#include "RacketSim.h"
#include <cmath>

using namespace RacketConfig;

// Circle (ball) vs. thick, optionally moving line segment. Returns true on contact.
static bool CollideSegment(FRacketBall& B, const FVector2D& A, const FVector2D& C,
	double HalfThick, double Restitution, const FVector2D& VA, const FVector2D& VC)
{
	const FVector2D AC = C - A;
	const double Len2 = AC.SizeSquared();
	const double T = Len2 > 1e-9
		? FMath::Clamp(FVector2D::DotProduct(B.Pos - A, AC) / Len2, 0.0, 1.0)
		: 0.0;
	const FVector2D Closest = A + AC * T;
	const FVector2D D = B.Pos - Closest;
	const double Dist2 = D.SizeSquared();
	const double R = B.Radius + HalfThick;
	if (Dist2 >= R * R)
	{
		return false;
	}

	const double Dist = FMath::Sqrt(Dist2);
	FVector2D N;
	if (Dist > 1e-6)
	{
		N = D / Dist;
	}
	else
	{
		N = FVector2D(-AC.Y, AC.X).GetSafeNormal();
		if (N.IsZero())
		{
			N = FVector2D(0.0, -1.0);
		}
	}

	B.Pos = Closest + N * R;

	// Reflect in the frame of the (possibly moving) surface, so a rising diaphragm
	// transfers its velocity to the ball.
	const FVector2D Vs = VA + (VC - VA) * T;
	FVector2D Rel = B.Vel - Vs;
	const double Vn = FVector2D::DotProduct(Rel, N);
	if (Vn < 0.0)
	{
		Rel -= N * ((1.0 + Restitution) * Vn);
		B.Vel = Rel + Vs;
	}
	return true;
}

// Distance between two axis-aligned rectangles (0 if they touch or overlap).
static double RectGap(double AX0, double AY0, double AX1, double AY1, double BX0, double BY0, double BX1, double BY1)
{
	const double Dx = FMath::Max(0.0, FMath::Max(AX0 - BX1, BX0 - AX1));
	const double Dy = FMath::Max(0.0, FMath::Max(AY0 - BY1, BY0 - AY1));
	return FMath::Sqrt(Dx * Dx + Dy * Dy);
}

// The cup's outer footprint (walls included) as a rectangle.
static void CupRect(const FRacketCup& C, double& X0, double& Y0, double& X1, double& Y1)
{
	X0 = C.Left() - C.Wall * 0.5;
	X1 = C.Right() + C.Wall * 0.5;
	Y0 = C.TopY - C.Wall * 0.5;
	Y1 = C.Bottom() + C.Wall * 0.5;
}

FRacketSim::FRacketSim()
{
	MemY.Init(0.0, MembraneNodes);
	MemV.Init(0.0, MembraneNodes);
	DriveHist.Init(0.0, HistLen);
	DelaySteps.Init(0, MembraneNodes);
	Shape.Init(0.0, MembraneNodes);

	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		const double U = static_cast<double>(i) / (MembraneNodes - 1);
		Shape[i] = FMath::Pow(FMath::Sin(3.14159265358979 * U), 0.6);
	}
	RecomputeMembrane();
	Rng.Initialize(1);
}

void FRacketSim::ApplySettings(const FRacketSettings& InSettings)
{
	Settings = InSettings;
	RecomputeMembrane();
}

// Ripples travel outward from the centre at WaveSpeed: nodes further out see the drive later.
void FRacketSim::RecomputeMembrane()
{
	const double Dx = FieldW / (MembraneNodes - 1);
	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		const double DistFromCentre = FMath::Abs(i * Dx - FieldW * 0.5);
		DelaySteps[i] = FMath::Clamp(static_cast<int32>(DistFromCentre / Settings.DiaphragmWaveSpeed * StepRate), 0, HistLen - 1);
	}
}

