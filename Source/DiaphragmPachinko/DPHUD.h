#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "DPHUD.generated.h"

/** Draws the entire sandbox with canvas primitives (lines, polygons, tiles, text). No assets. */
UCLASS()
class DIAPHRAGMPACHINKO_API ADPHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void FillRect(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color);
	void Label(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale);
};
