// Tests for the 2D physics / layout / scoring core (RacketSim).
#include "TestFramework.h"
#include "RacketSim.h"

using namespace RacketConfig;

namespace
{
	constexpr double Dt = 1.0 / StepRate;

	void Run(FRacketSim& S, double Seconds, double Drive = 0.0)
	{
		const int N = static_cast<int>(Seconds * StepRate);
		for (int i = 0; i < N; ++i)
		{
			S.Step(Dt, Drive);
		}
	}

	// An empty arena: only walls, ceiling and the diaphragm. Tests add what they need.
	void ClearArena(FRacketSim& S)
	{
		S.Balls.Reset();
		S.Pins.Reset();
		S.Cups.Reset();
		S.Popups.Reset();
	}

	bool AllFinite(const FRacketSim& S)
	{
		for (const FRacketBall& B : S.Balls)
		{
			if (!std::isfinite(B.Pos.X) || !std::isfinite(B.Pos.Y) || !std::isfinite(B.Vel.X) || !std::isfinite(B.Vel.Y))
			{
				return false;
			}
		}
		for (int32 i = 0; i < MembraneNodes; ++i)
		{
			if (!std::isfinite(S.MemY[i]) || !std::isfinite(S.MemV[i]))
			{
				return false;
			}
		}
		return true;
	}

	FRacketCup MakeCup(double CenterX, double TopY, double Width, int32 Score)
	{
		FRacketCup C;
		C.CenterX = CenterX;
		C.TopY = TopY;
		C.Width = Width;
		C.Score = Score;
		return C;
	}
}

// ---------------------------------------------------------------- layout generation

TEST(Generate_BuildsSixCupsManyPinsAndEightBalls)
{
	for (int Seed = 1; Seed <= 40; ++Seed)
	{
		FRacketSim S;
		S.Generate(Seed);
		CHECK_EQ(S.Cups.Num(), 6);
		CHECK(S.Pins.Num() > 25);
		CHECK_EQ(S.Balls.Num(), 8); // the game starts with 8 balls
		CHECK_EQ(S.Score, 0);
		for (int32 i = 0; i < S.Balls.Num(); ++i)
		{
			CHECK(S.Balls[i].Pos.Y < 100.0);
			for (int32 j = i + 1; j < S.Balls.Num(); ++j)
			{
				CHECK(FVector2D::DistSquared(S.Balls[i].Pos, S.Balls[j].Pos) >= FMath::Square(2.0 * BallRadius)); // none overlap
			}
		}
	}
}

TEST(Generate_NarrowerCupsScoreMore)
{
	FRacketSim S;
	S.Generate(7);
	for (int32 i = 0; i < S.Cups.Num(); ++i)
	{
		for (int32 j = i + 1; j < S.Cups.Num(); ++j)
		{
			CHECK(S.Cups[i].Width < S.Cups[j].Width);
			CHECK(S.Cups[i].Score > S.Cups[j].Score);
		}
	}
	CHECK_EQ(S.Cups[0].Score, 100);
	CHECK_EQ(S.Cups[5].Score, 10);
}

namespace
{
	double RectGap(double AX0, double AY0, double AX1, double AY1, double BX0, double BY0, double BX1, double BY1)
	{
		const double Dx = FMath::Max(0.0, FMath::Max(AX0 - BX1, BX0 - AX1));
		const double Dy = FMath::Max(0.0, FMath::Max(AY0 - BY1, BY0 - AY1));
		return FMath::Sqrt(Dx * Dx + Dy * Dy);
	}
	double CupGap(const FRacketCup& A, const FRacketCup& B)
	{
		const double H = A.Wall * 0.5, G = B.Wall * 0.5;
		return RectGap(A.Left() - H, A.TopY - H, A.Right() + H, A.Bottom() + H,
			B.Left() - G, B.TopY - G, B.Right() + G, B.Bottom() + G);
	}
	// Highest point the diaphragm surface reaches (flex + overshoot clamp + half its thickness).
	constexpr double MembraneTopMost = MembraneY - MembraneMaxDisp * 1.2 - 3.0;
}

TEST(Generate_CupsKeepAFullBallGapFromWallsEachOtherAndTheDiaphragm)
{
	// 300 seeds: no cup may ever sit closer than MinGap (> a ball's width) to anything,
	// or a ball could wedge in the slot and never fall.
	for (int Seed = 1; Seed <= 300; ++Seed)
	{
		FRacketSim S;
		S.Generate(Seed);
		CHECK_EQ(S.Cups.Num(), 6);
		for (int32 i = 0; i < S.Cups.Num(); ++i)
		{
			const FRacketCup& C = S.Cups[i];
			CHECK(C.Left() - C.Wall * 0.5 >= MinGap - 1e-9);
			CHECK(C.Right() + C.Wall * 0.5 <= FieldW - MinGap + 1e-9);
			CHECK(C.TopY >= 640.0 - 1e-9);
			CHECK(MembraneTopMost - (C.Bottom() + C.Wall * 0.5) >= MinGap - 1e-9);
			CHECK(C.Width - C.Wall > 2.0 * BallRadius); // a ball fits inside
			for (int32 j = i + 1; j < S.Cups.Num(); ++j)
			{
				CHECK(CupGap(C, S.Cups[j]) >= MinGap - 1e-9);
			}
		}
	}
}