void FRacketSim::Generate(int32 Seed)
{
	RecomputeMembrane();
	Rng.Initialize(Seed);
	Balls.Reset();
	Pins.Reset();
	Cups.Reset();
	Flippers.Reset();
	Popups.Reset();
	Score = 0;

	const double Gap = Settings.MinGap();

	// --- Cups: one per configured score; narrower = harder = more points ---
	TArray<int32> Scores;
	for (int Sc : Settings.CupScores) { Scores.Add(static_cast<int32>(Sc)); }
	if (Scores.Num() == 0) { Scores.Add(10); }
	Scores.Sort([](int32 A, int32 B) { return A > B; });
	const int32 NumCups = FMath::Min(Scores.Num(), 8);
	for (int32 k = 0; k < NumCups; ++k)
	{
		FRacketCup C;
		C.Width = NumCups == 1 ? 90.0 : FMath::Lerp(52.0, 126.0, static_cast<double>(k) / (NumCups - 1));
		C.Score = Scores[k];
		C.Wall = 6.0;

		// Lowest allowed cup bottom: clear of the diaphragm even at its highest flex (incl. overshoot).
		const double MaxBottom = MembraneY - Settings.DiaphragmMaxFlex * 1.2 - 3.0 - Gap - C.Wall * 0.5;
		const double SideMargin = Gap + C.Wall * 0.5;

		for (int32 Attempt = 0; Attempt < 2000; ++Attempt)
		{
			C.CenterX = Rand(SideMargin + C.Width * 0.5, FieldW - SideMargin - C.Width * 0.5);
			C.TopY = Rand(640.0, MaxBottom - C.Depth());

			double AX0, AY0, AX1, AY1;
			CupRect(C, AX0, AY0, AX1, AY1);
			bool bOk = true;
			for (const FRacketCup& O : Cups)
			{
				double BX0, BY0, BX1, BY1;
				CupRect(O, BX0, BY0, BX1, BY1);
				if (RectGap(AX0, AY0, AX1, AY1, BX0, BY0, BX1, BY1) < Gap)
				{
					bOk = false;
					break;
				}
			}
			if (bOk)
			{
				Cups.Add(C);
				break;
			}
		}
	}

	// Pins and flippers live only ABOVE the cups: the lowest pin centre is a full gap above the highest rim.
	const double PinTop = 130.0;
	double PinBottom = MembraneY - Settings.DiaphragmMaxFlex * 1.2 - 3.0 - Gap - Settings.PinRadius; // clear of the diaphragm
	for (const FRacketCup& C : Cups)
	{
		PinBottom = FMath::Min(PinBottom, C.TopY - C.Wall * 0.5 - Gap - Settings.PinRadius);
	}
	PinBottom = FMath::Max(PinBottom, PinTop + 50.0);

	// --- Flippers (optional): random small flippers. Each one reserves its whole swept disc, kept a full gap
	// away from walls, cups, the diaphragm and other flippers, so a ball can never wedge against one. ---
	if (Settings.FlippersEnabled)
	{
		const double MembraneTopMost = MembraneY - Settings.DiaphragmMaxFlex * 1.2 - 3.0;
		for (int32 k = 0; k < Settings.FlipperCount; ++k)
		{
			FRacketFlipper F;
			F.Length = Rand(Settings.FlipperMinLength, Settings.FlipperMaxLength);
			F.Side = Rng.FRand() < 0.5 ? 1.0 : -1.0;
			F.RestAngle = Settings.FlipperRestAngle * 3.14159265358979 / 180.0;
			F.FlipAngle = -Settings.FlipperFlipAngle * 3.14159265358979 / 180.0;
			F.Angle = F.RestAngle;
			F.Threshold = FMath::Min(0.95, Settings.FlipperThreshold * Rand(0.7, 1.3));
			const double Sweep = F.SweepRadius();

			for (int32 Attempt = 0; Attempt < 600; ++Attempt)
			{
				F.Pivot = FVector2D(Rand(Gap + Sweep, FieldW - Gap - Sweep), Rand(90.0 + Sweep, MembraneTopMost - Gap - Sweep));
				bool bOk = true;
				for (const FRacketCup& C : Cups)
				{
					double X0, Y0, X1, Y1;
					CupRect(C, X0, Y0, X1, Y1);
					if (RectGap(F.Pivot.X, F.Pivot.Y, F.Pivot.X, F.Pivot.Y, X0, Y0, X1, Y1) - Sweep < Gap)
					{
						bOk = false;
						break;
					}
				}
				for (const FRacketFlipper& O : Flippers)
				{
					if (!bOk) { break; }
					bOk = FVector2D::DistSquared(F.Pivot, O.Pivot) >= FMath::Square(Sweep + O.SweepRadius() + Gap);
				}
				if (bOk)
				{
					Flippers.Add(F);
					break;
				}
			}
		}
	}

	// --- Pins: dart-throwing, denser near the top, sparser near the cups ---
	// Every pin keeps at least a full gap (surface to surface) from the walls, cups, flippers and other pins.
	const double PinSide = Gap + Settings.PinRadius;
	for (int32 Attempt = 0; Attempt < 8000 && Pins.Num() < Settings.PinCount; ++Attempt)
	{
		const FVector2D P(Rand(PinSide, FieldW - PinSide), Rand(PinTop, PinBottom));
		const double T = (P.Y - PinTop) / (PinBottom - PinTop);
		const double Spacing = FMath::Max(FMath::Lerp(54.0, 100.0, T), 2.0 * Settings.PinRadius + Gap);

		bool bOk = true;
		for (const FRacketCup& C : Cups)
		{
			double X0, Y0, X1, Y1;
			CupRect(C, X0, Y0, X1, Y1);
			if (RectGap(P.X, P.Y, P.X, P.Y, X0, Y0, X1, Y1) < Settings.PinRadius + Gap)
			{
				bOk = false;
				break;
			}
		}
		for (const FRacketFlipper& F : Flippers)
		{
			if (!bOk) { break; }
			bOk = FVector2D::DistSquared(P, F.Pivot) >= FMath::Square(F.SweepRadius() + Settings.PinRadius + Gap);
		}
		if (bOk)
		{
			for (const FRacketPin& O : Pins)
			{
				if (FVector2D::DistSquared(P, O.Pos) < Spacing * Spacing)
				{
					bOk = false;
					break;
				}
			}
		}
		if (bOk)
		{
			FRacketPin Pin;
			Pin.Pos = P;
			Pin.Radius = Settings.PinRadius;
			Pins.Add(Pin);
		}
	}

	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		MemY[i] = 0.0;
		MemV[i] = 0.0;
	}
	for (double& H : DriveHist) { H = 0.0; }

	// Starting balls: scattered along the top, not overlapping where there is room for that.
	BumpTimer = 0.0;
	const int32 Start = FMath::Clamp(Settings.StartingBalls, FMath::Max(1, Settings.MinBalls), Settings.MaxBalls);
	for (int32 i = 0; i < Start; ++i)
	{
		FVector2D P(Rand(70.0, FieldW - 70.0), Rand(22.0, 90.0));
		for (int32 Attempt = 0; Attempt < 40; ++Attempt)
		{
			bool bClear = true;
			for (const FRacketBall& O : Balls)
			{
				if (FVector2D::DistSquared(P, O.Pos) < FMath::Square(2.0 * Settings.BallRadius + 2.0)) { bClear = false; break; }
			}
			if (bClear) { break; }
			P = FVector2D(Rand(70.0, FieldW - 70.0), Rand(22.0, 90.0));
		}
		SpawnBall(P, FVector2D(Rand(-60.0, 60.0), 0.0));
	}
}

