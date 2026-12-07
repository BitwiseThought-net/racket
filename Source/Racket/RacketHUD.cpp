#include "RacketHUD.h"
#include "RacketGameMode.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "CanvasItem.h"
#include "RenderResource.h"

using namespace RacketConfig;

namespace
{
	FLinearColor Col(const FRgb8& C, float A = 1.f)
	{
		return FLinearColor(C.R / 255.f, C.G / 255.f, C.B / 255.f, A);
	}

	FString MinSec(double Seconds)
	{
		const int32 T = FMath::Max(0, static_cast<int32>(FMath::CeilToDouble(Seconds)));
		return FString::Printf(TEXT("%d:%02d"), T / 60, T % 60);
	}
}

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

float ARacketHUD::TextWidth(const FString& Text, float Scale)
{
	float W = 0.f, H = 0.f;
	Canvas->TextSize(GEngine->GetMediumFont(), Text, W, H, Scale, Scale);
	return W;
}

void ARacketHUD::LabelCentered(const FString& Text, float CenterX, float Y, const FLinearColor& Color, float Scale)
{
	Label(Text, CenterX - TextWidth(Text, Scale) * 0.5f, Y, Color, Scale);
}

void ARacketHUD::DrawHUD()
{
	Super::DrawHUD();

	ARacketGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ARacketGameMode>() : nullptr;
	if (!GM || !Canvas)
	{
		return;
	}
	const FRacketSim& Sim = GM->GetSim();
	const FRacketSettings& St = GM->GetSettings();

	// Layout: [ status panel | playfield | top-score panel ]. The panels never overlap the field; the field is
	// scaled to whatever room is left between them.
	const double ScreenW = Canvas->SizeX;
	const double ScreenH = Canvas->SizeY;
	const bool bPanels = St.SidePanel || GM->IsChallenge();
	const double PanelW = bPanels ? FMath::Clamp(ScreenW * 0.22, 200.0, 340.0) : 0.0;
	const double AvailW = bPanels ? ScreenW - 2.0 * PanelW - 16.0 : ScreenW * 0.97;
	const double Scale = FMath::Max(0.05, FMath::Min(ScreenH * 0.97 / FieldH, AvailW / FieldW));
	const FVector2D Off((ScreenW - FieldW * Scale) * 0.5, (ScreenH - FieldH * Scale) * 0.5);
	GM->SetViewTransform(Scale, Off);
	const float U = static_cast<float>(FMath::Clamp(PanelW / 300.0, 0.6, 1.4)); // text scale inside the panels

	auto S = [&](const FVector2D& P) { return Off + P * Scale; };
	const float TextScale = static_cast<float>(FMath::Clamp(Scale * 1.15, 0.8, 1.6));
	const float FlashOn = St.FlashEffects ? 1.f : 0.f;

	// Background + playfield
	FillRect(FVector2D::ZeroVector, FVector2D(ScreenW, ScreenH), Col(St.Background));
	FillRect(S(FVector2D::ZeroVector), FVector2D(FieldW, FieldH) * Scale, Col(St.Playfield));
	const FLinearColor Frame = Col(St.Frame);
	const float FrameT = static_cast<float>(3.0 * Scale);
	Canvas->K2_DrawLine(S(FVector2D(0, 0)), S(FVector2D(FieldW, 0)), FrameT, Frame);
	Canvas->K2_DrawLine(S(FVector2D(0, 0)), S(FVector2D(0, FieldH)), FrameT, Frame);
	Canvas->K2_DrawLine(S(FVector2D(FieldW, 0)), S(FVector2D(FieldW, FieldH)), FrameT, Frame);
	Canvas->K2_DrawLine(S(FVector2D(0, FieldH)), S(FVector2D(FieldW, FieldH)), FrameT, Frame);

	// Cups (semicircular bowls) with score labels
	for (const FRacketCup& C : Sim.Cups)
	{
		const FLinearColor ColCup = FMath::Lerp(Col(St.Cup), FLinearColor::White, static_cast<float>(C.Flash) * FlashOn);
		const float T = static_cast<float>(C.Wall * Scale);
		FVector2D Prev = C.ArcPoint(0);
		for (int32 i = 1; i <= FRacketCup::ArcSegments; ++i)
		{
			const FVector2D Next = C.ArcPoint(i);
			Canvas->K2_DrawLine(S(Prev), S(Next), T, ColCup);
			Prev = Next;
		}

		const FString Txt = FString::FromInt(C.Score);
		float TW = 0.f, TH = 0.f;
		Canvas->TextSize(GEngine->GetMediumFont(), Txt, TW, TH, TextScale, TextScale);
		const FVector2D LabelPos = S(FVector2D(C.CenterX, C.TopY + C.Depth() * 0.5));
		Label(Txt, static_cast<float>(LabelPos.X) - TW * 0.5f, static_cast<float>(LabelPos.Y) - TH * 0.5f,
			Col(St.CupLabel, 0.55f + 0.45f * static_cast<float>(C.Flash) * FlashOn), TextScale);
	}

	// Pins
	for (const FRacketPin& P : Sim.Pins)
	{
		const FLinearColor ColPin = FMath::Lerp(Col(St.Pin), Col(St.PinFlash), static_cast<float>(P.Flash) * FlashOn);
		const float R = static_cast<float>(P.Radius * Scale);
		Canvas->K2_DrawPolygon(nullptr, S(P.Pos), FVector2D(R, R), 14, ColPin);
	}

	// Flippers
	for (const FRacketFlipper& F : Sim.Flippers)
	{
		const FLinearColor ColFlip = F.bActive ? Col(St.FlipperActive) : Col(St.Flipper);
		Canvas->K2_DrawLine(S(F.Pivot), S(F.Tip()), static_cast<float>(F.HalfThick * 2.0 * Scale), ColFlip);
		const float R = static_cast<float>(F.HalfThick * 1.3 * Scale);
		Canvas->K2_DrawPolygon(nullptr, S(F.Pivot), FVector2D(R, R), 12, ColFlip);
		Canvas->K2_DrawPolygon(nullptr, S(F.Tip()), FVector2D(F.HalfThick * Scale, F.HalfThick * Scale), 10, ColFlip);
	}

	// Diaphragm: faint "cone" lines down to the frame, then the flexing membrane itself.
	const double Dx = FieldW / (MembraneNodes - 1);
	FLinearColor ConeCol = Col(St.Diaphragm, 0.25f);
	for (int32 i = 1; i < MembraneNodes - 1; i += 2)
	{
		const FVector2D Top = S(FVector2D(i * Dx, MembraneY - Sim.MemY[i]));
		const FVector2D Bottom = S(FVector2D(i * Dx, FieldH - 4.0));
		Canvas->K2_DrawLine(Top, Bottom, 1.f, ConeCol);
	}
	for (int32 i = 0; i < MembraneNodes - 1; ++i)
	{
		const float Energy = static_cast<float>(FMath::Min(1.0, FMath::Abs(Sim.MemY[i]) / St.DiaphragmMaxFlex));
		const FLinearColor ColMem = FMath::Lerp(Col(St.Diaphragm), Col(St.DiaphragmHot), Energy);
		Canvas->K2_DrawLine(
			S(FVector2D(i * Dx, MembraneY - Sim.MemY[i])),
			S(FVector2D((i + 1) * Dx, MembraneY - Sim.MemY[i + 1])),
			static_cast<float>(6.0 * Scale), ColMem);
	}

	// Balls
	for (const FRacketBall& B : Sim.Balls)
	{
		const float R = static_cast<float>(B.Radius * Scale);
		// A caught ball fades out over its last third before it vanishes.
		const float Fade = B.bScored
			? static_cast<float>(FMath::Clamp((St.CaughtSeconds - B.ScoredAge) / (St.CaughtSeconds * 0.35), 0.0, 1.0))
			: 1.f;
		Canvas->K2_DrawPolygon(nullptr, S(B.Pos), FVector2D(R, R), 28, Col(St.Ball, Fade));
	}

	// Score popups
	if (St.ScorePopups)
	{
		for (const FScorePopup& P : Sim.Popups)
		{
			const float A = static_cast<float>(FMath::Clamp(1.4 - P.Age, 0.0, 1.0));
			const FVector2D Pos = S(P.Pos + FVector2D(0.0, -P.Age * 60.0));
			Label(FString::Printf(TEXT("+%d"), P.Score), static_cast<float>(Pos.X) - 14.f, static_cast<float>(Pos.Y),
				Col(St.Score, A), TextScale * 1.4f);
		}
	}

	// ---- Left panel: title, score (Challenge: SCORE / GOAL / TIME), mic status, keys ----
	const bool bScreensaver = GM->IsScreensaver();
	const float LeftW = static_cast<float>(PanelW) - 14.f;
	const float X = FMath::Max(8.f, static_cast<float>(Off.X) - static_cast<float>(PanelW));
	float Y = 24.f;
	const float Line = 24.f * U;

	if (bPanels)
	{
		if (St.SidePanel)
		{
			Label(TEXT("RACKET"), X, Y, Col(St.Title), U * 1.2f);
			Y += Line * 1.4f;
			Label(GM->IsChallenge() ? FString::Printf(TEXT("CHALLENGE  LEVEL %d"), GM->GetChallenge().Level) : FString(TEXT("INFINITE")),
				X, Y, Col(St.Text), U * 0.85f);
			Y += Line * 1.6f;
		}

		const float BigScale = U * 1.3f;
		Label(FString::Printf(TEXT("SCORE %d"), GM->GetDisplayScore()), X, Y, Col(St.Score), BigScale);
		Y += Line * 1.5f;
		if (GM->IsChallenge())
		{
			const FChallengeState& Ch = GM->GetChallenge();
			Label(FString::Printf(TEXT("GOAL  %d"), Ch.Target), X, Y, Col(St.Title), BigScale);
			Y += Line * 1.5f;
			const bool bHurry = Ch.TimeLeft < 10.0 && !Ch.bFinished;
			const FLinearColor TimeCol = bHurry ? FLinearColor(1.f, 0.4f, 0.35f, 1.f) : Col(St.Text);
			Label(FString::Printf(TEXT("TIME  %s"), *MinSec(Ch.TimeLeft)), X, Y, TimeCol, BigScale);
			Y += Line * 1.5f;
		}
		Y += Line * 0.6f;
	}

	if (St.SidePanel)
	{
		if (GM->IsMicMuted())
		{
			Label(TEXT("Mic: MUTED"), X, Y, FLinearColor(1.f, 0.8f, 0.35f, 1.f), U);
			Y += Line;
			Label(TEXT("Hold SPACE for sound"), X, Y, FLinearColor(1.f, 0.85f, 0.6f, 1.f), U * 0.85f);
		}
		else if (GM->IsMicRunning())
		{
			Label(FString::Printf(TEXT("Mic: ON  (%d Hz)"), GM->GetMic().GetSampleRate()), X, Y, FLinearColor(0.5f, 1.f, 0.6f, 1.f), U);
		}
		else
		{
			Label(TEXT("Mic: unavailable"), X, Y, FLinearColor(1.f, 0.5f, 0.45f, 1.f), U);
			Y += Line;
			Label(TEXT("Hold SPACE to simulate sound"), X, Y, FLinearColor(1.f, 0.75f, 0.6f, 1.f), U * 0.85f);
		}
		Y += Line * 1.3f;

		if (St.LevelMeter)
		{
			const float MeterW = LeftW, MeterH = 12.f * U;
			FillRect(FVector2D(X, Y), FVector2D(MeterW, MeterH), FLinearColor(0.12f, 0.13f, 0.16f, 1.f));
			const float Level = GM->IsSimulatingSound() ? FMath::Max(GM->GetMeterLevel(), 0.8f) : GM->GetMeterLevel();
			FillRect(FVector2D(X, Y), FVector2D(MeterW * Level, MeterH), FLinearColor(0.2f + 0.8f * Level, 0.9f - 0.5f * Level, 0.35f, 1.f));
			Y += Line * 1.1f;
		}
		Label(FString::Printf(TEXT("Sensitivity x%.1f"), GM->GetSensitivity()), X, Y, Col(St.Text), U * 0.9f);
		Y += Line;
		Label(FString::Printf(TEXT("Balls %d"), Sim.Balls.Num()), X, Y, Col(St.Text), U * 0.9f);
		Y += Line * 2.0f;

		if (!bScreensaver && St.KeyHelp)
		{
			const FLinearColor Dim = Col(St.Text);
			const float Small = U * 0.8f;
			Label(TEXT("SPACE   simulate sound"), X, Y, Dim, Small); Y += Line;
			Label(TEXT("M       mute / unmute mic"), X, Y, Dim, Small); Y += Line;
			Label(TEXT("UP/DOWN sensitivity"), X, Y, Dim, Small); Y += Line;
			Label(TEXT("+ / -   add / remove ball"), X, Y, Dim, Small); Y += Line;
			Label(TEXT("CLICK   drop ball"), X, Y, Dim, Small); Y += Line;
			Label(TEXT("G       Infinite / Challenge"), X, Y, Dim, Small); Y += Line;
			Label(TEXT("R       new game"), X, Y, Dim, Small); Y += Line;
			Label(TEXT("ESC     quit"), X, Y, Dim, Small);
		}

		// ---- Right panel: the top-score list (always visible beside the playfield) ----
		DrawScorePanel(*GM, static_cast<float>(Off.X + FieldW * Scale) + 14.f, 24.f, LeftW, static_cast<float>(ScreenH) - 24.f, U);
	}

	// What config.json was loaded (or why it was not), shown for the first seconds so a wrong or ignored file is obvious.
	if (GM->GetConfigNoticeSeconds() > 0.0 && !bScreensaver)
	{
		const FString& Note = GM->GetConfigNotice();
		TArray<FString> Lines;
		Note.ParseIntoArrayLines(Lines);
		float NY = static_cast<float>(ScreenH) - 20.f - Lines.Num() * 18.f * U;
		for (const FString& L : Lines)
		{
			Label(L, 12.f, NY, FLinearColor(1.f, 0.85f, 0.5f, 1.f), U * 0.75f);
			NY += 18.f * U;
		}
	}

	// ---- Toast ("LEVEL 2 - GOAL 750") ----
	if (GM->GetToastAlpha() > 0.f)
	{
		const float A = GM->GetToastAlpha();
		LabelCentered(GM->GetToast(), static_cast<float>(ScreenW * 0.5), static_cast<float>(ScreenH * 0.12), Col(St.Score, A), TextScale * 2.0f);
	}

	// ---- Overlays: initials entry, results, top-score list ----
	if (GM->GetPhase() != ERacketPhase::Playing)
	{
		DrawOverlay(*GM, TextScale);
	}
}

