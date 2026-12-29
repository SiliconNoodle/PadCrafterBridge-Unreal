#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PadCrafterSettings.generated.h"

UCLASS(config = Editor, defaultconfig, meta = (DisplayName = "PadCrafter Bridge"))
class UPadCrafterSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** On: a label used in several mapping contexts is one Input Action. Off: each mapping context gets its own. */
	UPROPERTY(config, EditAnywhere, Category = "Import", meta = (DisplayName = "Share Actions Across Mapping Contexts"))
	bool bShareActionsAcrossTabs = true;

	UPROPERTY(config, EditAnywhere, Category = "Import")
	FString DefaultFolder = TEXT("/Game/Input/PadCrafter");

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
