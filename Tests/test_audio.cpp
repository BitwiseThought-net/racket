// Tests for the audio -> diaphragm-drive logic (DriveAudio.h).
#include "TestFramework.h"
#include "DriveAudio.h"
#include "PachinkoSim.h"

using namespace RacketAudio;

TEST(Accumulator_EmitsOneWindowPer100SamplesAt48k)
{
	FDriveAccumulator A;
	FDriveSample S;
	int Emitted = 0;
	for (int i = 0; i < 1000; ++i)
	{
		if (A.Push(0.5, 48000, S))
		{
			++Emitted;
			CHECK_NEAR(S.Avg, 0.5, 1e-6);
			CHECK_NEAR(S.Rms, 0.5, 1e-6);
		}
	}
	CHECK_EQ(Emitted, 10);
}

TEST(Accumulator_FirstWindowCompletesOnTheHundredthSample)
{
	FDriveAccumulator A;
	FDriveSample S;
	for (int i = 0; i < 99; ++i)
	{
		CHECK(!A.Push(0.1, 48000, S));
	}
	CHECK(A.Push(0.1, 48000, S));
}

TEST(Accumulator_SineHasZeroMeanAndRmsOverRootTwo)
{
	// 480 Hz at 48 kHz: each 100-sample window is exactly one cycle.
	FDriveAccumulator A;
	FDriveSample S;
	int Emitted = 0;
	for (int i = 0; i < 4800; ++i)
	{
		const double Sample = 0.5 * std::sin(2.0 * 3.14159265358979 * 480.0 * i / 48000.0);
		if (A.Push(Sample, 48000, S))
		{
			++Emitted;
			CHECK_NEAR(S.Avg, 0.0, 1e-5);
			CHECK_NEAR(S.Rms, 0.5 / std::sqrt(2.0), 1e-4);
		}
	}
	CHECK_EQ(Emitted, 48);
}

TEST(Accumulator_HandlesFractionalWindowsAt44100)
{
	FDriveAccumulator A;
	FDriveSample S;
	int Emitted = 0;
	for (int i = 0; i < 44100 * 10; ++i)
	{
		if (A.Push(0.2, 44100, S))
		{
			++Emitted;
		}
	}
	CHECK(Emitted >= 4799 && Emitted <= 4800); // 480 windows per second
}

TEST(Accumulator_IgnoresInvalidSampleRates)
{
	FDriveAccumulator A;
	FDriveSample S;
	CHECK(!A.Push(1.0, 0, S));
	CHECK(!A.Push(1.0, -48000, S));
	for (int i = 0; i < 99; ++i)
	{
		CHECK(!A.Push(0.3, 48000, S));
	}
	CHECK(A.Push(0.3, 48000, S));
	CHECK_NEAR(S.Avg, 0.3, 1e-6); // the invalid pushes left no residue
}

TEST(Accumulator_ResetDiscardsAPartialWindow)
{
	FDriveAccumulator A;
	FDriveSample S;
	for (int i = 0; i < 50; ++i)
	{
		A.Push(1.0, 48000, S);
	}
	A.Reset();
	for (int i = 0; i < 99; ++i)
	{
		CHECK(!A.Push(0.0, 48000, S));
	}
	CHECK(A.Push(0.0, 48000, S));
	CHECK_NEAR(S.Avg, 0.0, 1e-9);
}

TEST(Accumulator_ConsecutiveWindowsAreIndependent)
{
	FDriveAccumulator A;
	FDriveSample S;
	for (int i = 0; i < 100; ++i) { A.Push(1.0, 48000, S); }
	CHECK_NEAR(S.Avg, 1.0, 1e-6);
	for (int i = 0; i < 100; ++i) { A.Push(-1.0, 48000, S); }
	CHECK_NEAR(S.Avg, -1.0, 1e-6);
	CHECK_NEAR(S.Rms, 1.0, 1e-6);
}

TEST(MapDrive_SilenceAndNoiseAreGatedToZero)
{
	CHECK_NEAR(MapDrive(FDriveSample{ 0.f, 0.f }, 12.0), 0.0, 1e-12);
	CHECK_NEAR(MapDrive(FDriveSample{ 0.5f, 0.003f }, 12.0), 0.0, 1e-12); // below the gate, whatever Avg says
}

TEST(MapDrive_LoudnessPushesTheDiaphragmUp)
{
	const double D = MapDrive(FDriveSample{ 0.f, 0.05f }, 12.0);
	CHECK(D > 0.3);
	CHECK(D < 1.0);
}

TEST(MapDrive_HigherSensitivityGivesMoreDrive)
{
	const FDriveSample S{ 0.f, 0.02f };
	CHECK(MapDrive(S, 5.0) < MapDrive(S, 12.0));
	CHECK(MapDrive(S, 12.0) < MapDrive(S, 60.0));
}

