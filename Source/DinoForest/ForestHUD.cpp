#include "ForestHUD.h"

#include "Beetle.h"
#include "Chicks.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "ForestGameMode.h"
#include "ForestPlayerController.h"
#include "ForestSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Dinosaur.h"
#include "FeatheredDinosaur.h"
#include "Flyers.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "Forest"

namespace
{
	const FLinearColor Amber(1.f, 0.62f, 0.2f);
	const FLinearColor Leaf(0.62f, 0.9f, 0.4f);
	constexpr float UnitsPerMetre = 500.f;       // the world is five times life size
}

void AForestHUD::Say(const FText& Text, float X, float Y, float Size, float Align, const FLinearColor& Colour)
{
	const float Scale = Canvas->SizeY / 1080.f;
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FMath::RoundToInt(Size * Scale));
	FCanvasTextItem Item(FVector2D::ZeroVector, Text, Font, Colour);
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.7f), FVector2D(1.5f, 1.5f) * Scale);
	const FVector2D Extent = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
	Canvas->DrawItem(Item, FVector2D(Canvas->SizeX * X - Extent.X * Align, Canvas->SizeY * Y - Extent.Y * 0.5f));
}

void AForestHUD::Mark(const FVector& Place, const FLinearColor& Colour)
{
	FVector Eye;
	FRotator Turn;
	PlayerOwner->GetPlayerViewPoint(Eye, Turn);
	const FVector Local = Turn.UnrotateVector(Place - Eye);
	const float Side = Canvas->SizeY * 0.06f;
	FVector2D At;
	const FVector Screen = Canvas->Project(Place);
	if (Local.X > 0.f && Screen.X > Side && Screen.X < Canvas->SizeX - Side && Screen.Y > Side && Screen.Y < Canvas->SizeY - Side)
	{
		At = FVector2D(Screen);
	}
	else
	{
		// Out of sight: at the edge of the screen, on the side to turn to.
		const FVector2D Way = FVector2D(Local.Y, -Local.Z).GetSafeNormal();
		const FVector2D Half(Canvas->SizeX * 0.5f - Side, Canvas->SizeY * 0.5f - Side);
		const float Reach = FMath::Min(Half.X / FMath::Max(FMath::Abs(Way.X), 0.001f), Half.Y / FMath::Max(FMath::Abs(Way.Y), 0.001f));
		At = FVector2D(Canvas->SizeX, Canvas->SizeY) * 0.5f + Way * Reach;
	}
	const float Dot = Canvas->SizeY * 0.006f;
	Canvas->K2_DrawPolygon(nullptr, At, FVector2D(Dot, Dot), 20, Colour);
	FNumberFormattingOptions OneDigit;
	OneDigit.SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
	Say(FText::Format(LOCTEXT("Metres", "{0} m"), FText::AsNumber(Local.Size() / UnitsPerMetre, &OneDigit)),
		At.X / Canvas->SizeX, At.Y / Canvas->SizeY + 0.025f, 15.f, 0.5f, Colour);
}

void AForestHUD::DrawHUD()
{
	Super::DrawHUD();
	const AForestGameMode* Game = GetWorld()->GetAuthGameMode<AForestGameMode>();
	const AFeatheredDinosaur* Player = Cast<AFeatheredDinosaur>(GetOwningPawn());
	if (!Game || !Player || !Canvas)
	{
		return;
	}

	const AForestPlayerController* Controller = Cast<AForestPlayerController>(PlayerOwner);
	const bool bMenu = Controller && Controller->IsMenuOpen();
	const UForestSettings* Settings = UForestSettings::Get();
	if (Settings && Settings->bShowFrameRate)
	{
		Frame = FMath::Lerp(Frame, float(FApp::GetDeltaTime()), 0.05f);
		Say(FText::AsNumber(FMath::RoundToInt(1.f / FMath::Max(Frame, 0.001f))), 0.98f, 0.04f, 18.f, 1.f, Leaf);
	}
	if (bMenu)
	{
		return;
	}

	if (Game->IsHome())
	{
		if (Game->GetTimeAtHome() < 1.5f)
		{
			return;
		}
		const auto Clock = [](float Time)
		{
			const int32 Seconds = FMath::RoundToInt(Time);
			return FText::FromString(FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60));
		};
		Say(LOCTEXT("Home", "The chicks are full"), 0.5f, 0.13f, 52.f, 0.5f, Amber);
		Say(FText::Format(LOCTEXT("Result", "All {0} beetles in {1}     Best {2}"), Game->GetTotal(), Clock(Game->GetSeconds()), Clock(Game->GetBestSeconds())), 0.5f, 0.21f, 26.f, 0.5f);
		Say(LOCTEXT("Again", "R  Play again     Esc  Menu"), 0.5f, 0.88f, 20.f, 0.5f);
		return;
	}

	Say(FText::Format(LOCTEXT("Count", "Beetles  {0} / {1}"), Game->GetFound(), Game->GetTotal()), 0.03f, 0.05f, 24.f, 0.f, Amber);
	if (Game->GetFound() >= Game->GetTotal() && Game->GetNest())
	{
		Say(LOCTEXT("GoHome", "Bring them to your chicks, up in the giant tree"), 0.03f, 0.09f, 18.f, 0.f, Leaf);
		Mark(Game->GetNest()->GetActorLocation(), Leaf);
	}
	else if (Player->IsSniffing())
	{
		for (TActorIterator<ABeetle> It(GetWorld()); It; ++It)
		{
			Mark(It->GetActorLocation(), Amber);
		}
	}
	if (Game->GetSeconds() < 14.f)
	{
		Say(LOCTEXT("Keys1", "WASD run     Mouse look     Shift sprint     Space jump     E find beetles     R restart     Esc menu and mouse"), 0.5f, 0.86f, 20.f, 0.5f);
		Say(LOCTEXT("Keys2", "In the air: hold Space to glide, press it to beat the wings     Run against a tree or the giant to climb     C let go"), 0.5f, 0.90f, 20.f, 0.5f);
		return;
	}

	// The hunter: what to do is said twice, afterwards only whether it has lost the player.
	for (TActorIterator<AFlyers> It(GetWorld()); It; ++It)
	{
		if (It->IsHunting())
		{
			if (!It->CanSee())
			{
				Say(LOCTEXT("Hidden", "Hidden"), 0.5f, 0.86f, 22.f, 0.5f, Leaf);
			}
			else if (It->GetHunts() < 3)
			{
				Say(LOCTEXT("Hunter", "A shadow! Hide under a fern, behind a tree or beside one of the giants"), 0.5f, 0.86f, 22.f, 0.5f, Amber);
			}
			return;
		}
	}

	// Said when it is of use, until the player has done it.
	bHasRidden |= Player->IsOnGiant();
	if (Player->ShouldLearnToFly())
	{
		Say(LOCTEXT("Fly", "Hold Space to glide     Press it again to beat your wings"), 0.5f, 0.86f, 22.f, 0.5f);
	}
	else if (!bHasRidden)
	{
		for (TActorIterator<ADinosaur> It(GetWorld()); It; ++It)
		{
			if (!It->bFarAway && FVector::Dist2D(It->GetActorLocation(), Player->GetActorLocation()) < 2600.f)
			{
				Say(LOCTEXT("Ride", "Run against a leg to climb it"), 0.5f, 0.86f, 22.f, 0.5f);
				break;
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
