#include "PachinkoSim.h"
#include <cmath>

using namespace PachinkoConfig;

// Circle (ball) vs. thick, optionally moving line segment. Returns true on contact.
static bool CollideSegment(FPachinkoBall& B, const FVector2D& A, const FVector2D& C,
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

FPachinkoSim::FPachinkoSim()
{
	MemY.Init(0.0, MembraneNodes);
	MemV.Init(0.0, MembraneNodes);
	DriveHist.Init(0.0, HistLen);
	DelaySteps.Init(0, MembraneNodes);
	Shape.Init(0.0, MembraneNodes);

	const double Dx = FieldW / (MembraneNodes - 1);
	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		const double U = static_cast<double>(i) / (MembraneNodes - 1);
		Shape[i] = FMath::Pow(FMath::Sin(3.14159265358979 * U), 0.6);
		const double DistFromCentre = FMath::Abs(i * Dx - FieldW * 0.5);
		DelaySteps[i] = FMath::Clamp(static_cast<int32>(DistFromCentre / WaveSpeed * StepRate), 0, HistLen - 1);
	}
	Rng.Initialize(1);
}

void FPachinkoSim::Generate(int32 Seed)
{
	Rng.Initialize(Seed);
	Balls.Reset();
	Pins.Reset();
	Cups.Reset();
	Popups.Reset();
	Score = 0;

	// --- Cups: narrower = harder = more points ---
	static const double Widths[] = { 52.0, 64.0, 76.0, 90.0, 106.0, 126.0 };
	static const int32 Scores[] = { 100, 75, 50, 25, 15, 10 };
	for (int32 k = 0; k < 6; ++k)
	{
		FPachinkoCup C;
		C.Width = Widths[k];
		C.Score = Scores[k];
		C.Height = Rand(46.0, 72.0);
		C.Wall = 6.0;

		for (int32 Attempt = 0; Attempt < 500; ++Attempt)
		{
			C.CenterX = Rand(26.0 + C.Width * 0.5, FieldW - 26.0 - C.Width * 0.5);
			C.TopY = Rand(640.0, 975.0 - C.Height);
			const double CY = C.TopY + C.Height * 0.5;

			bool bOk = true;
			for (const FPachinkoCup& O : Cups)
			{
				const double OY = O.TopY + O.Height * 0.5;
				if (FMath::Abs(C.CenterX - O.CenterX) < (C.Width + O.Width) * 0.5 + 34.0 &&
					FMath::Abs(CY - OY) < (C.Height + O.Height) * 0.5 + 50.0)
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

	// --- Pins: dart-throwing, denser near the top, sparser near the cups ---
	const double PinTop = 130.0;
	const double PinBottom = 960.0;
	for (int32 Attempt = 0; Attempt < 8000 && Pins.Num() < 150; ++Attempt)
	{
		const FVector2D P(Rand(24.0, FieldW - 24.0), Rand(PinTop, PinBottom));
		const double T = (P.Y - PinTop) / (PinBottom - PinTop);
		const double Spacing = FMath::Lerp(54.0, 100.0, T);

		bool bOk = true;
		for (const FPachinkoCup& C : Cups)
		{
			if (P.X > C.Left() - 40.0 && P.X < C.Right() + 40.0 &&
				P.Y > C.TopY - 40.0 && P.Y < C.Bottom() + 30.0)
			{
				bOk = false;
				break;
			}
		}
		if (bOk)
		{
			for (const FPachinkoPin& O : Pins)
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
			FPachinkoPin Pin;
			Pin.Pos = P;
			Pins.Add(Pin);
		}
	}

	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		MemY[i] = 0.0;
		MemV[i] = 0.0;
	}
	for (double& H : DriveHist) { H = 0.0; }

	SpawnBallAtTop();
}

void FPachinkoSim::SpawnBallAtTop()
{
	SpawnBall(FVector2D(Rand(70.0, FieldW - 70.0), 26.0), FVector2D(Rand(-60.0, 60.0), 0.0));
}

void FPachinkoSim::SpawnBall(const FVector2D& Pos, const FVector2D& Vel)
{
	// Reject garbage rather than letting NaN/Inf into the simulation.
	if (!std::isfinite(Pos.X) || !std::isfinite(Pos.Y))
	{
		return;
	}
	const FVector2D SafeVel(
		std::isfinite(Vel.X) ? FMath::Clamp(Vel.X, -MaxBallSpeed, MaxBallSpeed) : 0.0,
		std::isfinite(Vel.Y) ? FMath::Clamp(Vel.Y, -MaxBallSpeed, MaxBallSpeed) : 0.0);

	if (Balls.Num() >= MaxBalls)
	{
		Balls.RemoveAt(0);
	}
	FPachinkoBall B;
	B.Pos = FVector2D(FMath::Clamp(Pos.X, BallRadius, FieldW - BallRadius), FMath::Max(Pos.Y, BallRadius));
	B.Vel = SafeVel;
	Balls.Add(B);
}

void FPachinkoSim::Step(double Dt, double Drive)
{
	Time += Dt;
	StepMembrane(Dt, std::isfinite(Drive) ? Drive : 0.0);
	for (FPachinkoBall& B : Balls)
	{
		StepBall(B, Dt);
	}
	CollideBalls();

	for (FPachinkoPin& P : Pins) { P.Flash = FMath::Max(0.0, P.Flash - Dt * 3.0); }
	for (FPachinkoCup& C : Cups) { C.Flash = FMath::Max(0.0, C.Flash - Dt * 1.5); }
	for (int32 i = Popups.Num() - 1; i >= 0; --i)
	{
		Popups[i].Age += Dt;
		if (Popups[i].Age > 1.4)
		{
			Popups.RemoveAtSwap(i);
		}
	}
}

void FPachinkoSim::StepMembrane(double Dt, double Drive)
{
	DriveHist[HistHead] = FMath::Clamp(Drive, -1.0, 1.0);
	HistHead = (HistHead + 1) % HistLen;

	const double W2 = MembraneOmega * MembraneOmega;
	const double Damp = 2.0 * MembraneZeta * MembraneOmega;

	for (int32 i = 0; i < MembraneNodes; ++i)
	{
		if (i == 0 || i == MembraneNodes - 1) // clamped at the frame
		{
			MemY[i] = 0.0;
			MemV[i] = 0.0;
			continue;
		}
		const int32 Idx = ((HistHead - 1 - DelaySteps[i]) % HistLen + HistLen) % HistLen;
		const double Target = Shape[i] * DriveHist[Idx] * MembraneMaxDisp;
		const double Acc = W2 * (Target - MemY[i]) - Damp * MemV[i];
		MemV[i] = FMath::Clamp(MemV[i] + Acc * Dt, -MembraneMaxSpeed, MembraneMaxSpeed);
		MemY[i] = FMath::Clamp(MemY[i] + MemV[i] * Dt, -MembraneMaxDisp * 1.2, MembraneMaxDisp * 1.2);
	}
}

void FPachinkoSim::StepBall(FPachinkoBall& B, double Dt)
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

	B.Vel.Y += Gravity * Dt;
	B.Vel *= (1.0 - AirDrag * Dt);
	const double Speed = B.Vel.Size();
	if (Speed > MaxBallSpeed)
	{
		B.Vel *= MaxBallSpeed / Speed;
	}
	B.Pos += B.Vel * Dt;

	// Side walls and ceiling
	if (B.Pos.X < B.Radius)
	{
		B.Pos.X = B.Radius;
		if (B.Vel.X < 0.0) { B.Vel.X *= -WallRestitution; }
	}
	else if (B.Pos.X > FieldW - B.Radius)
	{
		B.Pos.X = FieldW - B.Radius;
		if (B.Vel.X > 0.0) { B.Vel.X *= -WallRestitution; }
	}
	if (B.Pos.Y < B.Radius)
	{
		B.Pos.Y = B.Radius;
		if (B.Vel.Y < 0.0) { B.Vel.Y *= -WallRestitution; }
	}

	// Pins
	for (FPachinkoPin& P : Pins)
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
				B.Vel -= N * ((1.0 + PinRestitution) * Vn);
				// Tiny sideways jitter so a ball can never balance on a pin top.
				B.Vel += FVector2D(-N.Y, N.X) * Rand(-10.0, 10.0);
				P.Flash = 1.0;
			}
		}
	}

	// Cups: two walls + bottom, each a thick static segment.
	for (const FPachinkoCup& C : Cups)
	{
		if (B.Pos.X < C.Left() - 40.0 || B.Pos.X > C.Right() + 40.0 ||
			B.Pos.Y < C.TopY - 40.0 || B.Pos.Y > C.Bottom() + 40.0)
		{
			continue;
		}
		const double HT = C.Wall * 0.5;
		const FVector2D TL(C.Left(), C.TopY), BL(C.Left(), C.Bottom());
		const FVector2D TR(C.Right(), C.TopY), BR(C.Right(), C.Bottom());
		const FVector2D Zero = FVector2D::ZeroVector;
		CollideSegment(B, TL, BL, HT, CupRestitution, Zero, Zero);
		CollideSegment(B, TR, BR, HT, CupRestitution, Zero, Zero);
		CollideSegment(B, BL, BR, HT, CupRestitution, Zero, Zero);
	}

	// Diaphragm: polyline whose nodes move. Surface velocity is passed through.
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
			if (CollideSegment(B, A, C, 3.0, MembraneRestitution, VA, VC))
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

	// Cup scoring: ball centre sinks below the rim between the walls.
	bool bInsideAny = false;
	for (int32 ci = 0; ci < Cups.Num(); ++ci)
	{
		FPachinkoCup& C = Cups[ci];
		const bool bInside =
			B.Pos.X > C.Left() + C.Wall * 0.5 && B.Pos.X < C.Right() - C.Wall * 0.5 &&
			B.Pos.Y > C.TopY + 6.0 && B.Pos.Y < C.Bottom();
		if (bInside)
		{
			bInsideAny = true;
			if (B.LastCup != ci)
			{
				Score += C.Score;
				C.Flash = 1.0;
				FScorePopup Pop;
				Pop.Pos = FVector2D(C.CenterX, C.TopY - 10.0);
				Pop.Score = C.Score;
				Popups.Add(Pop);
				B.LastCup = ci;
				B.LastCupTime = Time;
			}
		}
	}
	if (!bInsideAny && Time - B.LastCupTime > 0.4)
	{
		B.LastCup = INDEX_NONE;
	}

	// Stuck handling: a ball that stops anywhere except on the diaphragm gets popped loose.
	// (On the diaphragm it simply waits for you to make some noise.)
	if (B.Vel.SizeSquared() < 15.0 * 15.0 && !B.bOnMembrane)
	{
		B.StillTime += Dt;
		if (B.StillTime > 2.5)
		{
			B.StillTime = 0.0;
			if (bInsideAny)
			{
				B.Vel = FVector2D(Rand(-120.0, 120.0), -650.0); // cup spits the ball back out
			}
			else
			{
				B.Vel = FVector2D(Rand(-200.0, 200.0), -250.0);
			}
		}
	}
	else
	{
		B.StillTime = 0.0;
	}
}

void FPachinkoSim::CollideBalls()
{
	for (int32 i = 0; i < Balls.Num(); ++i)
	{
		for (int32 j = i + 1; j < Balls.Num(); ++j)
		{
			FPachinkoBall& A = Balls[i];
			FPachinkoBall& B = Balls[j];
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
				const double Imp = -(1.0 + BallRestitution) * Vn * 0.5;
				A.Vel -= N * Imp;
				B.Vel += N * Imp;
			}
		}
	}
}