TEST(MapDrive_SaturatesAtOne)
{
	const double D = MapDrive(FDriveSample{ 0.f, 0.9f }, 200.0);
	CHECK(D <= 1.0);
	CHECK(D > 0.999);
}

TEST(MapDrive_WaveformTermCanPullTheDiaphragmDown)
{
	CHECK(MapDrive(FDriveSample{ -0.1f, 0.01f }, 12.0) < 0.0);
}

TEST(MapDrive_CustomGateIsHonoured)
{
	const FDriveSample S{ 0.f, 0.05f };
	CHECK_NEAR(MapDrive(S, 12.0, 0.1), 0.0, 1e-12);
	CHECK(MapDrive(S, 12.0, 0.0) > 0.0);
}

TEST(SynthDrive_StaysWithinItsDocumentedRange)
{
	CHECK_NEAR(SynthDrive(0.0), 0.35, 1e-12);
	double Lo = 1e9, Hi = -1e9;
	for (int i = 0; i <= 1000; ++i)
	{
		const double V = SynthDrive(2.0 * 3.14159265358979 * i / 1000.0);
		Lo = FMath::Min(Lo, V);
		Hi = FMath::Max(Hi, V);
	}
	CHECK(Lo >= -0.3 - 1e-9);
	CHECK(Hi <= 1.0 + 1e-9);
	CHECK(Hi > 0.99);
}

TEST(Constants_AudioDriveRateMatchesPhysicsStepRate)
{
	CHECK_EQ(DriveRate, static_cast<int32>(PachinkoConfig::StepRate));
}

// ---------------------------------------------------------------- hostile / malformed input

TEST(Security_AccumulatorTreatsNonFiniteSamplesAsSilence)
{
	FDriveAccumulator A;
	FDriveSample S;
	const double Bad[] = { std::nan(""), HUGE_VAL, -HUGE_VAL };
	for (int i = 0; i < 99; ++i) { A.Push(Bad[i % 3], 48000, S); }
	CHECK(A.Push(Bad[0], 48000, S));
	CHECK(std::isfinite(S.Avg) && std::isfinite(S.Rms));
	CHECK_NEAR(S.Avg, 0.0, 1e-12);
	CHECK_NEAR(S.Rms, 0.0, 1e-12);
}

TEST(Security_MapDriveGivesZeroForNonFiniteInput)
{
	const float NaN = std::nanf("");
	CHECK_NEAR(MapDrive(FDriveSample{ NaN, NaN }, 12.0), 0.0, 1e-12);
	CHECK_NEAR(MapDrive(FDriveSample{ 0.f, NaN }, 12.0), 0.0, 1e-12);
	CHECK_NEAR(MapDrive(FDriveSample{ NaN, 0.5f }, 12.0), 0.0, 1e-12);
	CHECK_NEAR(MapDrive(FDriveSample{ 0.f, 0.5f }, HUGE_VAL), 0.0, 1e-12);
	CHECK_NEAR(MapDrive(FDriveSample{ 0.f, 0.5f }, std::nan("")), 0.0, 1e-12);
	CHECK(std::isfinite(MapDrive(FDriveSample{ 1e30f, 1e30f }, 1e300)));
}

// ---------------------------------------------------------------- mic mute / drive composition

TEST(ComposeDrive_MicOnlyCountsWhenActive)
{
	const FDriveSample Loud{ 0.f, 0.2f };
	CHECK(ComposeDrive(true, Loud, 12.0, false, 0.0) > 0.5);
	CHECK_NEAR(ComposeDrive(false, Loud, 12.0, false, 0.0), 0.0, 1e-12); // muted / no mic: loud noise is ignored
}

TEST(ComposeDrive_SpaceStillWorksWhileTheMicIsMuted)
{
	const FDriveSample Loud{ 0.f, 0.9f };
	const double Phase = 3.14159265358979 / 2.0; // SynthDrive peak = 1.0
	CHECK_NEAR(ComposeDrive(false, Loud, 200.0, true, Phase), SynthDrive(Phase), 1e-12);
}

TEST(ComposeDrive_MicAndSpaceAddUpAndAreClamped)
{
	const FDriveSample Loud{ 0.f, 0.9f };
	CHECK_NEAR(ComposeDrive(true, Loud, 200.0, true, 3.14159265358979 / 2.0), 1.0, 1e-12);
	CHECK(ComposeDrive(true, FDriveSample{ -0.5f, 0.01f }, 200.0, true, -3.14159265358979 / 2.0) >= -1.0);
}

TEST(ComposeDrive_NothingActiveIsSilence)
{
	CHECK_NEAR(ComposeDrive(false, FDriveSample{ 1.f, 1.f }, 12.0, false, 1.0), 0.0, 1e-12);
	CHECK_NEAR(ComposeDrive(true, FDriveSample{ std::nanf(""), 0.5f }, 12.0, false, 0.0), 0.0, 1e-12);
}
