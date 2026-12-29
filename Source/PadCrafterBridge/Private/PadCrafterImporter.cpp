#include "PadCrafterImporter.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "EnhancedActionKeyMapping.h"
#include "EnhancedInputLibrary.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/PackageName.h"
#include "PadCrafterLayout.h"
#include "PadCrafterSettings.h"
#include "PadCrafterSync.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "PadCrafterImport"

namespace PadCrafterImportLocal
{
using PadCrafterSync::ObjectPath;
using PadCrafterSync::PackageTaken;

template <typename T>
T* LoadIfPresent(const FString& Package)
{
	return PackageTaken(Package) ? LoadObject<T>(nullptr, *ObjectPath(Package), nullptr, LOAD_NoWarn) : nullptr;
}

template <typename T>
T* CreateAssetAt(const FString& Package)
{
	UPackage* NewPackage = CreatePackage(*Package);
	T* Asset = NewObject<T>(NewPackage, *FPackageName::GetShortName(Package),
		RF_Public | RF_Standalone | RF_Transactional);
	FAssetRegistryModule::AssetCreated(Asset);
	NewPackage->MarkPackageDirty();
	return Asset;
}

bool TypeFits(EInputActionValueType Wanted, EInputActionValueType Found)
{
	return Wanted == Found
		|| (Wanted == EInputActionValueType::Boolean && Found == EInputActionValueType::Axis1D);
}

/** Returns Base, or Base_2, Base_3... so that no planned or saved asset is overwritten. */
FString FreePackage(const FString& Base, TSet<FString>& Planned)
{
	FString Result = Base;
	for (int32 Number = 2; Planned.Contains(Result) || PackageTaken(Result); ++Number)
	{
		Result = FString::Printf(TEXT("%s_%d"), *Base, Number);
	}
	Planned.Add(Result);
	return Result;
}
}

FString FPadCrafterActionPlan::Path() const
{
	return Existing ? Existing->GetPathName() : PadCrafterSync::ObjectPath(NewPackage);
}

