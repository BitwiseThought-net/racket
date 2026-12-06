// Self-contained 2D physics for the pachinko sandbox.
// Coordinates: field units, origin top-left, +Y is DOWN (same as screen space).
#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include <cmath>

#include "RacketSettings.h" // RacketConfig defaults + FRacketSettings (loaded from config.json)

struct FRacketBall
{
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	double Radius = RacketConfig::BallRadius;
	double StillTime = 0.0;
	bool bOnMembrane = false;
	double MembraneRestTime = 0.0; // how long it has sat still on the diaphragm (drives the optional auto-bump)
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

// A small pinball-style flipper. It pivots at one end and swings up when the sound is loud enough.
// Angle is measured below the horizontal (radians, +Y is down): rest = slightly down, raised = slightly up.
// Side = +1 means the pivot is on the left and the flipper points right; -1 is the mirror image.
struct FRacketFlipper
{
	FVector2D Pivot = FVector2D::ZeroVector;
	double Length = 40.0;
	double HalfThick = 5.0;
	double Side = 1.0;
	double RestAngle = 0.5;
	double FlipAngle = -0.5;
	double Angle = 0.5;
	double AngVel = 0.0;       // radians per second (negative = swinging up)
	double Threshold = 0.25;   // drive level that raises this flipper
	bool bActive = false;

	FVector2D Tip() const { return Pivot + FVector2D(Side * std::cos(Angle), std::sin(Angle)) * Length; }
	FVector2D TipVelocity() const { return FVector2D(-Side * std::sin(Angle), std::cos(Angle)) * (Length * AngVel); }
	double SweepRadius() const { return Length + HalfThick; } // the whole area the flipper can ever touch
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

	// Settings (from config.json). Call before Generate so the layout uses them.
	void ApplySettings(const FRacketSettings& InSettings);

	// Builds a fresh random layout (pins + cups), clears balls and score, drops one ball.
	void Generate(int32 Seed);

	void SpawnBallAtTop();
	void SpawnBall(const FVector2D& Pos, const FVector2D& Vel);
	// Removes the most recently added ball (a caught one last). Returns false if that would go below MinBalls.
	bool RemoveBall();

	// Advance one fixed step. Drive is the audio-derived membrane drive in [-1, 1].
	void Step(double Dt, double Drive);

	// --- State (read by the renderer) ---
	TArray<FRacketBall> Balls;
	TArray<FRacketPin> Pins;
	TArray<FRacketCup> Cups;
	TArray<FRacketFlipper> Flippers;
	TArray<FScorePopup> Popups;
	TArray<double> MemY;   // membrane node displacement, up is positive
	TArray<double> MemV;   // membrane node velocity, up is positive
	FRacketSettings Settings;
	double BumpTimer = 0.0;     // > 0 while an automatic bump is in progress
	double BumpStrength = 0.0;
	int32 Score = 0;
	double Time = 0.0;

private:
	void StepMembrane(double Dt, double Drive);
	void StepFlippers(double Dt, double Drive);
	void RecomputeMembrane();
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
