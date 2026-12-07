#include "RacketGameMode.h"
#include "RacketHUD.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ConfigCacheIni.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "Containers/StringConv.h"
#include <cmath>

namespace
{
	constexpr double StepDt = 1.0 / RacketConfig::StepRate;

	// One audio drive sample is consumed per physics step, so the rates must match.
	static_assert(RacketAudio::DriveRate == static_cast<int32>(RacketConfig::StepRate),
		"Audio drive rate must equal the physics step rate");

	std::string ToStd(const FString& In)
	{
		FTCHARToUTF8 Conv(*In);
		return std::string(Conv.Get(), static_cast<size_t>(Conv.Length()));
	}

	FString ToFString(const std::string& In)
	{
		return FString(UTF8_TO_TCHAR(In.c_str()));
	}

	const TCHAR* PrefSection = TEXT("/Script/Racket.RacketSettings");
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
	LoadConfig();

	// Start from config.json; what the player last chose in-game (sensitivity, mute, mode) overrides it.
	Sensitivity = static_cast<float>(Settings.Sensitivity);
	bMicMuted = Settings.MicMuted;
	bChallenge = Settings.Mode == "challenge";
	if (bScreensaver)
	{
		// The screensaver runs hands-free: it may bump a stuck ball, and picks its own game mode.
		Settings.AutoBump = Settings.ScreensaverAutoBump;
		bChallenge = Settings.ScreensaverMode == "random" ? FMath::RandBool() : Settings.ScreensaverMode == "challenge";
	}
	else
	{
		LoadSavedPreferences();
	}

	Sim.ApplySettings(Settings);
	Scores.SetMaxEntries(Settings.MaxScoreEntries);
	LoadScores();
	BeginRun();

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
		ApplyDisplaySettings(PC);
	}
}

void ARacketGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SavePreferences();
	SaveScoresOnExit();
	Mic.Stop();
	Super::EndPlay(EndPlayReason);
}

