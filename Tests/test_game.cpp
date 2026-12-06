// Tests for config.json parsing, Challenge mode and the high-score table (RacketSettings.h, RacketGame.h).
#include "TestFramework.h"
#include "RacketGame.h"

namespace
{
	bool Parse(const std::string& Json, FRacketSettings& S, std::string* Warn = nullptr, std::string* Err = nullptr)
	{
		std::string W, E;
		const bool bOk = ParseRacketSettings(Json, S, W, E);
		if (Warn) { *Warn = W; }
		if (Err) { *Err = E; }
		return bOk;
	}
	bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
}

// ---------------------------------------------------------------- config.json

TEST(Config_EmptyObjectKeepsEveryDefault)
{
	FRacketSettings S, D;
	CHECK(Parse("{}", S));
	CHECK_EQ(S.MaxBalls, D.MaxBalls);
	CHECK_EQ(S.StartingBalls, 8);
	CHECK(S.FlippersEnabled);
	CHECK(S.Mode == "infinite");
	CHECK(S.CupScores == D.CupScores);
}

TEST(Config_ReadsEverySection)
{
	const char* J = R"({
		"gameplay": { "minBalls": 2, "maxBalls": 40, "startingBalls": 12, "autoBump": true, "autoBumpSeconds": 3.5,
			"mode": "Challenge", "caughtSeconds": 2, "settleSeconds": 0.7, "settleSpeed": 50, "cupDamping": 5,
			"pinCount": 80, "cupScores": [1000, 200, 20] },
		"challenge": { "startGoal": 500, "goalGrowth": 1.5, "secondsPerPoint": 0.3, "baseSeconds": 10, "minSeconds": 20, "maxSeconds": 400 },
		"highScores": { "initialsSeconds": 9, "maxEntries": 5 },
		"screensaver": { "mode": "infinite", "autoBump": false, "resultSeconds": 3 },
		"audio": { "sensitivity": 30, "noiseGate": 0.01, "micMuted": true },
		"physics": { "gravity": 500, "airDrag": 0.1, "maxBallSpeed": 2000, "ballRadius": 12, "pinRadius": 5,
			"pinBounce": 0.7, "wallBounce": 0.4, "cupBounce": 0.2, "ballBounce": 0.9,
			"diaphragm": { "bounce": 0.6, "maxFlex": 40, "maxSpeed": 900, "stiffnessHz": 25, "damping": 0.5, "waveSpeed": 4000 } },
		"flippers": { "enabled": false, "count": 6, "minLength": 30, "maxLength": 50, "threshold": 0.4,
			"restAngle": 25, "flipAngle": 35, "speed": 20, "returnSpeed": 10, "bounce": 0.7 },
		"display": { "fullscreen": true, "width": 1280, "height": 720, "vsync": false, "maxFps": 144,
			"sidePanel": false, "keyHelp": false, "scorePopups": false, "flashEffects": false, "levelMeter": false },
		"colors": { "background": "#102030", "ball": "FF0000" }
	})";
	FRacketSettings S;
	std::string W;
	CHECK(Parse(J, S, &W));
	CHECK(W.empty());
	CHECK_EQ(S.MinBalls, 2); CHECK_EQ(S.MaxBalls, 40); CHECK_EQ(S.StartingBalls, 12);
	CHECK(S.AutoBump); CHECK_NEAR(S.AutoBumpSeconds, 3.5, 1e-12);
	CHECK(S.Mode == "challenge"); // case-insensitive
	CHECK_NEAR(S.CaughtSeconds, 2.0, 1e-12); CHECK_NEAR(S.SettleSeconds, 0.7, 1e-12);
	CHECK_NEAR(S.SettleSpeed, 50.0, 1e-12); CHECK_NEAR(S.CupDamping, 5.0, 1e-12);
	CHECK_EQ(S.PinCount, 80);
	CHECK_EQ(static_cast<int>(S.CupScores.size()), 3); CHECK_EQ(S.CupScores[0], 1000);
	CHECK_EQ(S.ChallengeStartGoal, 500); CHECK_NEAR(S.ChallengeGoalGrowth, 1.5, 1e-12);
	CHECK_NEAR(S.ChallengeSecondsPerPoint, 0.3, 1e-12); CHECK_NEAR(S.ChallengeBaseSeconds, 10.0, 1e-12);
	CHECK_NEAR(S.ChallengeMinSeconds, 20.0, 1e-12); CHECK_NEAR(S.ChallengeMaxSeconds, 400.0, 1e-12);
	CHECK_NEAR(S.InitialsSeconds, 9.0, 1e-12); CHECK_EQ(S.MaxScoreEntries, 5);
	CHECK(S.ScreensaverMode == "infinite"); CHECK(!S.ScreensaverAutoBump); CHECK_NEAR(S.ScreensaverResultSeconds, 3.0, 1e-12);
	CHECK_NEAR(S.Sensitivity, 30.0, 1e-12); CHECK_NEAR(S.NoiseGate, 0.01, 1e-12); CHECK(S.MicMuted);
	CHECK_NEAR(S.Gravity, 500.0, 1e-12); CHECK_NEAR(S.AirDrag, 0.1, 1e-12); CHECK_NEAR(S.MaxBallSpeed, 2000.0, 1e-12);
	CHECK_NEAR(S.BallRadius, 12.0, 1e-12); CHECK_NEAR(S.PinRadius, 5.0, 1e-12);
	CHECK_NEAR(S.PinBounce, 0.7, 1e-12); CHECK_NEAR(S.WallBounce, 0.4, 1e-12);
	CHECK_NEAR(S.CupBounce, 0.2, 1e-12); CHECK_NEAR(S.BallBounce, 0.9, 1e-12);
	CHECK_NEAR(S.DiaphragmBounce, 0.6, 1e-12); CHECK_NEAR(S.DiaphragmMaxFlex, 40.0, 1e-12);
	CHECK_NEAR(S.DiaphragmMaxSpeed, 900.0, 1e-12); CHECK_NEAR(S.DiaphragmHz, 25.0, 1e-12);
	CHECK_NEAR(S.DiaphragmDamping, 0.5, 1e-12); CHECK_NEAR(S.DiaphragmWaveSpeed, 4000.0, 1e-12);
	CHECK(!S.FlippersEnabled); CHECK_EQ(S.FlipperCount, 6);
	CHECK_NEAR(S.FlipperMinLength, 30.0, 1e-12); CHECK_NEAR(S.FlipperMaxLength, 50.0, 1e-12);
	CHECK_NEAR(S.FlipperThreshold, 0.4, 1e-12); CHECK_NEAR(S.FlipperRestAngle, 25.0, 1e-12);
	CHECK_NEAR(S.FlipperFlipAngle, 35.0, 1e-12); CHECK_NEAR(S.FlipperSpeed, 20.0, 1e-12);
	CHECK_NEAR(S.FlipperReturnSpeed, 10.0, 1e-12); CHECK_NEAR(S.FlipperBounce, 0.7, 1e-12);
	CHECK(S.Fullscreen); CHECK_EQ(S.Width, 1280); CHECK_EQ(S.Height, 720); CHECK(!S.VSync); CHECK_EQ(S.MaxFps, 144);
	CHECK(!S.SidePanel); CHECK(!S.KeyHelp); CHECK(!S.ScorePopups); CHECK(!S.FlashEffects); CHECK(!S.LevelMeter);
	CHECK_EQ(S.Background.R, 0x10); CHECK_EQ(S.Background.G, 0x20); CHECK_EQ(S.Background.B, 0x30);
	CHECK_EQ(S.Ball.R, 0xFF); CHECK_EQ(S.Ball.G, 0x00); // "#" is optional
}

