#include "Chicks.h"

#include "Beetle.h"
#include "ForestGameMode.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
	template <class T> T* Load(const TCHAR* Path) { return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/Forest/%s"), Path), nullptr, LOAD_NoWarn); }
	float Smooth(float Rate, float DeltaSeconds) { return 1.f - FMath::Exp(-Rate * DeltaSeconds); }
}

AChicks::AChicks()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UPoseableMeshComponent* Body = CreateDefaultSubobject<UPoseableMeshComponent>(*FString::Printf(TEXT("Chick%d"), Index));
		Body->SetupAttachment(RootComponent);
		Body->SetRelativeTransform(Place(Index));
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bodies.Add(Body);
		USphereComponent* Solid = CreateDefaultSubobject<USphereComponent>(*FString::Printf(TEXT("Solid%d"), Index));
		Solid->SetupAttachment(Body);
		Solid->InitSphereRadius(34.f);
		Solid->SetRelativeLocation(FVector(0.f, 0.f, 28.f));
		Solid->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Solid->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
		Solid->CanCharacterStepUpOn = ECB_No;
		Solids.Add(Solid);
	}
	Food = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Food"));
	Food->SetupAttachment(RootComponent);
	Food->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Food->SetHiddenInGame(true);
}

FTransform AChicks::Place(int32 Index) const
{
	// In a half circle at the back of the nest; whoever feeds them has room in front.
	const float Angle = FMath::DegreesToRadians(180.f + (Index - 1) * 62.f);
	static const float Sizes[] = { 0.94f, 1.06f, 0.88f };
	return FTransform(FRotator(0.f, -(Index - 1) * -26.f, 0.f), FVector(FMath::Cos(Angle) * 92.f, FMath::Sin(Angle) * 92.f, 0.f), FVector(Sizes[Index]));
}

void AChicks::BeginPlay()
{
	Super::BeginPlay();
	USkeletalMesh* Mesh = Load<USkeletalMesh>(TEXT("Bones/SK_Chick/SK_Chick/SkeletalMeshes/SK_Chick"));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Bodies[Index]->SetSkinnedAssetAndUpdate(Mesh);
		FChick& Chick = Chicks.AddDefaulted_GetRef();
		Chick.Bones.Setup(Bodies[Index]);
		Chick.Clock = Index * 7.3f;
		Chick.Cheep = 1.f + Index;
	}
	Food->SetStaticMesh(Load<UStaticMesh>(TEXT("Props/SM_Beetle")));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		if (USoundBase* Sound = Load<USoundBase>(*FString::Printf(TEXT("Sound/S_Cheep%d"), Index))) { Cheeps.Add(Sound); }
	}
	Crunch = Load<USoundBase>(TEXT("Sound/S_Chew1"));
}

FVector AChicks::Beak() const
{
	return Bodies[Next]->GetSkinnedAsset() ? Bodies[Next]->GetBoneLocationByName(TEXT("jaw"), EBoneSpaces::WorldSpace) + Bodies[Next]->GetForwardVector() * 10.f : Bodies[Next]->GetComponentLocation();
}

void AChicks::Swallow(const FTransform& Thing)
{
	FlightTime = FMath::Clamp(0.12f + FVector::Dist(Thing.GetLocation(), Beak()) / 700.f, 0.17f, 0.34f);
	Eater = Next;
	Next = (Next + 1) % Count;
	From = Thing;
	Flight = 0.f;
	Food->SetWorldTransform(Thing);
	Food->SetHiddenInGame(false);
}

