#include "Beetle.h"

#include "Arms.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ForestGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "FeatheredDinosaur.h"

ABeetle::ABeetle()
{
	Reach = CreateDefaultSubobject<USphereComponent>(TEXT("Reach"));
	Reach->InitSphereRadius(62.f);
	Reach->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	RootComponent = Reach;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Reach);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrimaryActorTick.bCanEverTick = true;
}

void ABeetle::BeginPlay()
{
	Super::BeginPlay();
	if (!Mesh->GetStaticMesh())      // one that was dropped, not one of the level
	{
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Forest/Props/SM_Beetle"), nullptr, LOAD_NoWarn));
	}
	Rest = FMath::FRandRange(0.f, 2.f);
	Phase = FMath::FRand();
}

void ABeetle::Struggle(UStaticMeshComponent* Beetle)
{
	Beetle->SetCustomPrimitiveDataFloat(0, FMath::Frac(Beetle->GetWorld()->GetTimeSeconds() * 3.3f));
	Beetle->SetCustomPrimitiveDataFloat(1, 1.25f);
}

void ABeetle::NewGoal()
{
	const FVector2D Way = FMath::RandPointInCircle(75.f);
	Goal = Home + GetRootComponent()->GetRelativeRotation().RotateVector(FVector(Way.X, Way.Y, 0.f));
	Walked = 0.f;
}

void ABeetle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		return;
	}
	const double DistanceSq = FVector::DistSquared(Player->GetActorLocation(), GetActorLocation());
	if (DistanceSq > FMath::Square(110.f))
	{
		RetryWithin = MAX_flt;
	}
	if (DistanceSq > FMath::Square(5000.f))
	{
		return;
	}
	if (bCaught)
	{
		Struggle(Mesh);
		return;
	}
	if (IsOverlappingActor(Player))
	{
		TryPickup(Player);
		if (bCaught) { return; }
	}
	if (!bSettled)
	{
		bSettled = true;
		Home = GetRootComponent()->GetRelativeLocation();
		NewGoal();
	}
	constexpr float Above = 5.6f;                  // its middle over its feet
	const USceneComponent* Base = GetRootComponent()->GetAttachParent();
	const FVector To = (Base ? Base->GetComponentTransform().TransformPosition(Goal) : Goal) - GetActorLocation();
	const FVector Up = GetActorUpVector();
	const FVector Flat = FVector::VectorPlaneProject(To, Up);
	Walked += DeltaSeconds;
	if (Rest <= 0.f && (Flat.Size() < 10.f || Walked > 5.f))
	{
		Rest = FMath::FRandRange(0.6f, 3.2f);
		NewGoal();
	}
	Rest -= DeltaSeconds;
	Speed = FMath::FInterpTo(Speed, Rest > 0.f ? 0.f : 58.f, DeltaSeconds, 9.f);
	if (Speed > 1.f)
	{
		// It turns while it walks, at most half a circle in a second.
		const FVector Ahead = GetActorForwardVector();
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2((Ahead ^ Flat) | Up, Ahead | Flat)), Most = 180.f * DeltaSeconds * Speed / 58.f;
		const FVector Way = FQuat(Up, FMath::DegreesToRadians(FMath::Clamp(Angle, -Most, Most))).RotateVector(Ahead);
		const FVector Next = GetActorLocation() + Way * Speed * DeltaSeconds;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BeetleFloor), true, this);
		Params.AddIgnoredActor(Player);
		if (FMath::Max(FMath::Abs(Next.X), FMath::Abs(Next.Y)) < ForestEdge - 40.f &&
			GetWorld()->LineTraceSingleByChannel(Hit, Next + Up * 16.f, Next - Up * 26.f, FArms::Touch, Params) &&
			!Hit.bStartPenetrating && (Hit.ImpactNormal | Up) > 0.35f &&
			(Base ? Hit.GetComponent() == Base : Hit.GetComponent()->Mobility == EComponentMobility::Static))
		{
			const FVector Tilted = FMath::Lerp(Up, FVector(Hit.ImpactNormal), 1.f - FMath::Exp(-10.f * DeltaSeconds)).GetSafeNormal();
			SetActorLocationAndRotation(Hit.ImpactPoint + Tilted * Above, FRotationMatrix::MakeFromZX(Tilted, Way).ToQuat());
			Phase = FMath::Frac(Phase + Speed * DeltaSeconds / 20.f);      // a foot goes 10 units back while it stands
		}
		else
		{
			Goal = Home;                               // an edge or a wall: back, and round on the spot
			SetActorRotation(FRotationMatrix::MakeFromZX(Up, Way).ToQuat());
			Phase = FMath::Frac(Phase + DeltaSeconds * 2.f);
		}
	}
	Mesh->SetCustomPrimitiveDataFloat(0, Phase);
	const float Effort = FMath::Clamp(Speed / 40.f, 0.f, 1.f);
	Mesh->SetCustomPrimitiveDataFloat(1, Effort);
	const float Beat = Phase * UE_TWO_PI;
	Mesh->SetRelativeRotation(FRotator(.9f * FMath::Sin(2.f * Beat), 1.6f * FMath::Cos(Beat), 1.4f * FMath::Sin(Beat)) * Effort);
}

void ABeetle::NotifyActorBeginOverlap(AActor* Other)
{
	Super::NotifyActorBeginOverlap(Other);
	TryPickup(Other);
}

void ABeetle::Release(const FVector& Player)
{
	bCaught = false;
	RetryWithin = FVector::Dist(Player, GetActorLocation()) - 12.f;
}

void ABeetle::TryPickup(AActor* Other)
{
	AFeatheredDinosaur* Player = Cast<AFeatheredDinosaur>(Other);
	if (Player && !Player->IsBusy() && !Player->IsSitting() && !bCaught && !IsActorBeingDestroyed() &&
		FVector::Dist(Player->GetActorLocation(), GetActorLocation()) <= RetryWithin)
	{
		bCaught = true;
		Player->PickUp(this);
	}
}

void ABeetle::Taken()
{
	if (AForestGameMode* Game = GetWorld()->GetAuthGameMode<AForestGameMode>())
	{
		Game->BeetleFound();
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Forest/Sound/S_Beetle"), nullptr, LOAD_NoWarn))
	{
		UGameplayStatics::PlaySound2D(this, Sound);
	}
	Destroy();
}