// The window was closed (or the game ended some other way) without going through ESC / R / G: still keep the score.
void ARacketGameMode::SaveScoresOnExit()
{
	if (bScreensaver || Phase == ERacketPhase::Results)
	{
		return;
	}
	if (Phase == ERacketPhase::EnteringInitials)
	{
		// Typed so far (possibly nothing) is saved; FinalScore was fixed when the run ended.
		FScoreEntry E;
		E.Initials = ToStd(Initials);
		E.Score = FinalScore;
		E.Mode = bChallenge ? "challenge" : "infinite";
		E.Stamp = ToStd(FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M")));
		Scores.Insert(E);
		SaveScores();
		return;
	}
	if (Scores.Qualifies(Sim.Score))
	{
		FScoreEntry E;
		E.Score = Sim.Score; // no chance to ask for initials any more: left blank
		E.Mode = bChallenge ? "challenge" : "infinite";
		E.Stamp = ToStd(FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M")));
		Scores.Insert(E);
		SaveScores();
	}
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

	ToastTimer = FMath::Max(0.0, ToastTimer - DeltaSeconds);
	ConfigNoticeTimer = FMath::Max(0.0, ConfigNoticeTimer - DeltaSeconds);

	switch (Phase)
	{
	case ERacketPhase::Playing:
		if (bChallenge)
		{
			switch (Challenge.Tick(Steps * StepDt, Sim.Score))
			{
			case FChallengeState::EEvent::LevelCleared:
				Toast(FString::Printf(TEXT("LEVEL %d  -  GOAL %d"), Challenge.Level, Challenge.Target));
				break;
			case FChallengeState::EEvent::TimeUp:
				EndRun(EAfter::ShowResults);
				break;
			default:
				break;
			}
		}
		break;

	case ERacketPhase::EnteringInitials:
		InitialsTimer -= DeltaSeconds;
		if (InitialsTimer <= 0.0)
		{
			ConfirmInitials(); // too slow: whatever was typed (usually nothing) is saved
		}
		break;

	case ERacketPhase::Results:
		if (bScreensaver)
		{
			ResultsTimer -= DeltaSeconds;
			if (ResultsTimer <= 0.0)
			{
				bChallenge = Settings.ScreensaverMode == "random" ? FMath::RandBool() : Settings.ScreensaverMode == "challenge";
				BeginRun();
			}
		}
		break;
	}
}

// ---- config.json, saved preferences, high-score file --------------------------------------------------

FString ARacketGameMode::FindConfigPath() const
{
	FString Explicit;
	if (FParse::Value(FCommandLine::Get(), TEXT("RacketConfig="), Explicit) && !Explicit.IsEmpty())
	{
		return FPaths::ConvertRelativePathToFull(Explicit);
	}

	// Next to the game: the packaged layout is <root>/Racket/Binaries/<platform>/, with config.json in <root>.
	const FString Base = FPlatformProcess::BaseDir();
	const FString Candidates[] =
	{
		FPaths::Combine(Base, TEXT("config.json")),
		FPaths::Combine(Base, TEXT("../../../config.json")),
		FPaths::Combine(FPaths::ProjectDir(), TEXT("config.json")),
		FPaths::Combine(FPaths::ProjectDir(), TEXT("../config.json")),
	};
	for (const FString& C : Candidates)
	{
		FString Full = FPaths::ConvertRelativePathToFull(C);
		FPaths::CollapseRelativeDirectories(Full);
		if (IFileManager::Get().FileExists(*Full))
		{
			return Full;
		}
	}
	return FString();
}

void ARacketGameMode::LoadConfig()
{
	ConfigPath = FindConfigPath();
	ConfigNoticeTimer = 12.0;
	if (ConfigPath.IsEmpty())
	{
		ConfigNotice = FString::Printf(TEXT("config.json not found: using built-in defaults.\nPut it next to the game (searched from %s)"), FPlatformProcess::BaseDir());
		UE_LOG(LogTemp, Warning, TEXT("Racket: %s"), *ConfigNotice);
		return;
	}

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *ConfigPath))
	{
		ConfigNotice = FString::Printf(TEXT("Could not read %s\nUsing built-in defaults."), *ConfigPath);
		UE_LOG(LogTemp, Warning, TEXT("Racket: %s"), *ConfigNotice);
		return;
	}

	std::string Warnings, Error;
	FRacketSettings Loaded = Settings;
	if (!ParseRacketSettings(ToStd(Text), Loaded, Warnings, Error))
	{
		ConfigNotice = FString::Printf(TEXT("IGNORED %s\nnot valid JSON: %s\nUsing built-in defaults."), *ConfigPath, *ToFString(Error));
		UE_LOG(LogTemp, Error, TEXT("Racket: %s"), *ConfigNotice);
		return;
	}
	Settings = Loaded;
	ConfigNotice = FString::Printf(TEXT("Loaded settings from %s"), *ConfigPath);
	UE_LOG(LogTemp, Log, TEXT("Racket: %s (startingBalls=%d, flippers=%s)"), *ConfigNotice, Settings.StartingBalls,
		Settings.FlippersEnabled ? TEXT("on") : TEXT("off"));
	if (!Warnings.empty())
	{
		TArray<FString> Lines;
		ToFString(Warnings).ParseIntoArrayLines(Lines);
		for (const FString& L : Lines)
		{
			ConfigNotice += TEXT("\n") + L;
			UE_LOG(LogTemp, Warning, TEXT("Racket config: %s"), *L);
		}
	}
}