void ARacketHUD::DrawScorePanel(const ARacketGameMode& GM, float X, float Y, float W, float MaxY, float U)
{
	const FRacketSettings& St = GM.GetSettings();
	const float Line = 22.f * U;
	Label(TEXT("TOP SCORES"), X, Y, Col(St.Score), U * 1.2f);
	Y += Line * 1.7f;

	const FTopScores& T = GM.GetTopScores();
	if (T.Entries.empty())
	{
		Label(TEXT("no scores yet"), X, Y, Col(St.Text), U * 0.9f);
		return;
	}
	for (size_t i = 0; i < T.Entries.size(); ++i)
	{
		if (Y + Line * 2.f > MaxY)
		{
			break; // out of room: the rest still exist in the file
		}
		const FScoreEntry& E = T.Entries[i];
		const bool bMine = static_cast<int32>(i) == GM.GetHighlightRank();
		const FLinearColor C = bMine ? Col(St.Score) : Col(St.Text);
		const FString Who = E.Initials.empty() ? FString(TEXT("---")) : FString(UTF8_TO_TCHAR(E.Initials.c_str()));
		Label(FString::Printf(TEXT("%d. %s"), static_cast<int32>(i) + 1, *Who), X, Y, C, U * 0.95f);
		const FString Sc = FString::FromInt(E.Score);
		Label(Sc, X + W - TextWidth(Sc, U * 0.95f), Y, C, U * 0.95f);
		Y += Line;
		Label(FString::Printf(TEXT("%s  %s"), E.Mode == "challenge" ? TEXT("challenge") : TEXT("infinite"), *FString(UTF8_TO_TCHAR(E.Stamp.c_str()))),
			X + 14.f * U, Y, FMath::Lerp(C, FLinearColor(0.f, 0.f, 0.f, 1.f), 0.35f), U * 0.7f);
		Y += Line * 1.1f;
	}
}

