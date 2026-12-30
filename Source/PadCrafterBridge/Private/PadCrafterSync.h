// Helpers shared by import and export.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "PadCrafterBindings.h"
#include "Misc/PackageName.h"
#include "PadCrafterCore.h"

class UInputAction;
class UInputMappingContext;
class UPadCrafterLayout;

namespace PadCrafterSync
{
std::string ToUtf8(const FString& In);
FString FromUtf8(const std::string& In);
/** Lower case, because Unreal object paths are not case sensitive. */
std::set<std::string> ToCore(const TSet<FString>& Paths);
FString ObjectPath(const FString& Package);
bool PackageTaken(const FString& Package);

/** For each input, the "path|trigger|direction" values on it. */
using FInputState = TMap<FString, TSet<FString>>;

FString PackBinding(const FString& Path, PadCrafterCore::ETrigger Trigger, const FString& Direction);
void UnpackBinding(const FString& Value, FString& Path, PadCrafterCore::ETrigger& Trigger, FString& Direction);

/** What a mapping context binds. Modifier helper actions are not listed. */
FInputState State(const UInputMappingContext* Context, TArray<FString>* Notes = nullptr);
/** The last-sync record of one mapping context, following renamed actions. */
FInputState Baseline(const UPadCrafterLayout* Layout, const FString& ContextName);
/** Gives every input listed in Target exactly those values. Other mappings are left alone. */
bool ApplyState(UInputMappingContext* Context, const FInputState& Target, const FString& HelperFolder,
	FString& OutError);

FString ActionId(bool bStick, const FString& ContextName, const FString& Label);
/** "Evade + Jump (Hold)", or "(none)". */
FString ActionNames(const TSet<FString>& Paths);
}
