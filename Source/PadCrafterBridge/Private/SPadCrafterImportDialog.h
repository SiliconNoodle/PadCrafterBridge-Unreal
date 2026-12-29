#pragma once

#include "CoreMinimal.h"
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
	FReply OnImport();

	TSharedPtr<SEditableTextBox> UrlBox;
	TSharedPtr<SEditableTextBox> FolderBox;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SMultiLineEditableTextBox> Output;
};