void ARacketHUD::DrawOverlay(const ARacketGameMode& GM, float TextScale)
{
	const FRacketSettings& St = GM.GetSettings();
	const float W = static_cast<float>(Canvas->SizeX);
	const float H = static_cast<float>(Canvas->SizeY);
	const float CX = W * 0.5f;
	const float Line = 26.f * TextScale;

	FillRect(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.02f, 0.72f));

	float Y = H * 0.14f;
	const ERacketPhase Phase = GM.GetPhase();
	const bool bSaver = GM.IsScreensaver();

	if (Phase == ERacketPhase::EnteringInitials)
	{
		LabelCentered(TEXT("NEW HIGH SCORE!"), CX, Y, Col(St.Score), TextScale * 2.2f); Y += Line * 2.6f;
		LabelCentered(FString::Printf(TEXT("%d"), GM.GetDisplayScore()), CX, Y, Col(St.Title), TextScale * 2.6f); Y += Line * 3.2f;
		LabelCentered(TEXT("Type your initials"), CX, Y, Col(St.Text), TextScale * 1.1f); Y += Line * 1.6f;
		FString Slots;
		const FString& In = GM.GetInitials();
		for (int32 i = 0; i < 3; ++i)
		{
			Slots += i < In.Len() ? FString::Printf(TEXT("%c  "), In[i]) : FString(TEXT("_  "));
		}
		LabelCentered(Slots, CX, Y, FLinearColor::White, TextScale * 2.6f); Y += Line * 3.2f;
		LabelCentered(FString::Printf(TEXT("ENTER to save   -   left blank in %d s"), FMath::CeilToInt(GM.GetInitialsSecondsLeft())),
			CX, Y, Col(St.Text), TextScale * 0.95f);
		return;
	}

	if (Phase == ERacketPhase::Results)
	{
		LabelCentered(TEXT("TIME'S UP"), CX, Y, Col(St.Score), TextScale * 2.4f); Y += Line * 2.6f;
		LabelCentered(FString::Printf(TEXT("FINAL SCORE  %d   (level %d)"), GM.GetDisplayScore(), GM.GetChallenge().Level),
			CX, Y, Col(St.Title), TextScale * 1.5f); Y += Line * 3.0f;
	}
	else
	{
		LabelCentered(TEXT("TOP SCORES"), CX, Y, Col(St.Score), TextScale * 2.0f); Y += Line * 2.6f;
	}

	// The table: rank, initials, score, mode, time.
	const FTopScores& T = GM.GetTopScores();
	const float Small = TextScale * 1.0f;
	const float X0 = CX - 250.f * TextScale;
	if (T.Entries.empty())
	{
		LabelCentered(TEXT("no scores yet"), CX, Y, Col(St.Text), Small);
		Y += Line;
	}
	for (size_t i = 0; i < T.Entries.size(); ++i)
	{
		const FScoreEntry& E = T.Entries[i];
		const bool bMine = static_cast<int32>(i) == GM.GetHighlightRank();
		const FLinearColor C = bMine ? Col(St.Score) : Col(St.Text);
		Label(FString::Printf(TEXT("%d."), static_cast<int32>(i) + 1), X0, Y, C, Small);
		Label(E.Initials.empty() ? FString(TEXT("---")) : FString(UTF8_TO_TCHAR(E.Initials.c_str())), X0 + 50.f * TextScale, Y, C, Small);
		Label(FString::FromInt(E.Score), X0 + 130.f * TextScale, Y, C, Small);
		Label(E.Mode == "challenge" ? TEXT("CHALLENGE") : TEXT("INFINITE"), X0 + 240.f * TextScale, Y, C, Small * 0.85f);
		Label(FString(UTF8_TO_TCHAR(E.Stamp.c_str())), X0 + 350.f * TextScale, Y, C, Small * 0.85f);
		Y += Line;
	}

	Y += Line;
	if (!bSaver)
	{
		LabelCentered(Phase == ERacketPhase::Results ? TEXT("Press R or ENTER to play again   -   ESC to quit") : TEXT("Press T to close"),
			CX, Y, Col(St.Text), TextScale * 0.95f);
	}
}
