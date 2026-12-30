#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "InputCoreTypes.h"
#include "PadCrafterLayout.generated.h"

class UInputAction;
class UInputMappingContext;

USTRUCT()
struct FPadCrafterActionRecord
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "PadCrafter")
	FString Id;

	UPROPERTY(EditAnywhere, Category = "PadCrafter")
	TSoftObjectPtr<UInputAction> Action;
};

/** What the URL held for one key at the last import. */
USTRUCT()
struct FPadCrafterKeyRecord
{
	GENERATED_BODY()

	/** Key with any modifiers, such as "SpaceBar" or "Ctrl+E". */
	UPROPERTY(VisibleAnywhere, Category = "PadCrafter")
	FString Input;

	/** Written by version 0.2 and earlier instead of Input. */
	UPROPERTY()
	FKey Key;

	/** "path|trigger|direction". Version 0.2 and earlier wrote the path alone. */
	UPROPERTY(VisibleAnywhere, Category = "PadCrafter")
	TArray<FString> ActionPaths;
};

USTRUCT()
struct FPadCrafterContextRecord
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "PadCrafter", meta = (DisplayName = "Mapping Context Name"))
	FString Tab;

	UPROPERTY(EditAnywhere, Category = "PadCrafter")
	TSoftObjectPtr<UInputMappingContext> Context;

	UPROPERTY(VisibleAnywhere, Category = "PadCrafter")
	TArray<FPadCrafterKeyRecord> Keys;
};

/** Keeps the whole URL, so nothing Unreal cannot express is lost. */
UCLASS()
class UPadCrafterLayout : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, Category = "PadCrafter")
	FString SourceUrl;

	UPROPERTY(VisibleAnywhere, Category = "PadCrafter")
	TArray<FPadCrafterActionRecord> Actions;

	UPROPERTY(VisibleAnywhere, Category = "PadCrafter")
	TArray<FPadCrafterContextRecord> Contexts;

	virtual bool IsEditorOnly() const override { return true; }
};
