// Racket settings: compile-time structure constants, the runtime settings struct (defaults), and a small,
// dependency-free parser for config.json. Standard C++ only, so it is unit tested without Unreal Engine.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

// ---- Fixed structure and default values -------------------------------------------------------------
namespace RacketConfig
{
	// Fixed by the design (not configurable).
	constexpr double FieldW = 800.0;
	constexpr double FieldH = 1100.0;
	constexpr double MembraneY = 1040.0;     // resting height of the diaphragm
	constexpr int    MembraneNodes = 65;
	constexpr double StepRate = 480.0;       // fixed physics steps per second (matches the audio drive rate)

	// Defaults for everything config.json can change.
	constexpr double Gravity = 900.0;
	constexpr double AirDrag = 0.03;
	constexpr double MaxBallSpeed = 1500.0;

	constexpr double BallRadius = 14.0;
	constexpr double PinRadius = 6.0;
	constexpr double PinRestitution = 0.55;
	constexpr double WallRestitution = 0.50;
	constexpr double CupRestitution = 0.35;
	constexpr double BallRestitution = 0.80;
	constexpr double MembraneRestitution = 0.55;

	// Diaphragm: each node is a damped spring chasing the audio-driven target.
	constexpr double MembraneMaxDisp = 34.0;   // max flex (field units) at full drive
	constexpr double MembraneMaxSpeed = 800.0; // clamp on surface speed (limits launch power)
	constexpr double MembraneHz = 30.0;        // spring stiffness as a frequency
	constexpr double MembraneOmega = 2.0 * 3.14159265358979 * MembraneHz; // (rad/s)
	constexpr double MembraneZeta = 0.35;      // damping ratio (<1 = ringing)
	constexpr double WaveSpeed = 3500.0;       // audio ripples travel outward from the centre

	// Layout clearance: the smallest gap (surface to surface) allowed between any two fixed objects
	// (pins, cups, flippers' sweep, side walls, the flexing diaphragm). A ball is 2*BallRadius wide, so a gap of
	// 2*BallRadius + 10 always leaves it room to pass and can never form a slot it could wedge into.
	constexpr double MinGap = 2.0 * BallRadius + 10.0;

	// A ball only scores once it has SETTLED in a cup: continuously inside the bowl, moving slower than
	// CupSettleSpeed, for CupSettleTime. One that rolls or bounces back out scores nothing and stays in play.
	// Inside a bowl a ball is also slowed by CupDamping (per second) so it comes to rest instead of swinging forever.
	constexpr double CupSettleTime = 0.4;
	constexpr double CupSettleSpeed = 80.0;
	constexpr double CupDamping = 3.0;

	constexpr int    MaxBalls = 100;
	constexpr double CaughtLifetime = 1.0;   // seconds a scored ball stays in its cup before vanishing
}

// ---- Runtime settings ---------------------------------------------------------------------------------
struct FRgb8
{
	unsigned char R = 0, G = 0, B = 0;
};

struct FRacketSettings
{
	// gameplay
	int MinBalls = 1;                  // the - key cannot remove balls below this
	int MaxBalls = RacketConfig::MaxBalls; // the + key cannot add balls above this
	int StartingBalls = 8;
	bool AutoBump = false;             // a ball resting on a silent diaphragm gets an automatic bump...
	double AutoBumpSeconds = 2.0;      // ...after this long
	std::string Mode = "infinite";     // "infinite" or "challenge"
	// Challenge mode: the goal grows each level; the time allowed depends on the goal.
	int ChallengeStartGoal = 300;      // points needed for level 1
	double ChallengeGoalGrowth = 1.35; // each level's goal is this much bigger than the last
	double ChallengeSecondsPerPoint = 0.2;
	double ChallengeBaseSeconds = 15.0;
	double ChallengeMinSeconds = 30.0;
	double ChallengeMaxSeconds = 300.0;
	// High scores
	double InitialsSeconds = 15.0;     // time to type initials before the entry is saved blank
	int MaxScoreEntries = 10;
	// Screensaver
	std::string ScreensaverMode = "random"; // "random", "infinite" or "challenge"
	bool ScreensaverAutoBump = true;
	double ScreensaverResultSeconds = 8.0;  // how long a finished challenge's results show before the next game
	double CaughtSeconds = RacketConfig::CaughtLifetime;
	double SettleSeconds = RacketConfig::CupSettleTime;
	double SettleSpeed = RacketConfig::CupSettleSpeed;
	double CupDamping = RacketConfig::CupDamping;
	std::vector<int> CupScores = { 100, 75, 50, 25, 15, 10 }; // one cup per entry; narrower cups score more
	int PinCount = 150;                                       // upper limit; 0 = no pins

