#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;
class SMultiLineEditableTextBox;
class SVerticalBox;

class SPadCrafterExportDialog : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPadCrafterExportDialog) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	void SelectLayout(TSharedPtr<FString> Item);
	void RebuildContextList();
	const FAssetData* SelectedLayoutData() const;
	FReply OnExport();

	TArray<FAssetData> LayoutAssets;
	TArray<FAssetData> ContextAssets;
	TArray<TSharedPtr<FString>> LayoutOptions;
	TSharedPtr<FString> Selected;
	TSet<FString> InLayout;  // context paths the layout already has
	TSet<FString> Checked;   // context paths ticked by the user
	FString ExportedUrl;

	TSharedPtr<SVerticalBox> ContextList;
	TSharedPtr<SEditableTextBox> FolderBox;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SMultiLineEditableTextBox> UrlOutput;
	TSharedPtr<SMultiLineEditableTextBox> Notes;
};