TEST(Generate_PinsKeepAFullBallGapFromWallsCupsEachOtherAndTheDiaphragm)
{
	for (int Seed = 1; Seed <= 100; ++Seed)
	{
		FRacketSim S;
		S.Generate(Seed);
		CHECK(S.Pins.Num() > 25);
		double HighestRim = 1e9; // smallest TopY = the highest cup
		for (const FRacketCup& C : S.Cups) { HighestRim = FMath::Min(HighestRim, C.TopY - C.Wall * 0.5); }
		for (int32 i = 0; i < S.Pins.Num(); ++i)
		{
			const FVector2D P = S.Pins[i].Pos;
			CHECK(P.Y + S.Pins[i].Radius <= HighestRim - MinGap + 1e-9); // pins only ever above the cups
			const double R = S.Pins[i].Radius;
			CHECK(P.X - R >= MinGap - 1e-9);                 // left wall
			CHECK(FieldW - (P.X + R) >= MinGap - 1e-9);      // right wall
			CHECK(P.Y - R >= 100.0);                         // ceiling
			CHECK(MembraneTopMost - (P.Y + R) >= MinGap - 1e-9);
			for (const FRacketCup& C : S.Cups)
			{
				const double H = C.Wall * 0.5;
				const double Gap = RectGap(P.X, P.Y, P.X, P.Y, C.Left() - H, C.TopY - H, C.Right() + H, C.Bottom() + H) - R;
				CHECK(Gap >= MinGap - 1e-9);
			}
			for (const FRacketFlipper& F : S.Flippers)
			{
				CHECK(FMath::Sqrt(FVector2D::DistSquared(P, F.Pivot)) - F.SweepRadius() - R >= MinGap - 1e-9);
			}
			for (int32 j = i + 1; j < S.Pins.Num(); ++j)
			{
				const double Gap = FMath::Sqrt(FVector2D::DistSquared(P, S.Pins[j].Pos)) - R - S.Pins[j].Radius;
				CHECK(Gap >= MinGap - 1e-9);
			}
		}
	}
}

TEST(Generate_SameSeedGivesSameLayoutDifferentSeedDiffers)
{
	FRacketSim A, B, C;
	A.Generate(123);
	B.Generate(123);
	C.Generate(124);
	CHECK_EQ(A.Pins.Num(), B.Pins.Num());
	bool bSame = true;
	for (int32 i = 0; i < A.Pins.Num() && i < B.Pins.Num(); ++i)
	{
		bSame = bSame && A.Pins[i].Pos.X == B.Pins[i].Pos.X && A.Pins[i].Pos.Y == B.Pins[i].Pos.Y;
	}
	CHECK(bSame);
	CHECK(A.Cups[0].CenterX == B.Cups[0].CenterX);
	CHECK(A.Pins[0].Pos.X != C.Pins[0].Pos.X || A.Pins[0].Pos.Y != C.Pins[0].Pos.Y);
}

TEST(Generate_ResetsScorePopupsMembraneAndBalls)
{
	FRacketSim S;
	S.Generate(5);
	S.Score = 999;
	S.Popups.Add(FScorePopup());
	S.MemY[10] = 5.0;
	S.MemV[10] = 50.0;
	S.SpawnBallAtTop();
	S.Generate(6);
	CHECK_EQ(S.Score, 0);
	CHECK_EQ(S.Popups.Num(), 0);
	CHECK_EQ(S.Balls.Num(), 8);
	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		CHECK_NEAR(S.MemY[i], 0.0, 1e-12);
		CHECK_NEAR(S.MemV[i], 0.0, 1e-12);
	}
}

// ---------------------------------------------------------------- spawning

TEST(SpawnBallAtTop_StartsNearTopWithinTheField)
{
	FRacketSim S;
	ClearArena(S);
	for (int i = 0; i < 5; ++i)
	{
		S.SpawnBallAtTop();
	}
	CHECK_EQ(S.Balls.Num(), 5);
	for (const FRacketBall& B : S.Balls)
	{
		CHECK_NEAR(B.Pos.Y, 26.0, 1e-9);
		CHECK(B.Pos.X >= 70.0 && B.Pos.X <= FieldW - 70.0);
	}
}

TEST(SpawnBall_ClampsPositionInsideTheField)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(-50.0, -50.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(9999.0, 5.0), FVector2D::ZeroVector);
	CHECK_NEAR(S.Balls[0].Pos.X, BallRadius, 1e-9);
	CHECK_NEAR(S.Balls[0].Pos.Y, BallRadius, 1e-9);
	CHECK_NEAR(S.Balls[1].Pos.X, FieldW - BallRadius, 1e-9);
}

TEST(SpawnBall_CapsAtMaxBallsDroppingTheOldest)
{
	FRacketSim S;
	ClearArena(S);
	S.Settings.MaxBalls = 10;
	for (int i = 0; i < 15; ++i)
	{
		S.SpawnBall(FVector2D(20.0 + i * 50.0, 100.0), FVector2D::ZeroVector);
	}
	CHECK_EQ(S.Balls.Num(), 10);
	CHECK_NEAR(S.Balls[0].Pos.X, 20.0 + 5 * 50.0, 1e-9); // balls 0..4 were dropped
}

// ---------------------------------------------------------------- ball physics

TEST(Ball_FallsUnderGravity)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 100.0), FVector2D::ZeroVector);
	Run(S, 0.3);
	const FRacketBall& B = S.Balls[0];
	CHECK(B.Pos.Y > 135.0 && B.Pos.Y < 145.0); // 100 + 0.5*g*t^2 = 140.5
	CHECK(B.Vel.Y > 240.0 && B.Vel.Y < 275.0); // g*t = 270, minus a little air drag
	CHECK_NEAR(B.Pos.X, 400.0, 1e-9);
	CHECK_NEAR(S.Time, 0.3, 0.01);
}

TEST(Ball_RestsOnASilentDiaphragm)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 500.0), FVector2D::ZeroVector);
	Run(S, 6.0);
	const FRacketBall& B = S.Balls[0];
	CHECK(B.bOnMembrane);
	CHECK_NEAR(B.Pos.Y, MembraneY - BallRadius - 3.0, 3.0);
	CHECK(B.Vel.Size() < 10.0);
}

