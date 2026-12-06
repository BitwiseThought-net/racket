#include "MicInput.h"
#include "Runtime/Launch/Resources/Version.h"

// SAFETY: OnAudio() indexes the capture buffer as NumFrames * NumChannels. In engines before 5.3 the
// callback's second argument counted total *samples*, not frames, which would make that an out-of-bounds
// read. Refuse to compile on those versions instead of misreading memory.
static_assert(ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 3),
	"Racket's microphone capture needs Unreal Engine 5.3 or newer (AudioCaptureCore callback semantics)");

namespace
{
	// ~1 second of drive samples. If the game thread stalls, drop the oldest instead of growing forever.
	constexpr int32 MaxQueuedSamples = FMicInput::DriveRate;
}

FMicInput::FMicInput() {}

FMicInput::~FMicInput()
{
	Stop();
}

bool FMicInput::Start(FString& OutStatus)
{
	Stop();

	Capture = MakeUnique<Audio::FAudioCapture>();

	Audio::FAudioCaptureDeviceParams Params; // default device
	// The capture callback delivers 32-bit float samples by default in every supported engine version,
	// so no encoding needs to be requested (the setting's name changed between releases).

	const bool bOpened = Capture->OpenAudioCaptureStream(
		Params,
		[this](const void* InAudio, int32 NumFrames, int32 NumChannels, int32 InSampleRate, double /*StreamTime*/, bool /*bOverflow*/)
		{
			OnAudio(static_cast<const float*>(InAudio), NumFrames, NumChannels, InSampleRate);
		},
		1024);

	if (!bOpened)
	{
		OutStatus = TEXT("could not open the default capture device (no microphone, or access denied)");
		Capture.Reset();
		return false;
	}

	if (!Capture->StartStream())
	{
		OutStatus = TEXT("capture device opened but the stream would not start");
		Capture->CloseStream();
		Capture.Reset();
		return false;
	}

	bRunning = true;
	OutStatus = TEXT("default capture device");
	return true;
}

void FMicInput::Stop()
{
	if (Capture.IsValid())
	{
		if (Capture->IsStreamOpen())
		{
			Capture->StopStream();
			Capture->CloseStream();
		}
		Capture.Reset();
	}
	bRunning = false;
}

bool FMicInput::PopDrive(FDriveSample& Out)
{
	FScopeLock ScopeLock(&Lock);

	// Stay close to real time: if the game thread stalled, skip the backlog.
	if (Queue.Num() > 48)
	{
		Queue.RemoveAt(0, Queue.Num() - 24);
	}
	if (Queue.IsEmpty())
	{
		return false;
	}
	Out = Queue[0];
	Queue.RemoveAt(0, 1);
	return true;
}

// Runs on the audio thread.
void FMicInput::OnAudio(const float* Data, int32 NumFrames, int32 NumChannels, int32 InSampleRate)
{
	if (!Data || NumFrames <= 0 || NumChannels <= 0 || InSampleRate <= 0)
	{
		return;
	}
	SampleRate.store(InSampleRate);

	float BlockPeak = 0.f;

	FScopeLock ScopeLock(&Lock);
	for (int32 f = 0; f < NumFrames; ++f)
	{
		double Mono = 0.0;
		for (int32 c = 0; c < NumChannels; ++c)
		{
			Mono += Data[f * NumChannels + c];
		}
		Mono /= NumChannels;

		BlockPeak = FMath::Max(BlockPeak, static_cast<float>(FMath::Abs(Mono)));
		FDriveSample S;
		if (Accumulator.Push(Mono, InSampleRate, S))
		{
			if (Queue.Num() >= MaxQueuedSamples)
			{
				Queue.RemoveAt(0, Queue.Num() - MaxQueuedSamples / 2);
			}
			Queue.Add(S);
		}
	}
	PeakLevel.store(BlockPeak);
}
