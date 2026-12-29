// Helpers shared by import and export.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Misc/PackageName.h"
#include "PadCrafterCore.h"

class UInputAction;
class UInputMappingContext;
class UPadCrafterLayout;
struct FEnhancedActionKeyMapping;

namespace PadCrafterSync
{
std::string ToUtf8(const FString& In);
FString FromUtf8(const std::string& In);
/** Lower case, because Unreal object paths are not case sensitive. */
std::set<std::string> ToCore(const TSet<FString>& Paths);
FString ObjectPath(const FString& Package);
bool PackageTaken(const FString& Package);

/** Triggers and sticks can be mapped through several FKeys. This returns one of them. */
FKey CanonicalKey(const FKey& Key);
bool IsChorded(const FEnhancedActionKeyMapping& Mapping);
/** Gamepad mappings by canonical key, as action paths. Chorded mappings are left out. */
TMap<FKey, TSet<FString>> GamepadState(const UInputMappingContext* Context);
/** The last-sync record of one mapping context, following renamed actions. */
TMap<FKey, TSet<FString>> Baseline(const UPadCrafterLayout* Layout, const FString& ContextName);
FString ActionId(bool bStick, const FString& ContextName, const FString& Label);
/** "Evade + Jump", or "(none)". */
FString ActionNames(const TSet<FString>& Paths);
}
