// Microphone capture via Unreal's AudioCaptureCore (RtAudio backend on Windows and Linux).
//
// The audio thread reduces the raw stream to "drive samples" at DriveRate (480 Hz, matching the
// physics step). Each drive sample holds the signed average (the low-frequency waveform) and the
// RMS (loudness) of one window. The game thread pops one per physics step.
#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "AudioCaptureCore.h"
#include <atomic>

struct FDriveSample
{
	float Avg = 0.f; // signed mean of the window
	float Rms = 0.f; // loudness of the window
};

class FMicInput
{
public:
	FMicInput();
	~FMicInput();

	// Opens the default capture device and starts streaming. Returns false (with a reason) on failure.
	bool Start(FString& OutStatus);
	void Stop();

	bool IsRunning() const { return bRunning; }
	int32 GetSampleRate() const { return SampleRate.load(); }
	float GetPeakLevel() const { return PeakLevel.load(); }

	// Pops the oldest pending drive sample. Returns false when none is available.
	bool PopDrive(FDriveSample& Out);

	static constexpr int32 DriveRate = 480;

private:
	void OnAudio(const float* Data, int32 NumFrames, int32 NumChannels, int32 InSampleRate);

	TUniquePtr<Audio::FAudioCapture> Capture;
	bool bRunning = false;

	FCriticalSection Lock;
	TArray<FDriveSample> Queue; // guarded by Lock
	double WindowFill = 0.0;    // guarded by Lock (audio thread only, really)
	double SumSigned = 0.0;
	double SumSquares = 0.0;
	int32 WindowCount = 0;

	std::atomic<int32> SampleRate{ 0 };
	std::atomic<float> PeakLevel{ 0.f };
};
