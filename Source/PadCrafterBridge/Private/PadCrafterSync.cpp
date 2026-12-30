#include "PadCrafterSync.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "EnhancedActionKeyMapping.h"
#include "EnhancedInputLibrary.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "PadCrafterLayout.h"
#include "PadCrafterSettings.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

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

FString PackBinding(const FString& Path, PadCrafterCore::ETrigger Trigger, const FString& Direction)
{
	return FString::Printf(TEXT("%s|%d|%s"), *Path, static_cast<int32>(Trigger), *Direction);
}

void UnpackBinding(const FString& Value, FString& Path, PadCrafterCore::ETrigger& Trigger, FString& Direction)
{
	TArray<FString> Parts;
	Value.ParseIntoArray(Parts, TEXT("|"), false);
	Path = Parts.Num() > 0 ? Parts[0] : FString();
	Trigger = static_cast<PadCrafterCore::ETrigger>(Parts.Num() > 1 ? FCString::Atoi(*Parts[1]) : 0);
	Direction = Parts.Num() > 2 ? Parts[2] : FString();
}

namespace
{
const TCHAR* const HelperPrefix = TEXT("IA_Modifier_");

bool IsHelper(const UInputAction* Action)
{
	return Action && Action->GetName().StartsWith(HelperPrefix);
}

/** Triggers and sticks can be mapped through several FKeys. This names one of them. */
FString CanonicalKey(const FKey& Key)
{
	const std::string Name = ToUtf8(Key.GetFName().ToString());
	if (const char* Canonical = PadCrafterCore::GamepadKeyName(PadCrafterCore::ButtonForKey(Name)))
	{
		return FromUtf8(Canonical);
	}
	return Key.GetFName().ToString();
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

/** The modifier an action stands for in this context, or empty if it has no key. */
FString ModifierFor(const UInputMappingContext* Context, const UInputAction* ChordAction, bool bPreferGamepad)
{
	TArray<FString> Preferred;
	TArray<FString> Others;
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		if (Mapping.Action.Get() != ChordAction || IsChorded(Mapping))
		{
			continue;
		}
		if (Mapping.Key == EKeys::LeftControl || Mapping.Key == EKeys::RightControl) { return TEXT("Ctrl"); }
		if (Mapping.Key == EKeys::LeftShift || Mapping.Key == EKeys::RightShift) { return TEXT("Shift"); }
		if (Mapping.Key == EKeys::LeftAlt || Mapping.Key == EKeys::RightAlt) { return TEXT("Alt"); }
		(Mapping.Key.IsGamepadKey() == bPreferGamepad ? Preferred : Others).Add(CanonicalKey(Mapping.Key));
	}
	TArray<FString>& Keys = Preferred.Num() ? Preferred : Others;
	Keys.Sort();
	return Keys.Num() ? Keys[0] : FString();
}

PadCrafterCore::ETrigger TriggerOf(const FEnhancedActionKeyMapping& Mapping)
{
	for (const UInputTrigger* Trigger : Mapping.Triggers)
	{
		if (!Trigger)
		{
			continue;
		}
		const FString ClassName = Trigger->GetClass()->GetName();
		if (ClassName.Contains(TEXT("RepeatedTap")) || ClassName.Contains(TEXT("DoubleTap")))
		{
			return PadCrafterCore::ETrigger::DoubleTap;
		}
		if (Trigger->IsA<UInputTriggerHold>() || Trigger->IsA<UInputTriggerHoldAndRelease>())
		{
			return PadCrafterCore::ETrigger::Hold;
		}
		if (Trigger->IsA<UInputTriggerTap>())
		{
			return PadCrafterCore::ETrigger::Tap;
		}
	}
	return PadCrafterCore::ETrigger::Press;
}

FString DirectionOf(const FEnhancedActionKeyMapping& Mapping)
{
	const FKey& Key = Mapping.Key;
	if (Mapping.Action->ValueType != EInputActionValueType::Axis2D || Key.IsAxis1D() || Key.IsAxis2D())
	{
		return FString();
	}
	bool bSwizzle = false;
	bool bNegate = false;
	for (const UInputModifier* Modifier : Mapping.Modifiers)
	{
		bSwizzle |= Modifier && Modifier->IsA<UInputModifierSwizzleAxis>();
		bNegate |= Modifier && Modifier->IsA<UInputModifierNegate>();
	}
	if (bSwizzle) { return bNegate ? TEXT("down") : TEXT("up"); }
	if (bNegate) { return TEXT("left"); }
	const bool bRightKey = Key == EKeys::D || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right;
	return bRightKey ? TEXT("right") : TEXT("");
}

/** False for helpers and for mappings PadCrafter has no way to express; those are never changed. */
bool Read(const UInputMappingContext* Context, const FEnhancedActionKeyMapping& Mapping, FString& OutInput,
	FString& OutValue)
{
	if (!Mapping.Action || IsHelper(Mapping.Action.Get()) || !Mapping.Key.IsValid())
	{
		return false;
	}
	if (Mapping.Key.IsGamepadKey()
		&& PadCrafterCore::ButtonForKey(ToUtf8(Mapping.Key.GetFName().ToString())).empty())
	{
		return false;
	}

	std::set<std::string> Modifiers;
	for (const UInputTrigger* Trigger : Mapping.Triggers)
	{
		if (const UInputTriggerChordAction* Chord = Cast<UInputTriggerChordAction>(Trigger))
		{
			const FString Modifier = ModifierFor(Context, Chord->ChordAction.Get(), Mapping.Key.IsGamepadKey());
			if (Modifier.IsEmpty())
			{
				return false;
			}
			Modifiers.insert(ToUtf8(Modifier));
		}
	}
	OutInput = FromUtf8(PadCrafterCore::MakeInput(Modifiers, ToUtf8(CanonicalKey(Mapping.Key))));
	OutValue = PackBinding(Mapping.Action->GetPathName(), TriggerOf(Mapping), DirectionOf(Mapping));
	return true;
}

void SetTriggerAndDirection(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping,
	PadCrafterCore::ETrigger Trigger, const FString& Direction)
{
	if (Direction == TEXT("up") || Direction == TEXT("down"))
	{
		Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context, NAME_None, RF_Transactional));
	}
	if (Direction == TEXT("left") || Direction == TEXT("down"))
	{
		Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context, NAME_None, RF_Transactional));
	}

	if (Trigger == PadCrafterCore::ETrigger::Hold)
	{
		Mapping.Triggers.Add(NewObject<UInputTriggerHold>(Context, NAME_None, RF_Transactional));
	}
	else if (Trigger == PadCrafterCore::ETrigger::Tap)
	{
		Mapping.Triggers.Add(NewObject<UInputTriggerTap>(Context, NAME_None, RF_Transactional));
	}
	else if (Trigger == PadCrafterCore::ETrigger::DoubleTap)
	{
		// Looked up by name, so the plugin still builds where the engine has no such trigger.
		UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/EnhancedInput.InputTriggerRepeatedTap"));
		if (Class)
		{
			UInputTrigger* Repeated = NewObject<UInputTrigger>(Context, Class, NAME_None, RF_Transactional);
			if (FIntProperty* Taps = FindFProperty<FIntProperty>(Class, TEXT("NumberOfTapsWhichTriggerRepeat")))
			{
				Taps->SetPropertyValue_InContainer(Repeated, 2);
			}
			Mapping.Triggers.Add(Repeated);
		}
	}
}