TEST(Ball_StaysInsideSideWallsAndCeiling)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(100.0, 100.0), FVector2D(-1500.0, 0.0));
	S.SpawnBall(FVector2D(700.0, 100.0), FVector2D(1500.0, 0.0));
	S.SpawnBall(FVector2D(400.0, 40.0), FVector2D(0.0, -1400.0));
	double MinX = 1e9, MaxX = -1e9, MinY = 1e9;
	for (int i = 0; i < static_cast<int>(1.5 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		for (const FRacketBall& B : S.Balls)
		{
			MinX = FMath::Min(MinX, B.Pos.X);
			MaxX = FMath::Max(MaxX, B.Pos.X);
			MinY = FMath::Min(MinY, B.Pos.Y);
		}
	}
	CHECK(MinX >= BallRadius - 1e-9);
	CHECK(MaxX <= FieldW - BallRadius + 1e-9);
	CHECK(MinY >= BallRadius - 1e-9);
}

TEST(Ball_BouncesOffAPinWithoutPenetratingAndFlashesIt)
{
	FRacketSim S;
	ClearArena(S);
	FRacketPin Pin;
	Pin.Pos = FVector2D(400.0, 300.0);
	S.Pins.Add(Pin);
	S.SpawnBall(FVector2D(400.0, 230.0), FVector2D::ZeroVector);

	const double MinDist = BallRadius + PinRadius;
	bool bFlashed = false, bBouncedUp = false;
	for (int i = 0; i < static_cast<int>(2.0 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		const double D = (S.Balls[0].Pos - Pin.Pos).Size();
		CHECK(D >= MinDist - 1e-6);
		bFlashed = bFlashed || S.Pins[0].Flash > 0.9;
		bBouncedUp = bBouncedUp || S.Balls[0].Vel.Y < -50.0;
	}
	CHECK(bFlashed);
	CHECK(bBouncedUp);
	Run(S, 3.0);
	CHECK_NEAR(S.Pins[0].Flash, 0.0, 1e-9); // flash decays away
}

TEST(Ball_ResolvesBeingExactlyOnACupWallWithoutNaN)
{
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 10));
	// Dead centre of the bowl's wall: exactly on a joint of the arc's centre line.
	S.SpawnBall(S.Cups[0].ArcPoint(7), FVector2D::ZeroVector);
	S.Step(Dt, 0.0);
	CHECK(AllFinite(S));
	// Pushed clear of the wall (one ball radius + half the wall) to one side or the other.
	const double R = (S.Balls[0].Pos - FVector2D(400.0, S.Cups[0].TopY)).Size();
	CHECK_NEAR(std::fabs(R - 45.0), BallRadius + 3.0, 1.5);
}

TEST(Ball_SafetyNetStopsTunnellingThroughTheDiaphragm)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 500.0), FVector2D::ZeroVector);
	S.Balls[0].Pos = FVector2D(400.0, MembraneY + 50.0);
	S.Balls[0].Vel = FVector2D(0.0, 500.0);
	S.Step(Dt, 0.0);
	CHECK(S.Balls[0].Pos.Y < MembraneY);
	CHECK(S.Balls[0].Vel.Y < 0.0);
}

TEST(Balls_CollideAndBounceApart)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(380.0, 300.0), FVector2D(100.0, 0.0));
	S.SpawnBall(FVector2D(410.0, 300.0), FVector2D(-100.0, 0.0));
	Run(S, 0.1);
	CHECK(S.Balls[0].Vel.X < 0.0);
	CHECK(S.Balls[1].Vel.X > 0.0);
	CHECK((S.Balls[1].Pos - S.Balls[0].Pos).Size() >= 2.0 * BallRadius - 1e-6);
}

TEST(Balls_OverlappingBallsArePushedApart)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 300.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(405.0, 300.0), FVector2D::ZeroVector);
	S.Step(Dt, 0.0);
	CHECK((S.Balls[1].Pos - S.Balls[0].Pos).Size() >= 2.0 * BallRadius - 1e-3);
}

TEST(Balls_ExactlyCoincidentBallsDoNotProduceNaN)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 300.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(400.0, 300.0), FVector2D::ZeroVector);
	Run(S, 0.2);
	CHECK(AllFinite(S));
}

// ---------------------------------------------------------------- cups and scoring

TEST(Cup_ScoresOnceThenTheBallVanishesAndANewOneDrops)
{
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 50));
	S.SpawnBall(FVector2D(400.0, 400.0), FVector2D::ZeroVector);

	// Run until it scores.
	int Guard = 0;
	while (S.Score == 0 && Guard++ < static_cast<int>(3.0 * StepRate)) { S.Step(Dt, 0.0); }
	CHECK_EQ(S.Score, 50);
	CHECK_EQ(S.Popups.Num(), 1);
	CHECK_EQ(S.Popups[0].Score, 50);
	CHECK(S.Cups[0].Flash > 0.0);
	CHECK_EQ(S.Balls.Num(), 1);
	CHECK(S.Balls[0].bScored);

	Run(S, CaughtLifetime * 0.5); // still sitting in the cup, not yet replaced
	CHECK_EQ(S.Balls.Num(), 1);
	CHECK(S.Balls[0].bScored);

	Run(S, CaughtLifetime * 0.5 + 0.1); // gone, and a fresh ball spawned at the top
	CHECK_EQ(S.Balls.Num(), 1);
	CHECK(!S.Balls[0].bScored);
	CHECK(S.Balls[0].Pos.Y < 200.0);
	CHECK_EQ(S.Score, 50); // vanishing never scores again
}

