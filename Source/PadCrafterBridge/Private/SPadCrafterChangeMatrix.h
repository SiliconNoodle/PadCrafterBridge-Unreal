#pragma once

#include "CoreMinimal.h"
#include "PadCrafterImporter.h"
#include "Widgets/SCompoundWidget.h"

class SVerticalBox;
class SWindow;

/** One window showing every change, with a choice of side for each. */
class SPadCrafterChangeMatrix : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPadCrafterChangeMatrix) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, FPadCrafterImport* InImport, TSharedRef<SWindow> InWindow);
	bool WasAccepted() const { return bAccepted; }

private:
	/** Recomputes the changes, keeping the choices already made. */
	void Refresh();
	TSharedRef<SWidget> BuildMatrix();
	TSharedRef<SWidget> BuildActionPickers();

	FPadCrafterImport* Import = nullptr;
	TWeakPtr<SWindow> Window;
	TSharedPtr<SVerticalBox> MatrixHolder;
	TArray<TSharedPtr<TArray<TSharedPtr<FString>>>> PickerOptions;
	TMap<FString, bool> Choices;
	bool bAccepted = false;
};
