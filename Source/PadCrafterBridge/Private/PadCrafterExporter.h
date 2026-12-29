#pragma once

#include "CoreMinimal.h"

class UInputMappingContext;
class UPadCrafterLayout;

struct FPadCrafterExportRequest
{
	/** Null to start a new layout from the mapping contexts alone. */
	UPadCrafterLayout* Layout = nullptr;
	/** Used only when Layout is null. */
	FString Folder;
	FString LayoutName;
	/** Mapping contexts to add. Those the layout already has are always included. */
	TArray<UInputMappingContext*> Contexts;
};

namespace PadCrafterExport
{
/** Builds the URL from the assets and records it in the layout asset. */
bool Run(const FPadCrafterExportRequest& Request, FString& OutUrl, TArray<FString>& OutNotes, FString& OutError);
}
