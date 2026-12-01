#include "MicInput.h"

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
	// We read the buffer as 32-bit float below, so ask for exactly that.
	Params.PCMAudioEncoding = Audio::EPCMAudioEncoding::PCM_FLOAT;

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

	const double WindowSize = static_cast<double>(InSampleRate) / DriveRate;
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
		SumSigned += Mono;
		SumSquares += Mono * Mono;
		++WindowCount;
		WindowFill += 1.0;

		if (WindowFill >= WindowSize)
		{
			FDriveSample S;
			S.Avg = static_cast<float>(SumSigned / WindowCount);
			S.Rms = static_cast<float>(FMath::Sqrt(SumSquares / WindowCount));
			Queue.Add(S);

			WindowFill -= WindowSize;
			SumSigned = 0.0;
			SumSquares = 0.0;
			WindowCount = 0;
		}
	}
	PeakLevel.store(BlockPeak);
}