bool FPadCrafterImport::Analyze(const FString& Url, const FString& Folder, const FString& LayoutName,
	FString& OutError)
{
	using namespace PadCrafterImportLocal;
	using namespace PadCrafterSync;

	*this = FPadCrafterImport();
	SourceUrl = Url.TrimStartAndEnd();

	PadCrafterCore::Layout Parsed;
	if (!PadCrafterCore::Parse(ToUtf8(SourceUrl), Parsed))
	{
		OutError = TEXT("This is not a PadCrafter layout URL.");
		return false;
	}

	const FString Name = FromUtf8(PadCrafterCore::AssetSuffix(ToUtf8(LayoutName)));
	const FString Root = Folder.TrimStartAndEnd();
	LayoutPackage = Root / (TEXT("PC_") + Name);
	if (Name.IsEmpty() || !Root.StartsWith(TEXT("/Game")) || !FPackageName::IsValidLongPackageName(LayoutPackage))
	{
		OutError = TEXT("Enter a layout name and a folder under /Game.");
		return false;
	}

	IAssetRegistry& Registry = IAssetRegistry::GetChecked();
	if (Registry.IsLoadingAssets())
	{
		OutError = TEXT("Unreal is still scanning assets. Try again in a moment.");
		return false;
	}

	Layout = LoadIfPresent<UPadCrafterLayout>(LayoutPackage);
	if (!Layout && PackageTaken(LayoutPackage))
	{
		OutError = LayoutPackage + TEXT(" exists and is not a PadCrafter layout.");
		return false;
	}

	TArray<FAssetData> ExistingActions;
	Registry.GetAssetsByClass(UInputAction::StaticClass()->GetClassPathName(), ExistingActions, true);

	const bool bShare = GetDefault<UPadCrafterSettings>()->bShareActionsAcrossTabs;
	TSet<FString> Planned;
	Planned.Add(LayoutPackage);

	for (const std::string& TabUtf8 : PadCrafterCore::UniqueTabNames(Parsed))
	{
		const FString Tab = FromUtf8(TabUtf8);

		FPadCrafterContextPlan& Context = Contexts.AddDefaulted_GetRef();
		Context.Tab = Tab;

		if (Layout)
		{
			for (const FPadCrafterContextRecord& Record : Layout->Contexts)
			{
				if (Record.Tab == Tab)
				{
					Context.Existing = Record.Context.LoadSynchronous();
				}
			}
		}

		const FString Suffix = FromUtf8(PadCrafterCore::AssetSuffix(ToUtf8(Tab)));
		Context.Package = Root / FString::Printf(TEXT("IMC_%s_%s"), *Name, *Suffix);
		if (!Context.Existing)
		{
			Context.Existing = LoadIfPresent<UInputMappingContext>(Context.Package);
			if (!Context.Existing)
			{
				Context.Package = FreePackage(Context.Package, Planned);
			}
		}
		if (Context.Existing)
		{
			Context.Package = Context.Existing->GetOutermost()->GetName();
			Planned.Add(Context.Package);
		}
	}

	PadCrafterCore::Layout Previous;
	if (Layout)
	{
		PadCrafterCore::Parse(ToUtf8(Layout->SourceUrl), Previous);
	}
	const std::vector<std::string> PreviousTabs = PadCrafterCore::UniqueTabNames(Previous);

	int32 Chords = 0;
	TSet<FString> NoGamepadKey;

	for (const PadCrafterCore::Param& Param : Parsed.Params)
	{
		if (!Param.bBinding)
		{
			continue;
		}

		const bool bChord = Param.Name.find('#') != std::string::npos;
		const char* KeyName = PadCrafterCore::GamepadKeyName(Param.Name);
		const bool bStick = PadCrafterCore::IsStick(Param.Name);

		for (int32 Index = 0; Index < static_cast<int32>(Param.Slots.size()) && Index < Contexts.Num(); ++Index)
		{
			const std::string& LabelUtf8 = Param.Slots[Index].Label;
			if (LabelUtf8.empty())
			{
				continue;
			}
			if (bChord)
			{
				++Chords;
				continue;
			}
			if (!KeyName)
			{
				NoGamepadKey.Add(FromUtf8(Param.Name));
				continue;
			}

			const FString Label = FromUtf8(LabelUtf8);
			const FString TabPart = bShare ? FString() : Contexts[Index].Tab;
			const std::string MatchKey = PadCrafterCore::MatchName(ToUtf8(TabPart) + LabelUtf8);
			const FString Id = ActionId(bStick, Contexts[Index].Tab, Label);
			const FKey Key{FName(KeyName)};

			// Export writes a button with several actions as one label. If that label is
			// unchanged, it still means the same actions.
			TArray<int32> Combined;
			for (int32 Old = 0; Old < static_cast<int32>(PreviousTabs.size()); ++Old)
			{
				if (FromUtf8(PreviousTabs[Old]) != Contexts[Index].Tab
					|| PadCrafterCore::SlotLabel(Previous, Param.Name, Old) != LabelUtf8)
				{
					continue;
				}
				const TSet<FString> Paths = Baseline(Layout, Contexts[Index].Tab).FindRef(Key);
				if (Paths.Num() < 2)
				{
					continue;
				}
				for (const FString& Path : Paths)
				{
					if (UInputAction* Known = LoadObject<UInputAction>(nullptr, *Path, nullptr, LOAD_NoWarn))
					{
						int32 Found = Actions.IndexOfByPredicate(
							[Known](const FPadCrafterActionPlan& Plan) { return Plan.Existing == Known; });
						if (Found == INDEX_NONE)
						{
							Found = Actions.AddDefaulted();
							Actions[Found].Label = Known->GetName();
							Actions[Found].Existing = Known;
						}
						Combined.Add(Found);
					}
				}
			}
			if (Combined.Num() > 0)
			{
				for (const int32 Found : Combined)
				{
					Contexts[Index].UrlKeys.FindOrAdd(Key).AddUnique(Found);
				}
				continue;
			}

			int32 ActionIndex = Actions.IndexOfByPredicate(
				[&Id](const FPadCrafterActionPlan& Plan) { return Plan.Id == Id; });

			if (ActionIndex == INDEX_NONE)
			{
				ActionIndex = Actions.AddDefaulted();
				FPadCrafterActionPlan& Action = Actions[ActionIndex];
				Action.Id = Id;
				Action.Label = Label;
				Action.Type = bStick ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;

				// An action chosen at an earlier import wins over name matching.
				if (Layout)
				{
					for (const FPadCrafterActionRecord& Record : Layout->Actions)
					{
						if (Record.Id == Id)
						{
							Action.Existing = Record.Action.LoadSynchronous();
						}
					}
				}

				if (!Action.Existing && !MatchKey.empty())
				{
					for (const FAssetData& Data : ExistingActions)
					{
						if (Data.PackageName.ToString().StartsWith(TEXT("/Engine"))
							|| PadCrafterCore::MatchName(ToUtf8(Data.AssetName.ToString())) != MatchKey)
						{
							continue;
						}
						const UInputAction* Found = Cast<UInputAction>(Data.GetAsset());
						if (Found && TypeFits(Action.Type, Found->ValueType))
						{
							Action.Candidates.Add(Data);
						}
					}
					if (Action.Candidates.Num() > 0)
					{
						Action.Candidates.Sort([](const FAssetData& A, const FAssetData& B)
						{
							return A.GetObjectPathString() < B.GetObjectPathString();
						});
						// Prefer the match this mapping context already uses on this key.
						const TSet<FString> Used = GamepadState(Contexts[Index].Existing).FindRef(Key);
						const FAssetData* Preferred = Action.Candidates.FindByPredicate(
							[&Used](const FAssetData& Data) { return Used.Contains(Data.GetObjectPathString()); });
						Action.Existing = Cast<UInputAction>((Preferred ? *Preferred : Action.Candidates[0]).GetAsset());
					}
				}

				std::string Suffix = PadCrafterCore::AssetSuffix(ToUtf8(TabPart + TEXT(" ") + Label));
				if (Suffix.empty())
				{
					Suffix = "Unnamed";
				}
				Action.NewPackage = FreePackage(Root / (TEXT("IA_") + FromUtf8(Suffix)), Planned);
			}

			Contexts[Index].UrlKeys.FindOrAdd(Key).AddUnique(ActionIndex);
		}
	}

	if (Chords > 0)
	{
		Warnings.Add(FString::Printf(TEXT("%d chord bindings are not imported yet."), Chords));
	}
	if (NoGamepadKey.Num() > 0)
	{
		Warnings.Add(TEXT("No Unreal gamepad key, so not imported: ") + FString::Join(NoGamepadKey.Array(), TEXT(", ")));
	}
	Warnings.Add(TEXT("Keyboard and mouse bindings are not imported yet. They stay stored in the layout asset."));
	return true;
}

