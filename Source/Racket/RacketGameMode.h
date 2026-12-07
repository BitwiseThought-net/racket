#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RacketSim.h"
#include "RacketGame.h"
#include "MicInput.h"
#include "RacketGameMode.generated.h"

/** What the game is doing right now. */
enum class ERacketPhase : uint8
{
	Playing,
	EnteringInitials, // a qualifying score: the player types up to 3 initials (blank if the time runs out)
	Results           // a finished Challenge: final score and the top-score list
};

/**
 * Owns the simulation and the microphone. Runs the fixed-step physics loop, turns audio
 * into the diaphragm drive signal, runs the game modes (Infinite / Challenge), the high-score table,
 * and handles keyboard/mouse input. ARacketHUD draws it. Settings come from config.json.
 */
UCLASS()
class RACKET_API ARacketGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARacketGameMode();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	const FRacketSim& GetSim() const { return Sim; }
	const FMicInput& GetMic() const { return Mic; }
	const FRacketSettings& GetSettings() const { return Settings; }

	bool IsMicRunning() const { return Mic.IsRunning(); }
	const FString& GetMicStatus() const { return MicStatus; }
	float GetSensitivity() const { return Sensitivity; }
	float GetMeterLevel() const { return MeterLevel; }
	float GetLastDrive() const { return static_cast<float>(LastDrive); }
	bool IsSimulatingSound() const { return bSpaceHeld; }
	bool IsMicMuted() const { return bMicMuted; }
	// True when launched as a screensaver (-screensaver): fullscreen, any input exits.
	bool IsScreensaver() const { return bScreensaver; }

	// Game mode / run state, for the HUD.
	bool IsChallenge() const { return bChallenge; }
	const FChallengeState& GetChallenge() const { return Challenge; }
	ERacketPhase GetPhase() const { return Phase; }
	const FTopScores& GetTopScores() const { return Scores; }
	int32 GetHighlightRank() const { return HighlightRank; }
	// The score on the panel (frozen once a run has ended).
	int32 GetDisplayScore() const { return Phase == ERacketPhase::Playing ? Sim.Score : FinalScore; }
	const FString& GetInitials() const { return Initials; }
	float GetInitialsSecondsLeft() const { return static_cast<float>(FMath::Max(0.0, InitialsTimer)); }
	// A short banner such as "LEVEL 2 CLEARED"; Alpha fades it out.
	// Which config.json was loaded (or why none was), shown on screen for the first seconds.
	const FString& GetConfigNotice() const { return ConfigNotice; }
	double GetConfigNoticeSeconds() const { return ConfigNoticeTimer; }
	const FString& GetToast() const { return ToastText; }
	float GetToastAlpha() const { return static_cast<float>(FMath::Clamp(ToastTimer, 0.0, 1.0)); }

	// The HUD reports how field coordinates map to the screen so mouse clicks can be converted.
	void SetViewTransform(double InScale, const FVector2D& InOffset)
	{
		ViewScale = InScale;
		ViewOffset = InOffset;
	}

private:
	enum class EAfter : uint8 { Restart, Quit, ToggleMode, ShowResults };

	void HandleInput(float DeltaSeconds);
	bool HandleScreensaverInput(class APlayerController* PC, float DeltaSeconds);
	void HandleInitialsInput(class APlayerController* PC);
	void LoadConfig();
	void ApplyDisplaySettings(class APlayerController* PC);
	void LoadSavedPreferences();
	void SavePreferences() const;
	void LoadScores();
	void SaveScores() const;
	FString FindConfigPath() const;

	void BeginRun();
	void EndRun(EAfter After);   // a run is over (or being abandoned): record the score if it qualifies, then do After
	void ConfirmInitials();
	void DoAfter(EAfter After);
	void Toast(const FString& Text);
	double NextDrive(double Dt);

	FRacketSim Sim;
	FMicInput Mic;
	FString MicStatus;
	FRacketSettings Settings;

	double Accumulator = 0.0;
	double LastDrive = 0.0;
	FDriveSample LastSample;
	float Sensitivity = 12.f;
	float MeterLevel = 0.f;

	bool bSpaceHeld = false;
	bool bMicMuted = false;     // M toggles; saved with the sensitivity
	bool bScreensaver = false;
	double SaverAge = 0.0;
	bool bHaveSaverMouse = false;
	FVector2D SaverMouseStart = FVector2D::ZeroVector;
	double SynthPhase = 0.0;

	// Game modes and high scores
	bool bChallenge = false;
	FChallengeState Challenge;
	ERacketPhase Phase = ERacketPhase::Playing;
	EAfter PendingAfter = EAfter::Restart;
	FTopScores Scores;
	int32 FinalScore = 0;
	int32 HighlightRank = -1;
	FString Initials;
	double InitialsTimer = 0.0;
	double ResultsTimer = 0.0;
	FString ToastText;
	double ToastTimer = 0.0;
	FString ConfigPath;
	FString ConfigNotice;
	double ConfigNoticeTimer = 0.0;
	void SaveScoresOnExit();

	double ViewScale = 1.0;
	FVector2D ViewOffset = FVector2D::ZeroVector;
};
