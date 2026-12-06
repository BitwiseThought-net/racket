// Self-contained 2D physics for the pachinko sandbox.
// Coordinates: field units, origin top-left, +Y is DOWN (same as screen space).
#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include <cmath>

// ---- Tunables ---------------------------------------------------------------
namespace RacketConfig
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

	// Layout clearance: the smallest gap (surface to surface) allowed between any two fixed objects
	// (pins, cups, side walls, the flexing diaphragm). A ball is 2*BallRadius = 28 wide, so a gap of 38
	// always leaves it room to pass and can never form a slot it could wedge into.
	constexpr double MinGap = 2.0 * BallRadius + 10.0;

	// A ball only scores once it has SETTLED in a cup: continuously inside the bowl, moving slower than
	// CupSettleSpeed, for CupSettleTime. One that rolls or bounces back out scores nothing and stays in play.
	// Inside a bowl a ball is also slowed by CupDamping (per second) so it comes to rest instead of swinging forever.
	constexpr double CupSettleTime = 0.4;
	constexpr double CupSettleSpeed = 80.0;
	constexpr double CupDamping = 3.0;

	constexpr int32 MaxBalls = 10;
	constexpr double CaughtLifetime = 1.0;   // seconds a scored ball stays in its cup before vanishing
}

struct FRacketBall
{
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	double Radius = RacketConfig::BallRadius;
	double StillTime = 0.0;
	bool bOnMembrane = false;
	double SettleTimer = 0.0; // how long the ball has been resting inside a cup (resets if it leaves)
	// A ball that has scored is "caught": it is inert to the diaphragm (and so to the sound) and to other
	// balls, and it disappears CaughtLifetime seconds later, when a fresh ball is dropped in.
	bool bScored = false;
	double ScoredAge = 0.0;
};

struct FRacketPin
{
	FVector2D Pos = FVector2D::ZeroVector;
	double Radius = RacketConfig::PinRadius;
	double Flash = 0.0;
};

// A scoring cup: an upward-opening semicircular bowl. The rim is the horizontal line y = TopY from Left() to
// Right(); the bowl hangs below it with a centre-line radius of Width / 2, so it is Width / 2 deep.
struct FRacketCup
{
	static constexpr int32 ArcSegments = 20; // the arc is a polyline of this many thick segments

	double CenterX = 0.0;
	double TopY = 0.0;
	double Width = 60.0;
	double Wall = 6.0;
	int32 Score = 10;
	double Flash = 0.0;

	double Radius() const { return Width * 0.5; }
	double Depth() const { return Width * 0.5; }
	double Left() const { return CenterX - Radius(); }
	double Right() const { return CenterX + Radius(); }
	double Bottom() const { return TopY + Depth(); } // centre line of the lowest point

	// Point i of the arc, i = 0 (left rim) .. ArcSegments (right rim), passing through the bottom.
	FVector2D ArcPoint(int32 i) const
	{
		const double Theta = 3.14159265358979 * static_cast<double>(i) / ArcSegments;
		return FVector2D(CenterX - Radius() * std::cos(Theta), TopY + Radius() * std::sin(Theta));
	}
};

struct FScorePopup
{
	FVector2D Pos = FVector2D::ZeroVector;
	int32 Score = 0;
	double Age = 0.0;
};

class FRacketSim
{
public:
	FRacketSim();

	// Builds a fresh random layout (pins + cups), clears balls and score, drops one ball.
	void Generate(int32 Seed);

	void SpawnBallAtTop();
	void SpawnBall(const FVector2D& Pos, const FVector2D& Vel);

	// Advance one fixed step. Drive is the audio-derived membrane drive in [-1, 1].
	void Step(double Dt, double Drive);

	// --- State (read by the renderer) ---
	TArray<FRacketBall> Balls;
	TArray<FRacketPin> Pins;
	TArray<FRacketCup> Cups;
	TArray<FScorePopup> Popups;
	TArray<double> MemY;   // membrane node displacement, up is positive
	TArray<double> MemV;   // membrane node velocity, up is positive
	int32 Score = 0;
	double Time = 0.0;

private:
	void StepMembrane(double Dt, double Drive);
	void StepBall(FRacketBall& B, double Dt);
	void CollideBalls();
	double Rand(double A, double B) { return A + (B - A) * Rng.FRand(); }

	FRandomStream Rng;

	static constexpr int32 HistLen = 256;
	TArray<double> DriveHist;
	TArray<int32> DelaySteps;
	TArray<double> Shape;
	int32 HistHead = 0;
};