TEST(Config_ClampsOutOfRangeNumbersAndWarns)
{
	FRacketSettings S;
	std::string W;
	const bool bParsed1 = Parse(R"({"physics":{"gravity":99999,"ballRadius":1}, "gameplay":{"maxBalls":100000}})", S, &W);
	CHECK(bParsed1);
	CHECK_NEAR(S.Gravity, 5000.0, 1e-12);
	CHECK_NEAR(S.BallRadius, 8.0, 1e-12);
	CHECK_EQ(S.MaxBalls, 500);
	CHECK(Has(W, "physics.gravity"));
	CHECK(Has(W, "physics.ballRadius"));
}

TEST(Config_WrongTypesAndBadValuesKeepDefaultsAndWarn)
{
	FRacketSettings S, D;
	std::string W;
	const bool bParsed2 = Parse(R"({"physics":{"gravity":"heavy"}, "flippers":{"enabled":"yes"}, "colors":{"ball":"red"},
		"gameplay":{"mode":"zen","cupScores":[1,"x"]}, "audio": 5, "mystery": 1})", S, &W);
	CHECK(bParsed2);
	CHECK_NEAR(S.Gravity, D.Gravity, 1e-12);
	CHECK(S.FlippersEnabled);
	CHECK_EQ(S.Ball.R, D.Ball.R);
	CHECK(S.Mode == "infinite");
	CHECK(S.CupScores == D.CupScores);
	CHECK(Has(W, "physics.gravity")); CHECK(Has(W, "flippers.enabled")); CHECK(Has(W, "colors.ball"));
	CHECK(Has(W, "gameplay.mode")); CHECK(Has(W, "gameplay.cupScores"));
	CHECK(Has(W, "audio must be an object")); CHECK(Has(W, "unknown section \"mystery\""));
}