TEST(Cup_CaughtBallIgnoresTheDiaphragmAndOtherBalls)
{
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 900.0, 90.0, 50)); // bowl bottom at 945, close to the diaphragm
	S.SpawnBall(FVector2D(400.0, 930.0), FVector2D::ZeroVector);
	for (int i = 0; i < static_cast<int>(2.0 * StepRate) && !S.Balls[0].bScored; ++i) { S.Step(Dt, 0.0); }
	CHECK(S.Balls[0].bScored);

	// Blast the diaphragm at full drive and fire a free ball straight into the caught one.
	const FVector2D Before = S.Balls[0].Pos;
	S.SpawnBall(FVector2D(400.0, 800.0), FVector2D(0.0, 600.0));
	const double Rest = CaughtLifetime * 0.5;
	for (int i = 0; i < static_cast<int>(Rest * StepRate); ++i)
	{
		S.Step(Dt, 1.0);
		if (!S.Balls[0].bScored) { break; }
		CHECK(S.Balls[0].Vel.Y >= -1e-9 || S.Balls[0].Pos.Y >= Before.Y - 30.0); // never launched upward
	}
	CHECK(S.Balls[0].bScored);
	CHECK(S.Balls[0].Pos.Y > Before.Y - 30.0);
}

TEST(Cup_IsAnUpwardOpeningSemicircle)
{
	const FRacketCup C = MakeCup(400.0, 600.0, 90.0, 10);
	CHECK_NEAR(C.Depth(), 45.0, 1e-9);
	CHECK_NEAR(C.Bottom(), 645.0, 1e-9);
	CHECK_NEAR(C.ArcPoint(0).X, C.Left(), 1e-9);
	CHECK_NEAR(C.ArcPoint(0).Y, 600.0, 1e-9);
	CHECK_NEAR(C.ArcPoint(FRacketCup::ArcSegments).X, C.Right(), 1e-9);
	CHECK_NEAR(C.ArcPoint(FRacketCup::ArcSegments / 2).X, 400.0, 1e-9);
	CHECK_NEAR(C.ArcPoint(FRacketCup::ArcSegments / 2).Y, 645.0, 1e-9); // lowest point at the middle
	for (int i = 0; i <= FRacketCup::ArcSegments; ++i)
	{
		const FVector2D P = C.ArcPoint(i);
		CHECK_NEAR((P - FVector2D(400.0, 600.0)).Size(), 45.0, 1e-9); // every point on the circle
		CHECK(P.Y >= 600.0 - 1e-9);                                   // never above the rim
	}
}

TEST(Cup_BallSettlesAtTheBottomOfTheBowl)
{
	// Drop a ball well off-centre: it must roll down the curved wall toward the middle, not stick to the side.
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 126.0, 10)); // radius 63
	S.SpawnBall(FVector2D(400.0 - 35.0, 560.0), FVector2D::ZeroVector);
	for (int i = 0; i < static_cast<int>(3.0 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		if (S.Balls[0].bScored) { break; }
	}
	CHECK_EQ(S.Score, 10);
	CHECK(S.Balls[0].Pos.Y > 600.0);
	CHECK((S.Balls[0].Pos - FVector2D(400.0, 600.0)).Size() < 63.0 - 3.0); // inside the inner surface
}

TEST(Cup_BoundingBoxCornersAreOpenSpace)
{
	// The corner of the bowl's bounding box (below the rim, outside the arc) is empty: a ball passes straight by.
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 10)); // outer edge at x = 355 - 3
	S.SpawnBall(FVector2D(355.0 - 3.0 - BallRadius - 2.0, 500.0), FVector2D::ZeroVector);
	const double X0 = S.Balls[0].Pos.X;
	Run(S, 0.6);
	CHECK(S.Balls[0].Pos.Y > 640.0); // it fell past the cup's rim level and beyond
	CHECK_NEAR(S.Balls[0].Pos.X, X0, 1.0);
	CHECK_EQ(S.Score, 0);
}

TEST(Cup_BallThatBouncesOutDoesNotScoreAndStaysInPlay)
{
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 50));
	// Inside the bowl but flung straight up: it leaves long before it could settle.
	S.SpawnBall(FVector2D(400.0, 630.0), FVector2D(0.0, -900.0));
	Run(S, 0.25);
	CHECK_EQ(S.Score, 0);
	CHECK_EQ(S.Balls.Num(), 1);
	CHECK(!S.Balls[0].bScored);
	CHECK(S.Balls[0].Pos.Y < 600.0); // out of the bowl and still flying
	CHECK_EQ(S.Popups.Num(), 0);
	CHECK_NEAR(S.Balls[0].SettleTimer, 0.0, 1e-12);
}

TEST(Cup_FastBallPassingThroughTheBowlDoesNotScore)
{
	// Hammered through the bowl region at speed: never slow enough for CupSettleTime, so no score.
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 126.0, 50));
	S.SpawnBall(FVector2D(400.0, 590.0), FVector2D(0.0, -700.0)); // up and out
	Run(S, 0.3);
	CHECK_EQ(S.Score, 0);
	CHECK_EQ(S.Balls.Num(), 1);
}

TEST(Cup_ScoresOnlyAfterSettlingForTheSettleTime)
{
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 50));
	// Resting at the bottom of the bowl: still scores only once CupSettleTime has passed.
	S.SpawnBall(FVector2D(400.0, 600.0 + 45.0 - 3.0 - BallRadius), FVector2D::ZeroVector);
	Run(S, CupSettleTime * 0.5);
	CHECK_EQ(S.Score, 0);
	Run(S, CupSettleTime * 0.5 + 0.1);
	CHECK_EQ(S.Score, 50);
}

TEST(Cup_BallRollsToRestInTheBowlInsteadOfSwingingForever)
{
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 126.0, 50));
	S.SpawnBall(FVector2D(400.0 - 40.0, 625.0), FVector2D::ZeroVector); // high on the side wall
	Run(S, 4.0);
	CHECK_EQ(S.Score, 50);
}