	// audio
	double Sensitivity = 12.0;
	double NoiseGate = 0.004;
	bool MicMuted = false;

	// physics
	double Gravity = RacketConfig::Gravity;
	double AirDrag = RacketConfig::AirDrag;
	double MaxBallSpeed = RacketConfig::MaxBallSpeed;
	double BallRadius = RacketConfig::BallRadius;
	double PinRadius = RacketConfig::PinRadius;
	double PinBounce = RacketConfig::PinRestitution;
	double WallBounce = RacketConfig::WallRestitution;
	double CupBounce = RacketConfig::CupRestitution;
	double BallBounce = RacketConfig::BallRestitution;
	double DiaphragmBounce = RacketConfig::MembraneRestitution;
	double DiaphragmMaxFlex = RacketConfig::MembraneMaxDisp;
	double DiaphragmMaxSpeed = RacketConfig::MembraneMaxSpeed;
	double DiaphragmHz = RacketConfig::MembraneHz;
	double DiaphragmDamping = RacketConfig::MembraneZeta;
	double DiaphragmWaveSpeed = RacketConfig::WaveSpeed;

	// flippers
	bool FlippersEnabled = true;
	int FlipperCount = 4;
	double FlipperMinLength = 34.0;
	double FlipperMaxLength = 46.0;
	double FlipperThreshold = 0.25;     // drive level (0..1) that raises a flipper; each one varies +-30%
	double FlipperRestAngle = 30.0;     // degrees below horizontal when relaxed
	double FlipperFlipAngle = 30.0;     // degrees above horizontal when raised
	double FlipperSpeed = 16.0;         // rad/s going up
	double FlipperReturnSpeed = 8.0;    // rad/s coming back down
	double FlipperBounce = 0.6;

	// display
	bool Fullscreen = false;
	int Width = 1400;
	int Height = 1000;
	bool VSync = true;
	int MaxFps = 0;                     // 0 = unlimited
	bool SidePanel = true;
	bool KeyHelp = true;
	bool ScorePopups = true;
	bool FlashEffects = true;
	bool LevelMeter = true;

	// visual (RGB, written as "#RRGGBB" in config.json)
	FRgb8 Background{ 0x04, 0x04, 0x05 };
	FRgb8 Playfield{ 0x0B, 0x0D, 0x11 };
	FRgb8 Frame{ 0x59, 0x61, 0x73 };
	FRgb8 Ball{ 0xF2, 0xF7, 0xFF };
	FRgb8 Pin{ 0x8C, 0x9E, 0xBF };
	FRgb8 PinFlash{ 0xFF, 0xF2, 0x66 };
	FRgb8 Cup{ 0xF2, 0x9E, 0x33 };
	FRgb8 CupLabel{ 0xFF, 0xD9, 0x8C };
	FRgb8 Diaphragm{ 0x33, 0xBF, 0xCC };
	FRgb8 DiaphragmHot{ 0xE6, 0xFF, 0xFF };
	FRgb8 Flipper{ 0xD9, 0x4C, 0xA6 };
	FRgb8 FlipperActive{ 0xFF, 0xB2, 0xE6 };
	FRgb8 Text{ 0x99, 0xA1, 0xB2 };
	FRgb8 Score{ 0xFF, 0xE6, 0x66 };
	FRgb8 Title{ 0xB2, 0xD9, 0xFF };

	double MinGap() const { return 2.0 * BallRadius + 10.0; }
	double DiaphragmOmega() const { return 2.0 * 3.14159265358979 * DiaphragmHz; }
};

// ---- A small JSON reader --------------------------------------------------------------------------------
namespace RacketJson
{
	struct Value
	{
		enum class Kind { Null, Bool, Number, String, Array, Object };
		Kind Type = Kind::Null;
		bool Boolean = false;
		double Number = 0.0;
		std::string Text;
		std::vector<Value> Items;
		std::vector<std::pair<std::string, Value>> Members;

