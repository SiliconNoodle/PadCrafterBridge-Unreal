#include "SPadCrafterExportDialog.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "InputMappingContext.h"
#include "PadCrafterExporter.h"
#include "PadCrafterLayout.h"
#include "PadCrafterSettings.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PadCrafterExportDialog"

void SPadCrafterExportDialog::Construct(const FArguments& InArgs)
{
	IAssetRegistry& Registry = IAssetRegistry::GetChecked();
	Registry.GetAssetsByClass(UPadCrafterLayout::StaticClass()->GetClassPathName(), LayoutAssets, true);
	Registry.GetAssetsByClass(UInputMappingContext::StaticClass()->GetClassPathName(), ContextAssets, true);
	ContextAssets.RemoveAll([](const FAssetData& Data) { return Data.PackageName.ToString().StartsWith(TEXT("/Engine")); });
	ContextAssets.Sort([](const FAssetData& A, const FAssetData& B)
	{
		return A.GetObjectPathString() < B.GetObjectPathString();
	});

	LayoutOptions.Add(MakeShared<FString>(TEXT("(New layout)")));
	for (const FAssetData& Data : LayoutAssets)
	{
		LayoutOptions.Add(MakeShared<FString>(Data.GetObjectPathString()));
	}
	Selected = LayoutOptions[0];

	auto IsNew = [this]() { return SelectedLayoutData() == nullptr; };

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Layout", "Layout")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[
			SNew(SComboBox<TSharedPtr<FString>>)
			.OptionsSource(&LayoutOptions)
			.InitiallySelectedItem(Selected)
			.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) -> TSharedRef<SWidget>
			{
				return SNew(STextBlock).Text(FText::FromString(*Item));
			})
			.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type) { SelectLayout(Item); })
			[
				SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(*Selected); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Folder", "Content folder (new layout only)")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[
			SAssignNew(FolderBox, SEditableTextBox)
			.Text(FText::FromString(GetDefault<UPadCrafterSettings>()->DefaultFolder))
			.IsEnabled_Lambda(IsNew)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Name", "Layout name (new layout only)")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[ SAssignNew(NameBox, SEditableTextBox).IsEnabled_Lambda(IsNew) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Contexts", "Mapping contexts")) ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(8, 0)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[ SAssignNew(ContextList, SVerticalBox) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Url", "PadCrafter URL")) ]
		+ SVerticalBox::Slot().AutoHeight().MaxHeight(100).Padding(8, 0)
		[ SAssignNew(UrlOutput, SMultiLineEditableTextBox).IsReadOnly(true).AutoWrapText(true) ]
		+ SVerticalBox::Slot().AutoHeight().MaxHeight(100).Padding(8, 4)
		[ SAssignNew(Notes, SMultiLineEditableTextBox).IsReadOnly(true).AutoWrapText(true) ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
			[
				SNew(SButton).Text(LOCTEXT("Export", "Export and Copy"))
				.OnClicked(this, &SPadCrafterExportDialog::OnExport)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Open", "Open in Browser"))
				.IsEnabled_Lambda([this]() { return !ExportedUrl.IsEmpty(); })
				.OnClicked_Lambda([this]()
				{
					FPlatformProcess::LaunchURL(*ExportedUrl, nullptr, nullptr);
					return FReply::Handled();
				})
			]
		]
	];

	RebuildContextList();
}

const FAssetData* SPadCrafterExportDialog::SelectedLayoutData() const
{
	return LayoutAssets.FindByPredicate(
		[this](const FAssetData& Data) { return Selected.IsValid() && Data.GetObjectPathString() == *Selected; });
}

void SPadCrafterExportDialog::SelectLayout(TSharedPtr<FString> Item)
{
	if (!Item.IsValid())
	{
		return;
	}
	Selected = Item;
	InLayout.Reset();
	Checked.Reset();
	ExportedUrl.Reset();
	if (const FAssetData* Data = SelectedLayoutData())
	{
		if (const UPadCrafterLayout* Layout = Cast<UPadCrafterLayout>(Data->GetAsset()))
		{
			for (const FPadCrafterContextRecord& Record : Layout->Contexts)
			{
				InLayout.Add(Record.Context.ToSoftObjectPath().ToString());
			}
		}
	}
	RebuildContextList();
}

void SPadCrafterExportDialog::RebuildContextList()
{
	if (!ContextList.IsValid())
	{
		return;
	}
	ContextList->ClearChildren();
	for (const FAssetData& Data : ContextAssets)
	{
		const FString Path = Data.GetObjectPathString();
		ContextList->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SCheckBox)
			.IsEnabled(!InLayout.Contains(Path))
			.IsChecked_Lambda([this, Path]()
			{
				return InLayout.Contains(Path) || Checked.Contains(Path)
					? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([this, Path](ECheckBoxState State)
			{
				if (State == ECheckBoxState::Checked) { Checked.Add(Path); }
				else { Checked.Remove(Path); }
			})
			[ SNew(STextBlock).Text(FText::FromString(Path)) ]
		];
	}
}

FReply SPadCrafterExportDialog::OnExport()
{
	ExportedUrl.Reset();
	UrlOutput->SetText(FText::GetEmpty());

	FPadCrafterExportRequest Request;
	if (const FAssetData* Data = SelectedLayoutData())
	{
		Request.Layout = Cast<UPadCrafterLayout>(Data->GetAsset());
		if (!Request.Layout)
		{
			Notes->SetText(LOCTEXT("LoadFailed", "Could not load the layout asset."));
			return FReply::Handled();
		}
	}
	Request.Folder = FolderBox->GetText().ToString();
	Request.LayoutName = NameBox->GetText().ToString();
	for (const FAssetData& Data : ContextAssets)
	{
		if (Checked.Contains(Data.GetObjectPathString()))
		{
			Request.Contexts.Add(Cast<UInputMappingContext>(Data.GetAsset()));
		}
	}

	FString Url;
	FString Error;
	TArray<FString> Messages;
	if (!PadCrafterExport::Run(Request, Url, Messages, Error))
	{
		Notes->SetText(FText::FromString(Error));
		return FReply::Handled();
	}

	ExportedUrl = Url;
	UrlOutput->SetText(FText::FromString(Url));
	FPlatformApplicationMisc::ClipboardCopy(*Url);
	Messages.Insert(TEXT("Copied to the clipboard. Save the layout asset."), 0);
	Notes->SetText(FText::FromString(FString::Join(Messages, TEXT("\n"))));
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