void FRacketSim::SpawnBallAtTop()
{
	SpawnBall(FVector2D(Rand(70.0, FieldW - 70.0), 26.0), FVector2D(Rand(-60.0, 60.0), 0.0));
}

void FRacketSim::SpawnBall(const FVector2D& Pos, const FVector2D& Vel)
{
	// Reject garbage rather than letting NaN/Inf into the simulation.
	if (!std::isfinite(Pos.X) || !std::isfinite(Pos.Y))
	{
		return;
	}
	const FVector2D SafeVel(
		std::isfinite(Vel.X) ? FMath::Clamp(Vel.X, -Settings.MaxBallSpeed, Settings.MaxBallSpeed) : 0.0,
		std::isfinite(Vel.Y) ? FMath::Clamp(Vel.Y, -Settings.MaxBallSpeed, Settings.MaxBallSpeed) : 0.0);

	if (Balls.Num() >= Settings.MaxBalls)
	{
		Balls.RemoveAt(0);
	}
	FRacketBall B;
	B.Radius = Settings.BallRadius;
	B.Pos = FVector2D(FMath::Clamp(Pos.X, Settings.BallRadius, FieldW - Settings.BallRadius), FMath::Max(Pos.Y, Settings.BallRadius));
	B.Vel = SafeVel;
	Balls.Add(B);
}