TEST(Config_BallLimitsStayConsistent)
{
	FRacketSettings S;
	std::string W;
	const bool bParsed3 = Parse(R"({"gameplay":{"minBalls":30,"maxBalls":10,"startingBalls":99}})", S, &W);
	CHECK(bParsed3);
	CHECK(S.MinBalls <= S.MaxBalls);
	CHECK(S.StartingBalls >= S.MinBalls && S.StartingBalls <= S.MaxBalls);

	FRacketSettings T;
	const bool bParsed4 = Parse(R"({"gameplay":{"maxBalls":5}})", T);
	CHECK(bParsed4);
	CHECK_EQ(T.StartingBalls, 5); // the default 8 is pulled down to the cap
}

TEST(Config_FlipperLengthsAreSortedIfSwapped)
{
	FRacketSettings S;
	const bool bParsed5 = Parse(R"({"flippers":{"minLength":60,"maxLength":30}})", S);
	CHECK(bParsed5);
	CHECK(S.FlipperMinLength <= S.FlipperMaxLength);
}

TEST(Config_InvalidJsonIsRejectedAndLeavesSettingsUntouched)
{
	const char* Bad[] = { "", "{", "[]", "{\"a\":}", "{\"a\":1,}", "{'a':1}", "{\"a\":1} extra", "nul", "{\"a\":01x}",
		"{\"a\":\"unterminated}", "{\"a\":1e}", "{\"a\":\"\\q\"}" };
	for (const char* J : Bad)
	{
		FRacketSettings S;
		S.Gravity = 123.0;
		std::string E;
		CHECK(!Parse(J, S, nullptr, &E));
		CHECK(!E.empty());
		CHECK_NEAR(S.Gravity, 123.0, 1e-12);
	}
}

TEST(Config_ToleratesWhitespaceEscapesAndUnicode)
{
	FRacketSettings S;
	CHECK(Parse("  \n\t{ \"_comment\" : \"line\\nbreak \\u00e9 \\\"quoted\\\"\" ,\r\n \"audio\" : { \"sensitivity\" : 2.5E1 } }  ", S));
	CHECK_NEAR(S.Sensitivity, 25.0, 1e-12);
}

TEST(Security_ConfigRejectsDeepNestingHugeFilesAndNonFiniteNumbers)
{
	FRacketSettings S;
	std::string Deep;
	for (int i = 0; i < 200; ++i) { Deep += "{\"a\":"; }
	Deep += "1";
	for (int i = 0; i < 200; ++i) { Deep += "}"; }
	CHECK(!Parse(Deep, S));

	std::string Arr(5000, '[');
	CHECK(!Parse(Arr, S));

	std::string Huge = "{\"_comment\":\"" + std::string(300 * 1024, 'x') + "\"}";
	CHECK(!Parse(Huge, S));

	CHECK(!Parse("{\"physics\":{\"gravity\":1e999}}", S)); // overflows to infinity
}

