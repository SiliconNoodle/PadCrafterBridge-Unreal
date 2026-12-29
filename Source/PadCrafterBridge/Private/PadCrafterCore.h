// Engine-independent PadCrafter URL handling. All strings are UTF-8.
#pragma once

#include <set>
#include <string>
#include <vector>

namespace PadCrafterCore
{
struct Slot
{
	std::string Label;
	std::vector<std::string> Keys;
};

struct Param
{
	std::string Name;
	bool bBinding = false;
	std::vector<Slot> Slots; // one per tab, may be shorter than the tab list
	std::string Value;       // non-binding parameters
};

struct Layout
{
	std::string Base;
	std::vector<Param> Params; // original order, unknown parameters included
};

// Returns false unless the text has a query with a "templates" parameter.
bool Parse(const std::string& Url, Layout& Out);
std::string Build(const Layout& In);

// Tab names with any "^suffix" removed.
std::vector<std::string> TabNames(const Layout& In);

// Unreal FKey name for a PadCrafter button, or nullptr if there is none.
const char* GamepadKeyName(const std::string& Button);
bool IsStick(const std::string& Button);

// "Punch (R)" -> "PunchR". Empty if the label has no usable characters.
std::string AssetSuffix(const std::string& Label);
// Lower case letters and digits only, leading "IA_" ignored.
std::string MatchName(const std::string& Name);

// Three-way decision for the actions on one key of one mapping context.
enum class EDecision { NoChange, ApplyUrl, KeepAsset, Conflict };
EDecision Decide(const std::set<std::string>& LastSync, const std::set<std::string>& Url,
	const std::set<std::string>& Asset);
}
