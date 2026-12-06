#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PachinkoSim.h"
#include "MicInput.h"
#include "RacketGameMode.generated.h"

/**
 * Owns the simulation and the microphone. Runs the fixed-step physics loop, turns audio
 * into the diaphragm drive signal, and handles keyboard/mouse input. ARacketHUD draws it.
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

	const FPachinkoSim& GetSim() const { return Sim; }
	const FMicInput& GetMic() const { return Mic; }

	bool IsMicRunning() const { return Mic.IsRunning(); }
	const FString& GetMicStatus() const { return MicStatus; }
	float GetSensitivity() const { return Sensitivity; }
	float GetMeterLevel() const { return MeterLevel; }
	float GetLastDrive() const { return static_cast<float>(LastDrive); }
	bool IsSimulatingSound() const { return bSpaceHeld; }
	bool IsMicMuted() const { return bMicMuted; }
	// True when launched as a screensaver (-screensaver): fullscreen, any input exits.
	bool IsScreensaver() const { return bScreensaver; }

	// The HUD reports how field coordinates map to the screen so mouse clicks can be converted.
	void SetViewTransform(double InScale, const FVector2D& InOffset)
	{
		ViewScale = InScale;
		ViewOffset = InOffset;
	}

private:
	void HandleInput(float DeltaSeconds);
	bool HandleScreensaverInput(class APlayerController* PC, float DeltaSeconds);
	void LoadSettings();
	void SaveSettings() const;
	double NextDrive(double Dt);

	FPachinkoSim Sim;
	FMicInput Mic;
	FString MicStatus;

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

	double ViewScale = 1.0;
	FVector2D ViewOffset = FVector2D::ZeroVector;
};
