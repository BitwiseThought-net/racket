#include "RacketGameMode.h"
#include "RacketHUD.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"
#include <cmath>

namespace
{
	constexpr double StepDt = 1.0 / PachinkoConfig::StepRate;
	constexpr double NoiseGate = 0.004; // RMS below this is treated as silence
}

ARacketGameMode::ARacketGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	HUDClass = ARacketHUD::StaticClass();
	DefaultPawnClass = nullptr; // no 3D pawn: the whole game is drawn by the HUD
}

void ARacketGameMode::BeginPlay()
{
	Super::BeginPlay();

	Sim.Generate(static_cast<int32>(FPlatformTime::Cycles()));

	FString Status;
	if (Mic.Start(Status))
	{
		MicStatus = Status;
		UE_LOG(LogTemp, Log, TEXT("Racket: microphone started (%s)"), *Status);
	}
	else
	{
		MicStatus = Status;
		UE_LOG(LogTemp, Warning, TEXT("Racket: microphone unavailable: %s. Hold SPACE to simulate sound."), *Status);
	}

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->bShowMouseCursor = true;
	}
}

void ARacketGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Mic.Stop();
	Super::EndPlay(EndPlayReason);
}

void ARacketGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	HandleInput(DeltaSeconds);

	// Fixed-step physics; one audio drive sample is consumed per step.
	Accumulator += FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
	int32 Steps = 0;
	while (Accumulator >= StepDt && Steps < 40)
	{
		LastDrive = NextDrive(StepDt);
		Sim.Step(StepDt, LastDrive);
		Accumulator -= StepDt;
		++Steps;
	}

	// Smoothed meter for the HUD.
	const float Peak = FMath::Clamp(Mic.GetPeakLevel() * Sensitivity, 0.f, 1.f);
	MeterLevel = FMath::Max(Peak, MeterLevel - DeltaSeconds * 1.5f);
}

void ARacketGameMode::HandleInput(float DeltaSeconds)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	PC->bShowMouseCursor = true;

	bSpaceHeld = PC->IsInputKeyDown(EKeys::SpaceBar);

	if (PC->WasInputKeyJustPressed(EKeys::R))
	{
		Sim.Generate(static_cast<int32>(FPlatformTime::Cycles()));
	}
	if (PC->WasInputKeyJustPressed(EKeys::N) || PC->WasInputKeyJustPressed(EKeys::B))
	{
		Sim.SpawnBallAtTop();
	}
	if (PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		PC->ConsoleCommand(TEXT("quit"));
	}

	if (PC->IsInputKeyDown(EKeys::Up))
	{
		Sensitivity = FMath::Min(Sensitivity * FMath::Exp(1.5f * DeltaSeconds), 200.f);
	}
	if (PC->IsInputKeyDown(EKeys::Down))
	{
		Sensitivity = FMath::Max(Sensitivity * FMath::Exp(-1.5f * DeltaSeconds), 1.f);
	}

	if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		float MX = 0.f, MY = 0.f;
		if (PC->GetMousePosition(MX, MY) && ViewScale > 0.0)
		{
			const FVector2D Field = (FVector2D(MX, MY) - ViewOffset) / ViewScale;
			if (Field.X >= 0.0 && Field.X <= PachinkoConfig::FieldW &&
				Field.Y >= 0.0 && Field.Y <= PachinkoConfig::FieldH)
			{
				Sim.SpawnBall(Field, FVector2D::ZeroVector);
			}
		}
	}
}

// Turns the latest microphone sample (and/or the SPACE simulator) into a drive value in [-1, 1].
//   Rms term  -> membrane bulges UP with loudness (this is what launches the ball)
//   Avg term  -> membrane follows the actual low-frequency waveform (visible vibration)
double ARacketGameMode::NextDrive(double Dt)
{
	double Drive = 0.0;

	if (Mic.IsRunning())
	{
		FDriveSample S;
		if (Mic.PopDrive(S))
		{
			LastSample = S;
		}
		else
		{
			LastSample.Avg *= 0.98f; // starved: fade out rather than freeze
			LastSample.Rms *= 0.98f;
		}

		if (LastSample.Rms > NoiseGate)
		{
			const double Loud = LastSample.Rms - NoiseGate;
			const double Wave = LastSample.Avg;
			Drive = std::tanh(static_cast<double>(Sensitivity) * (0.7 * Wave + 0.9 * Loud));
		}
	}

	if (bSpaceHeld)
	{
		// Fake "sound": a pulsing ~9 Hz thump so the game is playable without a microphone.
		SynthPhase += Dt * 2.0 * 3.14159265358979 * 9.0;
		Drive += 0.35 + 0.65 * std::sin(SynthPhase);
	}

	return FMath::Clamp(Drive, -1.0, 1.0);
}