TEST(Config_ColorParsing)
{
	FRacketSettings S;
	std::string W;
	const bool bParsed6 = Parse(R"({"colors":{"pin":"#0a0B0c","cup":"#12345","flipper":"#GGGGGG","text":123}})", S, &W);
	CHECK(bParsed6);
	CHECK_EQ(S.Pin.R, 0x0A); CHECK_EQ(S.Pin.G, 0x0B); CHECK_EQ(S.Pin.B, 0x0C);
	FRacketSettings D;
	CHECK_EQ(S.Cup.R, D.Cup.R); CHECK_EQ(S.Flipper.R, D.Flipper.R); CHECK_EQ(S.Text.R, D.Text.R);
	CHECK(Has(W, "colors.cup")); CHECK(Has(W, "colors.flipper")); CHECK(Has(W, "colors.text"));
}

// ---------------------------------------------------------------- Challenge mode

TEST(Challenge_LevelGoalsGrowAndAreTidy)
{
	FRacketSettings S;
	CHECK_EQ(FChallengeState::LevelPoints(S, 1), 300);
	const int L2 = FChallengeState::LevelPoints(S, 2);
	const int L3 = FChallengeState::LevelPoints(S, 3);
	CHECK(L2 > 300 && L3 > L2);
	CHECK_EQ(L2 % 25, 0);
	CHECK_EQ(L3 % 25, 0);
	CHECK_EQ(FChallengeState::LevelPoints(S, 0), 300); // nonsense levels are treated as level 1
	S.ChallengeGoalGrowth = 5.0;
	CHECK(FChallengeState::LevelPoints(S, 5000) > 0); // huge levels do not overflow
}

TEST(Challenge_TimeDependsOnTheGoalAndIsClamped)
{
	FRacketSettings S; // 0.2 s/point + 15 s base, clamped to 30..300
	CHECK_NEAR(FChallengeState::LevelSeconds(S, 300), 75.0, 1e-9);
	CHECK(FChallengeState::LevelSeconds(S, 600) > FChallengeState::LevelSeconds(S, 300));
	CHECK_NEAR(FChallengeState::LevelSeconds(S, 25), 30.0, 1e-9);        // floor
	CHECK_NEAR(FChallengeState::LevelSeconds(S, 100000), 300.0, 1e-9);   // ceiling
}

TEST(Challenge_StartsAtLevelOneWithTheGoalAndTimer)
{
	FRacketSettings S;
	FChallengeState C;
	C.Start(S);
	CHECK_EQ(C.Level, 1);
	CHECK_EQ(C.Target, 300);
	CHECK_NEAR(C.TimeLeft, 75.0, 1e-9);
	CHECK(!C.bFinished);
}

TEST(Challenge_ReachingTheGoalClearsTheLevelAndRaisesTheBar)
{
	FRacketSettings S;
	FChallengeState C;
	C.Start(S);
	CHECK(C.Tick(1.0, 100) == FChallengeState::EEvent::None);
	CHECK_NEAR(C.TimeLeft, 74.0, 1e-9);
	CHECK(C.Tick(1.0, 300) == FChallengeState::EEvent::LevelCleared);
	CHECK_EQ(C.Level, 2);
	CHECK_EQ(C.Target, 300 + FChallengeState::LevelPoints(S, 2)); // cumulative goal
	CHECK_NEAR(C.TimeLeft, FChallengeState::LevelSeconds(S, FChallengeState::LevelPoints(S, 2)), 1e-9); // fresh timer
}

TEST(Challenge_RunningOutOfTimeEndsTheRunOnce)
{
	FRacketSettings S;
	FChallengeState C;
	C.Start(S);
	int TimeUps = 0;
	for (int i = 0; i < 100 * 60; ++i) // 100 seconds at 60 Hz
	{
		if (C.Tick(1.0 / 60.0, 10) == FChallengeState::EEvent::TimeUp) { ++TimeUps; }
	}
	CHECK_EQ(TimeUps, 1);
	CHECK(C.bFinished);
	CHECK_NEAR(C.TimeLeft, 0.0, 1e-12);
	CHECK(C.Tick(1.0, 99999) == FChallengeState::EEvent::None); // finished: nothing more happens
}

TEST(Challenge_ABigScoreCanClearSeveralLevelsAtOnce)
{
	FRacketSettings S;
	FChallengeState C;
	C.Start(S);
	CHECK(C.Tick(0.1, 5000) == FChallengeState::EEvent::LevelCleared);
	CHECK(C.Level > 3);
	CHECK(C.Target > 5000);
}

TEST(Challenge_TheGoalWinsATieWithTheClock)
{
	FRacketSettings S;
	FChallengeState C;
	C.Start(S);
	C.TimeLeft = 0.01;
	CHECK(C.Tick(1.0, 300) == FChallengeState::EEvent::LevelCleared); // scored in time: not a time-up
	CHECK(!C.bFinished);
}

// ---------------------------------------------------------------- high scores

TEST(Scores_SanitizeInitials)
{
	CHECK(FTopScores::SanitizeInitials("abc") == "ABC");
	CHECK(FTopScores::SanitizeInitials("a-b c d") == "ABC");
	CHECK(FTopScores::SanitizeInitials("  ") == "");
	CHECK(FTopScores::SanitizeInitials("q9!") == "Q9");
	CHECK(FTopScores::SanitizeInitials("\xC3\xA9xy") == "XY"); // non-ASCII dropped
}

TEST(Scores_InsertsHighestFirstAndCapsTheTable)
{
	FTopScores T(3);
	CHECK_EQ(T.Insert({ "AAA", 100, "infinite", "t1" }), 0);
	CHECK_EQ(T.Insert({ "BBB", 300, "challenge", "t2" }), 0);
	CHECK_EQ(T.Insert({ "CCC", 200, "infinite", "t3" }), 1);
	CHECK_EQ(static_cast<int>(T.Entries.size()), 3);
	CHECK(T.Entries[0].Initials == "BBB" && T.Entries[1].Initials == "CCC" && T.Entries[2].Initials == "AAA");
	CHECK_EQ(T.Insert({ "DDD", 50, "infinite", "t4" }), -1); // does not make a full table
	CHECK_EQ(T.Insert({ "EEE", 150, "infinite", "t5" }), 2); // bumps AAA out
	CHECK_EQ(static_cast<int>(T.Entries.size()), 3);
	CHECK_EQ(T.Entries[2].Score, 150);
}

TEST(Scores_TiesKeepTheOlderEntryAhead)
{
	FTopScores T(5);
	T.Insert({ "OLD", 100, "infinite", "t1" });
	CHECK_EQ(T.Insert({ "NEW", 100, "infinite", "t2" }), 1);
	CHECK(T.Entries[0].Initials == "OLD");
}

TEST(Scores_QualifiesRules)
{
	FTopScores T(2);
	CHECK(!T.Qualifies(0));
	CHECK(!T.Qualifies(-5));
	CHECK(T.Qualifies(1));
	T.Insert({ "A", 10, "infinite", "t" });
	CHECK(T.Qualifies(1)); // room left
	T.Insert({ "B", 20, "infinite", "t" });
	CHECK(!T.Qualifies(10)); // full: must beat the lowest
	CHECK(T.Qualifies(11));
}

TEST(Scores_BlankInitialsAreAllowed)
{
	FTopScores T;
	CHECK_EQ(T.Insert({ "", 500, "challenge", "2026-12-06 11:00" }), 0);
	CHECK(T.Entries[0].Initials.empty());
}

TEST(Scores_JsonRoundTrip)
{
	FTopScores A(10);
	A.Insert({ "ABC", 900, "challenge", "2026-12-06 11:10" });
	A.Insert({ "", 400, "infinite", "2026-12-06 11:20" });
	FTopScores B(10);
	CHECK(B.FromJson(A.ToJson()));
	CHECK_EQ(static_cast<int>(B.Entries.size()), 2);
	CHECK(B.Entries[0].Initials == "ABC" && B.Entries[0].Score == 900 && B.Entries[0].Mode == "challenge");
	CHECK(B.Entries[0].Stamp == "2026-12-06 11:10");
	CHECK(B.Entries[1].Initials.empty() && B.Entries[1].Mode == "infinite");
	FTopScores Empty;
	CHECK(Empty.FromJson(FTopScores().ToJson()));
	CHECK(Empty.Entries.empty());
}

TEST(Security_ScoreFileWithGarbageIsHandled)
{
	FTopScores T;
	CHECK(!T.FromJson("not json"));
	CHECK(!T.FromJson("{}"));
	CHECK(!T.FromJson("{\"scores\": 5}"));
	const std::string Messy = R"({"scores":[{"score":-5},{"score":"x"},{"initials":"A"},7,{"score":50,"initials":"<script>","mode":"evil","time":"a\"b"}]})";
	CHECK(T.FromJson(Messy));
	CHECK_EQ(static_cast<int>(T.Entries.size()), 1); // only the usable entry survived
	CHECK(T.Entries[0].Initials == "SCR");           // sanitised
	CHECK(T.Entries[0].Mode == "infinite");          // unknown mode normalised
	CHECK(T.Entries[0].Stamp.find(static_cast<char>(34)) == std::string::npos); // no quote character survived
}