TEST(Cup_MissedBallDoesNotScore)
{
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 50));
	S.SpawnBall(FVector2D(150.0, 400.0), FVector2D::ZeroVector);
	Run(S, 3.0);
	CHECK_EQ(S.Score, 0);
}

TEST(Ball_WedgedBesideACupIsPoppedLoose)
{
	// Cups may sit 26 units from the side wall. The 23-unit gap beside the cup is narrower than
	// the ball, so a ball can come to rest wedged on top of it: touching the wall and the cup's rim.
	FRacketSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(71.0, 700.0, 90.0, 10)); // Left() == 26
	S.SpawnBall(FVector2D(BallRadius, 687.96), FVector2D::ZeroVector);

	// It must stay put (not fall into the gap, not score)...
	Run(S, 2.0);
	CHECK(S.Balls[0].Pos.Y > 670.0 && S.Balls[0].Pos.Y < 700.0);
	CHECK(S.Balls[0].Vel.Size() < 15.0);
	CHECK_EQ(S.Score, 0);

	// ...and then be kicked upward (-250) after ~2.5 s of stillness.
	double MinVyNearRim = 0.0;
	for (int i = 0; i < static_cast<int>(2.0 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		if (S.Balls[0].Pos.Y < 720.0)
		{
			MinVyNearRim = FMath::Min(MinVyNearRim, S.Balls[0].Vel.Y);
		}
	}
	CHECK(MinVyNearRim < -200.0);
}

// ---------------------------------------------------------------- diaphragm

TEST(Membrane_EdgesStayPinnedAndFlexIsBounded)
{
	FRacketSim S;
	ClearArena(S);
	Run(S, 1.0, 1.0);
	CHECK_NEAR(S.MemY[0], 0.0, 1e-12);
	CHECK_NEAR(S.MemY[MembraneNodes - 1], 0.0, 1e-12);
	CHECK(S.MemY[MembraneNodes / 2] > 10.0);
	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		CHECK(FMath::Abs(S.MemY[i]) <= MembraneMaxDisp * 1.2 + 1e-9);
		CHECK(FMath::Abs(S.MemV[i]) <= MembraneMaxSpeed + 1e-9);
	}
}

TEST(Membrane_NegativeDriveDipsDown)
{
	FRacketSim S;
	Run(S, 1.0, -1.0);
	CHECK(S.MemY[MembraneNodes / 2] < -10.0);
}

TEST(Membrane_RipplesReachTheCentreBeforeTheEdges)
{
	FRacketSim S;
	Run(S, 10.0 * Dt, 1.0); // ten steps
	CHECK(S.MemY[MembraneNodes / 2] > 0.0);
	CHECK_NEAR(S.MemY[8], 0.0, 1e-12); // 300 units from centre: the ripple has not arrived yet
}

TEST(Membrane_ReturnsToRestWhenSilent)
{
	FRacketSim S;
	Run(S, 1.0, 1.0);
	Run(S, 1.5, 0.0);
	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		CHECK(FMath::Abs(S.MemY[i]) < 0.5);
	}
}

TEST(Membrane_LaunchesARestingBallUpward)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 900.0), FVector2D::ZeroVector);
	Run(S, 2.0); // settle on the silent diaphragm
	CHECK(S.Balls[0].bOnMembrane);

	double MinVy = 0.0;
	for (int i = 0; i < static_cast<int>(0.3 * StepRate); ++i)
	{
		S.Step(Dt, 1.0);
		MinVy = FMath::Min(MinVy, S.Balls[0].Vel.Y);
	}
	CHECK(MinVy < -300.0);
	CHECK(S.Balls[0].Pos.Y < MembraneY - 100.0);
}

TEST(Membrane_QuietDriveLaunchesLessThanLoudDrive)
{
	double Peak[2] = { 0.0, 0.0 };
	const double Drives[2] = { 0.1, 1.0 };
	for (int k = 0; k < 2; ++k)
	{
		FRacketSim S;
		ClearArena(S);
		S.SpawnBall(FVector2D(400.0, 900.0), FVector2D::ZeroVector);
		Run(S, 2.0);
		for (int i = 0; i < static_cast<int>(0.3 * StepRate); ++i)
		{
			S.Step(Dt, Drives[k]);
			Peak[k] = FMath::Max(Peak[k], -S.Balls[0].Vel.Y);
		}
	}
	CHECK(Peak[1] > Peak[0]);
}

// ---------------------------------------------------------------- whole-system soak

TEST(Soak_RandomLayoutsStayFiniteAndInBounds)
{
	for (int Seed = 1; Seed <= 12; ++Seed)
	{
		FRacketSim S;
		S.Generate(Seed);
		bool bOk = true;
		for (int i = 0; i < static_cast<int>(20.0 * StepRate); ++i)
		{
			const double T = i * Dt;
			const double Drive = std::fmod(T, 4.0) < 2.0 ? 0.0 : (0.35 + 0.65 * std::sin(2.0 * 3.14159265 * 9.0 * T));
			S.Step(Dt, Drive);
			if (i % static_cast<int>(StepRate) == 0 && S.Balls.Num() < 4)
			{
				S.SpawnBallAtTop();
			}
			if (i % 48 == 0)
			{
				bOk = bOk && AllFinite(S);
				for (const FRacketBall& B : S.Balls)
				{
					bOk = bOk && B.Pos.X >= 0.0 && B.Pos.X <= FieldW && B.Pos.Y >= 0.0 && B.Pos.Y <= MembraneY + 25.0;
				}
			}
		}
		CHECK(bOk);
		CHECK(S.Score >= 0);
	}
}

// ---------------------------------------------------------------- hostile / malformed input