bool FRacketSim::RemoveBall()
{
	if (Balls.Num() <= FMath::Max(1, Settings.MinBalls))
	{
		return false;
	}
	for (int32 i = Balls.Num() - 1; i >= 0; --i)
	{
		if (!Balls[i].bScored)
		{
			Balls.RemoveAt(i);
			return true;
		}
	}
	Balls.RemoveAt(Balls.Num() - 1);
	return true;
}

void FRacketSim::Step(double Dt, double Drive)
{
	Time += Dt;
	double SafeDrive = std::isfinite(Drive) ? Drive : 0.0;

	// Auto-bump (optional): a ball sitting still on a silent diaphragm gets a short automatic push, as if
	// there had been a sound, so the game never stalls waiting for noise.
	if (Settings.AutoBump)
	{
		if (BumpTimer > 0.0)
		{
			BumpTimer -= Dt;
			SafeDrive = FMath::Max(SafeDrive, BumpStrength);
		}
		else
		{
			bool bStuck = false;
			for (FRacketBall& B : Balls)
			{
				if (B.bOnMembrane && !B.bScored && B.Vel.SizeSquared() < 30.0 * 30.0) { B.MembraneRestTime += Dt; }
				else { B.MembraneRestTime = 0.0; }
				bStuck = bStuck || B.MembraneRestTime >= Settings.AutoBumpSeconds;
			}
			if (bStuck)
			{
				BumpTimer = 0.25;
				BumpStrength = Rand(0.55, 0.95);
				for (FRacketBall& B : Balls) { B.MembraneRestTime = 0.0; }
			}
		}
	}
	StepMembrane(Dt, SafeDrive);
	StepFlippers(Dt, SafeDrive);
	for (FRacketBall& B : Balls)
	{
		StepBall(B, Dt);
	}
	CollideBalls();

	// Caught balls vanish after CaughtLifetime; each one is immediately replaced by a new ball at the top.
	int32 Replacements = 0;
	for (int32 i = Balls.Num() - 1; i >= 0; --i)
	{
		if (Balls[i].bScored)
		{
			Balls[i].ScoredAge += Dt;
			if (Balls[i].ScoredAge >= Settings.CaughtSeconds)
			{
				Balls.RemoveAt(i);
				++Replacements;
			}
		}
	}
	for (int32 i = 0; i < Replacements; ++i)
	{
		SpawnBallAtTop();
	}

	for (FRacketPin& P : Pins) { P.Flash = FMath::Max(0.0, P.Flash - Dt * 3.0); }
	for (FRacketCup& C : Cups) { C.Flash = FMath::Max(0.0, C.Flash - Dt * 1.5); }
	for (int32 i = Popups.Num() - 1; i >= 0; --i)
	{
		Popups[i].Age += Dt;
		if (Popups[i].Age > 1.4)
		{
			Popups.RemoveAtSwap(i);
		}
	}
}

