#include "PadCrafterSync.h"

#include "EnhancedActionKeyMapping.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "PadCrafterLayout.h"
#include "PadCrafterSettings.h"
#include "UObject/Package.h"

namespace PadCrafterSync
{
std::string ToUtf8(const FString& In)
{
	const FTCHARToUTF8 Converted(*In);
	return std::string(Converted.Get(), Converted.Length());
}

FString FromUtf8(const std::string& In)
{
	return FString(UTF8_TO_TCHAR(In.c_str()));
}

std::set<std::string> ToCore(const TSet<FString>& Paths)
{
	std::set<std::string> Result;
	for (const FString& Path : Paths)
	{
		Result.insert(ToUtf8(Path.ToLower()));
	}
	return Result;
}

FString ObjectPath(const FString& Package)
{
	return Package + TEXT(".") + FPackageName::GetShortName(Package);
}

bool PackageTaken(const FString& Package)
{
	return FindPackage(nullptr, *Package) != nullptr || FPackageName::DoesPackageExist(Package);
}

FKey CanonicalKey(const FKey& Key)
{
	const std::string Button = PadCrafterCore::ButtonForKey(ToUtf8(Key.GetFName().ToString()));
	if (const char* Name = PadCrafterCore::GamepadKeyName(Button))
	{
		return FKey(FName(Name));
	}
	return Key;
}

bool IsChorded(const FEnhancedActionKeyMapping& Mapping)
{
	for (const UInputTrigger* Trigger : Mapping.Triggers)
	{
		if (Trigger && Trigger->IsA<UInputTriggerChordAction>())
		{
			return true;
		}
	}
	return false;
}

TMap<FKey, TSet<FString>> GamepadState(const UInputMappingContext* Context)
{
	TMap<FKey, TSet<FString>> Result;
	if (!Context)
	{
		return Result;
	}
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		if (Mapping.Action && !IsChorded(Mapping)
			&& !PadCrafterCore::ButtonForKey(ToUtf8(Mapping.Key.GetFName().ToString())).empty())
		{
			Result.FindOrAdd(CanonicalKey(Mapping.Key)).Add(Mapping.Action->GetPathName());
		}
	}
	return Result;
}

TMap<FKey, TSet<FString>> Baseline(const UPadCrafterLayout* Layout, const FString& ContextName)
{
	TMap<FKey, TSet<FString>> Result;
	if (!Layout)
	{
		return Result;
	}
	for (const FPadCrafterContextRecord& Record : Layout->Contexts)
	{
		if (Record.Tab != ContextName)
		{
			continue;
		}
		for (const FPadCrafterKeyRecord& KeyRecord : Record.Keys)
		{
			for (const FString& Path : KeyRecord.ActionPaths)
			{
				const UInputAction* Action = LoadObject<UInputAction>(nullptr, *Path, nullptr, LOAD_NoWarn);
				Result.FindOrAdd(KeyRecord.Key).Add(Action ? Action->GetPathName() : Path);
			}
		}
	}
	return Result;
}

FString ActionId(bool bStick, const FString& ContextName, const FString& Label)
{
	const FString Scope = GetDefault<UPadCrafterSettings>()->bShareActionsAcrossTabs ? FString() : ContextName;
	const std::string MatchKey = PadCrafterCore::MatchName(ToUtf8(Scope + Label));
	return FString::Printf(TEXT("%s|%s"), bStick ? TEXT("2D") : TEXT("Button"),
		MatchKey.empty() ? *(Scope + Label) : *FromUtf8(MatchKey));
}

FString ActionNames(const TSet<FString>& Paths)
{
	TArray<FString> Names;
	for (const FString& Path : Paths)
	{
		Names.Add(FromUtf8(PadCrafterCore::HumanLabel(ToUtf8(FPackageName::ObjectPathToObjectName(Path)), "IA_")));
	}
	Names.Sort();
	return Names.Num() ? FString::Join(Names, TEXT(" + ")) : FString(TEXT("(none)"));
}
}
