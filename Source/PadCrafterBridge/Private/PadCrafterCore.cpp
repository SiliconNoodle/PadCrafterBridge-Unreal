#include "PadCrafterCore.h"

#include <cstring>

namespace PadCrafterCore
{
namespace
{
bool IsAsciiAlnum(unsigned char C)
{
	return (C >= '0' && C <= '9') || (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z');
}

int HexValue(char C)
{
	if (C >= '0' && C <= '9') return C - '0';
	if (C >= 'A' && C <= 'F') return C - 'A' + 10;
	if (C >= 'a' && C <= 'f') return C - 'a' + 10;
	return -1;
}

std::string Decode(const std::string& In)
{
	std::string Out;
	for (size_t i = 0; i < In.size(); ++i)
	{
		if (In[i] == '+') { Out += ' '; continue; }
		if (In[i] == '%' && i + 2 < In.size())
		{
			const int High = HexValue(In[i + 1]), Low = HexValue(In[i + 2]);
			if (High >= 0 && Low >= 0)
			{
				Out += static_cast<char>(High * 16 + Low);
				i += 2;
				continue;
			}
		}
		Out += In[i];
	}
	return Out;
}

// Browser form encoding, which is what PadCrafter URLs use.
std::string Encode(const std::string& In)
{
	static const char* Hex = "0123456789ABCDEF";
	std::string Out;
	for (const char Raw : In)
	{
		const unsigned char C = static_cast<unsigned char>(Raw);
		if (IsAsciiAlnum(C) || C == '*' || C == '-' || C == '.' || C == '_') Out += Raw;
		else if (C == ' ') Out += '+';
		else
		{
			Out += '%';
			Out += Hex[C >> 4];
			Out += Hex[C & 15];
		}
	}
	return Out;
}

std::vector<std::string> Split(const std::string& In, char Separator)
{
	std::vector<std::string> Out(1);
	for (const char C : In)
	{
		if (C == Separator) Out.emplace_back();
		else Out.back() += C;
	}
	return Out;
}

struct ButtonInfo { const char* Name; const char* Key; };

// Buttons with a null key are valid PadCrafter inputs with no Unreal gamepad key.
const ButtonInfo Buttons[] = {
	{"aButton", "Gamepad_FaceButton_Bottom"}, {"bButton", "Gamepad_FaceButton_Right"},
	{"xButton", "Gamepad_FaceButton_Left"}, {"yButton", "Gamepad_FaceButton_Top"},
	{"leftBumper", "Gamepad_LeftShoulder"}, {"rightBumper", "Gamepad_RightShoulder"},
	{"leftTrigger", "Gamepad_LeftTrigger"}, {"rightTrigger", "Gamepad_RightTrigger"},
	{"leftStick", "Gamepad_Left2D"}, {"rightStick", "Gamepad_Right2D"},
	{"leftStickClick", "Gamepad_LeftThumbstick"}, {"rightStickClick", "Gamepad_RightThumbstick"},
	{"dpadUp", "Gamepad_DPad_Up"}, {"dpadDown", "Gamepad_DPad_Down"},
	{"dpadLeft", "Gamepad_DPad_Left"}, {"dpadRight", "Gamepad_DPad_Right"},
	{"backButton", "Gamepad_Special_Left"}, {"startButton", "Gamepad_Special_Right"},
	{"leftBumperSingle", nullptr}, {"rightBumperSingle", nullptr},
	{"leftTriggerSingle", nullptr}, {"rightTriggerSingle", nullptr},
	{"crankUp", nullptr}, {"crankDown", nullptr},
	{"custom_0", nullptr}, {"custom_1", nullptr}, {"custom_2", nullptr},
	{"custom_3", nullptr}, {"custom_4", nullptr}, {"custom_5", nullptr},
};

const ButtonInfo* FindButton(const std::string& Name)
{
	for (const ButtonInfo& Info : Buttons)
	{
		if (Name == Info.Name) return &Info;
	}
	return nullptr;
}

bool IsBinding(const std::string& Name)
{
	for (const std::string& Part : Split(Name, '#'))
	{
		if (!FindButton(Part)) return false;
	}
	return true;
}
}

bool Parse(const std::string& Url, Layout& Out)
{
	Out = Layout();
	const size_t First = Url.find_first_not_of(" \t\r\n");
	if (First == std::string::npos) return false;
	const std::string Trimmed = Url.substr(First, Url.find_last_not_of(" \t\r\n") - First + 1);
	const size_t Question = Trimmed.find('?');
	if (Question == std::string::npos) return false;
	Out.Base = Trimmed.substr(0, Question);

	bool bHasTemplates = false;
	for (const std::string& Pair : Split(Trimmed.substr(Question + 1), '&'))
	{
		const size_t Equals = Pair.find('=');
		Param P;
		P.Name = Decode(Pair.substr(0, Equals));
		const std::string Value = Equals == std::string::npos ? "" : Decode(Pair.substr(Equals + 1));
		P.bBinding = IsBinding(P.Name);
		if (P.bBinding)
		{
			for (const std::string& Text : Split(Value, '|'))
			{
				std::vector<std::string> Parts = Split(Text, '~');
				Slot S;
				S.Label = Parts.front();
				S.Keys.assign(Parts.begin() + 1, Parts.end());
				P.Slots.push_back(S);
			}
		}
		else
		{
			P.Value = Value;
		}
		bHasTemplates |= P.Name == "templates";
		Out.Params.push_back(P);
	}
	return bHasTemplates;
}

std::string Build(const Layout& In)
{
	std::string Out = In.Base + "?";
	for (size_t i = 0; i < In.Params.size(); ++i)
	{
		const Param& P = In.Params[i];
		std::string Value = P.Value;
		if (P.bBinding)
		{
			Value.clear();
			for (size_t s = 0; s < P.Slots.size(); ++s)
			{
				if (s) Value += '|';
				Value += P.Slots[s].Label;
				for (const std::string& Key : P.Slots[s].Keys) Value += "~" + Key;
			}
		}
		if (i) Out += '&';
		Out += Encode(P.Name) + "=" + Encode(Value);
	}
	return Out;
}

std::vector<std::string> TabNames(const Layout& In)
{
	std::vector<std::string> Names;
	for (const Param& P : In.Params)
	{
		if (P.Name != "templates") continue;
		for (const std::string& Tab : Split(P.Value, '|')) Names.push_back(Tab.substr(0, Tab.find('^')));
		break;
	}
	return Names;
}

const char* GamepadKeyName(const std::string& Button)
{
	const ButtonInfo* Info = FindButton(Button);
	return Info ? Info->Key : nullptr;
}

bool IsStick(const std::string& Button)
{
	return Button == "leftStick" || Button == "rightStick";
}

std::string AssetSuffix(const std::string& Label)
{
	std::string Out;
	bool bUpper = true;
	for (const char Raw : Label)
	{
		const unsigned char C = static_cast<unsigned char>(Raw);
		if (C < 128 && !IsAsciiAlnum(C))
		{
			bUpper = true;
			continue;
		}
		// Cut long labels, but never inside a multi-byte character.
		if (Out.size() >= 60 && (C & 0xC0) != 0x80) break;
		Out += (bUpper && C >= 'a' && C <= 'z') ? static_cast<char>(C - 32) : Raw;
		bUpper = false;
	}
	return Out;
}

std::string MatchName(const std::string& Name)
{
	const bool bPrefixed = Name.size() > 3 && (Name[0] == 'I' || Name[0] == 'i')
		&& (Name[1] == 'A' || Name[1] == 'a') && Name[2] == '_';
	std::string Out;
	for (size_t i = bPrefixed ? 3 : 0; i < Name.size(); ++i)
	{
		const unsigned char C = static_cast<unsigned char>(Name[i]);
		if (C >= 'A' && C <= 'Z') Out += static_cast<char>(C + 32);
		else if (C >= 128 || IsAsciiAlnum(C)) Out += Name[i];
	}
	return Out;
}

EDecision Decide(const std::set<std::string>& LastSync, const std::set<std::string>& Url,
	const std::set<std::string>& Asset)
{
	if (Url == Asset) return EDecision::NoChange;
	if (Asset == LastSync) return EDecision::ApplyUrl;
	if (Url == LastSync) return EDecision::KeepAsset;
	return EDecision::Conflict;
}
}
