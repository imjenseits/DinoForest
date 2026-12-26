#include "ForestGameMode.h"

#include "Beetle.h"
#include "Chicks.h"
#include "Dinosaur.h"
#include "EngineUtils.h"
#include "ForestHUD.h"
#include "ForestPlayerController.h"
#include "ForestSettings.h"
#include "Misc/App.h"
#include "Kismet/GameplayStatics.h"
#include "FeatheredDinosaur.h"

namespace
{
	constexpr float HomeReach = 300.f;           // so near to the nest counts as home
}

AForestGameMode::AForestGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AFeatheredDinosaur::StaticClass();
	PlayerControllerClass = AForestPlayerController::StaticClass();
	HUDClass = AForestHUD::StaticClass();
}

void AForestGameMode::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ABeetle> It(GetWorld()); It; ++It)
	{
		++Total;
	}
	Chicks = Cast<AChicks>(UGameplayStatics::GetActorOfClass(this, AChicks::StaticClass()));
}

void AForestGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AForestPlayerController* Controller = Cast<AForestPlayerController>(GetWorld()->GetFirstPlayerController());
	if (bHome)
	{
		TimeAtHome += DeltaSeconds;
		return;
	}
	if (Controller && Controller->IsAtStart())
	{
		return;
	}
	AFeatheredDinosaur* Player = Cast<AFeatheredDinosaur>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bFood = Found > Brought;
	if (!Chicks || !Player || !Player->IsAwake())
	{
		return;
	}
	Seconds += FApp::GetDeltaTime();
	Chicks->SetHungry(bFood);
	// At home it gives one after the other, by itself.
	const float Away = FVector::Dist(Player->GetActorLocation(), Chicks->GetActorLocation());
	const bool bNear = Away < HomeReach;
	const FVector Taker = Chicks->Beak();
	if (bWasSitting && !Player->IsSitting())
	{
		bStoodUp = true;
	}
	bWasSitting = Player->IsSitting();
	if (Away > HomeReach + 60.f)
	{
		bStoodUp = false;
		InARow = 0;
	}
	FVector Seat;
	if (bFood && bNear && !bStoodUp && !bGiving && !Player->IsSitting() && !Player->IsBusy() && !Player->IsInAir() && FindSeat(Player, Seat))
	{
		Player->Sit(Seat, Chicks->Middle(), Chicks->GetActorLocation());
	}
	// Only from the seat: standing among them the player sees nothing but down.
	const bool bReady = bNear && Player->IsSeated();
	if (bGiving)
	{
		bGiving = Player->FollowBeak(Taker);
		if (!bGiving)
		{
			Pause = InARow < 3 ? 0.12f : 0.03f;
		}
	}
	else if ((Pause -= DeltaSeconds) < 0.f && bFood && bReady && !Player->IsBusy())
	{
		Player->OnGiven = [this](const FTransform& Thing) { Given(Thing); };
		// The first ones take their time, a mouth full of them goes quicker and quicker.
		Player->Feed(Taker, FMath::Clamp((InARow++ - 1) / 4.f, 0.f, 1.f));
		bGiving = true;
	}
}