TEST(Security_StepIgnoresNonFiniteDrive)
{
	const double Bad[] = { std::nan(""), HUGE_VAL, -HUGE_VAL };
	for (double D : Bad)
	{
		FRacketSim S;
		ClearArena(S);
		S.SpawnBall(FVector2D(400.0, 500.0), FVector2D::ZeroVector);
		Run(S, 1.0, D);
		CHECK(AllFinite(S));
		// Treated as silence: the diaphragm must not have moved.
		CHECK_NEAR(S.MemY[MembraneNodes / 2], 0.0, 1e-9);
	}
}

TEST(Security_SpawnBallRejectsNonFinitePosition)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(std::nan(""), 100.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(100.0, HUGE_VAL), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(-HUGE_VAL, 0.0), FVector2D::ZeroVector);
	CHECK_EQ(S.Balls.Num(), 0);
}

TEST(Security_SpawnBallSanitisesVelocity)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 100.0), FVector2D(HUGE_VAL, std::nan("")));
	S.SpawnBall(FVector2D(300.0, 100.0), FVector2D(1e300, -1e300));
	CHECK_EQ(S.Balls.Num(), 2);
	CHECK_NEAR(S.Balls[0].Vel.X, 0.0, 1e-12);
	CHECK_NEAR(S.Balls[0].Vel.Y, 0.0, 1e-12);
	CHECK(FMath::Abs(S.Balls[1].Vel.X) <= MaxBallSpeed && FMath::Abs(S.Balls[1].Vel.Y) <= MaxBallSpeed);
	Run(S, 2.0);
	CHECK(AllFinite(S));
}

TEST(Security_CorruptBallStateSelfHeals)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 500.0), FVector2D::ZeroVector);
	S.Balls[0].Pos = FVector2D(std::nan(""), std::nan(""));
	S.Balls[0].Vel = FVector2D(HUGE_VAL, -HUGE_VAL);
	S.Step(Dt, 0.0);
	CHECK(AllFinite(S));
	CHECK(S.Balls[0].Pos.Y < 100.0); // put back at the top
	Run(S, 1.0);
	CHECK(AllFinite(S));
}

// ---------------------------------------------------------------- flippers

namespace
{
	FRacketFlipper MakeFlipper(double X, double Y, double Length, double Side, double Threshold)
	{
		FRacketFlipper F;
		F.Pivot = FVector2D(X, Y);
		F.Length = Length;
		F.Side = Side;
		F.Threshold = Threshold;
		return F;
	}
}

TEST(Flippers_AreGeneratedByDefaultAndCanBeOmitted)
{
	for (int Seed = 1; Seed <= 40; ++Seed)
	{
		FRacketSim S;
		S.Generate(Seed);
		CHECK_EQ(S.Flippers.Num(), S.Settings.FlipperCount);
	}
	FRacketSettings Off;
	Off.FlippersEnabled = false;
	FRacketSim S;
	S.ApplySettings(Off);
	S.Generate(3);
	CHECK_EQ(S.Flippers.Num(), 0);

	FRacketSettings Zero;
	Zero.FlipperCount = 0;
	S.ApplySettings(Zero);
	S.Generate(3);
	CHECK_EQ(S.Flippers.Num(), 0);
}

TEST(Flippers_KeepAFullBallGapFromEverythingFixed)
{
	for (int Seed = 1; Seed <= 200; ++Seed)
	{
		FRacketSim S;
		S.Generate(Seed);
		for (int32 i = 0; i < S.Flippers.Num(); ++i)
		{
			const FRacketFlipper& F = S.Flippers[i];
			const double Sweep = F.SweepRadius();
			CHECK(F.Length >= S.Settings.FlipperMinLength - 1e-9 && F.Length <= S.Settings.FlipperMaxLength + 1e-9);
			CHECK(F.Pivot.X - Sweep >= MinGap - 1e-9);
			CHECK(FieldW - (F.Pivot.X + Sweep) >= MinGap - 1e-9);
			CHECK(F.Pivot.Y - Sweep >= 90.0 - 1e-9);
			CHECK(MembraneTopMost - (F.Pivot.Y + Sweep) >= MinGap - 1e-9);
			for (const FRacketCup& C : S.Cups)
			{
				const double H = C.Wall * 0.5;
				CHECK(RectGap(F.Pivot.X, F.Pivot.Y, F.Pivot.X, F.Pivot.Y, C.Left() - H, C.TopY - H, C.Right() + H, C.Bottom() + H) - Sweep >= MinGap - 1e-9);
			}
			for (int32 j = i + 1; j < S.Flippers.Num(); ++j)
			{
				const FRacketFlipper& O = S.Flippers[j];
				CHECK(FMath::Sqrt(FVector2D::DistSquared(F.Pivot, O.Pivot)) - Sweep - O.SweepRadius() >= MinGap - 1e-9);
			}
		}
	}
}

TEST(Flippers_RaiseOnLoudSoundAndRelaxWhenQuiet)
{
	FRacketSim S;
	ClearArena(S);
	S.Flippers.Add(MakeFlipper(400.0, 500.0, 40.0, 1.0, 0.3));
	const double Rest = S.Flippers[0].RestAngle;
	const double Up = S.Flippers[0].FlipAngle;

	Run(S, 0.5, 0.1); // below the threshold: nothing happens
	CHECK(!S.Flippers[0].bActive);
	CHECK_NEAR(S.Flippers[0].Angle, Rest, 1e-9);

	Run(S, 0.5, 0.9); // loud: swings all the way up
	CHECK(S.Flippers[0].bActive);
	CHECK_NEAR(S.Flippers[0].Angle, Up, 1e-9);
	CHECK(S.Flippers[0].Tip().Y < S.Flippers[0].Pivot.Y); // tip is above the pivot

	Run(S, 0.1, 0.2); // between 0.6*threshold and threshold: stays up (hysteresis)
	CHECK(S.Flippers[0].bActive);

	Run(S, 1.0, 0.0); // quiet: relaxes back down
	CHECK(!S.Flippers[0].bActive);
	CHECK_NEAR(S.Flippers[0].Angle, Rest, 1e-9);
	CHECK(S.Flippers[0].Tip().Y > S.Flippers[0].Pivot.Y);
}