		const Value* Find(const std::string& Key) const
		{
			if (Type != Kind::Object) { return nullptr; }
			for (const auto& M : Members) { if (M.first == Key) { return &M.second; } }
			return nullptr;
		}
	};

	class Parser
	{
	public:
		Parser(const std::string& InText) : Text(InText) {}

		// Parses the whole document. Returns false (with Error set) on any syntax problem.
		bool Parse(Value& Out, std::string& Error)
		{
			if (Text.size() > MaxBytes) { Error = "file is too large"; return false; }
			Skip();
			if (!ParseValue(Out, 0)) { Error = Err.empty() ? "invalid JSON" : Err; return false; }
			Skip();
			if (Pos != Text.size()) { Error = "unexpected text after the JSON value at offset " + std::to_string(Pos); return false; }
			return true;
		}

	private:
		static constexpr size_t MaxBytes = 256 * 1024;
		static constexpr int MaxDepth = 12;
		const std::string& Text;
		size_t Pos = 0;
		std::string Err;

		bool Fail(const std::string& M) { if (Err.empty()) { Err = M + " at offset " + std::to_string(Pos); } return false; }
		void Skip()
		{
			while (Pos < Text.size() && (Text[Pos] == ' ' || Text[Pos] == '\t' || Text[Pos] == '\r' || Text[Pos] == '\n')) { ++Pos; }
		}
		bool Lit(const char* S)
		{
			const size_t N = std::char_traits<char>::length(S);
			if (Text.compare(Pos, N, S) != 0) { return false; }
			Pos += N;
			return true;
		}

		bool ParseString(std::string& Out)
		{
			if (Pos >= Text.size() || Text[Pos] != '"') { return Fail("expected a string"); }
			++Pos;
			Out.clear();
			while (Pos < Text.size())
			{
				const char C = Text[Pos++];
				if (C == '"') { return true; }
				if (static_cast<unsigned char>(C) < 0x20) { return Fail("control character in string"); }
				if (C != '\\') { Out.push_back(C); continue; }
				if (Pos >= Text.size()) { break; }
				const char E = Text[Pos++];
				switch (E)
				{
				case '"': Out.push_back('"'); break;
				case '\\': Out.push_back('\\'); break;
				case '/': Out.push_back('/'); break;
				case 'b': Out.push_back('\b'); break;
				case 'f': Out.push_back('\f'); break;
				case 'n': Out.push_back('\n'); break;
				case 'r': Out.push_back('\r'); break;
				case 't': Out.push_back('\t'); break;
				case 'u':
					if (Pos + 4 > Text.size()) { return Fail("bad \\u escape"); }
					for (int i = 0; i < 4; ++i) { if (!std::isxdigit(static_cast<unsigned char>(Text[Pos + i]))) { return Fail("bad \\u escape"); } }
					Out.push_back('?'); // settings never need non-ASCII text
					Pos += 4;
					break;
				default: return Fail("bad escape");
				}
			}
			return Fail("unterminated string");
		}

		bool ParseNumber(double& Out)
		{
			const size_t Start = Pos;
			if (Pos < Text.size() && Text[Pos] == '-') { ++Pos; }
			if (Pos >= Text.size() || !std::isdigit(static_cast<unsigned char>(Text[Pos]))) { return Fail("bad number"); }
			while (Pos < Text.size() && std::isdigit(static_cast<unsigned char>(Text[Pos]))) { ++Pos; }
			if (Pos < Text.size() && Text[Pos] == '.')
			{
				++Pos;
				if (Pos >= Text.size() || !std::isdigit(static_cast<unsigned char>(Text[Pos]))) { return Fail("bad number"); }
				while (Pos < Text.size() && std::isdigit(static_cast<unsigned char>(Text[Pos]))) { ++Pos; }
			}
			if (Pos < Text.size() && (Text[Pos] == 'e' || Text[Pos] == 'E'))
			{
				++Pos;
				if (Pos < Text.size() && (Text[Pos] == '+' || Text[Pos] == '-')) { ++Pos; }
				if (Pos >= Text.size() || !std::isdigit(static_cast<unsigned char>(Text[Pos]))) { return Fail("bad number"); }
				while (Pos < Text.size() && std::isdigit(static_cast<unsigned char>(Text[Pos]))) { ++Pos; }
			}
			Out = std::strtod(Text.substr(Start, Pos - Start).c_str(), nullptr);
			return std::isfinite(Out) ? true : Fail("number out of range");
		}