/** The action that stands for a modifier, mapping a helper to it if nothing does. */
const UInputAction* HolderFor(UInputMappingContext* Context, const FString& Modifier, const FString& HelperFolder)
{
	TArray<FKey> Keys;
	const bool bNamed = Modifier == TEXT("Ctrl") || Modifier == TEXT("Shift") || Modifier == TEXT("Alt");
	if (Modifier == TEXT("Ctrl")) { Keys = { EKeys::LeftControl, EKeys::RightControl }; }
	else if (Modifier == TEXT("Shift")) { Keys = { EKeys::LeftShift, EKeys::RightShift }; }
	else if (Modifier == TEXT("Alt")) { Keys = { EKeys::LeftAlt, EKeys::RightAlt }; }
	else { Keys = { FKey(FName(*Modifier)) }; }

	// A button or mouse button that already has an action is held through that action.
	if (!bNamed)
	{
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Action && !IsChorded(Mapping) && CanonicalKey(Mapping.Key) == Modifier
				&& Mapping.Action->ValueType != EInputActionValueType::Axis2D)
			{
				return Mapping.Action.Get();
			}
		}
	}

	const FString Package = HelperFolder / (HelperPrefix + Modifier);
	UInputAction* Helper = PackageTaken(Package)
		? LoadObject<UInputAction>(nullptr, *ObjectPath(Package), nullptr, LOAD_NoWarn) : nullptr;
	if (!Helper)
	{
		if (PackageTaken(Package))
		{
			return nullptr;
		}
		UPackage* NewPackage = CreatePackage(*Package);
		Helper = NewObject<UInputAction>(NewPackage, *FPackageName::GetShortName(Package),
			RF_Public | RF_Standalone | RF_Transactional);
		// The key must keep working for its own action.
		Helper->bConsumeInput = false;
		FAssetRegistryModule::AssetCreated(Helper);
		NewPackage->MarkPackageDirty();
	}
	for (const FKey& Key : Keys)
	{
		const bool bMapped = Context->GetMappings().ContainsByPredicate(
			[Helper, &Key](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action.Get() == Helper && Mapping.Key == Key;
			});
		if (!bMapped)
		{
			Context->MapKey(Helper, Key);
		}
	}
	return Helper;
}
}

