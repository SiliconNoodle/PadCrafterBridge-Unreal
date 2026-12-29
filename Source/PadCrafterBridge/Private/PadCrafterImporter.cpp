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
#include "ScopedTransaction.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "PadCrafterImport"

namespace PadCrafterImportLocal
{
std::string ToUtf8(const FString& In)
{
	const FTCHARToUTF8 Converted(*In);
	return std::string(Converted.Get(), Converted.Length());
}

FString FromUtf8(const std::string& In)
{
	return FString(UTF8_TO_TCHAR(In.c_str()));
}

std::set<std::string> ToCore(const TSet<FString>& Paths)
{
	std::set<std::string> Result;
	for (const FString& Path : Paths)
	{
		// Lower case, because Unreal object paths are not case sensitive.
		Result.insert(ToUtf8(Path.ToLower()));
	}
	return Result;
}

FString ObjectPath(const FString& Package)
{
	return Package + TEXT(".") + FPackageName::GetShortName(Package);
}

bool PackageTaken(const FString& Package)
{
	return FindPackage(nullptr, *Package) != nullptr || FPackageName::DoesPackageExist(Package);
}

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
	return Existing ? Existing->GetPathName() : PadCrafterImportLocal::ObjectPath(NewPackage);
}

bool FPadCrafterImport::Analyze(const FString& Url, const FString& Folder, const FString& LayoutName,
	FString& OutError)
{
	using namespace PadCrafterImportLocal;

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
	TSet<FString> TabIds, Planned;
	Planned.Add(LayoutPackage);

	for (const std::string& TabUtf8 : PadCrafterCore::TabNames(Parsed))
	{
		const FString Base = FromUtf8(TabUtf8);
		FString Tab = Base;
		for (int32 Number = 2; TabIds.Contains(Tab); ++Number)
		{
			Tab = FString::Printf(TEXT("%s %d"), *Base, Number);
		}
		TabIds.Add(Tab);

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
			const FString Id = FString::Printf(TEXT("%s|%s"), bStick ? TEXT("2D") : TEXT("Button"),
				MatchKey.empty() ? *(TabPart + Label) : *FromUtf8(MatchKey));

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
					if (Action.Candidates.Num() == 1)
					{
						Action.Existing = Cast<UInputAction>(Action.Candidates[0].GetAsset());
					}
				}

				std::string Suffix = PadCrafterCore::AssetSuffix(ToUtf8(TabPart + TEXT(" ") + Label));
				if (Suffix.empty())
				{
					Suffix = "Unnamed";
				}
				Action.NewPackage = FreePackage(Root / (TEXT("IA_") + FromUtf8(Suffix)), Planned);
			}

			Contexts[Index].UrlKeys.FindOrAdd(FKey(FName(KeyName))).AddUnique(ActionIndex);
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
	using namespace PadCrafterImportLocal;

	Changes.Reset();
	for (int32 Index = 0; Index < Contexts.Num(); ++Index)
	{
		const FPadCrafterContextPlan& Context = Contexts[Index];

		TMap<FKey, TSet<FString>> LastSync;
		if (Layout && Context.Existing)
		{
			for (const FPadCrafterContextRecord& Record : Layout->Contexts)
			{
				if (Record.Tab != Context.Tab)
				{
					continue;
				}
				for (const FPadCrafterKeyRecord& KeyRecord : Record.Keys)
				{
					for (const FString& Path : KeyRecord.ActionPaths)
					{
						// Follows redirectors, so a renamed action is not mistaken for a changed one.
						const UInputAction* Action = LoadObject<UInputAction>(nullptr, *Path, nullptr, LOAD_NoWarn);
						LastSync.FindOrAdd(KeyRecord.Key).Add(Action ? Action->GetPathName() : Path);
					}
				}
			}
		}

		// Only keys the URL uses now or used last time. Other mappings are left alone.
		TSet<FKey> Keys;
		for (const auto& Pair : Context.UrlKeys) { Keys.Add(Pair.Key); }
		for (const auto& Pair : LastSync) { Keys.Add(Pair.Key); }

		for (const FKey& Key : Keys)
		{
			FPadCrafterKeyChange Change;
			Change.Context = Index;
			Change.Key = Key;

			if (const TArray<int32>* Wanted = Context.UrlKeys.Find(Key))
			{
				for (const int32 ActionIndex : *Wanted)
				{
					Change.Url.Add(Actions[ActionIndex].Path());
				}
			}
			if (Context.Existing)
			{
				for (const FEnhancedActionKeyMapping& Mapping : Context.Existing->GetMappings())
				{
					if (Mapping.Key == Key && Mapping.Action)
					{
						Change.Current.Add(Mapping.Action->GetPathName());
					}
				}
			}

			Change.Decision = PadCrafterCore::Decide(ToCore(LastSync.FindRef(Key)), ToCore(Change.Url),
				ToCore(Change.Current));
			Change.bUseUrl = Change.Decision == PadCrafterCore::EDecision::ApplyUrl;
			Changes.Add(MoveTemp(Change));
		}
	}
}

