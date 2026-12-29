#include "SPadCrafterImportDialog.h"

#include "Editor.h"
#include "InputAction.h"
#include "Misc/MessageDialog.h"
#include "PadCrafterSettings.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PadCrafterDialog"

void SPadCrafterImportDialog::Construct(const FArguments& InArgs)
{
	// Editing any field means the preview must be run again.
	auto Invalidate = [this](const FText&) { bPreviewed = false; };

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Url", "PadCrafter URL")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[ SAssignNew(UrlBox, SEditableTextBox).OnTextChanged_Lambda(Invalidate) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Folder", "Content folder")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[
			SAssignNew(FolderBox, SEditableTextBox)
			.Text(FText::FromString(GetDefault<UPadCrafterSettings>()->DefaultFolder))
			.OnTextChanged_Lambda(Invalidate)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2)
		[ SNew(STextBlock).Text(LOCTEXT("Name", "Layout name (use the same name to re-import)")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[ SAssignNew(NameBox, SEditableTextBox).OnTextChanged_Lambda(Invalidate) ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(8)
		[ SAssignNew(Output, SMultiLineEditableTextBox).IsReadOnly(true) ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
			[
				SNew(SButton).Text(LOCTEXT("Preview", "Preview"))
				.OnClicked(this, &SPadCrafterImportDialog::OnPreview)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Import", "Import"))
				.IsEnabled_Lambda([this]() { return bPreviewed; })
				.OnClicked(this, &SPadCrafterImportDialog::OnImport)
			]
		]
	];
}

bool SPadCrafterImportDialog::Analyze(FPadCrafterImport& Import)
{
	FString Error;
	if (!Import.Analyze(UrlBox->GetText().ToString(), FolderBox->GetText().ToString(),
		NameBox->GetText().ToString(), Error))
	{
		Output->SetText(FText::FromString(Error));
		return false;
	}
	return true;
}

FReply SPadCrafterImportDialog::OnPreview()
{
	FPadCrafterImport Import;
	bPreviewed = Analyze(Import);
	if (bPreviewed)
	{
		Import.ComputeChanges();
		Output->SetText(FText::FromString(Import.Describe()));
	}
	return FReply::Handled();
}

FReply SPadCrafterImportDialog::OnImport()
{
	// Analyzed again, in case assets changed since the preview.
	FPadCrafterImport Import;
	if (!Analyze(Import))
	{
		return FReply::Handled();
	}

	for (FPadCrafterActionPlan& Action : Import.Actions)
	{
		if (Action.IsAmbiguous() && !ChooseAction(Action))
		{
			return FReply::Handled();
		}
	}

	Import.ComputeChanges();
	if (!ResolveConflicts(Import))
	{
		return FReply::Handled();
	}

	const FString Summary = Import.Describe();
	FString Error;
	const bool bOk = Import.Apply(Error);
	Output->SetText(FText::FromString(bOk
		? TEXT("Imported. Save the new and changed assets.\n\n") + Summary
		: TEXT("Import stopped: ") + Error + TEXT("\nUse Undo to revert mapping changes.")));
	bPreviewed = false;
	return FReply::Handled();
}

bool SPadCrafterImportDialog::ChooseAction(FPadCrafterActionPlan& Action) const
{
	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("Choose", "Choose an Input Action"))
		.SizingRule(ESizingRule::Autosized)
		.SupportsMinimize(false)
		.SupportsMaximize(false);

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8)
		[
			SNew(STextBlock).Text(FText::Format(
				LOCTEXT("Several", "Several actions match \"{0}\". Which one should be used?"),
				FText::FromString(Action.Label)))
		];

	for (const FAssetData& Candidate : Action.Candidates)
	{
		Box->AddSlot().AutoHeight().Padding(8, 2)
		[
			SNew(SButton)
			.Text(FText::FromString(Candidate.GetObjectPathString()))
			.OnClicked_Lambda([&Action, Candidate, Window]()
			{
				Action.Existing = Cast<UInputAction>(Candidate.GetAsset());
				Window->RequestDestroyWindow();
				return FReply::Handled();
			})
		];
	}

	Window->SetContent(Box);
	GEditor->EditorAddModalWindow(Window);
	return Action.Existing != nullptr;
}

bool SPadCrafterImportDialog::ResolveConflicts(FPadCrafterImport& Import) const
{
	bool bAll = false;
	bool bAllUseUrl = false;
	for (FPadCrafterKeyChange& Change : Import.Changes)
	{
		if (Change.Decision != PadCrafterCore::EDecision::Conflict)
		{
			continue;
		}
		if (!bAll)
		{
			const FText Question = FText::Format(LOCTEXT("Conflict",
				"Tab \"{0}\", {1}: the URL and the assets differ.\n\nURL: {2}\nUnreal: {3}\n\n"
				"Yes: use the URL.\nNo: keep what Unreal has."),
				FText::FromString(Import.Contexts[Change.Context].Tab), Change.Key.GetDisplayName(),
				FText::FromString(FPadCrafterImport::NamesOf(Change.Url)),
				FText::FromString(FPadCrafterImport::NamesOf(Change.Current)));
			const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgType::YesNoYesAllNoAllCancel, Question);
			if (Answer == EAppReturnType::Cancel)
			{
				return false;
			}
			bAll = Answer == EAppReturnType::YesAll || Answer == EAppReturnType::NoAll;
			bAllUseUrl = Answer == EAppReturnType::Yes || Answer == EAppReturnType::YesAll;
		}
		Change.bUseUrl = bAllUseUrl;
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
