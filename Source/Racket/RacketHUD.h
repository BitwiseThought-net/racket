#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RacketHUD.generated.h"

/** Draws the entire sandbox with canvas primitives (lines, polygons, tiles, text). No assets. */
UCLASS()
class RACKET_API ARacketHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void FillRect(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color);
	void Label(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale);
	void LabelCentered(const FString& Text, float CenterX, float Y, const FLinearColor& Color, float Scale);
	float TextWidth(const FString& Text, float Scale);
	void DrawScorePanel(const class ARacketGameMode& GM, float X, float Y, float W, float MaxY, float U);
	void DrawOverlay(const class ARacketGameMode& GM, float TextScale);
};