FString FPadCrafterImport::NamesOf(const TSet<FString>& Paths)
{
	TArray<FString> Result;
	for (const FString& Path : Paths)
	{
		Result.Add(FPackageName::ObjectPathToObjectName(Path));
	}
	return Result.Num() ? FString::Join(Result, TEXT(" + ")) : FString(TEXT("nothing"));
}

FString FPadCrafterImport::Describe() const
{
	using namespace PadCrafterImportLocal;

	TArray<FString> Lines;
	Lines.Add(TEXT("ACTIONS"));
	for (const FPadCrafterActionPlan& Action : Actions)
	{
		if (Action.IsAmbiguous())
		{
			Lines.Add(FString::Printf(TEXT("  ask    %s (%d assets match)"), *Action.Label, Action.Candidates.Num()));
		}
		else
		{
			Lines.Add(FString::Printf(TEXT("  %s %s -> %s"), Action.Existing ? TEXT("reuse ") : TEXT("create"),
				*Action.Label, *Action.Path()));
		}
	}

	Lines.Add(TEXT("MAPPING CONTEXTS"));
	for (const FPadCrafterContextPlan& Context : Contexts)
	{
		Lines.Add(FString::Printf(TEXT("  %s %s"), Context.Existing ? TEXT("update") : TEXT("create"), *Context.Package));
	}

	Lines.Add(TEXT("KEY CHANGES"));
	for (const FPadCrafterKeyChange& Change : Changes)
	{
		if (Change.Decision == PadCrafterCore::EDecision::NoChange)
		{
			continue;
		}
		const TCHAR* Verb = Change.Decision == PadCrafterCore::EDecision::Conflict ? TEXT("ask ")
			: Change.Decision == PadCrafterCore::EDecision::KeepAsset ? TEXT("keep")
			: TEXT("set ");
		Lines.Add(FString::Printf(TEXT("  %s [%s] %s: Unreal has %s, URL has %s"), Verb,
			*Contexts[Change.Context].Tab, *Change.Key.ToString(), *NamesOf(Change.Current), *NamesOf(Change.Url)));
	}

	Lines.Add(TEXT("NOTES"));
	for (const FString& Warning : Warnings)
	{
		Lines.Add(TEXT("  ") + Warning);
	}
	return FString::Join(Lines, TEXT("\n"));
}

bool FPadCrafterImport::Apply(FString& OutError)
{
	using namespace PadCrafterImportLocal;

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
		for (const FString& Path : Change.Current)
		{
			if (!Change.Url.Contains(Path))
			{
				if (const UInputAction* Action = LoadObject<UInputAction>(nullptr, *Path))
				{
					Context->UnmapKey(Action, Change.Key);
				}
			}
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