FInputState State(const UInputMappingContext* Context, TArray<FString>* Notes)
{
	FInputState Result;
	if (!Context)
	{
		return Result;
	}
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		FString Input;
		FString Value;
		if (Read(Context, Mapping, Input, Value))
		{
			Result.FindOrAdd(Input).Add(Value);
		}
		else if (Notes && Mapping.Action && !IsHelper(Mapping.Action.Get()))
		{
			Notes->AddUnique(FString::Printf(TEXT("%s: the mapping of %s to %s cannot be shown in PadCrafter, so it is left alone."),
				*Context->GetName(), *Mapping.Key.GetFName().ToString(), *Mapping.Action->GetName()));
		}
	}
	return Result;
}

FInputState Baseline(const UPadCrafterLayout* Layout, const FString& ContextName)
{
	FInputState Result;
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
			const FString Input = KeyRecord.Input.IsEmpty() ? KeyRecord.Key.GetFName().ToString() : KeyRecord.Input;
			for (const FString& Stored : KeyRecord.ActionPaths)
			{
				FString Path;
				FString Direction;
				PadCrafterCore::ETrigger Trigger;
				UnpackBinding(Stored, Path, Trigger, Direction);
				const UInputAction* Action = LoadObject<UInputAction>(nullptr, *Path, nullptr, LOAD_NoWarn);
				Result.FindOrAdd(Input).Add(PackBinding(Action ? Action->GetPathName() : Path, Trigger, Direction));
			}
		}
	}
	return Result;
}