// Each flipper swings up while the drive is above its own threshold (with hysteresis so it doesn't chatter),
// and relaxes back down more slowly. Its tip velocity is handed to the ball on contact.
void FRacketSim::StepFlippers(double Dt, double Drive)
{
	for (FRacketFlipper& F : Flippers)
	{
		if (!F.bActive && Drive > F.Threshold)
		{
			F.bActive = true;
		}
		else if (F.bActive && Drive < F.Threshold * 0.6)
		{
			F.bActive = false;
		}
		const double Target = F.bActive ? F.FlipAngle : F.RestAngle;
		const double MaxMove = (F.bActive ? Settings.FlipperSpeed : Settings.FlipperReturnSpeed) * Dt;
		const double Move = FMath::Clamp(Target - F.Angle, -MaxMove, MaxMove);
		F.Angle += Move;
		F.AngVel = Move / Dt;
	}
}

void FRacketSim::StepMembrane(double Dt, double Drive)
{
	DriveHist[HistHead] = FMath::Clamp(Drive, -1.0, 1.0);
	HistHead = (HistHead + 1) % HistLen;

	const double W2 = Settings.DiaphragmOmega() * Settings.DiaphragmOmega();
	const double Damp = 2.0 * Settings.DiaphragmDamping * Settings.DiaphragmOmega();

	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		if (i == 0 || i == MembraneNodes - 1) // clamped at the frame
		{
			MemY[i] = 0.0;
			MemV[i] = 0.0;
			continue;
		}
		const int32 Idx = ((HistHead - 1 - DelaySteps[i]) % HistLen + HistLen) % HistLen;
		const double Target = Shape[i] * DriveHist[Idx] * Settings.DiaphragmMaxFlex;
		const double Acc = W2 * (Target - MemY[i]) - Damp * MemV[i];
		MemV[i] = FMath::Clamp(MemV[i] + Acc * Dt, -Settings.DiaphragmMaxSpeed, Settings.DiaphragmMaxSpeed);
		MemY[i] = FMath::Clamp(MemY[i] + MemV[i] * Dt, -Settings.DiaphragmMaxFlex * 1.2, Settings.DiaphragmMaxFlex * 1.2);
	}
}

