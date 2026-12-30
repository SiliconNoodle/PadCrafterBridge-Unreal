#include "PadCrafterImporter.h"

#include <algorithm>

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "EnhancedActionKeyMapping.h"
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
	RootFolder = Root;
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

	std::vector<std::string> Notes;
	for (int32 Index = 0; Index < Contexts.Num(); ++Index)
	{
		const FString ContextName = Contexts[Index].Tab;

		// What the previous URL said, to recognise labels that export combined.
		std::vector<PadCrafterCore::Bind> Old;
		for (int32 OldTab = 0; OldTab < static_cast<int32>(PreviousTabs.size()); ++OldTab)
		{
			if (FromUtf8(PreviousTabs[OldTab]) == ContextName)
			{
				Old = PadCrafterCore::Desired(Previous, OldTab);
			}
		}
		const FInputState LastSync = Baseline(Layout, ContextName);
		const FInputState Current = State(Contexts[Index].Existing, &Warnings);

		for (const PadCrafterCore::Bind& Bind : PadCrafterCore::Desired(Parsed, Index, &Notes))
		{
			const FString Input = FromUtf8(Bind.Input);
			const FString Label = FromUtf8(Bind.Label);
			TArray<FPadCrafterWanted>& Wanted = Contexts[Index].Wanted.FindOrAdd(Input);

			// Export writes several actions on one input as "A / B". Unchanged, it means the same ones.
			const bool bUnchanged = Label.Contains(TEXT(" / "))
				&& LastSync.FindRef(Input).Num() > 1
				&& std::any_of(Old.begin(), Old.end(), [&Bind](const PadCrafterCore::Bind& Other)
				{
					return Other.Input == Bind.Input && Other.Label == Bind.Label;
				});
			if (bUnchanged)
			{
				for (const FString& Value : LastSync.FindRef(Input))
				{
					FString Path;
					FPadCrafterWanted Item;
					UnpackBinding(Value, Path, Item.Trigger, Item.Direction);
					UInputAction* Known = LoadObject<UInputAction>(nullptr, *Path, nullptr, LOAD_NoWarn);
					if (!Known)
					{
						continue;
					}
					Item.Action = Actions.IndexOfByPredicate(
						[Known](const FPadCrafterActionPlan& Plan) { return Plan.Existing == Known; });
					if (Item.Action == INDEX_NONE)
					{
						Item.Action = Actions.AddDefaulted();
						Actions[Item.Action].Label = Known->GetName();
						Actions[Item.Action].Existing = Known;
					}
					Wanted.Add(Item);
				}
				continue;
			}

			const FString TabPart = bShare ? FString() : ContextName;
			const std::string MatchKey = PadCrafterCore::MatchName(ToUtf8(TabPart) + Bind.Label);
			const FString Id = ActionId(Bind.bTwoD, ContextName, Label);

			int32 ActionIndex = Actions.IndexOfByPredicate(
				[&Id](const FPadCrafterActionPlan& Plan) { return Plan.Id == Id; });

			if (ActionIndex == INDEX_NONE)
			{
				ActionIndex = Actions.AddDefaulted();
				FPadCrafterActionPlan& Action = Actions[ActionIndex];
				Action.Id = Id;
				Action.Label = Label;
				Action.Type = Bind.bTwoD ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;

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
							|| Data.AssetName.ToString().StartsWith(TEXT("IA_Modifier_"))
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
						// Prefer the match this mapping context already uses on this input.
						const TSet<FString> Used = Current.FindRef(Input);
						const FAssetData* Preferred = Action.Candidates.FindByPredicate(
							[&Used](const FAssetData& Data)
							{
								for (const FString& Value : Used)
								{
									if (Value.StartsWith(Data.GetObjectPathString() + TEXT("|")))
									{
										return true;
									}
								}
								return false;
							});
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

			Wanted.Add(FPadCrafterWanted{ ActionIndex, Bind.Trigger, FromUtf8(Bind.Direction) });
		}
	}

	for (const std::string& Note : Notes)
	{
		Warnings.AddUnique(FromUtf8(Note));
	}
	if (!FindObject<UClass>(nullptr, TEXT("/Script/EnhancedInput.InputTriggerRepeatedTap")))
	{
		for (const FPadCrafterContextPlan& Context : Contexts)
		{
			for (const auto& Pair : Context.Wanted)
			{
				for (const FPadCrafterWanted& Item : Pair.Value)
				{
					if (Item.Trigger == PadCrafterCore::ETrigger::DoubleTap)
					{
						Warnings.AddUnique(TEXT("This engine has no Repeated Tap trigger, so double taps are mapped without one."));
					}
				}
			}
		}
	}
	return true;
}

void FPadCrafterImport::ComputeChanges()
{
	using namespace PadCrafterSync;

	Changes.Reset();
	for (int32 Index = 0; Index < Contexts.Num(); ++Index)
	{
		const FPadCrafterContextPlan& Context = Contexts[Index];
		const FInputState LastSync = Context.Existing ? Baseline(Layout, Context.Tab) : FInputState();
		const FInputState Current = State(Context.Existing);

		TSet<FString> Inputs;
		for (const auto& Pair : Context.Wanted) { Inputs.Add(Pair.Key); }
		for (const auto& Pair : LastSync) { Inputs.Add(Pair.Key); }
		for (const auto& Pair : Current) { Inputs.Add(Pair.Key); }

		for (const FString& Input : Inputs)
		{
			FPadCrafterKeyChange Change;
			Change.Context = Index;
			Change.Input = Input;
			Change.Current = Current.FindRef(Input);

			TArray<FString> Labels;
			if (const TArray<FPadCrafterWanted>* Wanted = Context.Wanted.Find(Input))
			{
				for (const FPadCrafterWanted& Item : *Wanted)
				{
					Change.Url.Add(PackBinding(Actions[Item.Action].Path(), Item.Trigger, Item.Direction));
					FString Text = FromUtf8(PadCrafterCore::ComposeLabel(
						{ PadCrafterCore::Part{ ToUtf8(Actions[Item.Action].Label), Item.Trigger } }));
					if (!Item.Direction.IsEmpty())
					{
						Text += TEXT(" [") + Item.Direction + TEXT("]");
					}
					Labels.AddUnique(Text);
				}
			}
			Change.UrlText = Labels.Num() ? FString::Join(Labels, TEXT(" + ")) : FString(TEXT("(none)"));

			Change.Decision = PadCrafterCore::Decide(ToCore(LastSync.FindRef(Input)), ToCore(Change.Url),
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

	for (int32 Index = 0; Index < Contexts.Num(); ++Index)
	{
		FInputState Target;
		for (const FPadCrafterKeyChange& Change : Changes)
		{
			if (Change.Context == Index && Change.bUseUrl)
			{
				Target.Add(Change.Input, Change.Url);
			}
		}
		if (Target.Num() > 0 && !ApplyState(Contexts[Index].Existing, Target, RootFolder, OutError))
		{
			return false;
		}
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
		for (const auto& Pair : Context.Wanted)
		{
			FPadCrafterKeyRecord& KeyRecord = Record.Keys.AddDefaulted_GetRef();
			KeyRecord.Input = Pair.Key;
			for (const FPadCrafterWanted& Item : Pair.Value)
			{
				KeyRecord.ActionPaths.AddUnique(PackBinding(Actions[Item.Action].Path(), Item.Trigger, Item.Direction));
			}
		}
	}
	Layout->MarkPackageDirty();
	return true;
}

#undef LOCTEXT_NAMESPACE