void AChicks::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Away = Pawn ? FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) : 1e6f;
	if (Away > 9000.f && !WasRecentlyRendered(.3f) && Flight >= 1.f)
	{
		return;
	}
	const AForestGameMode* Game = GetWorld()->GetAuthGameMode<AForestGameMode>();
	const bool bFull = Game && Game->GetTimeAtHome() > 1.2f;
	for (int32 Index = 0; Index < Chicks.Num(); ++Index)
	{
		FChick& Chick = Chicks[Index];
		if (Chick.Bones.Num() == 0)
		{
			return;
		}
		Chick.Clock += DeltaSeconds;
		Chick.Gulp += DeltaSeconds;
		const float Time = Chick.Clock;
		const bool bSees = !bFull && Away < 1600.f, bBegs = bHungry && Away < 1100.f && Chick.Gulp > 1.6f;
		const bool bMine = Flight < 1.f && Eater == Index;

		// Dozing it sinks into its down; it looks up when somebody comes, and stretches and wobbles when it begs.
		const float Listen = bFull ? 0.f : FMath::SmoothStep(.18f, .86f, FMath::Sin(Time * (2.1f + .25f * Index) + Index));
		const float Wake = bSees ? .25f : -.55f + .95f * Listen;
		Chick.Up = FMath::Lerp(Chick.Up, bMine ? 1.15f : bBegs ? .85f + .15f * FMath::Sin(Time * 3.1f) : Wake, Smooth(bMine ? 12.f : 5.f, DeltaSeconds));
		FRotator Look(-16.f + 26.f * Listen, 31.f * FMath::Sin(Time * .89f + Index) * (.5f + Listen), 13.f * Listen * FMath::Sin(Time * 2.f));
		if (bSees)
		{
			const FVector To = Bodies[Index]->GetComponentTransform().InverseTransformPosition(bMine ? Food->GetComponentLocation() : Pawn->GetPawnViewLocation() + FVector(0.f, 0.f, 10.f)) - Chick.Bones.Joint(2);
			const FRotator Turned = To.Rotation();
			// Now and then its glance strays.
			const float Stray = bBegs ? 0.f : 20.f * FMath::SmoothStep(0.75f, 0.9f, FMath::Sin(Time * 0.47f + Index * 2.f));
			Look = FRotator(FMath::Clamp(Turned.Pitch, -20.f, 48.f), FMath::Clamp(Turned.Yaw + Stray, -75.f, 75.f), 9.f * FMath::Sin(Time * 0.7f + Index));
		}
		Chick.Look = FMath::Lerp(Chick.Look, Look, Smooth(bMine ? 14.f : 5.f, DeltaSeconds));

		const float Eager = bBegs ? 1.f : 0.f, Swallows = Chick.Gulp < 0.9f ? FMath::Sin(Chick.Gulp / 0.9f * UE_PI) : 0.f;
		const float Shiver = Eager * FMath::Sin(Time * 27.f + Index * 2.f);
		const float Chirp = 22.f * Listen * FMath::SmoothStep(.15f, .92f, FMath::Sin(Time * 10.f));
		Chick.Open = FMath::Lerp(Chick.Open, bMine ? (Flight < 0.86f ? 34.f : 0.f) : bBegs ? 21.f + 9.f * FMath::Sin(Time * 9.f + Index * 2.f) : Chirp, Smooth(18.f, DeltaSeconds));

		Chick.Bones.Turn(0, FRotator(1.5f * Shiver + 2.f * FMath::Sin(Time * 2.1f), 0.25f * Chick.Look.Yaw, 2.f * Shiver), FVector(0.f, 0.f, 0.8f * FMath::Sin(Time * 2.1f)));
		Chick.Bones.Turn(1, FRotator(0.25f * Chick.Look.Pitch - 16.f * Swallows, 0.3f * Chick.Look.Yaw, 0.f), FVector(bMine ? 9.f : 3.f * Eager, 0.f, 9.f * Chick.Up));
		Chick.Bones.Turn(2, FRotator(0.75f * Chick.Look.Pitch + 26.f * Swallows + 1.5f * Shiver, 0.45f * Chick.Look.Yaw, Chick.Look.Roll), FVector(0.f, 0.f, 4.f * Chick.Up));
		Chick.Bones.Turn(3, FRotator(-Chick.Open, 0.f, 0.f));

		Chick.Cheep -= DeltaSeconds;
		if (!bFull && Chick.Cheep < 0.f && Cheeps.Num())
		{
			Chick.Cheep = bBegs ? FMath::FRandRange(0.3f, 0.8f) : bSees ? FMath::FRandRange(2.5f, 6.f) : FMath::FRandRange(7.f, 14.f);
			if (Away < 2600.f)
			{
				UGameplayStatics::PlaySoundAtLocation(this, Cheeps[FMath::RandHelper(Cheeps.Num())], Bodies[Index]->GetComponentLocation(), (bBegs ? 0.5f : 0.22f) * FMath::Clamp(1.4f - Away / 1900.f, 0.f, 1.f), FMath::FRandRange(0.94f, 1.08f) + 0.06f * Index);
			}
		}
	}

	if (Flight < 1.f)
	{
		Flight += DeltaSeconds / FlightTime;
		UPoseableMeshComponent* Body = Bodies[Eater];
		const FVector To = Body->GetBoneLocationByName(TEXT("jaw"), EBoneSpaces::WorldSpace) + Body->GetForwardVector() * 7.f;
		const float T = FMath::Min(Flight, 1.f);
		ABeetle::Struggle(Food);
		Food->SetWorldTransform(FTransform(From.GetRotation(), FMath::Lerp(From.GetLocation(), To, T) + FVector(0.f, 0.f, 70.f * (FlightTime - 0.05f) * FMath::Sin(T * UE_PI)), From.GetScale3D() * FMath::Lerp(1.f, 0.55f, T * T)));
		if (Flight >= 1.f)
		{
			Food->SetHiddenInGame(true);
			Chicks[Eater].Gulp = 0.f;
			if (Crunch)
			{
				UGameplayStatics::PlaySoundAtLocation(this, Crunch, To, 0.7f, 1.7f);
			}
		}
	}
}