bool ApplyState(UInputMappingContext* Context, const FInputState& Target, const FString& HelperFolder,
	FString& OutError)
{
	Context->Modify();

	// Read everything before changing anything, because chords refer to other mappings.
	const TArray<FEnhancedActionKeyMapping> Before = Context->GetMappings();
	TArray<bool> Remove;
	FInputState Present;
	TArray<TPair<UInputTriggerChordAction*, FString>> Chords;
	for (const FEnhancedActionKeyMapping& Mapping : Before)
	{
		FString Input;
		FString Value;
		bool bRemove = false;
		if (Read(Context, Mapping, Input, Value))
		{
			const TSet<FString>* Wanted = Target.Find(Input);
			bRemove = Wanted && !Wanted->Contains(Value);
			if (!bRemove)
			{
				Present.FindOrAdd(Input).Add(Value);
			}
		}
		Remove.Add(bRemove);
		if (bRemove)
		{
			continue;
		}
		for (const TObjectPtr<UInputTrigger>& Trigger : Mapping.Triggers)
		{
			if (UInputTriggerChordAction* Chord = Cast<UInputTriggerChordAction>(Trigger.Get()))
			{
				const FString Modifier = ModifierFor(Context, Chord->ChordAction.Get(), Mapping.Key.IsGamepadKey());
				if (!Modifier.IsEmpty())
				{
					Chords.Emplace(Chord, Modifier);
				}
			}
		}
	}

	// UnmapKey takes every mapping of an action on a key, so the ones to keep are put back.
	TSet<int32> Handled;
	for (int32 Index = 0; Index < Before.Num(); ++Index)
	{
		if (!Remove[Index] || Handled.Contains(Index))
		{
			continue;
		}
		const UInputAction* Action = Before[Index].Action.Get();
		const FKey Key = Before[Index].Key;
		TArray<int32> Same;
		for (int32 Other = 0; Other < Before.Num(); ++Other)
		{
			if (Before[Other].Action.Get() == Action && Before[Other].Key == Key)
			{
				Same.Add(Other);
				Handled.Add(Other);
			}
		}
		for (int32 Count = 0; Count < Same.Num(); ++Count)
		{
			Context->UnmapKey(Action, Key);
		}
		for (const int32 Other : Same)
		{
			if (!Remove[Other])
			{
				Context->MapKey(Action, Key) = Before[Other];
			}
		}
	}

	// Plain inputs first, so that chords can be held through the actions they add.
	for (const bool bChordPass : { false, true })
	{
		for (const TPair<FString, TSet<FString>>& Pair : Target)
		{
			std::set<std::string> Modifiers;
			std::string KeyName;
			PadCrafterCore::SplitInput(ToUtf8(Pair.Key), Modifiers, KeyName);
			if (Modifiers.empty() == bChordPass)
			{
				continue;
			}
			for (const FString& Value : Pair.Value)
			{
				if (Present.FindRef(Pair.Key).Contains(Value))
				{
					continue;
				}
				FString Path;
				FString Direction;
				PadCrafterCore::ETrigger Trigger;
				UnpackBinding(Value, Path, Trigger, Direction);
				const UInputAction* Action = LoadObject<UInputAction>(nullptr, *Path);
				if (!Action)
				{
					OutError = TEXT("Could not load ") + Path;
					return false;
				}
				TArray<const UInputAction*> Holders;
				for (const std::string& Modifier : Modifiers)
				{
					const UInputAction* Holder = HolderFor(Context, FromUtf8(Modifier), HelperFolder);
					if (!Holder)
					{
						OutError = TEXT("Could not create a modifier action in ") + HelperFolder;
						return false;
					}
					Holders.Add(Holder);
				}

				FEnhancedActionKeyMapping& Added = Context->MapKey(Action, FKey(FName(*FromUtf8(KeyName))));
				SetTriggerAndDirection(Context, Added, Trigger, Direction);
				for (const UInputAction* Holder : Holders)
				{
					UInputTriggerChordAction* Chord = NewObject<UInputTriggerChordAction>(Context, NAME_None, RF_Transactional);
					Chord->ChordAction = Holder;
					Added.Triggers.Add(Chord);
				}
			}
		}
	}

	// A kept chord whose holding action moved is pointed at whatever holds that key now.
	for (const TPair<UInputTriggerChordAction*, FString>& Chord : Chords)
	{
		const bool bGamepad = Chord.Value.StartsWith(TEXT("Gamepad_"));
		if (ModifierFor(Context, Chord.Key->ChordAction.Get(), bGamepad) != Chord.Value)
		{
			if (const UInputAction* Holder = HolderFor(Context, Chord.Value, HelperFolder))
			{
				Chord.Key->Modify();
				Chord.Key->ChordAction = Holder;
			}
		}
	}

	// Drop helpers that nothing is chorded on any more.
	TSet<const UInputAction*> Used;
	TSet<const UInputAction*> Helpers;
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		if (IsHelper(Mapping.Action.Get()))
		{
			Helpers.Add(Mapping.Action.Get());
		}
		for (const UInputTrigger* Trigger : Mapping.Triggers)
		{
			if (const UInputTriggerChordAction* Chord = Cast<UInputTriggerChordAction>(Trigger))
			{
				Used.Add(Chord->ChordAction.Get());
			}
		}
	}
	for (const UInputAction* Helper : Helpers)
	{
		if (!Used.Contains(Helper))
		{
			Context->UnmapAllKeysFromAction(Helper);
		}
	}

	Context->MarkPackageDirty();
	UEnhancedInputLibrary::RequestRebuildControlMappingsUsingContext(Context);
	return true;
}

FString ActionId(bool bStick, const FString& ContextName, const FString& Label)
{
	const FString Scope = GetDefault<UPadCrafterSettings>()->bShareActionsAcrossTabs ? FString() : ContextName;
	const std::string MatchKey = PadCrafterCore::MatchName(ToUtf8(Scope + Label));
	return FString::Printf(TEXT("%s|%s"), bStick ? TEXT("2D") : TEXT("Button"),
		MatchKey.empty() ? *(Scope + Label) : *FromUtf8(MatchKey));
}

FString ActionNames(const TSet<FString>& Values)
{
	TArray<FString> Names;
	for (const FString& Value : Values)
	{
		FString Path;
		FString Direction;
		PadCrafterCore::ETrigger Trigger;
		UnpackBinding(Value, Path, Trigger, Direction);
		const std::string Name = PadCrafterCore::HumanLabel(ToUtf8(FPackageName::ObjectPathToObjectName(Path)), "IA_");
		FString Text = FromUtf8(PadCrafterCore::ComposeLabel({ PadCrafterCore::Part{ Name, Trigger } }));
		if (!Direction.IsEmpty())
		{
			Text += TEXT(" [") + Direction + TEXT("]");
		}
		Names.Add(Text);
	}
	Names.Sort();
	return Names.Num() ? FString::Join(Names, TEXT(" + ")) : FString(TEXT("(none)"));
}
}