		bool ParseValue(Value& Out, int Depth)
		{
			if (Depth > MaxDepth) { return Fail("nested too deeply"); }
			Skip();
			if (Pos >= Text.size()) { return Fail("unexpected end"); }
			const char C = Text[Pos];
			if (C == '{')
			{
				++Pos;
				Out.Type = Value::Kind::Object;
				Skip();
				if (Pos < Text.size() && Text[Pos] == '}') { ++Pos; return true; }
				for (;;)
				{
					Skip();
					std::string Key;
					if (!ParseString(Key)) { return false; }
					Skip();
					if (Pos >= Text.size() || Text[Pos] != ':') { return Fail("expected ':'"); }
					++Pos;
					Value V;
					if (!ParseValue(V, Depth + 1)) { return false; }
					Out.Members.emplace_back(std::move(Key), std::move(V));
					Skip();
					if (Pos < Text.size() && Text[Pos] == ',') { ++Pos; continue; }
					if (Pos < Text.size() && Text[Pos] == '}') { ++Pos; return true; }
					return Fail("expected ',' or '}'");
				}
			}
			if (C == '[')
			{
				++Pos;
				Out.Type = Value::Kind::Array;
				Skip();
				if (Pos < Text.size() && Text[Pos] == ']') { ++Pos; return true; }
				for (;;)
				{
					Value V;
					if (!ParseValue(V, Depth + 1)) { return false; }
					Out.Items.push_back(std::move(V));
					Skip();
					if (Pos < Text.size() && Text[Pos] == ',') { ++Pos; continue; }
					if (Pos < Text.size() && Text[Pos] == ']') { ++Pos; return true; }
					return Fail("expected ',' or ']'");
				}
			}
			if (C == '"') { Out.Type = Value::Kind::String; return ParseString(Out.Text); }
			if (C == 't') { Out.Type = Value::Kind::Bool; Out.Boolean = true; return Lit("true") ? true : Fail("bad literal"); }
			if (C == 'f') { Out.Type = Value::Kind::Bool; Out.Boolean = false; return Lit("false") ? true : Fail("bad literal"); }
			if (C == 'n') { Out.Type = Value::Kind::Null; return Lit("null") ? true : Fail("bad literal"); }
			Out.Type = Value::Kind::Number;
			return ParseNumber(Out.Number);
		}
	};
}

// ---- config.json -> FRacketSettings --------------------------------------------------------------------
namespace RacketSettingsFile
{
	struct Reader
	{
		std::string& Warnings;

		void Warn(const std::string& M) { Warnings += M; Warnings += '\n'; }

