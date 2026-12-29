#include "SPadCrafterImportDialog.h"

#include "Editor.h"
#include "PadCrafterImporter.h"
#include "PadCrafterSettings.h"
#include "SPadCrafterChangeMatrix.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PadCrafterDialog"

void SPadCrafterImportDialog::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Url", "PadCrafter URL")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[ SAssignNew(UrlBox, SEditableTextBox) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Folder", "Content folder")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[
			SAssignNew(FolderBox, SEditableTextBox)
			.Text(FText::FromString(GetDefault<UPadCrafterSettings>()->DefaultFolder))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Name", "Layout name (use the same name to re-import)")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[ SAssignNew(NameBox, SEditableTextBox) ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(8)
		[ SAssignNew(Output, SMultiLineEditableTextBox).IsReadOnly(true) ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8)
		[
			SNew(SButton).Text(LOCTEXT("Review", "Review and Import..."))
			.OnClicked(this, &SPadCrafterImportDialog::OnImport)
		]
	];
}

FReply SPadCrafterImportDialog::OnImport()
{
	FPadCrafterImport Import;
	FString Error;
	if (!Import.Analyze(UrlBox->GetText().ToString(), FolderBox->GetText().ToString(),
		NameBox->GetText().ToString(), Error))
	{
		Output->SetText(FText::FromString(Error));
		return FReply::Handled();
	}

	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("ReviewTitle", "Review PadCrafter Changes"))
		.ClientSize(FVector2D(900, 600));
	TSharedRef<SPadCrafterChangeMatrix> Matrix = SNew(SPadCrafterChangeMatrix, &Import, Window);
	Window->SetContent(Matrix);
	GEditor->EditorAddModalWindow(Window);

	if (!Matrix->WasAccepted())
	{
		Output->SetText(LOCTEXT("Cancelled", "Cancelled. Nothing was changed."));
		return FReply::Handled();
	}

	const bool bOk = Import.Apply(Error);
	Output->SetText(FText::FromString(bOk
		? FString(TEXT("Imported. Save the new and changed assets."))
		: TEXT("Import stopped: ") + Error + TEXT("\nUse Undo to revert mapping changes.")));
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