void ARacketGameMode::ApplyDisplaySettings(APlayerController* PC)
{
	// The screensaver is always fullscreen at the desktop size; the launcher passes that on the command line.
	if (!bScreensaver)
	{
		PC->ConsoleCommand(FString::Printf(TEXT("r.SetRes %dx%d%s"), Settings.Width, Settings.Height,
			Settings.Fullscreen ? TEXT("f") : TEXT("w")));
	}
	PC->ConsoleCommand(FString::Printf(TEXT("r.VSync %d"), Settings.VSync ? 1 : 0));
	PC->ConsoleCommand(FString::Printf(TEXT("t.MaxFPS %d"), Settings.MaxFps));
}

// What the player last chose with the keys (sensitivity, mic mute, mode) is remembered in
// Saved/Config/<platform>/GameUserSettings.ini and overrides config.json's starting values.
void ARacketGameMode::LoadSavedPreferences()
{
	if (!GConfig)
	{
		return;
	}
	float S = Sensitivity;
	if (GConfig->GetFloat(PrefSection, TEXT("Sensitivity"), S, GGameUserSettingsIni) && std::isfinite(S))
	{
		Sensitivity = FMath::Clamp(S, 1.f, 200.f);
	}
	bool bMuted = bMicMuted;
	if (GConfig->GetBool(PrefSection, TEXT("MicMuted"), bMuted, GGameUserSettingsIni))
	{
		bMicMuted = bMuted;
	}
	FString Mode;
	if (GConfig->GetString(PrefSection, TEXT("Mode"), Mode, GGameUserSettingsIni))
	{
		bChallenge = Mode.Equals(TEXT("challenge"), ESearchCase::IgnoreCase);
	}
}

void ARacketGameMode::SavePreferences() const
{
	// The screensaver only reads the settings; it never changes them.
	if (!GConfig || bScreensaver)
	{
		return;
	}
	GConfig->SetFloat(PrefSection, TEXT("Sensitivity"), Sensitivity, GGameUserSettingsIni);
	GConfig->SetBool(PrefSection, TEXT("MicMuted"), bMicMuted, GGameUserSettingsIni);
	GConfig->SetString(PrefSection, TEXT("Mode"), bChallenge ? TEXT("challenge") : TEXT("infinite"), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

static FString ScoresFilePath()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Racket"), TEXT("TopScores.json"));
}

void ARacketGameMode::LoadScores()
{
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *ScoresFilePath()))
	{
		if (!Scores.FromJson(ToStd(Text)))
		{
			UE_LOG(LogTemp, Warning, TEXT("Racket: %s is not a valid score file; starting an empty table."), *ScoresFilePath());
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Racket: loaded %d top score(s) from %s"), static_cast<int32>(Scores.Entries.size()), *ScoresFilePath());
		}
	}
}

void ARacketGameMode::SaveScores() const
{
	const FString Path = ScoresFilePath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	if (!FFileHelper::SaveStringToFile(ToFString(Scores.ToJson()), *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("Racket: could not save %s"), *Path);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("Racket: saved %d top score(s) to %s"), static_cast<int32>(Scores.Entries.size()), *Path);
	}
}

// ---- runs, game modes, high scores ---------------------------------------------------------------------

void ARacketGameMode::BeginRun()
{
	Sim.Generate(static_cast<int32>(FPlatformTime::Cycles()));
	if (bChallenge)
	{
		Challenge.Start(Settings);
	}
	Phase = ERacketPhase::Playing;
	FinalScore = 0;
	HighlightRank = -1;
	ToastTimer = 0.0;
	Accumulator = 0.0;
}

void ARacketGameMode::Toast(const FString& Text)
{
	ToastText = Text;
	ToastTimer = 3.0;
}

// A run is ending (time up, or the player restarted / switched mode / quit). If the score makes the table the
// player types initials first; otherwise the follow-up happens straight away.
void ARacketGameMode::EndRun(EAfter After)
{
	FinalScore = Sim.Score;
	PendingAfter = After;
	if (!bScreensaver && Scores.Qualifies(FinalScore))
	{
		Phase = ERacketPhase::EnteringInitials;
		Initials.Empty();
		InitialsTimer = Settings.InitialsSeconds;
		HighlightRank = -1;
		return;
	}
	DoAfter(After);
}

