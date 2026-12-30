// Engine-independent meaning of a layout: which input does what. Strings are UTF-8.
#pragma once

#include "PadCrafterCore.h"

#include <set>
#include <string>
#include <vector>

namespace PadCrafterCore
{
enum class ETrigger { Press = 0, Hold = 1, Tap = 2, DoubleTap = 3 };

/** One action on one input. */
struct Bind
{
	std::string Input;     // "SpaceBar", "Ctrl+E", "Gamepad_LeftTrigger+Gamepad_FaceButton_Bottom"
	std::string Label;
	ETrigger Trigger = ETrigger::Press;
	std::string Direction; // "up", "down", "left" or "right" for a key driving a 2D action
	bool bTwoD = false;
};

struct Part
{
	std::string Name;
	ETrigger Trigger = ETrigger::Press;
};

/** "(Tap) Select, (Dbl Tap) Edit" is two parts. A label with no marker stays whole. */
std::vector<Part> SplitLabel(const std::string& Label);
std::string ComposeLabel(std::vector<Part> Parts);

/** Modifiers are "Ctrl", "Shift", "Alt" or FKey names. */
std::string MakeInput(const std::set<std::string>& Modifiers, const std::string& Key);
void SplitInput(const std::string& Input, std::set<std::string>& Modifiers, std::string& Key);
/** True for gamepad buttons and gamepad chords, which have their own place in the URL. */
bool IsGamepadInput(const std::string& Input);
std::string DisplayInput(const std::string& Input);

/** False if the token has no Unreal equivalent on this kind of action. */
bool ParseToken(const std::string& Token, bool bTwoD, std::string& Input, std::string& Direction);
/** Empty if PadCrafter has no way to write it. */
std::string MakeToken(const std::string& Input, const std::string& Direction);

/** Everything one mapping context of the URL asks for. */
std::vector<Bind> Desired(const Layout& In, size_t Tab, std::vector<std::string>* Notes = nullptr);

/** Rewrites the parts of one mapping context whose inputs changed. Current holds what Unreal has. */
void ExportTab(Layout& In, size_t Tab, const std::vector<Bind>& Current, const std::set<std::string>& Changed,
	std::vector<std::string>& Notes);
}
