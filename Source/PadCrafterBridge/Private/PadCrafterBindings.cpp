#include "PadCrafterBindings.h"

#include <algorithm>

namespace PadCrafterCore
{
namespace BindingDetail
{
struct NamedKey { const char* Token; const char* Key; };

// The first token for each key is the one written on export.
const NamedKey NamedKeys[] = {
	{"SPACE", "SpaceBar"}, {"ESC", "Escape"}, {"ENTER", "Enter"}, {"TAB", "Tab"},
	{"LEFTSHIFT", "LeftShift"}, {"RIGHTSHIFT", "RightShift"}, {"CONTROL", "LeftControl"},
	{"CTRL", "LeftControl"}, {"RIGHTCONTROL", "RightControl"}, {"ALT", "LeftAlt"}, {"RIGHTALT", "RightAlt"},
	{"SHIFT", "LeftShift"}, {"DELETE", "Delete"}, {"BACKSPACE", "BackSpace"}, {"CAPSLOCK", "CapsLock"},
	{"UP", "Up"}, {"DOWN", "Down"}, {"LEFT", "Left"}, {"RIGHT", "Right"},
	{"INSERT", "Insert"}, {"HOME", "Home"}, {"END", "End"}, {"PAGEUP", "PageUp"}, {"PAGEDOWN", "PageDown"},
	{"`", "Tilde"}, {"-", "Hyphen"}, {"=", "Equals"}, {"[", "LeftBracket"}, {"]", "RightBracket"},
	{";", "Semicolon"}, {"'", "Apostrophe"}, {",", "Comma"}, {".", "Period"}, {"/", "Slash"}, {"\\", "Backslash"},
	{"LEFTCLICK", "LeftMouseButton"}, {"RIGHTCLICK", "RightMouseButton"}, {"MIDDLECLICK", "MiddleMouseButton"},
};

const char* const Digits[] = {"Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"};

// MS_<action><modifier><unused>
const char* const MouseKeys[] = {"LeftMouseButton", "MiddleMouseButton", "RightMouseButton",
	"MouseScrollUp", "MouseScrollDown", "Mouse2D", "Mouse2D", "Mouse2D", "Mouse2D"};
const char* const DragButtons[] = {"", "", "", "", "", "", "LeftMouseButton", "MiddleMouseButton", "RightMouseButton"};
const char* const MouseModifiers[] = {"", "Shift", "Alt", "Ctrl", "RightMouseButton", "MiddleMouseButton"};

std::string KeyFromName(const std::string& Token)
{
	if (Token.size() == 1 && Token[0] >= 'A' && Token[0] <= 'Z') return Token;
	if (Token.size() == 1 && Token[0] >= '0' && Token[0] <= '9') return Digits[Token[0] - '0'];
	if (Token.size() >= 2 && Token.size() <= 3 && Token[0] == 'F' && Token.find_first_not_of("0123456789", 1) == std::string::npos)
	{
		return Token;
	}
	for (const NamedKey& Named : NamedKeys)
	{
		if (Token == Named.Token) return Named.Key;
	}
	return "";
}

std::string NameFromKey(const std::string& Key)
{
	if (Key.size() == 1 && Key[0] >= 'A' && Key[0] <= 'Z') return Key;
	for (int i = 0; i < 10; ++i)
	{
		if (Key == Digits[i]) return std::string(1, static_cast<char>('0' + i));
	}
	if (Key.size() >= 2 && Key.size() <= 3 && Key[0] == 'F' && Key.find_first_not_of("0123456789", 1) == std::string::npos)
	{
		return Key;
	}
	for (const NamedKey& Named : NamedKeys)
	{
		if (Key == Named.Key) return Named.Token;
	}
	return "";
}

std::string Lower(std::string Text)
{
	for (char& C : Text)
	{
		if (C >= 'A' && C <= 'Z') C = static_cast<char>(C + 32);
	}
	return Text;
}

std::string Trim(const std::string& Text)
{
	const size_t First = Text.find_first_not_of(' ');
	return First == std::string::npos ? "" : Text.substr(First, Text.find_last_not_of(' ') - First + 1);
}

bool ReadMarker(std::string& Text, ETrigger& Trigger)
{
	const std::string Folded = Lower(Text);
	const struct { const char* Marker; ETrigger Trigger; } Markers[] = {
		{"(hold)", ETrigger::Hold}, {"(tap)", ETrigger::Tap},
		{"(dbl tap)", ETrigger::DoubleTap}, {"(double tap)", ETrigger::DoubleTap},
	};
	for (const auto& Candidate : Markers)
	{
		const std::string Marker = Candidate.Marker;
		if (Folded.compare(0, Marker.size(), Marker) == 0 && !Trim(Text.substr(Marker.size())).empty())
		{
			Text = Trim(Text.substr(Marker.size()));
			Trigger = Candidate.Trigger;
			return true;
		}
	}
	return false;
}

std::string DPadDirection(const std::string& Key)
{
	return Key.compare(0, 13, "Gamepad_DPad_") == 0 ? Lower(Key.substr(13)) : "";
}

std::string FirstName(const std::string& Label)
{
	return MatchName(SplitLabel(Label).front().Name);
}
}

std::vector<Part> SplitLabel(const std::string& Label)
{
	std::vector<std::string> Pieces;
	size_t Start = 0;
	for (size_t Comma = Label.find(", "); Comma != std::string::npos; Comma = Label.find(", ", Start))
	{
		Pieces.push_back(Label.substr(Start, Comma - Start));
		Start = Comma + 2;
	}
	Pieces.push_back(Label.substr(Start));

	std::vector<Part> Result;
	bool bAnyMarker = false;
	for (std::string Piece : Pieces)
	{
		Part P;
		Piece = BindingDetail::Trim(Piece);
		bAnyMarker |= BindingDetail::ReadMarker(Piece, P.Trigger);
		P.Name = Piece;
		Result.push_back(P);
	}
	if (!bAnyMarker)
	{
		return {Part{Label, ETrigger::Press}};
	}
	return Result;
}

std::string ComposeLabel(std::vector<Part> Parts)
{
	std::stable_sort(Parts.begin(), Parts.end(), [](const Part& A, const Part& B) { return A.Trigger < B.Trigger; });
	static const char* const Markers[] = {"", "(Hold) ", "(Tap) ", "(Dbl Tap) "};
	const bool bMarked = !Parts.empty() && Parts.back().Trigger != ETrigger::Press;
	std::string Out;
	for (const Part& P : Parts)
	{
		if (!Out.empty()) Out += bMarked ? ", " : " / ";
		Out += Markers[static_cast<int>(P.Trigger)] + P.Name;
	}
	return Out;
}

std::string MakeInput(const std::set<std::string>& Modifiers, const std::string& Key)
{
	std::string Out;
	for (const std::string& Modifier : Modifiers) Out += Modifier + "+";
	return Out + Key;
}

void SplitInput(const std::string& Input, std::set<std::string>& Modifiers, std::string& Key)
{
	Modifiers.clear();
	size_t Start = 0;
	for (size_t Plus = Input.find('+'); Plus != std::string::npos; Plus = Input.find('+', Start))
	{
		Modifiers.insert(Input.substr(Start, Plus - Start));
		Start = Plus + 1;
	}
	Key = Input.substr(Start);
}

bool IsGamepadInput(const std::string& Input)
{
	std::set<std::string> Modifiers;
	std::string Key;
	SplitInput(Input, Modifiers, Key);
	if (ButtonForKey(Key).empty() || Modifiers.size() > 1) return false;
	return Modifiers.empty() || !ButtonForKey(*Modifiers.begin()).empty();
}

std::string DisplayInput(const std::string& Input)
{
	std::set<std::string> Modifiers;
	std::string Key;
	SplitInput(Input, Modifiers, Key);
	auto Name = [](const std::string& Raw)
	{
		const std::string Button = ButtonForKey(Raw);
		if (!Button.empty()) return InputName(Button);
		if (Raw == "LeftMouseButton") return std::string("Left Mouse");
		if (Raw == "RightMouseButton") return std::string("Right Mouse");
		if (Raw == "MiddleMouseButton") return std::string("Middle Mouse");
		if (Raw == "Mouse2D") return std::string("Mouse Move");
		return HumanLabel(Raw, "");
	};
	std::string Out;
	for (const std::string& Modifier : Modifiers) Out += Name(Modifier) + " + ";
	return Out + Name(Key);
}

bool ParseToken(const std::string& Token, bool bTwoD, std::string& Input, std::string& Direction)
{
	using namespace BindingDetail;
	std::set<std::string> Modifiers;
	std::string Key;
	Direction.clear();

	if (Token.compare(0, 3, "MS_") == 0)
	{
		const std::string Code = Token.substr(3, Token.find("__LBL_") == std::string::npos ? std::string::npos : Token.find("__LBL_") - 3);
		if (Code.empty() || Code.size() > 3 || Code.find_first_not_of("0123456789") != std::string::npos) return false;
		const int Action = Code[0] - '0';
		const int Modifier = Code.size() > 1 ? Code[1] - '0' : 0;
		if (Action > 8 || Modifier > 5) return false;
		Key = MouseKeys[Action];
		if (*DragButtons[Action]) Modifiers.insert(DragButtons[Action]);
		if (*MouseModifiers[Modifier]) Modifiers.insert(MouseModifiers[Modifier]);
	}
	else
	{
		size_t Start = 0;
		for (size_t Plus = Token.find('+'); Plus != std::string::npos; Plus = Token.find('+', Start))
		{
			const std::string Name = Token.substr(Start, Plus - Start);
			Start = Plus + 1;
			if (Name == "CTRL" || Name == "CONTROL") Modifiers.insert("Ctrl");
			else if (Name == "SHIFT") Modifiers.insert("Shift");
			else if (Name == "ALT") Modifiers.insert("Alt");
			else if (!KeyFromName(Name).empty()) Modifiers.insert(KeyFromName(Name));
			else return false;
		}
		Key = KeyFromName(Token.substr(Start));
	}

	// A button cannot also be its own modifier, and a button action cannot take mouse movement.
	if (Key.empty() || Modifiers.count(Key) || (Key == "Mouse2D" && !bTwoD)) return false;

	if (bTwoD && Key != "Mouse2D")
	{
		if (Key == "W" || Key == "Up") Direction = "up";
		else if (Key == "S" || Key == "Down") Direction = "down";
		else if (Key == "A" || Key == "Left") Direction = "left";
		else if (Key == "D" || Key == "Right") Direction = "right";
	}
	Input = MakeInput(Modifiers, Key);
	return true;
}

std::string MakeToken(const std::string& Input, const std::string& Direction)
{
	using namespace BindingDetail;
	std::set<std::string> Modifiers;
	std::string Key;
	SplitInput(Input, Modifiers, Key);

	// A direction is only written if reading the key back would give the same one.
	std::string Read, ReadDirection;
	const std::string Name = NameFromKey(Key);
	if (!Direction.empty() && (!ParseToken(Name, true, Read, ReadDirection) || ReadDirection != Direction)) return "";

	int Action = -1;
	for (int i = 0; i < 6; ++i)
	{
		if (Key == MouseKeys[i]) { Action = i; break; }
	}
	if (Action >= 0)
	{
		if (Action == 5)
		{
			for (int i = 6; i <= 8; ++i)
			{
				if (Modifiers.erase(DragButtons[i])) { Action = i; break; }
			}
		}
		int Modifier = 0;
		if (Modifiers.size() > 1) return "";
		if (Modifiers.size() == 1)
		{
			for (int i = 1; i <= 5; ++i)
			{
				if (*Modifiers.begin() == MouseModifiers[i]) Modifier = i;
			}
			if (!Modifier) return "";
		}
		return "MS_" + std::to_string(Action) + std::to_string(Modifier) + "0";
	}

	if (Name.empty()) return "";
	std::string Out;
	for (const std::string& Modifier : Modifiers)
	{
		if (Modifier == "Ctrl") Out += "CTRL+";
		else if (Modifier == "Shift") Out += "SHIFT+";
		else if (Modifier == "Alt") Out += "ALT+";
		else if (!NameFromKey(Modifier).empty()) Out += NameFromKey(Modifier) + "+";
		else return "";
	}
	return Out + Name;
}

std::vector<Bind> Desired(const Layout& In, size_t Tab, std::vector<std::string>* Notes)
{
	// Labels on a stick, or driven by mouse movement from a custom button, are 2D actions.
	std::set<std::string> TwoD;
	for (const Param& P : In.Params)
	{
		if (!P.bBinding || Tab >= P.Slots.size() || P.Slots[Tab].Label.empty()) continue;
		bool bMovement = IsStick(P.Name);
		if (P.Name.compare(0, 7, "custom_") == 0)
		{
			for (const std::string& Token : P.Slots[Tab].Keys)
			{
				std::string Input, Direction;
				bMovement |= ParseToken(Token, true, Input, Direction)
					&& Input.size() >= 7 && Input.compare(Input.size() - 7, 7, "Mouse2D") == 0;
			}
		}
		if (bMovement) TwoD.insert(BindingDetail::FirstName(P.Slots[Tab].Label));
	}

	std::vector<Bind> Result;
	std::set<std::string> Seen;
	auto Add = [&Result, &Seen](const Bind& B)
	{
		if (Seen.insert(B.Input + "|" + MatchName(B.Label) + "|" + B.Label + "|" + std::to_string(static_cast<int>(B.Trigger)) + B.Direction).second)
		{
			Result.push_back(B);
		}
	};
	auto Note = [Notes](const std::string& Text)
	{
		if (Notes && std::find(Notes->begin(), Notes->end(), Text) == Notes->end()) Notes->push_back(Text);
	};

	for (const Param& P : In.Params)
	{
		if (!P.bBinding || Tab >= P.Slots.size()) continue;
		const Slot& S = P.Slots[Tab];
		if (S.Label.empty()) continue;

		const std::vector<Part> Parts = SplitLabel(S.Label);
		const bool bTwoD = TwoD.count(MatchName(Parts.front().Name)) > 0;

		const size_t Hash = P.Name.find('#');
		std::set<std::string> Holder;
		const char* Key = GamepadKeyName(Hash == std::string::npos ? P.Name : P.Name.substr(Hash + 1));
		if (Hash != std::string::npos)
		{
			const char* HolderKey = GamepadKeyName(P.Name.substr(0, Hash));
			if (HolderKey) Holder.insert(HolderKey);
			else Key = nullptr;
		}
		if (Key)
		{
			using BindingDetail::DPadDirection;
			for (const Part& Each : Parts)
			{
				Add(Bind{MakeInput(Holder, Key), Each.Name, Each.Trigger, bTwoD ? DPadDirection(Key) : "", bTwoD});
			}
		}

		else if (P.Name.compare(0, 7, "custom_") != 0)
		{
			Note("Unreal has no gamepad input for " + P.Name + ", so \"" + S.Label + "\" is not imported there.");
		}

		// Keyboard and mouse tokens belong to the first action of the label.
		for (const std::string& Token : S.Keys)
		{
			std::string Input, Direction;
			if (ParseToken(Token, bTwoD, Input, Direction))
			{
				Add(Bind{Input, Parts.front().Name, Parts.front().Trigger, Direction, bTwoD});
			}
			else if (Token != "NA" && !Token.empty())
			{
				Note("No Unreal equivalent for " + Token + " on \"" + Parts.front().Name + "\". It stays in the URL.");
			}
		}
	}
	return Result;
}

void ExportTab(Layout& In, size_t Tab, const std::vector<Bind>& Current, const std::set<std::string>& Changed,
	std::vector<std::string>& Notes)
{
	using namespace BindingDetail;
	if (Changed.empty()) return;

	std::set<std::string> Affected;
	for (const Bind& B : Desired(In, Tab))
	{
		if (Changed.count(B.Input)) Affected.insert(MatchName(B.Label));
	}
	for (const Bind& B : Current)
	{
		if (Changed.count(B.Input)) Affected.insert(MatchName(B.Label));
	}

	// Gamepad buttons and gamepad chords.
	std::vector<Edit> Edits;
	for (const std::string& Input : Changed)
	{
		std::set<std::string> Modifiers;
		std::string Key;
		SplitInput(Input, Modifiers, Key);
		if (!IsGamepadInput(Input))
		{
			if (!ButtonForKey(Key).empty()) Notes.push_back("PadCrafter cannot show " + DisplayInput(Input) + ".");
			continue;
		}
		std::vector<Part> Parts;
		for (const Bind& B : Current)
		{
			if (B.Input == Input) Parts.push_back(Part{B.Label, B.Trigger});
		}
		Edit E;
		E.Button = Modifiers.empty() ? ButtonForKey(Key) : ButtonForKey(*Modifiers.begin()) + "#" + ButtonForKey(Key);
		E.Tab = Tab;
		E.Label = ComposeLabel(Parts);
		if (Parts.size() > 1) Notes.push_back(DisplayInput(Input) + " has several actions, written as one label.");
		Edits.push_back(E);
	}
	for (const std::string& Dropped : ApplyEdits(In, Edits))
	{
		Affected.insert(FirstName(Dropped));
	}

	// Keyboard and mouse tokens follow their action.
	for (const std::string& Name : Affected)
	{
		std::vector<Bind> Wanted;
		std::set<std::string> WantedKeys;
		for (const Bind& B : Current)
		{
			if (!IsGamepadInput(B.Input) && MatchName(B.Label) == Name)
			{
				Wanted.push_back(B);
				WantedKeys.insert(B.Input + "|" + B.Direction);
			}
		}

		auto Rewrite = [&](std::vector<std::string>& Keys, bool bTwoD)
		{
			std::vector<std::string> Result;
			std::set<std::string> Covered;
			for (const std::string& Token : Keys)
			{
				std::string Input, Direction;
				if (!ParseToken(Token, bTwoD, Input, Direction)) Result.push_back(Token);
				else if (WantedKeys.count(Input + "|" + Direction))
				{
					Result.push_back(Token);
					Covered.insert(Input + "|" + Direction);
				}
			}
			for (const Bind& B : Wanted)
			{
				if (!Covered.insert(B.Input + "|" + B.Direction).second) continue;
				const std::string Token = MakeToken(B.Input, B.Direction);
				if (Token.empty()) Notes.push_back("PadCrafter cannot show " + DisplayInput(B.Input) + " for \"" + B.Label + "\".");
				else Result.push_back(Token);
			}
			Keys = Result;
		};

		bool bHasSlot = false;
		for (Param& P : In.Params)
		{
			if (!P.bBinding || Tab >= P.Slots.size()) continue;
			Slot& S = P.Slots[Tab];
			if (S.Label.empty() || FirstName(S.Label) != Name) continue;
			bool bTwoD = IsStick(P.Name);
			for (const Bind& B : Wanted) bTwoD |= B.bTwoD;
			Rewrite(S.Keys, bTwoD);
			if (P.Name.compare(0, 7, "custom_") == 0 && S.Keys.empty()) S.Label.clear();
			else bHasSlot = true;
		}

		if (bHasSlot || Wanted.empty()) continue;

		// Keyboard or mouse only: PadCrafter shows these on the custom buttons.
		std::vector<std::string> Keys;
		Rewrite(Keys, Wanted.front().bTwoD);
		if (Keys.empty()) continue;

		std::string Free;
		for (int i = 0; i < 6 && Free.empty(); ++i)
		{
			const std::string Button = "custom_" + std::to_string(i);
			if (SlotLabel(In, Button, Tab).empty()) Free = Button;
		}
		if (Free.empty())
		{
			Notes.push_back("No free custom button for the keys of \"" + Wanted.front().Label + "\".");
			continue;
		}
		ApplyEdits(In, {Edit{Free, Tab, ComposeLabel({Part{Wanted.front().Label, Wanted.front().Trigger}})}});
		for (Param& P : In.Params)
		{
			if (P.bBinding && P.Name == Free) P.Slots[Tab].Keys = Keys;
		}
	}
}
}