		bool Num(const RacketJson::Value* Obj, const char* Section, const char* Key, double& Out, double Lo, double Hi)
		{
			const RacketJson::Value* V = Obj ? Obj->Find(Key) : nullptr;
			if (!V) { return false; }
			if (V->Type != RacketJson::Value::Kind::Number) { Warn(std::string(Section) + "." + Key + " must be a number; using the default"); return false; }
			const double C = std::min(Hi, std::max(Lo, V->Number));
			if (C != V->Number) { Warn(std::string(Section) + "." + Key + " is out of range; using " + std::to_string(C)); }
			Out = C;
			return true;
		}
		void Int(const RacketJson::Value* Obj, const char* Section, const char* Key, int& Out, int Lo, int Hi)
		{
			double D = Out;
			if (Num(Obj, Section, Key, D, Lo, Hi)) { Out = static_cast<int>(std::lround(D)); }
		}
		void Dbl(const RacketJson::Value* Obj, const char* Section, const char* Key, double& Out, double Lo, double Hi)
		{
			Num(Obj, Section, Key, Out, Lo, Hi);
		}
		void Bool(const RacketJson::Value* Obj, const char* Section, const char* Key, bool& Out)
		{
			const RacketJson::Value* V = Obj ? Obj->Find(Key) : nullptr;
			if (!V) { return; }
			if (V->Type != RacketJson::Value::Kind::Bool) { Warn(std::string(Section) + "." + Key + " must be true or false; using the default"); return; }
			Out = V->Boolean;
		}
		void Str(const RacketJson::Value* Obj, const char* Section, const char* Key, std::string& Out, std::initializer_list<const char*> Allowed)
		{
			const RacketJson::Value* V = Obj ? Obj->Find(Key) : nullptr;
			if (!V) { return; }
			std::string L = V->Type == RacketJson::Value::Kind::String ? V->Text : std::string();
			for (char& C : L) { C = static_cast<char>(std::tolower(static_cast<unsigned char>(C))); }
			for (const char* A : Allowed) { if (L == A) { Out = L; return; } }
			std::string List;
			for (const char* A : Allowed) { List += std::string(List.empty() ? "" : ", ") + "\"" + A + "\""; }
			Warn(std::string(Section) + "." + Key + " must be one of " + List + "; using the default");
		}
		void Color(const RacketJson::Value* Obj, const char* Section, const char* Key, FRgb8& Out)
		{
			const RacketJson::Value* V = Obj ? Obj->Find(Key) : nullptr;
			if (!V) { return; }
			std::string S = V->Type == RacketJson::Value::Kind::String ? V->Text : std::string();
			if (!S.empty() && S[0] == '#') { S.erase(0, 1); }
			bool bOk = S.size() == 6;
			for (char C : S) { bOk = bOk && std::isxdigit(static_cast<unsigned char>(C)); }
			if (!bOk) { Warn(std::string(Section) + "." + Key + " must be a colour like \"#RRGGBB\"; using the default"); return; }
			const unsigned long N = std::strtoul(S.c_str(), nullptr, 16);
			Out.R = static_cast<unsigned char>((N >> 16) & 0xFF);
			Out.G = static_cast<unsigned char>((N >> 8) & 0xFF);
			Out.B = static_cast<unsigned char>(N & 0xFF);
		}
	};

	inline const RacketJson::Value* Section(const RacketJson::Value& Root, const char* Name, std::string& Warnings)
	{
		const RacketJson::Value* V = Root.Find(Name);
		if (!V) { return nullptr; }
		if (V->Type != RacketJson::Value::Kind::Object) { Warnings += std::string(Name) + " must be an object; ignored\n"; return nullptr; }
		return V;
	}
}

/**
 * Applies a config.json document on top of Out (which should hold the defaults). Missing keys keep their
 * defaults, numbers are clamped to sane ranges, and mistakes are reported in Warnings (one per line).
 * Returns false only if the text is not valid JSON; Out is then left unchanged.
 */
