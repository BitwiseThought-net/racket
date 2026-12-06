#include "RacketGameMode.h"
#include "RacketHUD.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ConfigCacheIni.h"
#include "GameFramework/PlayerInput.h"
#include <cmath>

namespace
{
	constexpr double StepDt = 1.0 / PachinkoConfig::StepRate;

	// One audio drive sample is consumed per physics step, so the rates must match.
	static_assert(RacketAudio::DriveRate == static_cast<int32>(PachinkoConfig::StepRate),
		"Audio drive rate must equal the physics step rate");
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

	bScreensaver = FParse::Param(FCommandLine::Get(), TEXT("screensaver"));
	LoadSettings();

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
	SaveSettings();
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
	const float Peak = bMicMuted ? 0.f : FMath::Clamp(Mic.GetPeakLevel() * Sensitivity, 0.f, 1.f);
	MeterLevel = FMath::Max(Peak, MeterLevel - DeltaSeconds * 1.5f);
}

namespace
{
	const TCHAR* SettingsSection = TEXT("/Script/Racket.RacketSettings");
}

// Settings (sensitivity, mic mute) persist in Saved/Config/<platform>/GameUserSettings.ini, so the windowed game
// (which is also the screensaver's configuration mode) and the screensaver share them.
void ARacketGameMode::LoadSettings()
{
	if (!GConfig)
	{
		return;
	}
	float S = Sensitivity;
	if (GConfig->GetFloat(SettingsSection, TEXT("Sensitivity"), S, GGameUserSettingsIni) && std::isfinite(S))
	{
		Sensitivity = FMath::Clamp(S, 1.f, 200.f);
	}
	bool bMuted = bMicMuted;
	if (GConfig->GetBool(SettingsSection, TEXT("MicMuted"), bMuted, GGameUserSettingsIni))
	{
		bMicMuted = bMuted;
	}
}

void ARacketGameMode::SaveSettings() const
{
	// The screensaver only reads the settings; it never changes them.
	if (!GConfig || bScreensaver)
	{
		return;
	}
	GConfig->SetFloat(SettingsSection, TEXT("Sensitivity"), Sensitivity, GGameUserSettingsIni);
	GConfig->SetBool(SettingsSection, TEXT("MicMuted"), bMicMuted, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

// Screensaver behaviour: any key, mouse button or real mouse movement ends it. Returns true if it quit.
bool ARacketGameMode::HandleScreensaverInput(APlayerController* PC, float DeltaSeconds)
{
	PC->bShowMouseCursor = true;
	PC->CurrentMouseCursor = EMouseCursor::None; // invisible, but we can still read its position

	SaverAge += DeltaSeconds;
	if (SaverAge < 1.5) // grace period: ignore start-up noise
	{
		return false;
	}

	bool bExit = false;
	TArray<FKey> Keys;
	EKeys::GetAllKeys(Keys);
	for (const FKey& K : Keys)
	{
		if (K.IsValid() && !K.IsAnalog() && PC->IsInputKeyDown(K))
		{
			bExit = true;
			break;
		}
	}

	float MX = 0.f, MY = 0.f;
	if (!bExit && PC->GetMousePosition(MX, MY))
	{
		const FVector2D Now(MX, MY);
		if (!bHaveSaverMouse)
		{
			SaverMouseStart = Now;
			bHaveSaverMouse = true;
		}
		else if (FVector2D::DistSquared(Now, SaverMouseStart) > 25.0 * 25.0)
		{
			bExit = true;
		}
	}

	if (bExit)
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
	return bExit;
}

void ARacketGameMode::HandleInput(float DeltaSeconds)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	if (bScreensaver)
	{
		bSpaceHeld = false;
		HandleScreensaverInput(PC, DeltaSeconds);
		return; // none of the game keys apply in screensaver mode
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

	if (PC->WasInputKeyJustPressed(EKeys::M))
	{
		bMicMuted = !bMicMuted;
		SaveSettings();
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
// The mapping itself lives in DriveAudio.h (RacketAudio::MapDrive) so it can be unit-tested.
double ARacketGameMode::NextDrive(double Dt)
{
	if (Mic.IsRunning())
	{
		FDriveSample S;
		if (Mic.PopDrive(S)) // always drain the queue, even when muted, so it never backs up
		{
			LastSample = S;
		}
		else
		{
			LastSample.Avg *= 0.98f; // starved: fade out rather than freeze
			LastSample.Rms *= 0.98f;
		}
	}

	if (bSpaceHeld)
	{
		// Fake "sound": a pulsing ~9 Hz thump so the game is playable without a microphone.
		SynthPhase += Dt * 2.0 * 3.14159265358979 * 9.0;
	}

	// The mapping itself lives in DriveAudio.h (RacketAudio::ComposeDrive) so it can be unit-tested.
	const bool bMicActive = Mic.IsRunning() && !bMicMuted;
	return RacketAudio::ComposeDrive(bMicActive, LastSample, static_cast<double>(Sensitivity), bSpaceHeld, SynthPhase);
}
