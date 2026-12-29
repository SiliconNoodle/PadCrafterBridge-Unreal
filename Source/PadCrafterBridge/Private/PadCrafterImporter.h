#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "PadCrafterCore.h"

class UInputAction;
class UInputMappingContext;
class UPadCrafterLayout;

struct FPadCrafterActionPlan
{
	FString Id;
	FString Label;
	FString NewPackage;                  // used when nothing existing is chosen
	EInputActionValueType Type = EInputActionValueType::Boolean;
	TArray<FAssetData> Candidates;       // more than one: ask the user
	UInputAction* Existing = nullptr;

	bool IsAmbiguous() const { return !Existing && Candidates.Num() > 1; }
	FString Path() const;
};

struct FPadCrafterContextPlan
{
	FString Tab;
	FString Package;
	UInputMappingContext* Existing = nullptr;
	TMap<FKey, TArray<int32>> UrlKeys;   // key -> indices into Actions
};

struct FPadCrafterKeyChange
{
	int32 Context = 0;
	FKey Key;
	TSet<FString> Url;       // action object paths
	TSet<FString> Current;
	PadCrafterCore::EDecision Decision = PadCrafterCore::EDecision::NoChange;
	bool bUseUrl = false;
};

/** Import in steps, so every question is answered before anything changes. */
class FPadCrafterImport
{
public:
	/** Reads the URL and looks for existing assets. Changes nothing. */
	bool Analyze(const FString& Url, const FString& Folder, const FString& LayoutName, FString& OutError);
	/** Three-way comparison of last import, URL and assets. Changes nothing. */
	void ComputeChanges();
	FString Describe() const;
	bool Apply(FString& OutError);
	static FString NamesOf(const TSet<FString>& Paths);

	TArray<FPadCrafterActionPlan> Actions;
	TArray<FPadCrafterContextPlan> Contexts;
	TArray<FPadCrafterKeyChange> Changes;
	TArray<FString> Warnings;

private:
	FString SourceUrl;
	FString LayoutPackage;
	UPadCrafterLayout* Layout = nullptr;
};