void AForestGameMode::Drop(FVector Knockback)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || Found <= Brought || bGiving)
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DropBeetle), true, Player);
	for (TActorIterator<ADinosaur> It(GetWorld()); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}
	const FVector From = Player->GetActorLocation();
	const float Radius = Player->GetSimpleCollisionRadius();
	const FCollisionShape Ball = FCollisionShape::MakeSphere(Radius);
	const float Angle = FMath::FRandRange(0.f, 360.f);
	// A tree against the boundary can leave just a narrow gap. Visit all 72 headings, five degrees apart.
	for (int32 Try = 0; Try < 80; ++Try)
	{
		// In the last eight tests skim each wall in both directions. The gap
		// beside a trunk can be narrower than the spacing of the random headings.
		const bool bAlongWall = Try >= 72;
		const float Yaw = bAlongWall ? ((Try - 72) / 2) * 90.f + (Try % 2 ? -5.f : 5.f) : Angle + Try * 145.f;
		const FVector Direction = FRotator(0.f, Yaw, 0.f).Vector();
		// In a corner every safe heading can point inward. Keep the beetle clear
		// of the player's path by distance instead of excluding a whole quadrant.
		const double Forward = Direction | Knockback;
		const FVector Offset = Direction * (bAlongWall || Forward > 0.7 ? 520.f : FMath::FRandRange(330.f, 520.f));
		if (Forward > 0. && FMath::Abs(Offset.X * Knockback.Y - Offset.Y * Knockback.X) < 200.f)
		{
			continue;
		}
		const FVector Over = From + Offset;
		const double Clearance = ABeetle::ForestEdge - FMath::Max(FMath::Abs(Over.X), FMath::Abs(Over.Y));
		// If a trunk pins the player against a wall, the only way out can run along it.
		// Keep a full player diameter clear; prefer more space whenever possible.
		if (Clearance < (bAlongWall ? 2.f * Radius : 150.f))
		{
			continue;
		}
		const FVector Peak = Over + FVector(0.f, 0.f, 120.f);
		if (GetWorld()->SweepTestByChannel(From, Peak, FQuat::Identity, ECC_Pawn, Ball, Params))
		{
			continue;
		}
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Peak, FVector(Over.X, Over.Y, -10000.f), ECC_Pawn, Params) &&
			!Hit.bStartPenetrating && Hit.ImpactNormal.Z > 0.75f && Hit.GetComponent()->Mobility == EComponentMobility::Static)
		{
			const FVector Landing = Hit.ImpactPoint + Hit.ImpactNormal * (Radius + 2.f);
			if (GetWorld()->SweepTestByChannel(Peak, Landing, FQuat::Identity, ECC_Pawn, Ball, Params) ||
				GetWorld()->OverlapBlockingTestByChannel(Landing, FQuat::Identity, ECC_Pawn, Ball, Params))
			{
				continue;
			}
			if (GetWorld()->SpawnActor<ABeetle>(ABeetle::StaticClass(), Hit.ImpactPoint + FVector(0.f, 0.f, 7.f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f)))
			{
				--Found;
			}
			return;
		}
	}
}

bool AForestGameMode::FindSeat(const AFeatheredDinosaur* Player, FVector& Out) const
{
	const FCollisionShape Ball = FCollisionShape::MakeSphere(Player->GetSimpleCollisionRadius());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NestSeat), false, Player);
	const FVector Centre = Chicks->GetActorLocation();
	for (const float Angle : { 0.f, 25.f, -25.f, 50.f, -50.f })
	{
		const FVector Over = Centre + Chicks->GetActorRotation().RotateVector(FRotator(0.f, Angle, 0.f).RotateVector(FVector(215.f, 0.f, 0.f)));
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Over + FVector(0.f, 0.f, 190.f), Over - FVector(0.f, 0.f, 90.f), FQuat::Identity, ECC_Pawn, Ball, Params) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > 0.4f)
		{
			Out = Hit.Location + FVector(0.f, 0.f, 1.f);
			return true;
		}
	}
	return false;
}

void AForestGameMode::Given(const FTransform& Thing)
{
	if (!bGiving || Brought >= Found)
	{
		return;
	}
	++Brought;
	Chicks->Swallow(Thing);
	bHome = Total > 0 && Brought >= Total;
	if (bHome)
	{
		Chicks->SetHungry(false);
		BestSeconds = Seconds;
		if (UForestSettings* Settings = UForestSettings::Get())
		{
			if (Settings->BestSeconds > 0 && Settings->BestSeconds <= Seconds)
			{
				BestSeconds = Settings->BestSeconds;
			}
			else if (!GIsEditor && !FApp::IsUnattended())
			{
				Settings->BestSeconds = Seconds;
				Settings->SaveSettings();
			}
		}
	}
}
