// Tests for the 2D physics / layout / scoring core (PachinkoSim).
#include "TestFramework.h"
#include "PachinkoSim.h"

using namespace PachinkoConfig;

namespace
{
	constexpr double Dt = 1.0 / StepRate;

	void Run(FPachinkoSim& S, double Seconds, double Drive = 0.0)
	{
		const int N = static_cast<int>(Seconds * StepRate);
		for (int i = 0; i < N; ++i)
		{
			S.Step(Dt, Drive);
		}
	}

	// An empty arena: only walls, ceiling and the diaphragm. Tests add what they need.
	void ClearArena(FPachinkoSim& S)
	{
		S.Balls.Reset();
		S.Pins.Reset();
		S.Cups.Reset();
		S.Popups.Reset();
	}

	bool AllFinite(const FPachinkoSim& S)
	{
		for (const FPachinkoBall& B : S.Balls)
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

	FPachinkoCup MakeCup(double CenterX, double TopY, double Width, double Height, int32 Score)
	{
		FPachinkoCup C;
		C.CenterX = CenterX;
		C.TopY = TopY;
		C.Width = Width;
		C.Height = Height;
		C.Score = Score;
		return C;
	}
}

// ---------------------------------------------------------------- layout generation

TEST(Generate_BuildsSixCupsManyPinsAndOneBall)
{
	for (int Seed = 1; Seed <= 40; ++Seed)
	{
		FPachinkoSim S;
		S.Generate(Seed);
		CHECK_EQ(S.Cups.Num(), 6);
		CHECK(S.Pins.Num() > 40);
		CHECK_EQ(S.Balls.Num(), 1);
		CHECK_EQ(S.Score, 0);
	}
}

TEST(Generate_NarrowerCupsScoreMore)
{
	FPachinkoSim S;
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

TEST(Generate_CupsStayInsideFieldAboveDiaphragmAndDontOverlap)
{
	for (int Seed = 1; Seed <= 40; ++Seed)
	{
		FPachinkoSim S;
		S.Generate(Seed);
		for (int32 i = 0; i < S.Cups.Num(); ++i)
		{
			const FPachinkoCup& C = S.Cups[i];
			CHECK(C.Left() >= 26.0 - 1e-9);
			CHECK(C.Right() <= FieldW - 26.0 + 1e-9);
			CHECK(C.TopY >= 640.0 - 1e-9);
			CHECK(C.Bottom() < MembraneY - 50.0);
			for (int32 j = i + 1; j < S.Cups.Num(); ++j)
			{
				const FPachinkoCup& O = S.Cups[j];
				const bool bOverlap =
					FMath::Abs(C.CenterX - O.CenterX) < (C.Width + O.Width) * 0.5 + 34.0 &&
					FMath::Abs((C.TopY + C.Height * 0.5) - (O.TopY + O.Height * 0.5)) < (C.Height + O.Height) * 0.5 + 50.0;
				CHECK(!bOverlap);
			}
		}
	}
}

TEST(Generate_PinsAreInBoundsSpacedApartAndClearOfCups)
{
	for (int Seed = 1; Seed <= 20; ++Seed)
	{
		FPachinkoSim S;
		S.Generate(Seed);
		for (int32 i = 0; i < S.Pins.Num(); ++i)
		{
			const FVector2D P = S.Pins[i].Pos;
			CHECK(P.X >= 24.0 && P.X <= FieldW - 24.0);
			CHECK(P.Y >= 130.0 && P.Y <= 960.0);
			for (const FPachinkoCup& C : S.Cups)
			{
				const bool bInKeepOut = P.X > C.Left() - 40.0 && P.X < C.Right() + 40.0 &&
					P.Y > C.TopY - 40.0 && P.Y < C.Bottom() + 30.0;
				CHECK(!bInKeepOut);
			}
			for (int32 j = i + 1; j < S.Pins.Num(); ++j)
			{
				CHECK(FVector2D::DistSquared(P, S.Pins[j].Pos) >= 54.0 * 54.0 - 1e-6);
			}
		}
	}
}

TEST(Generate_SameSeedGivesSameLayoutDifferentSeedDiffers)
{
	FPachinkoSim A, B, C;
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
	FPachinkoSim S;
	S.Generate(5);
	S.Score = 999;
	S.Popups.Add(FScorePopup());
	S.MemY[10] = 5.0;
	S.MemV[10] = 50.0;
	S.SpawnBallAtTop();
	S.Generate(6);
	CHECK_EQ(S.Score, 0);
	CHECK_EQ(S.Popups.Num(), 0);
	CHECK_EQ(S.Balls.Num(), 1);
	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		CHECK_NEAR(S.MemY[i], 0.0, 1e-12);
		CHECK_NEAR(S.MemV[i], 0.0, 1e-12);
	}
}

// ---------------------------------------------------------------- spawning

TEST(SpawnBallAtTop_StartsNearTopWithinTheField)
{
	FPachinkoSim S;
	S.Generate(1);
	for (int i = 0; i < 5; ++i)
	{
		S.SpawnBallAtTop();
	}
	for (const FPachinkoBall& B : S.Balls)
	{
		CHECK_NEAR(B.Pos.Y, 26.0, 1e-9);
		CHECK(B.Pos.X >= 70.0 && B.Pos.X <= FieldW - 70.0);
	}
}

TEST(SpawnBall_ClampsPositionInsideTheField)
{
	FPachinkoSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(-50.0, -50.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(9999.0, 5.0), FVector2D::ZeroVector);
	CHECK_NEAR(S.Balls[0].Pos.X, BallRadius, 1e-9);
	CHECK_NEAR(S.Balls[0].Pos.Y, BallRadius, 1e-9);
	CHECK_NEAR(S.Balls[1].Pos.X, FieldW - BallRadius, 1e-9);
}

TEST(SpawnBall_CapsAtMaxBallsDroppingTheOldest)
{
	FPachinkoSim S;
	ClearArena(S);
	for (int i = 0; i < 15; ++i)
	{
		S.SpawnBall(FVector2D(20.0 + i * 50.0, 100.0), FVector2D::ZeroVector);
	}
	CHECK_EQ(S.Balls.Num(), MaxBalls);
	CHECK_NEAR(S.Balls[0].Pos.X, 20.0 + 5 * 50.0, 1e-9); // balls 0..4 were dropped
}

// ---------------------------------------------------------------- ball physics

TEST(Ball_FallsUnderGravity)
{
	FPachinkoSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 100.0), FVector2D::ZeroVector);
	Run(S, 0.3);
	const FPachinkoBall& B = S.Balls[0];
	CHECK(B.Pos.Y > 135.0 && B.Pos.Y < 145.0); // 100 + 0.5*g*t^2 = 140.5
	CHECK(B.Vel.Y > 240.0 && B.Vel.Y < 275.0); // g*t = 270, minus a little air drag
	CHECK_NEAR(B.Pos.X, 400.0, 1e-9);
	CHECK_NEAR(S.Time, 0.3, 0.01);
}

