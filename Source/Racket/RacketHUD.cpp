#include "RacketHUD.h"
#include "RacketGameMode.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "CanvasItem.h"
#include "RenderResource.h"

using namespace PachinkoConfig;

void ARacketHUD::FillRect(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color)
{
	FCanvasTileItem Tile(Pos, GWhiteTexture, Size, Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

void ARacketHUD::Label(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale)
{
	Canvas->SetLinearDrawColor(Color);
	Canvas->DrawText(GEngine->GetMediumFont(), Text, X, Y, Scale, Scale);
}

void ARacketHUD::DrawHUD()
{
	Super::DrawHUD();

	ARacketGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ARacketGameMode>() : nullptr;
	if (!GM || !Canvas)
	{
		return;
	}
	const FPachinkoSim& Sim = GM->GetSim();

	// Fit the field into the window, centred, with a small margin.
	const double ScreenW = Canvas->SizeX;
	const double ScreenH = Canvas->SizeY;
	const double Scale = FMath::Max(0.05, FMath::Min(ScreenW * 0.97 / FieldW, ScreenH * 0.97 / FieldH));
	const FVector2D Off((ScreenW - FieldW * Scale) * 0.5, (ScreenH - FieldH * Scale) * 0.5);
	GM->SetViewTransform(Scale, Off);

	auto S = [&](const FVector2D& P) { return Off + P * Scale; };
	const float TextScale = static_cast<float>(FMath::Clamp(Scale * 1.15, 0.8, 1.6));

	// Background + playfield
	FillRect(FVector2D::ZeroVector, FVector2D(ScreenW, ScreenH), FLinearColor(0.015f, 0.016f, 0.02f, 1.f));
	FillRect(S(FVector2D::ZeroVector), FVector2D(FieldW, FieldH) * Scale, FLinearColor(0.045f, 0.05f, 0.065f, 1.f));
	const FLinearColor Frame(0.35f, 0.38f, 0.45f, 1.f);
	const float FrameT = static_cast<float>(3.0 * Scale);
	Canvas->K2_DrawLine(S(FVector2D(0, 0)), S(FVector2D(FieldW, 0)), FrameT, Frame);
	Canvas->K2_DrawLine(S(FVector2D(0, 0)), S(FVector2D(0, FieldH)), FrameT, Frame);
	Canvas->K2_DrawLine(S(FVector2D(FieldW, 0)), S(FVector2D(FieldW, FieldH)), FrameT, Frame);
	Canvas->K2_DrawLine(S(FVector2D(0, FieldH)), S(FVector2D(FieldW, FieldH)), FrameT, Frame);

	// Cups (semicircular bowls) with score labels
	for (const FPachinkoCup& C : Sim.Cups)
	{
		const FLinearColor Base(0.95f, 0.62f, 0.2f, 1.f);
		const FLinearColor Col = FMath::Lerp(Base, FLinearColor::White, static_cast<float>(C.Flash));
		const float T = static_cast<float>(C.Wall * Scale);
		FVector2D Prev = C.ArcPoint(0);
		for (int32 i = 1; i <= FPachinkoCup::ArcSegments; ++i)
		{
			const FVector2D Next = C.ArcPoint(i);
			Canvas->K2_DrawLine(S(Prev), S(Next), T, Col);
			Prev = Next;
		}

		const FString Txt = FString::FromInt(C.Score);
		float TW = 0.f, TH = 0.f;
		Canvas->TextSize(GEngine->GetMediumFont(), Txt, TW, TH, TextScale, TextScale);
		const FVector2D LabelPos = S(FVector2D(C.CenterX, C.TopY + C.Depth() * 0.5));
		Label(Txt, static_cast<float>(LabelPos.X) - TW * 0.5f, static_cast<float>(LabelPos.Y) - TH * 0.5f,
			FLinearColor(1.f, 0.85f, 0.55f, 0.55f + 0.45f * static_cast<float>(C.Flash)), TextScale);
	}

	// Pins
	for (const FPachinkoPin& P : Sim.Pins)
	{
		const FLinearColor Col = FMath::Lerp(FLinearColor(0.55f, 0.62f, 0.75f, 1.f), FLinearColor(1.f, 0.95f, 0.4f, 1.f), static_cast<float>(P.Flash));
		const float R = static_cast<float>(P.Radius * Scale);
		Canvas->K2_DrawPolygon(nullptr, S(P.Pos), FVector2D(R, R), 14, Col);
	}

	// Diaphragm: faint "cone" lines down to the frame, then the flexing membrane itself.
	const double Dx = FieldW / (MembraneNodes - 1);
	for (int32 i = 1; i < MembraneNodes - 1; i += 2)
	{
		const FVector2D Top = S(FVector2D(i * Dx, MembraneY - Sim.MemY[i]));
		const FVector2D Bottom = S(FVector2D(i * Dx, FieldH - 4.0));
		Canvas->K2_DrawLine(Top, Bottom, 1.f, FLinearColor(0.15f, 0.5f, 0.55f, 0.25f));
	}
	for (int32 i = 0; i < MembraneNodes - 1; ++i)
	{
		const float Energy = static_cast<float>(FMath::Min(1.0, FMath::Abs(Sim.MemY[i]) / MembraneMaxDisp));
		const FLinearColor Col = FMath::Lerp(FLinearColor(0.2f, 0.75f, 0.8f, 1.f), FLinearColor(0.9f, 1.f, 1.f, 1.f), Energy);
		Canvas->K2_DrawLine(
			S(FVector2D(i * Dx, MembraneY - Sim.MemY[i])),
			S(FVector2D((i + 1) * Dx, MembraneY - Sim.MemY[i + 1])),
			static_cast<float>(6.0 * Scale), Col);
	}

	// Balls
	for (const FPachinkoBall& B : Sim.Balls)
	{
		const float R = static_cast<float>(B.Radius * Scale);
		// A caught ball fades out over its last third before it vanishes.
		const float Fade = B.bScored
			? static_cast<float>(FMath::Clamp((CaughtLifetime - B.ScoredAge) / (CaughtLifetime * 0.35), 0.0, 1.0))
			: 1.f;
		Canvas->K2_DrawPolygon(nullptr, S(B.Pos), FVector2D(R, R), 28, FLinearColor(0.95f, 0.97f, 1.f, Fade));
	}

	// Score popups
	for (const FScorePopup& P : Sim.Popups)
	{
		const float A = static_cast<float>(FMath::Clamp(1.4 - P.Age, 0.0, 1.0));
		const FVector2D Pos = S(P.Pos + FVector2D(0.0, -P.Age * 60.0));
		Label(FString::Printf(TEXT("+%d"), P.Score), static_cast<float>(Pos.X) - 14.f, static_cast<float>(Pos.Y),
			FLinearColor(1.f, 0.9f, 0.4f, A), TextScale * 1.4f);
	}

	// Side panel
	const float X = 24.f;
	float Y = 24.f;
	const float Line = 24.f * TextScale;
	Label(TEXT("RACKET"), X, Y, FLinearColor(0.7f, 0.85f, 1.f, 1.f), TextScale * 1.2f); Y += Line * 1.8f;
	Label(FString::Printf(TEXT("SCORE  %d"), Sim.Score), X, Y, FLinearColor(1.f, 0.9f, 0.4f, 1.f), TextScale * 1.5f); Y += Line * 2.2f;

	if (GM->IsMicMuted())
	{
		Label(TEXT("Mic: MUTED"), X, Y, FLinearColor(1.f, 0.8f, 0.35f, 1.f), TextScale);
		Y += Line;
		Label(TEXT("Hold SPACE for sound  (M: unmute)"), X, Y, FLinearColor(1.f, 0.85f, 0.6f, 1.f), TextScale * 0.9f);
	}
	else if (GM->IsMicRunning())
	{
		Label(FString::Printf(TEXT("Mic: ON  (%d Hz)"), GM->GetMic().GetSampleRate()), X, Y, FLinearColor(0.5f, 1.f, 0.6f, 1.f), TextScale);
	}
	else
	{
		Label(TEXT("Mic: unavailable"), X, Y, FLinearColor(1.f, 0.5f, 0.45f, 1.f), TextScale);
		Y += Line;
		Label(TEXT("Hold SPACE to simulate sound"), X, Y, FLinearColor(1.f, 0.75f, 0.6f, 1.f), TextScale * 0.9f);
	}
	Y += Line * 1.3f;

	// Input level meter
	const float MeterW = 220.f * TextScale, MeterH = 12.f * TextScale;
	FillRect(FVector2D(X, Y), FVector2D(MeterW, MeterH), FLinearColor(0.12f, 0.13f, 0.16f, 1.f));
	const float Level = GM->IsSimulatingSound() ? FMath::Max(GM->GetMeterLevel(), 0.8f) : GM->GetMeterLevel();
	FillRect(FVector2D(X, Y), FVector2D(MeterW * Level, MeterH), FLinearColor(0.2f + 0.8f * Level, 0.9f - 0.5f * Level, 0.35f, 1.f));
	Y += Line * 1.1f;
	Label(FString::Printf(TEXT("Sensitivity x%.1f"), GM->GetSensitivity()), X, Y, FLinearColor(0.75f, 0.78f, 0.85f, 1.f), TextScale * 0.9f);
	Y += Line * 2.0f;

	if (GM->IsScreensaver())
	{
		return; // screensaver: score and mic only, no key help
	}

	const FLinearColor Dim(0.6f, 0.63f, 0.7f, 1.f);
	const float Small = TextScale * 0.85f;
	Label(TEXT("SPACE   simulate sound"), X, Y, Dim, Small); Y += Line;
	Label(TEXT("M       mute / unmute mic"), X, Y, Dim, Small); Y += Line;
	Label(TEXT("UP/DOWN sensitivity"), X, Y, Dim, Small); Y += Line;
	Label(TEXT("N / B   add ball"), X, Y, Dim, Small); Y += Line;
	Label(TEXT("CLICK   drop ball"), X, Y, Dim, Small); Y += Line;
	Label(TEXT("R       new random field"), X, Y, Dim, Small); Y += Line;
	Label(TEXT("ESC     quit"), X, Y, Dim, Small);
}
