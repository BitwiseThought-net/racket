// Game-mode rules and the high-score table. Standard C++ only (unit tested without Unreal Engine).
#pragma once

#include "RacketSettings.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

// ---- Challenge mode ------------------------------------------------------------------------------
// Level n asks for LevelPoints(n) more points than level n-1; the goal shown is cumulative. The time allowed for
// a level depends on its points: LevelSeconds = clamp(points * secondsPerPoint + baseSeconds, min, max).
// Reaching the goal clears the level (a harder goal and a fresh timer follow); running out of time ends the run.
class FChallengeState
{
public:
	enum class EEvent { None, LevelCleared, TimeUp };

	static int LevelPoints(const FRacketSettings& S, int Level)
	{
		const double Raw = S.ChallengeStartGoal * std::pow(S.ChallengeGoalGrowth, static_cast<double>(std::max(1, Level) - 1));
		const double Capped = std::min(Raw, 1.0e7);
		return std::max(25, static_cast<int>(std::lround(Capped / 25.0)) * 25); // tidy multiples of 25
	}

	static double LevelSeconds(const FRacketSettings& S, int Points)
	{
		const double Raw = static_cast<double>(Points) * S.ChallengeSecondsPerPoint + S.ChallengeBaseSeconds;
		return std::min(S.ChallengeMaxSeconds, std::max(S.ChallengeMinSeconds, Raw));
	}

	void Start(const FRacketSettings& S)
	{
		Settings = S;
		Level = 1;
		Target = LevelPoints(S, 1);
		LevelTime = LevelSeconds(S, Target);
		TimeLeft = LevelTime;
		bFinished = false;
	}

	// Advance by Dt seconds with the current total Score.
	EEvent Tick(double Dt, int Score)
	{
		if (bFinished) { return EEvent::None; }
		EEvent Result = EEvent::None;
		for (int Guard = 0; Score >= Target && Guard < 50; ++Guard) // a big catch can clear several levels
		{
			++Level;
			const int Points = LevelPoints(Settings, Level);
			Target += Points;
			LevelTime = LevelSeconds(Settings, Points);
			TimeLeft = LevelTime;
			Result = EEvent::LevelCleared;
		}
		if (Result == EEvent::LevelCleared) { return Result; }
		TimeLeft -= Dt;
		if (TimeLeft <= 0.0)
		{
			TimeLeft = 0.0;
			bFinished = true;
			return EEvent::TimeUp;
		}
		return EEvent::None;
	}

	int Level = 1;
	int Target = 0;         // cumulative score needed to clear the current level
	double LevelTime = 0.0; // seconds allowed for the current level
	double TimeLeft = 0.0;
	bool bFinished = false;

private:
	FRacketSettings Settings;
};

// ---- High scores ---------------------------------------------------------------------------------
struct FScoreEntry
{
	std::string Initials; // up to 3 characters A-Z / 0-9; empty if none were entered in time
	int Score = 0;
	std::string Mode;     // "infinite" or "challenge"
	std::string Stamp;    // "YYYY-MM-DD HH:MM" (local time, supplied by the game)
};

class FTopScores
{
public:
	explicit FTopScores(int InMaxEntries = 10) : MaxEntries(std::max(1, InMaxEntries)) {}

	// Keeps A-Z and 0-9 (upper-cased), at most three characters.
	static std::string SanitizeInitials(const std::string& In)
	{
		std::string Out;
		for (char C : In)
		{
			const unsigned char U = static_cast<unsigned char>(C);
			if (std::isalnum(U) && U < 128 && Out.size() < 3) { Out.push_back(static_cast<char>(std::toupper(U))); }
		}
		return Out;
	}

	static std::string SanitizeText(const std::string& In, size_t MaxLen)
	{
		std::string Out;
		for (char C : In)
		{
			const unsigned char U = static_cast<unsigned char>(C);
			if (U >= 0x20 && U < 0x7F && C != '"' && C != '\\' && Out.size() < MaxLen) { Out.push_back(C); }
		}
		return Out;
	}

	// Would this score make the table?
	bool Qualifies(int Score) const
	{
		if (Score <= 0) { return false; }
		return static_cast<int>(Entries.size()) < MaxEntries || Score > Entries.back().Score;
	}

	// Inserts the entry (highest first; ties keep the older one ahead). Returns its 0-based rank, or -1 if it
	// did not make the table.
	int Insert(FScoreEntry E)
	{
		if (!Qualifies(E.Score)) { return -1; }
		E.Initials = SanitizeInitials(E.Initials);
		E.Mode = E.Mode == "challenge" ? "challenge" : "infinite";
		E.Stamp = SanitizeText(E.Stamp, 32);
		size_t At = 0;
		while (At < Entries.size() && Entries[At].Score >= E.Score) { ++At; }
		Entries.insert(Entries.begin() + static_cast<std::ptrdiff_t>(At), E);
		if (static_cast<int>(Entries.size()) > MaxEntries) { Entries.pop_back(); }
		return static_cast<int>(At);
	}

	std::string ToJson() const
	{
		std::string J = "{\n  \"scores\": [";
		for (size_t i = 0; i < Entries.size(); ++i)
		{
			const FScoreEntry& E = Entries[i];
			J += i ? ",\n    " : "\n    ";
			J += "{ \"initials\": \"" + E.Initials + "\", \"score\": " + std::to_string(E.Score) +
				", \"mode\": \"" + E.Mode + "\", \"time\": \"" + E.Stamp + "\" }";
		}
		J += Entries.empty() ? "]\n}\n" : "\n  ]\n}\n";
		return J;
	}

	// Replaces the table from JSON text. Bad entries are skipped; returns false if the text is not a score file.
	bool FromJson(const std::string& Json)
	{
		RacketJson::Value Root;
		std::string Error;
		RacketJson::Parser P(Json);
		if (!P.Parse(Root, Error) || Root.Type != RacketJson::Value::Kind::Object) { return false; }
		const RacketJson::Value* List = Root.Find("scores");
		if (!List || List->Type != RacketJson::Value::Kind::Array) { return false; }
		Entries.clear();
		for (const RacketJson::Value& It : List->Items)
		{
			const RacketJson::Value* Sc = It.Find("score");
			if (!Sc || Sc->Type != RacketJson::Value::Kind::Number || Sc->Number <= 0.0 || Sc->Number > 2.0e9) { continue; }
			FScoreEntry E;
			E.Score = static_cast<int>(std::lround(Sc->Number));
			if (const auto* V = It.Find("initials")) { if (V->Type == RacketJson::Value::Kind::String) { E.Initials = V->Text; } }
			if (const auto* V = It.Find("mode")) { if (V->Type == RacketJson::Value::Kind::String) { E.Mode = V->Text; } }
			if (const auto* V = It.Find("time")) { if (V->Type == RacketJson::Value::Kind::String) { E.Stamp = V->Text; } }
			Insert(E);
		}
		return true;
	}

	void SetMaxEntries(int N)
	{
		MaxEntries = std::max(1, N);
		while (static_cast<int>(Entries.size()) > MaxEntries) { Entries.pop_back(); }
	}

	std::vector<FScoreEntry> Entries;
	int MaxEntries = 10;
};
