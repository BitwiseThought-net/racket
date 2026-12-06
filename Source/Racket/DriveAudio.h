// Engine-independent audio -> diaphragm-drive logic. Kept free of Unreal dependencies beyond
// basic types so it can be unit-tested without the engine (see Tests/).
#pragma once

#include "CoreMinimal.h"
#include <cmath>

/** One reduced audio window: signed mean (low-frequency waveform) and RMS (loudness). */
struct FDriveSample
{
	float Avg = 0.f;
	float Rms = 0.f;
};

namespace RacketAudio
{
	/** Drive samples per second. Must equal RacketConfig::StepRate (one per physics step). */
	constexpr int32 DriveRate = 480;

	/** RMS at or below this is treated as silence. */
	constexpr double NoiseGate = 0.004;

	/**
	 * Turns a drive sample into a membrane drive value in (-1, 1).
	 *   RMS term  -> membrane bulges UP with loudness (this is what launches the ball)
	 *   Avg term  -> membrane follows the actual low-frequency waveform (visible vibration)
	 */
	inline double MapDrive(const FDriveSample& S, double Sensitivity, double Gate = NoiseGate)
	{
		// `!(x > y)` rather than `x <= y` so a NaN sample counts as silence instead of slipping through.
		if (!(S.Rms > Gate) || !std::isfinite(Sensitivity))
		{
			return 0.0;
		}
		const double Loud = S.Rms - Gate;
		const double Drive = std::tanh(Sensitivity * (0.7 * S.Avg + 0.9 * Loud));
		return std::isfinite(Drive) ? Drive : 0.0;
	}

	/** Fake "sound" used while SPACE is held: a pulsing thump, always >= -0.3. */
	inline double SynthDrive(double Phase)
	{
		return 0.35 + 0.65 * std::sin(Phase);
	}

	/**
	 * Combines the two drive sources into the final membrane drive in [-1, 1].
	 * The microphone only counts when it is running and not muted; the SPACE simulator always counts.
	 */
	inline double ComposeDrive(bool bMicActive, const FDriveSample& Sample, double Sensitivity,
		bool bSimulate, double SynthPhase, double Gate = NoiseGate)
	{
		double Drive = 0.0;
		if (bMicActive)
		{
			Drive += MapDrive(Sample, Sensitivity, Gate);
		}
		if (bSimulate)
		{
			Drive += SynthDrive(SynthPhase);
		}
		if (!std::isfinite(Drive))
		{
			return 0.0;
		}
		return Drive < -1.0 ? -1.0 : (Drive > 1.0 ? 1.0 : Drive);
	}
}

/**
 * Reduces a stream of mono samples to DriveRate windows per second.
 * The window length is SampleRate / DriveRate samples and may be fractional (e.g. 44100 / 480).
 */
class FDriveAccumulator
{
public:
	/** Feeds one mono sample. Returns true and fills Out when a window completes. */
	bool Push(double Mono, int32 SampleRate, FDriveSample& Out)
	{
		if (SampleRate <= 0)
		{
			return false;
		}
		// Audio drivers occasionally hand back NaN/Inf on errors; never let that into the sums.
		if (!std::isfinite(Mono))
		{
			Mono = 0.0;
		}
		const double WindowSize = static_cast<double>(SampleRate) / RacketAudio::DriveRate;

		SumSigned += Mono;
		SumSquares += Mono * Mono;
		++Count;
		Fill += 1.0;

		if (Fill < WindowSize)
		{
			return false;
		}
		Out.Avg = static_cast<float>(SumSigned / Count);
		Out.Rms = static_cast<float>(std::sqrt(SumSquares / Count));
		Fill -= WindowSize;
		SumSigned = 0.0;
		SumSquares = 0.0;
		Count = 0;
		return true;
	}

	void Reset()
	{
		Fill = 0.0;
		SumSigned = 0.0;
		SumSquares = 0.0;
		Count = 0;
	}

private:
	double Fill = 0.0;
	double SumSigned = 0.0;
	double SumSquares = 0.0;
	int32 Count = 0;
};