TEST(Ball_RestsOnASilentDiaphragm)
{
	FPachinkoSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 500.0), FVector2D::ZeroVector);
	Run(S, 6.0);
	const FPachinkoBall& B = S.Balls[0];
	CHECK(B.bOnMembrane);
	CHECK_NEAR(B.Pos.Y, MembraneY - BallRadius - 3.0, 3.0);
	CHECK(B.Vel.Size() < 10.0);
}

TEST(Ball_StaysInsideSideWallsAndCeiling)
{
	FPachinkoSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(100.0, 100.0), FVector2D(-1500.0, 0.0));
	S.SpawnBall(FVector2D(700.0, 100.0), FVector2D(1500.0, 0.0));
	S.SpawnBall(FVector2D(400.0, 40.0), FVector2D(0.0, -1400.0));
	double MinX = 1e9, MaxX = -1e9, MinY = 1e9;
	for (int i = 0; i < static_cast<int>(1.5 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		for (const FPachinkoBall& B : S.Balls)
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
	FPachinkoSim S;
	ClearArena(S);
	FPachinkoPin Pin;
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
	FPachinkoSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 60.0, 10));
	S.SpawnBall(FVector2D(S.Cups[0].Left(), 630.0), FVector2D::ZeroVector); // dead centre of the wall
	S.Step(Dt, 0.0);
	CHECK(AllFinite(S));
	CHECK_NEAR(S.Balls[0].Pos.X, S.Cups[0].Left() - (BallRadius + 3.0), 0.5);
}