TEST(Flippers_MirroredFlipperPointsTheOtherWay)
{
	FRacketFlipper L = MakeFlipper(400.0, 500.0, 40.0, 1.0, 0.3);
	FRacketFlipper R = MakeFlipper(400.0, 500.0, 40.0, -1.0, 0.3);
	CHECK(L.Tip().X > 400.0);
	CHECK(R.Tip().X < 400.0);
	CHECK_NEAR(L.Tip().Y, R.Tip().Y, 1e-9);
	CHECK_NEAR(L.Tip().X - 400.0, 400.0 - R.Tip().X, 1e-9);
}

TEST(Flippers_AFlipKicksABallUpward)
{
	FRacketSim S;
	ClearArena(S);
	S.Flippers.Add(MakeFlipper(400.0, 500.0, 60.0, 1.0, 0.3));
	const FRacketFlipper& F = S.Flippers[0];
	// A ball sitting on the resting flipper, 60% of the way along it.
	const FVector2D Dir(std::cos(F.RestAngle), std::sin(F.RestAngle));
	const FVector2D Up(Dir.Y, -Dir.X);
	S.SpawnBall(F.Pivot + Dir * (F.Length * 0.6) + Up * (BallRadius + F.HalfThick + 0.5), FVector2D::ZeroVector);

	double MinVy = 0.0;
	for (int i = 0; i < static_cast<int>(0.3 * StepRate); ++i)
	{
		S.Step(Dt, 1.0);
		MinVy = FMath::Min(MinVy, S.Balls[0].Vel.Y);
	}
	CHECK(MinVy < -150.0);
	CHECK(AllFinite(S));
}

TEST(Flippers_AreSolidWhileTheSoundIsQuiet)
{
	// A resting flipper deflects a falling ball sideways; the ball never passes through it.
	FRacketSim S;
	ClearArena(S);
	S.Flippers.Add(MakeFlipper(400.0, 500.0, 60.0, 1.0, 0.3));
	S.SpawnBall(FVector2D(430.0, 400.0), FVector2D::ZeroVector);
	bool bTouched = false;
	for (int i = 0; i < static_cast<int>(0.6 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		const FRacketFlipper& F = S.Flippers[0];
		const FVector2D A = F.Pivot, B = F.Tip(), P = S.Balls[0].Pos;
		const FVector2D AB = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / AB.SizeSquared(), 0.0, 1.0);
		const double D = (P - (A + AB * T)).Size();
		CHECK(D >= BallRadius + F.HalfThick - 1e-6);
		bTouched = bTouched || D < BallRadius + F.HalfThick + 1.0;
	}
	CHECK(bTouched);
}

TEST(Flippers_CaughtBallsIgnoreThem)
{
	FRacketSim S;
	ClearArena(S);
	S.Flippers.Add(MakeFlipper(400.0, 500.0, 60.0, 1.0, 0.3));
	S.SpawnBall(FVector2D(430.0, 480.0), FVector2D::ZeroVector);
	S.Balls[0].bScored = true;
	Run(S, 0.2, 1.0);
	CHECK(S.Balls[0].Vel.Y >= 0.0); // falls straight through the swinging flipper's area, untouched
}

TEST(Flippers_PerFlipperThresholdsVaryAroundTheConfiguredValue)
{
	FRacketSim S;
	S.Generate(11);
	bool bDifferent = false;
	for (const FRacketFlipper& F : S.Flippers)
	{
		CHECK(F.Threshold >= S.Settings.FlipperThreshold * 0.7 - 1e-9);
		CHECK(F.Threshold <= S.Settings.FlipperThreshold * 1.3 + 1e-9);
		bDifferent = bDifferent || F.Threshold != S.Flippers[0].Threshold;
	}
	CHECK(bDifferent);
}

// ---------------------------------------------------------------- settings reach the simulation

TEST(Settings_GravityAndBallSizeAreHonoured)
{
	FRacketSettings St;
	St.Gravity = 0.0;
	St.AirDrag = 0.0;
	St.BallRadius = 20.0;
	FRacketSim S;
	S.ApplySettings(St);
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 300.0), FVector2D::ZeroVector);
	CHECK_NEAR(S.Balls[0].Radius, 20.0, 1e-12);
	Run(S, 0.5);
	CHECK_NEAR(S.Balls[0].Pos.Y, 300.0, 1e-6); // weightless: it does not fall
}

TEST(Settings_CupScoresDefineTheCups)
{
	FRacketSettings St;
	St.CupScores = { 5, 500, 50 };
	FRacketSim S;
	S.ApplySettings(St);
	S.Generate(4);
	CHECK_EQ(S.Cups.Num(), 3);
	CHECK_EQ(S.Cups[0].Score, 500); // narrowest cup scores the most
	CHECK_EQ(S.Cups[1].Score, 50);
	CHECK_EQ(S.Cups[2].Score, 5);
	CHECK(S.Cups[0].Width < S.Cups[1].Width && S.Cups[1].Width < S.Cups[2].Width);
}

TEST(Settings_PinCountStartingBallsAndMaxBalls)
{
	FRacketSettings St;
	St.PinCount = 0;
	St.StartingBalls = 3;
	St.MaxBalls = 3;
	FRacketSim S;
	S.ApplySettings(St);
	S.Generate(9);
	CHECK_EQ(S.Pins.Num(), 0);
	CHECK_EQ(S.Balls.Num(), 3);
	S.SpawnBallAtTop();
	CHECK_EQ(S.Balls.Num(), 3); // capped
	St.PinCount = 20;
	S.ApplySettings(St);
	S.Generate(9);
	CHECK(S.Pins.Num() <= 20 && S.Pins.Num() > 5);
}

