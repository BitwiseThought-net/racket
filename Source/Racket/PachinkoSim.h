// Self-contained 2D physics for the pachinko sandbox.
// Coordinates: field units, origin top-left, +Y is DOWN (same as screen space).
#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

// ---- Tunables ---------------------------------------------------------------
namespace PachinkoConfig
{
	constexpr double FieldW = 800.0;
	constexpr double FieldH = 1100.0;
	constexpr double MembraneY = 1040.0;     // resting height of the diaphragm
	constexpr int32  MembraneNodes = 65;

	constexpr double StepRate = 480.0;       // fixed physics steps per second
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
	constexpr double MembraneOmega = 2.0 * 3.14159265358979 * 30.0; // spring stiffness (rad/s)
	constexpr double MembraneZeta = 0.35;      // damping ratio (<1 = ringing)
	constexpr double WaveSpeed = 3500.0;       // audio ripples travel outward from the centre

	constexpr int32 MaxBalls = 10;
}

struct FPachinkoBall
{
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	double Radius = PachinkoConfig::BallRadius;
	double StillTime = 0.0;
	int32 LastCup = INDEX_NONE;
	double LastCupTime = -100.0;
	bool bOnMembrane = false;
};

struct FPachinkoPin
{
	FVector2D Pos = FVector2D::ZeroVector;
	double Radius = PachinkoConfig::PinRadius;
	double Flash = 0.0;
};

struct FPachinkoCup
{
	double CenterX = 0.0;
	double TopY = 0.0;
	double Width = 60.0;
	double Height = 50.0;
	double Wall = 6.0;
	int32 Score = 10;
	double Flash = 0.0;

	double Left() const { return CenterX - Width * 0.5; }
	double Right() const { return CenterX + Width * 0.5; }
	double Bottom() const { return TopY + Height; }
};

struct FScorePopup
{
	FVector2D Pos = FVector2D::ZeroVector;
	int32 Score = 0;
	double Age = 0.0;
};

class FPachinkoSim
{
public:
	FPachinkoSim();

	// Builds a fresh random layout (pins + cups), clears balls and score, drops one ball.
	void Generate(int32 Seed);

	void SpawnBallAtTop();
	void SpawnBall(const FVector2D& Pos, const FVector2D& Vel);

	// Advance one fixed step. Drive is the audio-derived membrane drive in [-1, 1].
	void Step(double Dt, double Drive);

	// --- State (read by the renderer) ---
	TArray<FPachinkoBall> Balls;
	TArray<FPachinkoPin> Pins;
	TArray<FPachinkoCup> Cups;
	TArray<FScorePopup> Popups;
	TArray<double> MemY;   // membrane node displacement, up is positive
	TArray<double> MemV;   // membrane node velocity, up is positive
	int32 Score = 0;
	double Time = 0.0;

private:
	void StepMembrane(double Dt, double Drive);
	void StepBall(FPachinkoBall& B, double Dt);
	void CollideBalls();
	double Rand(double A, double B) { return A + (B - A) * Rng.FRand(); }

	FRandomStream Rng;

	static constexpr int32 HistLen = 256;
	TArray<double> DriveHist;
	TArray<int32> DelaySteps;
	TArray<double> Shape;
	int32 HistHead = 0;
};
