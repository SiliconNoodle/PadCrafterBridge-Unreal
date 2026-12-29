#pragma once

#include "CoreMinimal.h"
#include "PadCrafterImporter.h"
#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;
class SMultiLineEditableTextBox;

class SPadCrafterImportDialog : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPadCrafterImportDialog) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	FReply OnPreview();
	FReply OnImport();
	bool Analyze(FPadCrafterImport& Import);
	/** Returns false if the user closed the window without choosing. */
	bool ChooseAction(FPadCrafterActionPlan& Action) const;
	bool ResolveConflicts(FPadCrafterImport& Import) const;

	TSharedPtr<SEditableTextBox> UrlBox;
	TSharedPtr<SEditableTextBox> FolderBox;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SMultiLineEditableTextBox> Output;
	bool bPreviewed = false;
};