void FPadCrafterImport::ComputeChanges()
{
	using namespace PadCrafterSync;

	Changes.Reset();
	for (int32 Index = 0; Index < Contexts.Num(); ++Index)
	{
		const FPadCrafterContextPlan& Context = Contexts[Index];
		const TMap<FKey, TSet<FString>> LastSync = Context.Existing
			? Baseline(Layout, Context.Tab) : TMap<FKey, TSet<FString>>();
		const TMap<FKey, TSet<FString>> Current = GamepadState(Context.Existing);

		TSet<FKey> Keys;
		for (const auto& Pair : Context.UrlKeys) { Keys.Add(Pair.Key); }
		for (const auto& Pair : LastSync) { Keys.Add(Pair.Key); }
		for (const auto& Pair : Current) { Keys.Add(Pair.Key); }

		for (const FKey& Key : Keys)
		{
			FPadCrafterKeyChange Change;
			Change.Context = Index;
			Change.Key = Key;
			Change.Current = Current.FindRef(Key);

			TArray<FString> Labels;
			if (const TArray<int32>* Wanted = Context.UrlKeys.Find(Key))
			{
				for (const int32 ActionIndex : *Wanted)
				{
					Change.Url.Add(Actions[ActionIndex].Path());
					Labels.Add(Actions[ActionIndex].Label);
				}
			}
			Change.UrlText = Labels.Num() ? FString::Join(Labels, TEXT(" + ")) : FString(TEXT("(none)"));

			Change.Decision = PadCrafterCore::Decide(ToCore(LastSync.FindRef(Key)), ToCore(Change.Url),
				ToCore(Change.Current));
			// Where both sides changed, the URL is the default.
			Change.bUseUrl = Change.Decision == PadCrafterCore::EDecision::ApplyUrl
				|| Change.Decision == PadCrafterCore::EDecision::Conflict;
			Changes.Add(MoveTemp(Change));
		}
	}
}

