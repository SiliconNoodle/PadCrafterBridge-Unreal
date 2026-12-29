#include "PadCrafterExporter.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "EnhancedActionKeyMapping.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "PadCrafterLayout.h"
#include "PadCrafterSync.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "PadCrafterExport"

bool PadCrafterExport::Run(const FPadCrafterExportRequest& Request, FString& OutUrl, TArray<FString>& OutNotes,
	FString& OutError)
{
	using namespace PadCrafterSync;

	UPadCrafterLayout* Layout = Request.Layout;
	PadCrafterCore::Layout Url;
	FString NewPackageName;

	if (Layout)
	{
		if (!PadCrafterCore::Parse(ToUtf8(Layout->SourceUrl), Url))
		{
			OutError = TEXT("The layout asset does not hold a valid PadCrafter URL.");
			return false;
		}
	}
	else
	{
		const FString Name = FromUtf8(PadCrafterCore::AssetSuffix(ToUtf8(Request.LayoutName)));
		const FString Root = Request.Folder.TrimStartAndEnd();
		NewPackageName = Root / (TEXT("PC_") + Name);
		if (Name.IsEmpty() || !Root.StartsWith(TEXT("/Game")) || !FPackageName::IsValidLongPackageName(NewPackageName))
		{
			OutError = TEXT("Enter a layout name and a folder under /Game.");
			return false;
		}
		if (PackageTaken(NewPackageName))
		{
			OutError = NewPackageName + TEXT(" already exists. Choose it as the layout, or use another name.");
			return false;
		}
		if (Request.Contexts.Num() == 0)
		{
			OutError = TEXT("Choose at least one mapping context.");
			return false;
		}
		Url = PadCrafterCore::NewLayout();
	}

	// Match each mapping context in the URL to its asset, then add the new ones.
	TArray<FString> Names;
	TArray<UInputMappingContext*> Assets;
	for (const std::string& NameUtf8 : PadCrafterCore::UniqueTabNames(Url))
	{
		if (!Layout)
		{
			break;
		}
		const FString Name = FromUtf8(NameUtf8);
		UInputMappingContext* Asset = nullptr;
		for (const FPadCrafterContextRecord& Record : Layout->Contexts)
		{
			if (Record.Tab == Name)
			{
				Asset = Record.Context.LoadSynchronous();
			}
		}
		if (!Asset)
		{
			OutNotes.Add(FString::Printf(TEXT("Mapping context \"%s\" has no asset, so it was left as it was."), *Name));
		}
		Names.Add(Name);
		Assets.Add(Asset);
	}

	bool bChanged = false;
	for (UInputMappingContext* Context : Request.Contexts)
	{
		if (!Context || Assets.Contains(Context))
		{
			continue;
		}
		const FString Base = FromUtf8(PadCrafterCore::HumanLabel(ToUtf8(Context->GetName()), "IMC_"));
		FString Name = Base;
		for (int32 Number = 2; Names.Contains(Name); ++Number)
		{
			Name = FString::Printf(TEXT("%s %d"), *Base, Number);
		}
		PadCrafterCore::AddTab(Url, ToUtf8(Name));
		Names.Add(Name);
		Assets.Add(Context);
		bChanged = true;
	}

	// Labels already used in the URL win over asset names.
	TMap<FString, FString> Labels;
	if (Layout)
	{
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			for (const auto& Pair : Baseline(Layout, Names[Index]))
			{
				const std::string Button = PadCrafterCore::ButtonForKey(ToUtf8(Pair.Key.GetFName().ToString()));
				const std::string Label = PadCrafterCore::SlotLabel(Url, Button, Index);
				if (Pair.Value.Num() == 1 && !Label.empty())
				{
					Labels.Add(*Pair.Value.CreateConstIterator(), FromUtf8(Label));
				}
			}
		}
	}
	auto LabelFor = [&Labels](const FString& Path)
	{
		if (const FString* Known = Labels.Find(Path))
		{
			return *Known;
		}
		return FromUtf8(PadCrafterCore::HumanLabel(ToUtf8(FPackageName::ObjectPathToObjectName(Path)), "IA_"));
	};

	std::vector<PadCrafterCore::Edit> Edits;
	bool bChords = false;
	bool bKeyboard = false;
	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		if (!Assets[Index])
		{
			continue;
		}
		for (const FEnhancedActionKeyMapping& Mapping : Assets[Index]->GetMappings())
		{
			bChords |= IsChorded(Mapping);
			bKeyboard |= !Mapping.Key.IsGamepadKey();
		}

		const TMap<FKey, TSet<FString>> Current = GamepadState(Assets[Index]);
		const TMap<FKey, TSet<FString>> LastSync = Baseline(Layout, Names[Index]);
		TSet<FKey> Keys;
		for (const auto& Pair : Current) { Keys.Add(Pair.Key); }
		for (const auto& Pair : LastSync) { Keys.Add(Pair.Key); }

		for (const FKey& Key : Keys)
		{
			const TSet<FString> Paths = Current.FindRef(Key);
			// Unchanged buttons keep their text exactly as it was.
			if (ToCore(Paths) == ToCore(LastSync.FindRef(Key)))
			{
				continue;
			}
			TArray<FString> Parts;
			for (const FString& Path : Paths)
			{
				Parts.Add(LabelFor(Path));
			}
			Parts.Sort();
			if (Parts.Num() > 1)
			{
				OutNotes.Add(FString::Printf(TEXT("%s in \"%s\" has several actions, written as one label."),
					*Key.GetDisplayName().ToString(), *Names[Index]));
			}

			PadCrafterCore::Edit Edit;
			Edit.Button = PadCrafterCore::ButtonForKey(ToUtf8(Key.GetFName().ToString()));
			Edit.Tab = Index;
			Edit.Label = ToUtf8(FString::Join(Parts, TEXT(" / ")));
			Edits.push_back(Edit);
		}
	}

	bChanged |= !Edits.empty();
	for (const std::string& Dropped : PadCrafterCore::ApplyEdits(Url, Edits))
	{
		OutNotes.Add(FString::Printf(TEXT("\"%s\" is no longer on a button, so its keyboard and mouse icons were dropped."),
			*FromUtf8(Dropped)));
	}
	if (bChords)
	{
		OutNotes.Add(TEXT("Chord mappings are not exported yet."));
	}
	if (bKeyboard)
	{
		OutNotes.Add(TEXT("Keyboard and mouse mappings are not read from Unreal yet. Icons already in the URL are kept."));
	}

	if (bChanged)
	{
		const FDateTime Now = FDateTime::UtcNow();
		const int64 Milliseconds = Now.ToUnixTimestamp() * 1000 + Now.GetMillisecond();
		PadCrafterCore::SetValue(Url, "timestamp", ToUtf8(FString::Printf(TEXT("%lld"), Milliseconds)));
	}
	OutUrl = FromUtf8(PadCrafterCore::Build(Url));

	// Record this export as the last sync, so a later import compares against it.
	const FScopedTransaction Transaction(LOCTEXT("Export", "Export PadCrafter URL"));
	if (!Layout)
	{
		UPackage* NewPackage = CreatePackage(*NewPackageName);
		Layout = NewObject<UPadCrafterLayout>(NewPackage, *FPackageName::GetShortName(NewPackageName),
			RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Layout);
	}
	Layout->Modify();
	Layout->SourceUrl = OutUrl;

	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		if (!Assets[Index])
		{
			continue;
		}
		const FString& Name = Names[Index];
		Layout->Contexts.RemoveAll([&Name](const FPadCrafterContextRecord& Record) { return Record.Tab == Name; });
		FPadCrafterContextRecord& Record = Layout->Contexts.AddDefaulted_GetRef();
		Record.Tab = Name;
		Record.Context = Assets[Index];

		for (const auto& Pair : GamepadState(Assets[Index]))
		{
			FPadCrafterKeyRecord& KeyRecord = Record.Keys.AddDefaulted_GetRef();
			KeyRecord.Key = Pair.Key;
			KeyRecord.ActionPaths = Pair.Value.Array();

			// Remember which asset each label means, for the next import.
			const std::string Button = PadCrafterCore::ButtonForKey(ToUtf8(Pair.Key.GetFName().ToString()));
			const FString Label = FromUtf8(PadCrafterCore::SlotLabel(Url, Button, Index));
			if (Pair.Value.Num() == 1 && !Label.IsEmpty())
			{
				const FString Id = ActionId(PadCrafterCore::IsStick(Button), Name, Label);
				const FString Path = *Pair.Value.CreateConstIterator();
				Layout->Actions.RemoveAll([&Id](const FPadCrafterActionRecord& Old) { return Old.Id == Id; });
				FPadCrafterActionRecord& ActionRecord = Layout->Actions.AddDefaulted_GetRef();
				ActionRecord.Id = Id;
				ActionRecord.Action = TSoftObjectPtr<UInputAction>(FSoftObjectPath(Path));
			}
		}
	}
	Layout->MarkPackageDirty();
	return true;
}

#undef LOCTEXT_NAMESPACE