void ARacketGameMode::ConfirmInitials()
{
	FScoreEntry E;
	E.Initials = ToStd(Initials);
	E.Score = FinalScore;
	E.Mode = bChallenge ? "challenge" : "infinite";
	E.Stamp = ToStd(FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M")));
	HighlightRank = Scores.Insert(E);
	SaveScores();
	Initials.Empty();
	DoAfter(PendingAfter);
}

void ARacketGameMode::DoAfter(EAfter After)
{
	switch (After)
	{
	case EAfter::Restart:
		BeginRun();
		break;
	case EAfter::Quit:
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			PC->ConsoleCommand(TEXT("quit"));
		}
		Phase = ERacketPhase::Playing;
		break;
	case EAfter::ToggleMode:
		bChallenge = !bChallenge;
		SavePreferences();
		BeginRun();
		break;
	case EAfter::ShowResults:
		Phase = ERacketPhase::Results;
		ResultsTimer = Settings.ScreensaverResultSeconds;
		break;
	}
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

// Typing initials: letters and digits (up to 3), Backspace deletes, Enter or Esc confirms.
void ARacketGameMode::HandleInitialsInput(APlayerController* PC)
{
	for (TCHAR C = TEXT('A'); C <= TEXT('Z'); ++C)
	{
		if (Initials.Len() < 3 && PC->WasInputKeyJustPressed(FKey(FName(*FString::Chr(C)))))
		{
			Initials.AppendChar(C);
		}
	}
	static const TCHAR* Digits[] = { TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"),
		TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine") };
	for (int32 d = 0; d < 10; ++d)
	{
		if (Initials.Len() < 3 && PC->WasInputKeyJustPressed(FKey(FName(Digits[d]))))
		{
			Initials.AppendChar(static_cast<TCHAR>(TEXT('0') + d));
		}
	}
	if (Initials.Len() > 0 && PC->WasInputKeyJustPressed(EKeys::BackSpace))
	{
		Initials.LeftChopInline(1);
	}
	if (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		ConfirmInitials();
	}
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

	if (Phase == ERacketPhase::EnteringInitials)
	{
		HandleInitialsInput(PC);
		return;
	}
	if (Phase == ERacketPhase::Results)
	{
		if (PC->WasInputKeyJustPressed(EKeys::R) || PC->WasInputKeyJustPressed(EKeys::Enter))
		{
			BeginRun();
		}
		else if (PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			PC->ConsoleCommand(TEXT("quit"));
		}
		return;
	}

	// ---- playing ----
	if (PC->WasInputKeyJustPressed(EKeys::R))
	{
		EndRun(EAfter::Restart);
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::G))
	{
		EndRun(EAfter::ToggleMode);
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		EndRun(EAfter::Quit);
		return;
	}

	// + adds a ball (up to maxBalls), - removes one (down to minBalls).
	if (PC->WasInputKeyJustPressed(EKeys::Equals) || PC->WasInputKeyJustPressed(EKeys::Add))
	{
		if (Sim.Balls.Num() < Settings.MaxBalls)
		{
			Sim.SpawnBallAtTop();
		}
	}
	if (PC->WasInputKeyJustPressed(EKeys::Hyphen) || PC->WasInputKeyJustPressed(EKeys::Subtract))
	{
		Sim.RemoveBall();
	}

	if (PC->WasInputKeyJustPressed(EKeys::M))
	{
		bMicMuted = !bMicMuted;
		SavePreferences();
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
			if (Field.X >= 0.0 && Field.X <= RacketConfig::FieldW &&
				Field.Y >= 0.0 && Field.Y <= RacketConfig::FieldH)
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
	return RacketAudio::ComposeDrive(bMicActive, LastSample, static_cast<double>(Sensitivity), bSpaceHeld, SynthPhase, Settings.NoiseGate);
}
