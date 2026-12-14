#include "NocturneHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "NocturneHero.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace
{
	const FLinearColor Teal(0.16f, 0.93f, 0.8f, 1.f);
	const FLinearColor Bone(0.93f, 0.91f, 0.85f, 0.96f);
	const FLinearColor Dim(0.93f, 0.91f, 0.85f, 0.58f);
	const FLinearColor Faint(0.93f, 0.91f, 0.85f, 0.22f);
	const FLinearColor Amber(1.f, 0.66f, 0.26f, 1.f);
	const FLinearColor Ink(0.f, 0.f, 0.f, 0.55f);

	enum class EFace : uint8 { Display, Regular, Medium, Semi, Count };

	// One typeface file from the project's Fonts folder. If the file is missing the engine's own font stands in.
	struct FFace
	{
		const TCHAR* File;
		const TCHAR* Fallback;
		TSharedPtr<const FCompositeFont> Font;
		bool bTried = false;
	};
	FFace GFaces[static_cast<int32>(EFace::Count)] =
	{
		{ TEXT("Marcellus-Regular.ttf"), TEXT("Regular") },
		{ TEXT("BarlowCondensed-Regular.ttf"), TEXT("Regular") },
		{ TEXT("BarlowCondensed-Medium.ttf"), TEXT("Regular") },
		{ TEXT("BarlowCondensed-SemiBold.ttf"), TEXT("Bold") },
	};

	FSlateFontInfo Font(EFace Which, float Pixels)
	{
		FFace& Face = GFaces[static_cast<int32>(Which)];
		const float Points = FMath::Max(Pixels, 4.f) * 0.75f;      // Slate sizes are points at 96 dpi
		if (!Face.bTried)
		{
			Face.bTried = true;
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Fonts") / Face.File);
			if (FPlatformFileManager::Get().GetPlatformFile().FileExists(*Path))
			{
				Face.Font = MakeShared<FCompositeFont>(FName(Face.File), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			}
		}
		if (Face.Font.IsValid())
		{
			return FSlateFontInfo(Face.Font, Points, FName(Face.File));
		}
		return FCoreStyle::GetDefaultFontStyle(Face.Fallback, Points);
	}

	// A small typesetter over the canvas: sizes in pixels, tracking in ems, alignment, and a baseline to sit on.
	struct FSetter
	{
		UCanvas* Canvas = nullptr;
		const UFont* Carrier = nullptr;
		TSharedPtr<FSlateFontMeasure> Measure;
		float K = 1.f;      // HUD scale

		float Advance(const FString& Text, const FSlateFontInfo& Info) const
		{
			return static_cast<float>(Measure->Measure(Text, Info).X);
		}

		/** Design size to real pixels: scaled with the view, but small type is never allowed to shrink into mush. */
		float Real(float Pixels) const
		{
			return FMath::Max(Pixels * K, FMath::Min(Pixels, 11.5f));
		}

		float Width(const FString& Text, EFace Face, float Pixels, float Tracking = 0.f) const
		{
			const FSlateFontInfo Info = Font(Face, Real(Pixels));
			if (Tracking == 0.f)
			{
				return Advance(Text, Info);
			}
			float Total = 0.f;
			const float Gap = Tracking * Real(Pixels);
			for (int32 Index = 0; Index < Text.Len(); ++Index)
			{
				Total += Advance(Text.Mid(Index, 1), Info) + (Index + 1 < Text.Len() ? Gap : 0.f);
			}
			return Total;
		}

		void Glyphs(const FString& Text, float X, float Top, const FSlateFontInfo& Info, const FLinearColor& Color) const
		{
			FCanvasTextItem Item(FVector2D(X, Top), FText::FromString(Text), Info, Color);
			// The engine only draws a text item that also carries a font object, even when the typeface comes from Info.
			Item.Font = Carrier;
			Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.55f * Color.A), FVector2D(0.0, 1.5 * K));
			Item.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Item);
		}

		/** Align: -1 starts at X, 0 centres on X, 1 ends at X. Baseline is the line the letters stand on. Returns the width. */
		float Set(const FString& Text, float X, float Baseline, EFace Face, float Pixels, const FLinearColor& Color, float Tracking = 0.f, int32 Align = -1) const
		{
			if (Text.IsEmpty())
			{
				return 0.f;
			}
			const FSlateFontInfo Info = Font(Face, Real(Pixels));
			const float Total = Width(Text, Face, Pixels, Tracking);
			// Slate measures a line from its top; the baseline sits MaxHeight + Baseline (a negative number) below that.
			const float Top = Baseline - (static_cast<float>(Measure->GetMaxCharacterHeight(Info)) + static_cast<float>(Measure->GetBaseline(Info)));
			float Pen = Align < 0 ? X : (Align == 0 ? X - Total * 0.5f : X - Total);
			if (Tracking == 0.f)
			{
				Glyphs(Text, Pen, Top, Info, Color);
				return Total;
			}
			const float Gap = Tracking * Real(Pixels);
			for (int32 Index = 0; Index < Text.Len(); ++Index)
			{
				const FString One = Text.Mid(Index, 1);
				if (One != TEXT(" "))
				{
					Glyphs(One, Pen, Top, Info, Color);
				}
				Pen += Advance(One, Info) + Gap;
			}
			return Total;
		}
	};

	FLinearColor Faded(const FLinearColor& Colour, float Alpha)
	{
		return FLinearColor(Colour.R, Colour.G, Colour.B, Colour.A * Alpha);
	}

	FString Grouped(int32 Value)
	{
		// 12345 -> "12 345": a thin gap reads more quietly than a comma at this size.
		FString Digits = FString::FromInt(FMath::Abs(Value));
		for (int32 At = Digits.Len() - 3; At > 0; At -= 3)
		{
			Digits.InsertAt(At, TEXT(' '));
		}
		return Value < 0 ? TEXT("-") + Digits : Digits;
	}

	const TCHAR* StateName(const ANocturneHero* Hero)
	{
		if (Hero->IsTricking()) { return TEXT("TRICK"); }
		if (Hero->IsDiving()) { return TEXT("DIVING"); }
		switch (Hero->GetHeroState())
		{
		case EHeroState::Ground: return TEXT("ON FOOT");
		case EHeroState::Air: return TEXT("AIRBORNE");
		case EHeroState::Swing: return TEXT("SWINGING");
		case EHeroState::WallRun: return TEXT("WALL RUN");
		default: return TEXT("");
		}
	}
}

void ANocturneHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !GEngine || !FSlateApplication::IsInitialized())
	{
		return;
	}
	FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
	if (!Renderer)
	{
		return;
	}
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	const float CX = W * 0.5f;
	const float CY = H * 0.5f;

	// An empty runtime font: it satisfies the canvas, while every glyph still comes from the typefaces above.
	static TWeakObjectPtr<UFont> CarrierFont;
	if (!CarrierFont.IsValid())
	{
		UFont* Made = NewObject<UFont>(GetTransientPackage(), NAME_None, RF_Transient);
		Made->FontCacheType = EFontCacheType::Runtime;
		Made->AddToRoot();
		CarrierFont = Made;
	}

	FSetter T;
	T.Canvas = Canvas;
	T.Carrier = CarrierFont.Get();
	T.Measure = Renderer->GetFontMeasureService();
	T.K = FMath::Clamp(H / 1080.f, 0.62f, 3.f) * HudScale;
	const float K = T.K;
	const float Margin = 56.f * K;
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;

	const ANocturneHero* Hero = Cast<ANocturneHero>(GetOwningPawn());
	const float Open = Hero ? Hero->WardrobeAlpha() : 0.f;      // 0 playing .. 1 the wardrobe is up
	const bool bPlaying = Open < 0.5f;

	// Crosshair: four hairlines around an open centre.
	if (bPlaying)
	{
		const float In = 4.f * K, Out = 10.f * K;
		DrawLine(CX - Out, CY, CX - In, CY, Dim, 1.2f * K);
		DrawLine(CX + In, CY, CX + Out, CY, Dim, 1.2f * K);
		DrawLine(CX, CY - Out, CX, CY - In, Dim, 1.2f * K);
		DrawLine(CX, CY + In, CX, CY + Out, Dim, 1.2f * K);
	}
	if (!Hero)
	{
		return;
	}

	// Where the next line will stick.
	if (bPlaying && Hero->HasPreviewAnchor())
	{
		const FVector Screen = Project(Hero->GetPreviewAnchor());
		if (Screen.Z > 0.0)
		{
			const float X = static_cast<float>(Screen.X);
			const float Y = static_cast<float>(Screen.Y);
			const float S = 9.f * K;
			DrawLine(X, Y - S, X + S, Y, Teal, 1.6f * K);
			DrawLine(X + S, Y, X, Y + S, Teal, 1.6f * K);
			DrawLine(X, Y + S, X - S, Y, Teal, 1.6f * K);
			DrawLine(X - S, Y, X, Y - S, Teal, 1.6f * K);
		}
	}
	else if (bPlaying && Hero->MissedAnchor())
	{
		T.Set(TEXT("NOTHING TO SWING FROM"), CX, CY + 46.f * K, EFace::Medium, 15.f, Amber, 0.2f, 0);
	}

	// ---- top left: where you are
	T.Set(FString(Hero->GetDistrictName()).ToUpper(), Margin, Margin + 26.f * K, EFace::Display, 30.f, Bone, 0.14f);
	DrawRect(Teal, Margin, Margin + 42.f * K, 44.f * K, FMath::Max(1.f, 1.5f * K));
	T.Set(FString(Hero->GetWeatherName()).ToUpper(), Margin, Margin + 46.f * K + T.Real(14.f) * 1.6f, EFace::Medium, 14.f, Dim, 0.26f);

	// ---- bottom left: speed
	const float Speed = Hero->GetSpeed();
	ShownSpeed = FMath::FInterpTo(ShownSpeed, Speed * 0.036f, Dt, 14.f);
	const float Base = H - Margin - 54.f * K;
	const float FigureWidth = T.Set(FString::FromInt(FMath::RoundToInt(ShownSpeed)), Margin - 2.f * K, Base, EFace::Semi, 84.f, Bone);
	T.Set(TEXT("KM/H"), Margin + FigureWidth + 10.f * K, Base, EFace::Medium, 14.f, Dim, 0.26f);

	// A hairline gauge to 400 km/h with a tick every hundred.
	const float Gauge = 300.f * K;
	const float GaugeY = Base + 16.f * K;
	const float Fill = FMath::Clamp(ShownSpeed / 400.f, 0.f, 1.f);
	DrawRect(Faint, Margin, GaugeY, Gauge, FMath::Max(1.f, 1.5f * K));
	DrawRect(ShownSpeed > 300.f ? Amber : Teal, Margin, GaugeY - 0.5f * K, Gauge * Fill, FMath::Max(2.f, 2.5f * K));
	for (int32 Tick = 0; Tick <= 4; ++Tick)
	{
		DrawRect(Dim, Margin + Gauge * Tick / 4.f - 0.5f, GaugeY + 4.f * K, FMath::Max(1.f, K), 5.f * K);
	}
	T.Set(StateName(Hero), Margin, GaugeY + 34.f * K, EFace::Medium, 14.f, Dim, 0.26f);

	// Banked momentum: three small lozenges at the end of the gauge.
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const float PipX = Margin + Gauge - (3 - Index) * 22.f * K + 6.f * K;
		DrawRect(Index < Hero->GetMomentum() ? Amber : Faint, PipX, GaugeY + 25.f * K, 16.f * K, 4.f * K);
	}

	// ---- top right: style
	ShownScore = FMath::FInterpTo(ShownScore, static_cast<float>(Hero->GetStyleScore()), Dt, 9.f);
	const float Right = W - Margin;
	T.Set(TEXT("STYLE"), Right, Margin + 12.f * K, EFace::Medium, 14.f, Dim, 0.3f, 1);
	T.Set(Grouped(FMath::RoundToInt(ShownScore)), Right, Margin + 56.f * K, EFace::Semi, 44.f, Bone, 0.02f, 1);
	if (Hero->GetCombo() > 0)
	{
		T.Set(FString::Printf(TEXT("×%d COMBO"), Hero->GetCombo() + 1), Right, Margin + 80.f * K, EFace::Semi, 18.f, Teal, 0.18f, 1);
	}

	// ---- centre: trick names and other call-outs, rising a little as they fade
	const float Alpha = bPlaying ? Hero->GetCalloutAlpha() : 0.f;
	if (Alpha > 0.f)
	{
		const float Rise = (1.f - Alpha) * 10.f * K;
		T.Set(Hero->GetCallout(), CX, CY - 170.f * K - Rise, EFace::Display, 34.f, FLinearColor(Teal.R, Teal.G, Teal.B, Alpha), 0.2f, 0);
	}

	// ---- bottom right: controls (H hides them), set as a two-column table
	if (Hero->ShowHelp() && bPlaying)
	{
		struct FRow { const TCHAR* Key; const TCHAR* Does; };
		static const FRow Rows[] =
		{
			{ TEXT("W A S D"), TEXT("Move") },
			{ TEXT("MOUSE"), TEXT("Look") },
			{ TEXT("SPACE"), TEXT("Jump, or boost out of a swing") },
			{ TEXT("RIGHT MOUSE"), TEXT("Swing. Keep holding to chain") },
			{ TEXT("LEFT MOUSE"), TEXT("Trick key (or F). Hold to keep turning") },
			{ TEXT("+ W / S"), TEXT("Front flip, back flip") },
			{ TEXT("+ A / D"), TEXT("Twists. No direction: starfall") },
			{ TEXT("CTRL"), TEXT("Dive") },
			{ TEXT("C"), TEXT("Wardrobe: change skin") },
			{ TEXT("R   N   H"), TEXT("Reset, next weather, hide this") },
		};
		const float Leading = 23.f * K;
		const float Column = Right - 300.f * K;
		float Line = H - Margin - (UE_ARRAY_COUNT(Rows) - 1) * Leading;
		T.Set(TEXT("CONTROLS"), Column, Line - Leading - 10.f * K, EFace::Medium, 13.f, Dim, 0.3f);
		DrawRect(Faint, Column - 132.f * K, Line - Leading - 2.f * K, 432.f * K, FMath::Max(1.f, K));
		for (const FRow& Row : Rows)
		{
			T.Set(Row.Key, Column - 18.f * K, Line, EFace::Semi, 14.f, FLinearColor(Teal.R, Teal.G, Teal.B, 0.85f), 0.16f, 1);
			T.Set(Row.Does, Column, Line, EFace::Regular, 16.f, Dim, 0.02f);
			Line += Leading;
		}
	}

	// ---- the wardrobe: the skin's name, what it is, and the whole rack as swatches
	if (Open > 0.01f)
	{
		const int32 Count = ANocturneHero::NumSkins();
		const int32 Worn = Hero->GetSkin();
		const float Top = H - 268.f * K + (1.f - Open) * 40.f * K;       // slides up as it opens
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.8f * Open), 0.f, Top, W, H - Top);
		DrawRect(Faded(Teal, 0.9f * Open), 0.f, Top, W, FMath::Max(1.f, 1.5f * K));

		T.Set(TEXT("WARDROBE"), CX, Top + 36.f * K, EFace::Medium, 13.f, Faded(Dim, Open), 0.36f, 0);
		T.Set(FString(ANocturneHero::SkinName(Worn)).ToUpper(), CX, Top + 88.f * K, EFace::Display, 42.f, Faded(Bone, Open), 0.16f, 0);
		T.Set(ANocturneHero::SkinNote(Worn), CX, Top + 118.f * K, EFace::Regular, 18.f, Faded(Dim, Open), 0.02f, 0);

		// One chip a skin: suit over jacket over lamp colour. The one being worn stands proud with a teal frame.
		const float ChipW = 54.f * K, ChipH = 34.f * K, Gap = 14.f * K;
		const float RackW = Count * ChipW + (Count - 1) * Gap;
		const float RackY = Top + 148.f * K;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FLinearColor Suit, Coat, Glow;
			ANocturneHero::SkinColours(Index, Suit, Coat, Glow);
			const bool bWorn = Index == Worn;
			const float X = CX - RackW * 0.5f + Index * (ChipW + Gap);
			const float Y = RackY - (bWorn ? 6.f * K : 0.f);
			const float Show = Open * (bWorn ? 1.f : 0.7f);
			Suit.A = Coat.A = Glow.A = Show;
			DrawRect(Suit, X, Y, ChipW, ChipH * 0.56f);
			DrawRect(Coat, X, Y + ChipH * 0.56f, ChipW, ChipH * 0.3f);
			DrawRect(Glow, X, Y + ChipH * 0.86f, ChipW, ChipH * 0.14f);
			const FLinearColor Frame = bWorn ? Faded(Teal, Open) : Faded(Faint, Open);
			const float Edge = bWorn ? FMath::Max(2.f, 2.f * K) : FMath::Max(1.f, K);
			const float Pad = bWorn ? 4.f * K : 0.f;
			DrawRect(Frame, X - Pad, Y - Pad, ChipW + 2.f * Pad, Edge);
			DrawRect(Frame, X - Pad, Y + ChipH + Pad - Edge, ChipW + 2.f * Pad, Edge);
			DrawRect(Frame, X - Pad, Y - Pad, Edge, ChipH + 2.f * Pad);
			DrawRect(Frame, X + ChipW + Pad - Edge, Y - Pad, Edge, ChipH + 2.f * Pad);
		}
		T.Set(FString::Printf(TEXT("%s     %02d / %02d"), ANocturneHero::SkinStyle(Worn), Worn + 1, Count), CX, RackY + ChipH + 30.f * K, EFace::Medium, 13.f,
			Faded(Teal, 0.9f * Open), 0.3f, 0);
		T.Set(TEXT("A / D  OR THE MOUSE BUTTONS  TO CHANGE          C  OR  SPACE  WHEN DONE"), CX, H - 26.f * K, EFace::Medium, 12.f, Faded(Dim, 0.85f * Open), 0.24f, 0);
	}
}