TEST(Scores_ShrinkingTheMaximumTrimsTheTable)
{
	FTopScores T(5);
	for (int i = 1; i <= 5; ++i) { T.Insert({ "X", i * 10, "infinite", "t" }); }
	T.SetMaxEntries(2);
	CHECK_EQ(static_cast<int>(T.Entries.size()), 2);
	CHECK_EQ(T.Entries[0].Score, 50);
}

// ---------------------------------------------------------------- the shipped config.json

#include <fstream>
#include <sstream>

TEST(Config_ShippedConfigJsonParsesCleanlyAndEqualsTheDefaults)
{
	std::ifstream In(RACKET_CONFIG_JSON_PATH);
	CHECK(In.good());
	std::stringstream Buf;
	Buf << In.rdbuf();

	FRacketSettings Loaded, D;
	std::string W, E;
	CHECK(ParseRacketSettings(Buf.str(), Loaded, W, E));
	CHECK(W.empty());   // no warnings: every key is known and in range
	CHECK(E.empty());
	// The file documents the built-in defaults, so loading it changes nothing.
	CHECK_EQ(Loaded.StartingBalls, D.StartingBalls); CHECK_EQ(Loaded.MaxBalls, D.MaxBalls); CHECK_EQ(Loaded.MinBalls, D.MinBalls);
	CHECK(Loaded.CupScores == D.CupScores); CHECK_EQ(Loaded.PinCount, D.PinCount);
	CHECK(Loaded.Mode == D.Mode); CHECK(Loaded.ScreensaverMode == D.ScreensaverMode);
	CHECK(Loaded.ScreensaverAutoBump == D.ScreensaverAutoBump); CHECK(Loaded.AutoBump == D.AutoBump);
	CHECK_NEAR(Loaded.Gravity, D.Gravity, 1e-12); CHECK_NEAR(Loaded.DiaphragmWaveSpeed, D.DiaphragmWaveSpeed, 1e-12);
	CHECK_NEAR(Loaded.SettleSeconds, D.SettleSeconds, 1e-12); CHECK_NEAR(Loaded.CaughtSeconds, D.CaughtSeconds, 1e-12);
	CHECK_EQ(Loaded.FlipperCount, D.FlipperCount); CHECK_NEAR(Loaded.FlipperThreshold, D.FlipperThreshold, 1e-12);
	CHECK_EQ(Loaded.Width, D.Width); CHECK_EQ(Loaded.Height, D.Height); CHECK_EQ(Loaded.MaxFps, D.MaxFps);
	CHECK_EQ(Loaded.ChallengeStartGoal, D.ChallengeStartGoal); CHECK_NEAR(Loaded.ChallengeGoalGrowth, D.ChallengeGoalGrowth, 1e-12);
	CHECK_NEAR(Loaded.InitialsSeconds, D.InitialsSeconds, 1e-12); CHECK_EQ(Loaded.MaxScoreEntries, D.MaxScoreEntries);
	CHECK_EQ(Loaded.Cup.R, D.Cup.R); CHECK_EQ(Loaded.Title.B, D.Title.B); CHECK_EQ(Loaded.FlipperActive.G, D.FlipperActive.G);
	CHECK_NEAR(Loaded.Sensitivity, D.Sensitivity, 1e-12); CHECK_NEAR(Loaded.NoiseGate, D.NoiseGate, 1e-12);
}