inline bool ParseRacketSettings(const std::string& Json, FRacketSettings& Out, std::string& Warnings, std::string& Error)
{
	RacketJson::Value Root;
	RacketJson::Parser P(Json);
	if (!P.Parse(Root, Error)) { return false; }
	if (Root.Type != RacketJson::Value::Kind::Object) { Error = "the top level must be an object { ... }"; return false; }

	using namespace RacketSettingsFile;
	FRacketSettings S = Out;
	Reader R{ Warnings };

	{
		const auto* G = Section(Root, "gameplay", Warnings);
		R.Int(G, "gameplay", "minBalls", S.MinBalls, 1, 500);
		R.Int(G, "gameplay", "maxBalls", S.MaxBalls, 1, 500);
		R.Int(G, "gameplay", "startingBalls", S.StartingBalls, 1, 500);
		R.Bool(G, "gameplay", "autoBump", S.AutoBump);
		R.Dbl(G, "gameplay", "autoBumpSeconds", S.AutoBumpSeconds, 0.5, 60.0);
		R.Str(G, "gameplay", "mode", S.Mode, { "infinite", "challenge" });
		R.Dbl(G, "gameplay", "caughtSeconds", S.CaughtSeconds, 0.1, 30.0);
		R.Dbl(G, "gameplay", "settleSeconds", S.SettleSeconds, 0.05, 10.0);
		R.Dbl(G, "gameplay", "settleSpeed", S.SettleSpeed, 1.0, 1000.0);
		R.Dbl(G, "gameplay", "cupDamping", S.CupDamping, 0.0, 30.0);
		R.Int(G, "gameplay", "pinCount", S.PinCount, 0, 400);
		if (const RacketJson::Value* A = G ? G->Find("cupScores") : nullptr)
		{
			std::vector<int> Scores;
			bool bOk = A->Type == RacketJson::Value::Kind::Array && !A->Items.empty() && A->Items.size() <= 8;
			for (size_t i = 0; bOk && i < A->Items.size(); ++i)
			{
				const RacketJson::Value& It = A->Items[i];
				bOk = It.Type == RacketJson::Value::Kind::Number && It.Number >= 0.0 && It.Number <= 1000000.0;
				if (bOk) { Scores.push_back(static_cast<int>(std::lround(It.Number))); }
			}
			if (bOk) { S.CupScores = Scores; }
			else { Warnings += "gameplay.cupScores must be a list of 1 to 8 non-negative numbers; using the default\n"; }
		}
	}
	{
		const auto* C = Section(Root, "challenge", Warnings);
		R.Int(C, "challenge", "startGoal", S.ChallengeStartGoal, 25, 100000);
		R.Dbl(C, "challenge", "goalGrowth", S.ChallengeGoalGrowth, 1.0, 5.0);
		R.Dbl(C, "challenge", "secondsPerPoint", S.ChallengeSecondsPerPoint, 0.01, 10.0);
		R.Dbl(C, "challenge", "baseSeconds", S.ChallengeBaseSeconds, 0.0, 600.0);
		R.Dbl(C, "challenge", "minSeconds", S.ChallengeMinSeconds, 5.0, 3600.0);
		R.Dbl(C, "challenge", "maxSeconds", S.ChallengeMaxSeconds, 5.0, 3600.0);
		if (S.ChallengeMaxSeconds < S.ChallengeMinSeconds) { std::swap(S.ChallengeMaxSeconds, S.ChallengeMinSeconds); }
	}
	{
		const auto* H = Section(Root, "highScores", Warnings);
		R.Dbl(H, "highScores", "initialsSeconds", S.InitialsSeconds, 2.0, 120.0);
		R.Int(H, "highScores", "maxEntries", S.MaxScoreEntries, 1, 50);
	}
	{
		const auto* Sv = Section(Root, "screensaver", Warnings);
		R.Str(Sv, "screensaver", "mode", S.ScreensaverMode, { "random", "infinite", "challenge" });
		R.Bool(Sv, "screensaver", "autoBump", S.ScreensaverAutoBump);
		R.Dbl(Sv, "screensaver", "resultSeconds", S.ScreensaverResultSeconds, 1.0, 60.0);
	}
	{
		const auto* A = Section(Root, "audio", Warnings);
		R.Dbl(A, "audio", "sensitivity", S.Sensitivity, 1.0, 200.0);
		R.Dbl(A, "audio", "noiseGate", S.NoiseGate, 0.0, 0.5);
		R.Bool(A, "audio", "micMuted", S.MicMuted);
	}
	{
		const auto* Ph = Section(Root, "physics", Warnings);
		R.Dbl(Ph, "physics", "gravity", S.Gravity, 0.0, 5000.0);
		R.Dbl(Ph, "physics", "airDrag", S.AirDrag, 0.0, 5.0);
		R.Dbl(Ph, "physics", "maxBallSpeed", S.MaxBallSpeed, 100.0, 4000.0);
		R.Dbl(Ph, "physics", "ballRadius", S.BallRadius, 8.0, 24.0);
		R.Dbl(Ph, "physics", "pinRadius", S.PinRadius, 2.0, 14.0);
		R.Dbl(Ph, "physics", "pinBounce", S.PinBounce, 0.0, 1.0);
		R.Dbl(Ph, "physics", "wallBounce", S.WallBounce, 0.0, 1.0);
		R.Dbl(Ph, "physics", "cupBounce", S.CupBounce, 0.0, 1.0);
		R.Dbl(Ph, "physics", "ballBounce", S.BallBounce, 0.0, 1.0);
		const auto* D = Ph ? Section(*Ph, "diaphragm", Warnings) : nullptr;
		R.Dbl(D, "physics.diaphragm", "bounce", S.DiaphragmBounce, 0.0, 1.0);
		R.Dbl(D, "physics.diaphragm", "maxFlex", S.DiaphragmMaxFlex, 2.0, 80.0);
		R.Dbl(D, "physics.diaphragm", "maxSpeed", S.DiaphragmMaxSpeed, 50.0, 3000.0);
		R.Dbl(D, "physics.diaphragm", "stiffnessHz", S.DiaphragmHz, 2.0, 100.0);
		R.Dbl(D, "physics.diaphragm", "damping", S.DiaphragmDamping, 0.05, 2.0);
		R.Dbl(D, "physics.diaphragm", "waveSpeed", S.DiaphragmWaveSpeed, 200.0, 20000.0);
	}
	{
		const auto* F = Section(Root, "flippers", Warnings);
		R.Bool(F, "flippers", "enabled", S.FlippersEnabled);
		R.Int(F, "flippers", "count", S.FlipperCount, 0, 12);
		R.Dbl(F, "flippers", "minLength", S.FlipperMinLength, 20.0, 90.0);
		R.Dbl(F, "flippers", "maxLength", S.FlipperMaxLength, 20.0, 90.0);
		R.Dbl(F, "flippers", "threshold", S.FlipperThreshold, 0.02, 0.95);
		R.Dbl(F, "flippers", "restAngle", S.FlipperRestAngle, 0.0, 80.0);
		R.Dbl(F, "flippers", "flipAngle", S.FlipperFlipAngle, 0.0, 80.0);
		R.Dbl(F, "flippers", "speed", S.FlipperSpeed, 1.0, 60.0);
		R.Dbl(F, "flippers", "returnSpeed", S.FlipperReturnSpeed, 1.0, 60.0);
		R.Dbl(F, "flippers", "bounce", S.FlipperBounce, 0.0, 1.0);
		if (S.FlipperMaxLength < S.FlipperMinLength) { std::swap(S.FlipperMaxLength, S.FlipperMinLength); }
	}
	{
		const auto* D = Section(Root, "display", Warnings);
		R.Bool(D, "display", "fullscreen", S.Fullscreen);
		R.Int(D, "display", "width", S.Width, 400, 7680);
		R.Int(D, "display", "height", S.Height, 400, 4320);
		R.Bool(D, "display", "vsync", S.VSync);
		R.Int(D, "display", "maxFps", S.MaxFps, 0, 1000);
		R.Bool(D, "display", "sidePanel", S.SidePanel);
		R.Bool(D, "display", "keyHelp", S.KeyHelp);
		R.Bool(D, "display", "scorePopups", S.ScorePopups);
		R.Bool(D, "display", "flashEffects", S.FlashEffects);
		R.Bool(D, "display", "levelMeter", S.LevelMeter);
	}
	{
		const auto* V = Section(Root, "colors", Warnings);
		R.Color(V, "colors", "background", S.Background);
		R.Color(V, "colors", "playfield", S.Playfield);
		R.Color(V, "colors", "frame", S.Frame);
		R.Color(V, "colors", "ball", S.Ball);
		R.Color(V, "colors", "pin", S.Pin);
		R.Color(V, "colors", "pinFlash", S.PinFlash);
		R.Color(V, "colors", "cup", S.Cup);
		R.Color(V, "colors", "cupLabel", S.CupLabel);
		R.Color(V, "colors", "diaphragm", S.Diaphragm);
		R.Color(V, "colors", "diaphragmHot", S.DiaphragmHot);
		R.Color(V, "colors", "flipper", S.Flipper);
		R.Color(V, "colors", "flipperActive", S.FlipperActive);
		R.Color(V, "colors", "text", S.Text);
		R.Color(V, "colors", "score", S.Score);
		R.Color(V, "colors", "title", S.Title);
	}

	// Keep the ball limits consistent: 1 <= minBalls <= startingBalls <= maxBalls.
	if (S.MinBalls > S.MaxBalls) { S.MinBalls = S.MaxBalls; Warnings += "gameplay.minBalls was above maxBalls; lowered\n"; }
	S.StartingBalls = std::min(S.MaxBalls, std::max(S.MinBalls, S.StartingBalls));

	for (const auto& M : Root.Members)
	{
		static const char* Known[] = { "gameplay", "challenge", "highScores", "screensaver", "audio", "physics", "flippers", "display", "colors", "_comment" };
		bool bKnown = false;
		for (const char* K : Known) { bKnown = bKnown || M.first == K; }
		if (!bKnown) { Warnings += "unknown section \"" + M.first + "\" ignored\n"; }
	}

	Out = S;
	return true;
}