TEST(Settings_CaughtSecondsAndSettleTimeAreHonoured)
{
	FRacketSettings St;
	St.CaughtSeconds = 0.2;
	St.SettleSeconds = 0.1;
	FRacketSim S;
	S.ApplySettings(St);
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 50));
	S.SpawnBall(FVector2D(400.0, 600.0 + 45.0 - 3.0 - BallRadius), FVector2D::ZeroVector);
	Run(S, 0.25);
	CHECK_EQ(S.Score, 50);
	Run(S, 0.3);
	CHECK(!S.Balls[0].bScored); // already vanished and replaced
}

TEST(Settings_StrongerDiaphragmLaunchesHarder)
{
	double Peak[2] = { 0.0, 0.0 };
	for (int k = 0; k < 2; ++k)
	{
		FRacketSettings St;
		St.DiaphragmMaxSpeed = k == 0 ? 200.0 : 1200.0;
		FRacketSim S;
		S.ApplySettings(St);
		ClearArena(S);
		S.SpawnBall(FVector2D(400.0, MembraneY - 40.0), FVector2D::ZeroVector);
		for (int i = 0; i < static_cast<int>(0.4 * StepRate); ++i)
		{
			S.Step(Dt, 1.0);
			Peak[k] = FMath::Max(Peak[k], -S.Balls[0].Vel.Y);
		}
	}
	CHECK(Peak[1] > Peak[0]);
}

// ---------------------------------------------------------------- ball count limits

TEST(Balls_DefaultLimitsAreOneAndOneHundred)
{
	FRacketSettings D;
	CHECK_EQ(D.MinBalls, 1);
	CHECK_EQ(D.MaxBalls, 100);
	CHECK_EQ(D.StartingBalls, 8);
	CHECK_EQ(MaxBalls, 100);
}

TEST(Balls_RemoveBallStopsAtTheMinimum)
{
	FRacketSim S;
	S.Generate(2);
	CHECK_EQ(S.Balls.Num(), 8);
	for (int i = 0; i < 7; ++i) { CHECK(S.RemoveBall()); }
	CHECK_EQ(S.Balls.Num(), 1);
	CHECK(!S.RemoveBall());
	CHECK_EQ(S.Balls.Num(), 1);

	S.Settings.MinBalls = 3;
	for (int i = 0; i < 5; ++i) { S.SpawnBallAtTop(); }
	while (S.RemoveBall()) {}
	CHECK_EQ(S.Balls.Num(), 3);
}

TEST(Balls_RemoveBallTakesTheNewestFreeBallAndKeepsCaughtOnesLast)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(100.0, 100.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(200.0, 100.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(300.0, 100.0), FVector2D::ZeroVector);
	S.Balls[2].bScored = true;
	CHECK(S.RemoveBall());
	CHECK_EQ(S.Balls.Num(), 2);
	CHECK_NEAR(S.Balls[0].Pos.X, 100.0, 1e-9);
	CHECK_NEAR(S.Balls[1].Pos.X, 300.0, 1e-9);
	CHECK(S.Balls[1].bScored); // the newest FREE ball went; the caught one stayed
}

TEST(Balls_HundredBallsStayStableAndInBounds)
{
	FRacketSettings St;
	St.StartingBalls = 100;
	FRacketSim S;
	S.ApplySettings(St);
	S.Generate(5);
	CHECK_EQ(S.Balls.Num(), 100);
	Run(S, 3.0, 0.5);
	CHECK(AllFinite(S));
	CHECK_EQ(S.Balls.Num(), 100);
}

// ---------------------------------------------------------------- auto-bump

TEST(AutoBump_DoesNothingWhenDisabled)
{
	FRacketSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, MembraneY - 30.0), FVector2D::ZeroVector);
	Run(S, 1.0); // let it land and settle
	double MinVy = 0.0;
	for (int i = 0; i < static_cast<int>(5.0 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		MinVy = FMath::Min(MinVy, S.Balls[0].Vel.Y);
	}
	CHECK(MinVy > -50.0); // rests on the silent diaphragm forever
}

TEST(AutoBump_PushesABallRestingOnASilentDiaphragm)
{
	FRacketSettings St;
	St.AutoBump = true;
	St.AutoBumpSeconds = 2.0;
	FRacketSim S;
	S.ApplySettings(St);
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, MembraneY - 30.0), FVector2D::ZeroVector);

	Run(S, 0.8); // lands and comes to rest
	double MinVyEarly = 0.0;
	for (int i = 0; i < static_cast<int>(1.0 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		MinVyEarly = FMath::Min(MinVyEarly, S.Balls[0].Vel.Y);
	}
	CHECK(MinVyEarly > -50.0); // not yet: it has not rested long enough

	double MinVy = 0.0;
	for (int i = 0; i < static_cast<int>(2.5 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		MinVy = FMath::Min(MinVy, S.Balls[0].Vel.Y);
	}
	CHECK(MinVy < -150.0); // bumped upward
	CHECK(AllFinite(S));
}

TEST(AutoBump_IgnoresBallsNotRestingOnTheDiaphragm)
{
	FRacketSettings St;
	St.AutoBump = true;
	St.AutoBumpSeconds = 0.5;
	FRacketSim S;
	S.ApplySettings(St);
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 50));
	S.SpawnBall(FVector2D(400.0, 600.0 + 45.0 - 3.0 - BallRadius), FVector2D::ZeroVector); // sitting in a cup
	Run(S, 0.45); // settles and scores, then is caught
	CHECK_EQ(S.Score, 50);
	CHECK(S.BumpTimer <= 0.0);
}