TEST(Ball_SafetyNetStopsTunnellingThroughTheDiaphragm)
{
	FPachinkoSim S;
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
	FPachinkoSim S;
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
	FPachinkoSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 300.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(405.0, 300.0), FVector2D::ZeroVector);
	S.Step(Dt, 0.0);
	CHECK((S.Balls[1].Pos - S.Balls[0].Pos).Size() >= 2.0 * BallRadius - 1e-3);
}

TEST(Balls_ExactlyCoincidentBallsDoNotProduceNaN)
{
	FPachinkoSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(400.0, 300.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(400.0, 300.0), FVector2D::ZeroVector);
	Run(S, 0.2);
	CHECK(AllFinite(S));
}

// ---------------------------------------------------------------- cups and scoring

TEST(Cup_ScoresOnceWhenABallDropsIn)
{
	FPachinkoSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 60.0, 50));
	S.SpawnBall(FVector2D(400.0, 400.0), FVector2D::ZeroVector);

	Run(S, 1.0);
	CHECK_EQ(S.Score, 50);
	CHECK_EQ(S.Popups.Num(), 1);
	CHECK_EQ(S.Popups[0].Score, 50);
	CHECK(S.Cups[0].Flash > 0.0);

	Run(S, 2.0); // still resting in the cup: must not score again
	CHECK_EQ(S.Score, 50);
	CHECK_EQ(S.Popups.Num(), 0); // popup has expired
	CHECK(S.Balls[0].Pos.X > S.Cups[0].Left() && S.Balls[0].Pos.X < S.Cups[0].Right());
}

TEST(Cup_SpitsAStuckBallBackOut)
{
	FPachinkoSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 60.0, 50));
	S.SpawnBall(FVector2D(400.0, 400.0), FVector2D::ZeroVector);
	double MinVy = 0.0;
	for (int i = 0; i < static_cast<int>(8.0 * StepRate); ++i)
	{
		S.Step(Dt, 0.0);
		MinVy = FMath::Min(MinVy, S.Balls[0].Vel.Y);
	}
	CHECK(MinVy < -500.0); // the -650 ejection pop
}

TEST(Cup_MissedBallDoesNotScore)
{
	FPachinkoSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(400.0, 600.0, 90.0, 60.0, 50));
	S.SpawnBall(FVector2D(150.0, 400.0), FVector2D::ZeroVector);
	Run(S, 3.0);
	CHECK_EQ(S.Score, 0);
}

TEST(Ball_WedgedBesideACupIsPoppedLoose)
{
	// Cups may sit 26 units from the side wall. The 23-unit gap beside the cup is narrower than
	// the ball, so a ball can come to rest wedged on top of it: touching the wall and the cup's rim.
	FPachinkoSim S;
	ClearArena(S);
	S.Cups.Add(MakeCup(71.0, 700.0, 90.0, 60.0, 10)); // Left() == 26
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
	FPachinkoSim S;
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
	FPachinkoSim S;
	Run(S, 1.0, -1.0);
	CHECK(S.MemY[MembraneNodes / 2] < -10.0);
}

TEST(Membrane_RipplesReachTheCentreBeforeTheEdges)
{
	FPachinkoSim S;
	Run(S, 10.0 * Dt, 1.0); // ten steps
	CHECK(S.MemY[MembraneNodes / 2] > 0.0);
	CHECK_NEAR(S.MemY[8], 0.0, 1e-12); // 300 units from centre: the ripple has not arrived yet
}

TEST(Membrane_ReturnsToRestWhenSilent)
{
	FPachinkoSim S;
	Run(S, 1.0, 1.0);
	Run(S, 1.5, 0.0);
	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		CHECK(FMath::Abs(S.MemY[i]) < 0.5);
	}
}

TEST(Membrane_LaunchesARestingBallUpward)
{
	FPachinkoSim S;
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
		FPachinkoSim S;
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
		FPachinkoSim S;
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
				for (const FPachinkoBall& B : S.Balls)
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
		FPachinkoSim S;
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
	FPachinkoSim S;
	ClearArena(S);
	S.SpawnBall(FVector2D(std::nan(""), 100.0), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(100.0, HUGE_VAL), FVector2D::ZeroVector);
	S.SpawnBall(FVector2D(-HUGE_VAL, 0.0), FVector2D::ZeroVector);
	CHECK_EQ(S.Balls.Num(), 0);
}

TEST(Security_SpawnBallSanitisesVelocity)
{
	FPachinkoSim S;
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
	FPachinkoSim S;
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