bool FPadCrafterImport::Apply(FString& OutError)
{
	using namespace PadCrafterImportLocal;
	using namespace PadCrafterSync;

	const FScopedTransaction Transaction(LOCTEXT("Import", "Import PadCrafter layout"));

	for (FPadCrafterActionPlan& Action : Actions)
	{
		if (!Action.Existing)
		{
			Action.Existing = CreateAssetAt<UInputAction>(Action.NewPackage);
			Action.Existing->ValueType = Action.Type;
		}
	}

	for (FPadCrafterContextPlan& Context : Contexts)
	{
		if (!Context.Existing)
		{
			Context.Existing = CreateAssetAt<UInputMappingContext>(Context.Package);
		}
	}

	for (const FPadCrafterKeyChange& Change : Changes)
	{
		if (!Change.bUseUrl)
		{
			continue;
		}
		UInputMappingContext* Context = Contexts[Change.Context].Existing;
		Context->Modify();

		// Mappings present on both sides are not touched, so their triggers and modifiers survive.
		TArray<TPair<const UInputAction*, FKey>> ToRemove;
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Action && !IsChorded(Mapping) && CanonicalKey(Mapping.Key) == Change.Key
				&& !Change.Url.Contains(Mapping.Action->GetPathName()))
			{
				ToRemove.Emplace(Mapping.Action.Get(), Mapping.Key);
			}
		}
		for (const TPair<const UInputAction*, FKey>& Removal : ToRemove)
		{
			Context->UnmapKey(Removal.Key, Removal.Value);
		}
		for (const FString& Path : Change.Url)
		{
			if (!Change.Current.Contains(Path))
			{
				const UInputAction* Action = LoadObject<UInputAction>(nullptr, *Path);
				if (!Action)
				{
					OutError = TEXT("Could not load ") + Path;
					return false;
				}
				Context->MapKey(Action, Change.Key);
			}
		}
		Context->MarkPackageDirty();
		UEnhancedInputLibrary::RequestRebuildControlMappingsUsingContext(Context);
	}

	if (!Layout)
	{
		Layout = CreateAssetAt<UPadCrafterLayout>(LayoutPackage);
	}
	Layout->Modify();
	Layout->SourceUrl = SourceUrl;

	for (const FPadCrafterActionPlan& Action : Actions)
	{
		if (Action.Id.IsEmpty())
		{
			continue;
		}
		Layout->Actions.RemoveAll([&Action](const FPadCrafterActionRecord& Record) { return Record.Id == Action.Id; });
		FPadCrafterActionRecord& Record = Layout->Actions.AddDefaulted_GetRef();
		Record.Id = Action.Id;
		Record.Action = Action.Existing;
	}

	// The last-sync copy is what the URL said, even where the user kept the Unreal side.
	for (const FPadCrafterContextPlan& Context : Contexts)
	{
		Layout->Contexts.RemoveAll([&Context](const FPadCrafterContextRecord& Record) { return Record.Tab == Context.Tab; });
		FPadCrafterContextRecord& Record = Layout->Contexts.AddDefaulted_GetRef();
		Record.Tab = Context.Tab;
		Record.Context = Context.Existing;
		for (const auto& Pair : Context.UrlKeys)
		{
			FPadCrafterKeyRecord& KeyRecord = Record.Keys.AddDefaulted_GetRef();
			KeyRecord.Key = Pair.Key;
			for (const int32 ActionIndex : Pair.Value)
			{
				KeyRecord.ActionPaths.Add(Actions[ActionIndex].Path());
			}
		}
	}
	Layout->MarkPackageDirty();
	return true;
}

#undef LOCTEXT_NAMESPACE