void FRacketSim::StepBall(FRacketBall& B, double Dt)
{
	// Safety net: a non-finite state would later be cast to an array index (undefined behaviour).
	// Inputs are sanitised, so this should be unreachable; if it ever isn't, put the ball back at the top.
	if (!std::isfinite(B.Pos.X) || !std::isfinite(B.Pos.Y) || !std::isfinite(B.Vel.X) || !std::isfinite(B.Vel.Y))
	{
		B.Pos = FVector2D(FieldW * 0.5, 26.0);
		B.Vel = FVector2D::ZeroVector;
		B.StillTime = 0.0;
	}
	B.bOnMembrane = false;

	B.Vel.Y += Settings.Gravity * Dt;
	B.Vel *= (1.0 - Settings.AirDrag * Dt);
	const double Speed = B.Vel.Size();
	if (Speed > Settings.MaxBallSpeed)
	{
		B.Vel *= Settings.MaxBallSpeed / Speed;
	}
	B.Pos += B.Vel * Dt;

	// Side walls and ceiling
	if (B.Pos.X < B.Radius)
	{
		B.Pos.X = B.Radius;
		if (B.Vel.X < 0.0) { B.Vel.X *= -Settings.WallBounce; }
	}
	else if (B.Pos.X > FieldW - B.Radius)
	{
		B.Pos.X = FieldW - B.Radius;
		if (B.Vel.X > 0.0) { B.Vel.X *= -Settings.WallBounce; }
	}
	if (B.Pos.Y < B.Radius)
	{
		B.Pos.Y = B.Radius;
		if (B.Vel.Y < 0.0) { B.Vel.Y *= -Settings.WallBounce; }
	}

	// Pins
	for (FRacketPin& P : Pins)
	{
		const FVector2D D = B.Pos - P.Pos;
		const double R = B.Radius + P.Radius;
		const double Dist2 = D.SizeSquared();
		if (Dist2 < R * R)
		{
			const double Dist = FMath::Sqrt(Dist2);
			const FVector2D N = Dist > 1e-6 ? D / Dist : FVector2D(0.0, -1.0);
			B.Pos = P.Pos + N * R;
			const double Vn = FVector2D::DotProduct(B.Vel, N);
			if (Vn < 0.0)
			{
				B.Vel -= N * ((1.0 + Settings.PinBounce) * Vn);
				// Tiny sideways jitter so a ball can never balance on a pin top.
				B.Vel += FVector2D(-N.Y, N.X) * Rand(-10.0, 10.0);
				P.Flash = 1.0;
			}
		}
	}

	// Flippers: thick moving segments (a caught ball is inert and ignores them).
	if (!B.bScored)
	{
		for (const FRacketFlipper& F : Flippers)
		{
			if (FVector2D::DistSquared(B.Pos, F.Pivot) < FMath::Square(F.SweepRadius() + B.Radius + 2.0))
			{
				CollideSegment(B, F.Pivot, F.Tip(), F.HalfThick, Settings.FlipperBounce, FVector2D::ZeroVector, F.TipVelocity());
			}
		}
	}

	// Cups: a semicircular bowl, collided as a polyline of thick segments (rounded ends give rounded rims).
	for (const FRacketCup& C : Cups)
	{
		if (B.Pos.X < C.Left() - 40.0 || B.Pos.X > C.Right() + 40.0 ||
			B.Pos.Y < C.TopY - 40.0 || B.Pos.Y > C.Bottom() + 40.0)
		{
			continue;
		}
		const double HT = C.Wall * 0.5;
		const FVector2D Zero = FVector2D::ZeroVector;
		FVector2D Prev = C.ArcPoint(0);
		for (int32 i = 1; i <= FRacketCup::ArcSegments; ++i)
		{
			const FVector2D Next = C.ArcPoint(i);
			CollideSegment(B, Prev, Next, HT, Settings.CupBounce, Zero, Zero);
			Prev = Next;
		}
	}

	// Diaphragm: polyline whose nodes move. Surface velocity is passed through.
	// A caught (scored) ball never touches it: sound only ever acts through direct contact.
	if (!B.bScored)
	{
		const double Dx = FieldW / (MembraneNodes - 1);
		const int32 I0 = FMath::Clamp(static_cast<int32>((B.Pos.X - B.Radius - 10.0) / Dx), 0, MembraneNodes - 2);
		const int32 I1 = FMath::Clamp(static_cast<int32>((B.Pos.X + B.Radius + 10.0) / Dx), 0, MembraneNodes - 2);
		for (int32 i = I0; i <= I1; ++i)
		{
			const FVector2D A(i * Dx, MembraneY - MemY[i]);
			const FVector2D C((i + 1) * Dx, MembraneY - MemY[i + 1]);
			const FVector2D VA(0.0, -MemV[i]);
			const FVector2D VC(0.0, -MemV[i + 1]);
			if (CollideSegment(B, A, C, 3.0, Settings.DiaphragmBounce, VA, VC))
			{
				B.bOnMembrane = true;
			}
		}
		// Safety net against tunnelling through the membrane.
		if (B.Pos.Y > MembraneY + 20.0)
		{
			B.Pos.Y = MembraneY - B.Radius - 4.0;
			B.Vel.Y = -FMath::Abs(B.Vel.Y);
			B.bOnMembrane = true;
		}
	}

	// A caught ball that has bounced out of its bowl still must not fall out of the field: it rests on an
	// invisible floor just above the diaphragm's highest possible flex (so it is never touched by it).
	if (B.bScored)
	{
		const double Floor = MembraneY - Settings.DiaphragmMaxFlex * 1.2 - 3.0 - B.Radius;
		if (B.Pos.Y > Floor)
		{
			B.Pos.Y = Floor;
			if (B.Vel.Y > 0.0) { B.Vel.Y = 0.0; }
		}
	}

	// Cups: a ball inside a bowl (centre within the inner surface and sunk below the rim line) is slowed, and
	// scores only after it has SETTLED there (CupSettleTime at low speed). Leaving the bowl resets the timer.
	int32 InCup = INDEX_NONE;
	for (int32 ci = 0; ci < Cups.Num(); ++ci)
	{
		const FRacketCup& C = Cups[ci];
		const double InnerR = C.Radius() - C.Wall * 0.5;
		if (B.Pos.Y > C.TopY + 6.0 &&
			FVector2D::DistSquared(B.Pos, FVector2D(C.CenterX, C.TopY)) < InnerR * InnerR)
		{
			InCup = ci;
			break;
		}
	}
	if (InCup != INDEX_NONE)
	{
		B.Vel *= FMath::Max(0.0, 1.0 - Settings.CupDamping * Dt);
		if (!B.bScored)
		{
			if (B.Vel.SizeSquared() < Settings.SettleSpeed * Settings.SettleSpeed)
			{
				B.SettleTimer += Dt;
			}
			else
			{
				B.SettleTimer = 0.0;
			}
			if (B.SettleTimer >= Settings.SettleSeconds)
			{
				FRacketCup& C = Cups[InCup];
				Score += C.Score;
				C.Flash = 1.0;
				FScorePopup Pop;
				Pop.Pos = FVector2D(C.CenterX, C.TopY - 10.0);
				Pop.Score = C.Score;
				Popups.Add(Pop);
				B.bScored = true;
				B.ScoredAge = 0.0;
				B.StillTime = 0.0;
			}
		}
	}
	else
	{
		B.SettleTimer = 0.0;
	}

	// Stuck handling: a ball that stops anywhere except on the diaphragm gets popped loose.
	// (On the diaphragm it simply waits for you to make some noise; a caught ball is about to vanish.)
	if (B.Vel.SizeSquared() < 15.0 * 15.0 && !B.bOnMembrane && !B.bScored)
	{
		B.StillTime += Dt;
		if (B.StillTime > 2.5)
		{
			B.StillTime = 0.0;
			B.Vel = FVector2D(Rand(-200.0, 200.0), -250.0);
		}
	}
	else
	{
		B.StillTime = 0.0;
	}
}

void FRacketSim::CollideBalls()
{
	for (int32 i = 0; i < Balls.Num(); ++i)
	{
		for (int32 j = i + 1; j < Balls.Num(); ++j)
		{
			FRacketBall& A = Balls[i];
			FRacketBall& B = Balls[j];
			if (A.bScored || B.bScored)
			{
				continue; // caught balls are inert: nothing can pass the diaphragm's push on to them
			}
			const FVector2D D = B.Pos - A.Pos;
			const double R = A.Radius + B.Radius;
			const double Dist2 = D.SizeSquared();
			if (Dist2 >= R * R || Dist2 < 1e-12)
			{
				continue;
			}
			const double Dist = FMath::Sqrt(Dist2);
			const FVector2D N = D / Dist;
			const double Overlap = R - Dist;
			A.Pos -= N * (Overlap * 0.5);
			B.Pos += N * (Overlap * 0.5);
			const double Vn = FVector2D::DotProduct(B.Vel - A.Vel, N);
			if (Vn < 0.0)
			{
				const double Imp = -(1.0 + Settings.BallBounce) * Vn * 0.5;
				A.Vel -= N * Imp;
				B.Vel += N * Imp;
			}
		}
	}
}
