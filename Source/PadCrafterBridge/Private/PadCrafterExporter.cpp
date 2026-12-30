#include "PadCrafterExporter.h"

#include "AssetRegistry/AssetRegistryModule.h"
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

	const std::string Original = PadCrafterCore::Build(Url);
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
	}

	// Labels already used in the URL win over asset names.
	TMap<FString, FString> Labels;
	if (Layout)
	{
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			const std::vector<PadCrafterCore::Bind> InUrl = PadCrafterCore::Desired(Url, Index);
			for (const auto& Pair : Baseline(Layout, Names[Index]))
			{
				if (Pair.Value.Num() != 1)
				{
					continue;
				}
				FString Path;
				FString Direction;
				PadCrafterCore::ETrigger Trigger;
				UnpackBinding(*Pair.Value.CreateConstIterator(), Path, Trigger, Direction);
				for (const PadCrafterCore::Bind& Bind : InUrl)
				{
					if (FromUtf8(Bind.Input) == Pair.Key)
					{
						Labels.Add(Path, FromUtf8(Bind.Label));
						break;
					}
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

	std::vector<std::string> Notes;
	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		if (!Assets[Index])
		{
			continue;
		}
		const FInputState Current = State(Assets[Index], &OutNotes);
		const FInputState LastSync = Baseline(Layout, Names[Index]);

		TSet<FString> Inputs;
		for (const auto& Pair : Current) { Inputs.Add(Pair.Key); }
		for (const auto& Pair : LastSync) { Inputs.Add(Pair.Key); }

		// Unchanged inputs keep their text exactly as it was.
		std::set<std::string> Changed;
		for (const FString& Input : Inputs)
		{
			if (ToCore(Current.FindRef(Input)) != ToCore(LastSync.FindRef(Input)))
			{
				Changed.insert(ToUtf8(Input));
			}
		}

		std::vector<PadCrafterCore::Bind> Binds;
		for (const auto& Pair : Current)
		{
			for (const FString& Value : Pair.Value)
			{
				FString Path;
				FString Direction;
				PadCrafterCore::Bind Bind;
				UnpackBinding(Value, Path, Bind.Trigger, Direction);
				Bind.Input = ToUtf8(Pair.Key);
				Bind.Label = ToUtf8(LabelFor(Path));
				Bind.Direction = ToUtf8(Direction);
				const UInputAction* Action = LoadObject<UInputAction>(nullptr, *Path, nullptr, LOAD_NoWarn);
				Bind.bTwoD = Action && Action->ValueType == EInputActionValueType::Axis2D;
				Binds.push_back(Bind);
			}
		}
		PadCrafterCore::ExportTab(Url, Index, Binds, Changed, Notes);
	}
	for (const std::string& Note : Notes)
	{
		OutNotes.AddUnique(FromUtf8(Note));
	}

	if (PadCrafterCore::Build(Url) != Original)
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

		const FInputState Current = State(Assets[Index]);
		for (const auto& Pair : Current)
		{
			FPadCrafterKeyRecord& KeyRecord = Record.Keys.AddDefaulted_GetRef();
			KeyRecord.Input = Pair.Key;
			KeyRecord.ActionPaths = Pair.Value.Array();
		}

		// Remember which asset each label means, for the next import.
		for (const PadCrafterCore::Bind& Bind : PadCrafterCore::Desired(Url, Index))
		{
			const TSet<FString> Values = Current.FindRef(FromUtf8(Bind.Input));
			if (Values.Num() != 1)
			{
				continue;
			}
			FString Path;
			FString Direction;
			PadCrafterCore::ETrigger Trigger;
			UnpackBinding(*Values.CreateConstIterator(), Path, Trigger, Direction);
			const FString Id = ActionId(Bind.bTwoD, Name, FromUtf8(Bind.Label));
			Layout->Actions.RemoveAll([&Id](const FPadCrafterActionRecord& Old) { return Old.Id == Id; });
			FPadCrafterActionRecord& ActionRecord = Layout->Actions.AddDefaulted_GetRef();
			ActionRecord.Id = Id;
			ActionRecord.Action = TSoftObjectPtr<UInputAction>(FSoftObjectPath(Path));
		}
	}
	Layout->MarkPackageDirty();
	return true;
}

#undef LOCTEXT_NAMESPACE
