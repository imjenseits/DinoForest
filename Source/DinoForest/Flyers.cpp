#include "Flyers.h"

#include "Chicks.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Dinosaur.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FeatheredDinosaur.h"
#include "ForestGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sounds.h"

namespace
{
	constexpr float Height = 2300.f;             // above the player while it looks for it
	constexpr float Loop = 1300.f;               // of the circle it flies there: its shadow does the same on the ground
	constexpr float Reach = 190.f;               // so near it hits

	float Smooth(float Rate, float DeltaSeconds) { return 1.f - FMath::Exp(-Rate * DeltaSeconds); }
	template <class T> T* Load(const TCHAR* Name) { return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/Forest/%s"), Name), nullptr, LOAD_NoWarn); }
}

AFlyers::AFlyers()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AFlyers::BeginPlay()
{
	Super::BeginPlay();
	USkeletalMesh* Flyer = Load<USkeletalMesh>(TEXT("Bones/SK_Flyer/SK_Flyer/SkeletalMeshes/SK_Flyer"));
	if (!ensure(Flyer))
	{
		return;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UPoseableMeshComponent* Body = NewObject<UPoseableMeshComponent>(this);
		Body->SetMobility(EComponentMobility::Movable);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->SetupAttachment(RootComponent.Get());
		Body->SetSkinnedAssetAndUpdate(Flyer);
		Body->RegisterComponent();
		Bodies.Add(Body);
		Rigs.AddDefaulted_GetRef().Setup(Body);
	}
	Scream = Load<USoundBase>(TEXT("Sound/S_Scream"));
	Rush = Load<USoundBase>(TEXT("Sound/S_Wing"));
	Range = MakeRange(this, 1500.f, 14000.f);
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = It->GetActorForwardVector();
	}
	Sun.Z = FMath::Min(Sun.Z, -0.35f);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UInstancedStaticMeshComponent*> Plants(*It);
		for (UInstancedStaticMeshComponent* Plant : Plants)
		{
			const FString Name = Plant->GetStaticMesh() ? Plant->GetStaticMesh()->GetName() : FString();
			if ((Name.StartsWith(TEXT("SM_Fern")) || Name.StartsWith(TEXT("SM_Cycad"))) && !Name.Contains(TEXT("Solid")))
			{
				Covers.Add(Plant);
			}
		}
	}
}

FTransform AFlyers::Orbit(int32 Index, float Time) const
{
	const float Radius = Circle * (0.55f + 0.17f * Index);
	const float Way = (Index % 2 ? 1.f : -1.f) * (Time * 1500.f / Radius) + Index * 2.1f;
	const float Lift = FMath::Sin(Time * 0.21f + Index * 1.7f);
	return FTransform(FRotator(5.f * FMath::Cos(Time * 0.21f + Index * 1.7f), FMath::RadiansToDegrees(Way) + (Index % 2 ? 90.f : -90.f), Index % 2 ? 16.f : -16.f),
		GetActorLocation() + FVector(FMath::Cos(Way), FMath::Sin(Way), 0.f) * Radius + FVector(0.f, 0.f, Lift * 900.f + Index * 420.f));
}

void AFlyers::Wings(int32 Index, float Effort, float Swept)
{
	const float Time = GetWorld()->GetTimeSeconds();
	const float Phase = Time * (4.8f + .11f * Index) + Index * 2.1f + .35f * FMath::Sin(Time * 1.3f);
	const float Stroke = FMath::Sin(Phase + .24f * FMath::Sin(Phase));
	const float Drive = Effort * (1.f - Swept);
	const float Recovery = Drive * FMath::Max(0.f, FMath::Cos(Phase));
	const float Beat = 8.f + 4.f * Swept + 31.f * Stroke * Drive + 2.4f * FMath::Sin(Time * 2.f + Index);
	const float Twist = 8.f * Drive * FMath::Cos(Phase - .4f);
	const float Trim = 2.7f * FMath::Sin(Time * 2.7f + Index);
	const float Sway = FMath::Sin(Time * 1.33f + Index * 3.f);
	FBones& Rig = Rigs[Index];
	const float Call = Index == 0 ? Gape : 0.f;
	Rig.Turn(Rig.Find(TEXT("thorax")), FRotator(3.f * Drive * Stroke, 0, Trim), FVector(0, 0, -16.f * Drive * FMath::Sin(Phase - .6f)));
	Rig.Turn(Rig.Find(TEXT("neck")), FRotator(-4.f * Drive * Stroke - 3.f * Sway, 3.f * Sway, -Trim));
	Rig.Turn(Rig.Find(TEXT("skull")), FRotator(-8.f + 10.f * Swept + 4.f * Call, 6.f * Sway * (1.f - Swept), -Trim));
	Rig.Turn(Rig.Find(TEXT("jaw")), FRotator(-1.f - 23.f * Call, 0, 0));
	Rig.Turn(Rig.Find(TEXT("rudder")), FRotator(3.f * Drive * FMath::Sin(Phase - .9f), -Trim, 0));
	Rig.Turn(Rig.Find(TEXT("vane")), FRotator(1.6f * Sway, 2.f * Sway, -2.f * Trim));
	// A folding elbow draws the wrist in. The finger flexes a little later
	// than the arm; the trailing edge stays attached to the hind leg.
	for (const bool Left : {true, false})
	{
		const float Side = Left ? 1.f : -1.f;
		Rig.Turn(Rig.Find(Left ? TEXT("arm_l") : TEXT("arm_r")), FRotator(Twist, -Side * (16.f * Swept + 12.f * Recovery), Side * Beat + Trim));
		Rig.Turn(Rig.Find(Left ? TEXT("elbow_l") : TEXT("elbow_r")), FRotator(0, Side * (6.f * Swept + 19.f * Recovery), -Side * 8.f * Recovery));
		Rig.Turn(Rig.Find(Left ? TEXT("wrist_l") : TEXT("wrist_r")), FRotator(-.6f * Twist, -Side * (36.f * Swept + 18.f * Recovery), -Side * (6.f + 11.f * Recovery)));
		Rig.Turn(Rig.Find(Left ? TEXT("finger_l") : TEXT("finger_r")), FRotator(0, 0, Side * (2.f - Twist)));
		Rig.Turn(Rig.Find(Left ? TEXT("tip_l") : TEXT("tip_r")), FRotator(0, 0, -Side * 6.f * Drive * FMath::Cos(Phase - .95f)));
		Rig.Turn(Rig.Find(Left ? TEXT("leg_l") : TEXT("leg_r")), FRotator(2.f * Stroke * Drive + 8.f * Call, -Side * 9.f * Swept, 0));
		Rig.Turn(Rig.Find(Left ? TEXT("ankle_l") : TEXT("ankle_r")), FRotator(16.f * Call - 5.f * Stroke * Drive, 0, 0));
	}
}

void AFlyers::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Time = GetWorld()->GetTimeSeconds();
	for (int32 Index = 1; Index < Bodies.Num(); ++Index)
	{
		Bodies[Index]->SetWorldTransform(Orbit(Index, Time));
		Wings(Index, FMath::SmoothStep(-0.2f, 0.5f, FMath::Sin(Time * 0.5f + Index * 2.3f)), 0.f);      // some strokes, then it sails
	}
	if (Bodies.Num() && DeltaSeconds > 0.f)
	{
		TickHunter(DeltaSeconds);
	}
}

void AFlyers::Begin()
{
	if (Hunt == EHunt::Circling)
	{
		++Hunts;
		Go(EHunt::Stalking);
	}
}

void AFlyers::Go(EHunt Next)
{
	if (Next == EHunt::Circling)
	{
		Offset = Place - Orbit(0, GetWorld()->GetTimeSeconds()).GetLocation();
		Back = 0.f;
		BackTime = FMath::Max(6.f, Offset.Size() / 1100.f);
		Wait = FMath::FRandRange(55.f, 95.f);
	}
	Hunt = Next;
	Clock = Unseen = 0.f;
	bSees = false;
}

void AFlyers::Cry(float Pitch) const
{
	if (Scream)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Scream, Place, 1.f, Pitch * FMath::FRandRange(0.95f, 1.05f), 0.f, Range);
	}
}

bool AFlyers::Sees(const AFeatheredDinosaur* Player) const
{
	const FVector At = Player->GetActorLocation();
	const AForestGameMode* Game = GetWorld()->GetAuthGameMode<AForestGameMode>();
	if (Player->IsSitting() || (Game && Game->GetNest() && FVector::Dist(Game->GetNest()->GetActorLocation(), At) < 1100.f))
	{
		return false;
	}
	for (TActorIterator<ADinosaur> It(GetWorld()); It; ++It)
	{
		if (!It->bFarAway && FVector::Dist(It->GetActorLocation(), At) < 1900.f)
		{
			return false;
		}
	}
	for (const UInstancedStaticMeshComponent* Plant : Covers)
	{
		// Fronds hang over: under the inner two thirds one is hidden.
		const FBoxSphereBounds Bounds = Plant->GetStaticMesh()->GetBounds();
		const float Wide = Bounds.BoxExtent.Size2D() * 0.7f;
		for (const int32 Index : Plant->GetInstancesOverlappingSphere(At, 30.f, true))
		{
			FTransform Where;
			if (Plant->GetInstanceTransform(Index, Where, true) && FVector::Dist2D(Where.GetLocation(), At) < Wide * 0.66f * Where.GetScale3D().X
				&& At.Z < Where.GetLocation().Z + Bounds.GetBox().Max.Z * Where.GetScale3D().Z + 20.f)
			{
				return false;
			}
		}
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HunterEyes), false, Player);
	FHitResult Hit;
	return !GetWorld()->SweepSingleByChannel(Hit, At + (Place - At).GetSafeNormal() * 60.f, Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(25.f), Params);
}

void AFlyers::Steer(const FVector& Target, float WantedSpeed, float DegreesPerSecond, float DeltaSeconds)
{
	const FVector Now = Speed.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector), Want = (Target - Place).GetSafeNormal(UE_SMALL_NUMBER, Now);
	const float Angle = FMath::Acos(FMath::Clamp(Now | Want, -1.f, 1.f)), Most = FMath::DegreesToRadians(DegreesPerSecond) * DeltaSeconds;
	FVector Axis = (Now ^ Want).GetSafeNormal();
	if (Axis.IsZero())
	{
		Axis = FVector::UpVector;
	}
	Speed = FQuat(Axis, FMath::Min(Angle, Most)).RotateVector(Now) * FMath::FInterpTo(Speed.Size(), WantedSpeed, DeltaSeconds, 1.6f);
	Place += Speed * DeltaSeconds;
}

void AFlyers::TickHunter(float DeltaSeconds)
{
	const FTransform Home = Orbit(0, GetWorld()->GetTimeSeconds());
	AFeatheredDinosaur* Player = Cast<AFeatheredDinosaur>(UGameplayStatics::GetPlayerPawn(this, 0));
	AForestGameMode* Game = GetWorld()->GetAuthGameMode<AForestGameMode>();
	const FVector Before = Speed, Prey = Player ? Player->GetActorLocation() : FVector::ZeroVector;
	const bool bCarries = Game && Game->GetFound() > Game->GetBrought() && !Game->IsHome();
	float Effort = 0.f, Swept = 0.f;
	if (Hunt == EHunt::Circling)
	{
		Back = FMath::Min(1.f, Back + DeltaSeconds / BackTime);
		const FVector Next = Home.GetLocation() + Offset * (1.f - FMath::SmoothStep(0.f, 1.f, Back));
		Speed = Place.IsZero() ? Home.GetRotation().GetForwardVector() * 1500.f : (Next - Place) / DeltaSeconds;
		Place = Next;
		Effort = float(FMath::SmoothStep(-0.2, 0.5, FMath::Sin(GetWorld()->GetTimeSeconds() * 0.5)));
		if (bHunts && Player && bCarries && Back >= 1.f && (Wait -= DeltaSeconds) < 0.f && Sees(Player))
		{
			Begin();
		}
	}
	else if (!Player || (!bCarries && Hunt != EHunt::Leaving))
	{
		Go(EHunt::Circling);
	}
	else if (Hunt == EHunt::Stalking)
	{
		const FVector Centre = Prey - Sun * (Height / -Sun.Z) + FVector(Loop * 0.8f, 0.f, 0.f), Out = Place - Centre;
		const float Angle = FMath::Atan2(Out.Y, Out.X) + 0.75f;
		Steer(Centre + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Loop, Out.Size2D() > Loop * 3.f ? 3000.f : 1500.f, 80.f, DeltaSeconds);
		Effort = Out.Size2D() > Loop * 3.f ? 1.f : 0.f;
		if (Out.Size() < Loop * 2.f || Clock > 0.f)
		{
			if (Clock == 0.f)
			{
				Cry(1.f);
			}
			Clock += DeltaSeconds;
			bSees = Sees(Player);
			Unseen = bSees ? FMath::Max(0.f, Unseen - DeltaSeconds * 0.5f) : Unseen + DeltaSeconds;
			if (Unseen > 4.f || Clock > 30.f)
			{
				Go(EHunt::Leaving);
			}
			else if (Clock > 7.f && bSees && !Player->IsBusy())
			{
				Go(EHunt::Diving);
				Cry(1.25f);
			}
		}
	}
	else if (Hunt == EHunt::Diving)
	{
		Clock += DeltaSeconds;
		Swept = 1.f;
		const float Far = FVector::Dist(Place, Prey);
		// Close to the ground it can hardly turn any more: a leap aside at the last moment saves the player.
		const FVector Aim = Prey + FVector(0.f, 0.f, 45.f) + Player->GetVelocity() * FMath::Min(0.5f, Far / 3400.f);
		const FVector Was = Place;
		Steer(Aim, 3400.f, Far < 1700.f ? 0.f : 120.f, DeltaSeconds);
		bSees = Sees(Player);
		if (bSees && FMath::PointDistToSegment(Prey, Was, Place) < Reach)
		{
			const FVector Knockback = Speed.GetSafeNormal2D();
			Player->Struck(Knockback);
			if (Game)
			{
				Game->Drop(Knockback);
			}
			Go(EHunt::Leaving);
		}
		else if (!bSees || Clock > 5.f || (Speed | (Prey - Place)) < 0.f)
		{
			if (Rush && Far < 1200.f)
			{
				UGameplayStatics::PlaySoundAtLocation(this, Rush, Place, 1.f, 0.7f, 0.f, Range);
			}
			Go(EHunt::Leaving);
		}
	}
	else
	{
		Clock += DeltaSeconds;
		Effort = FMath::SmoothStep(0.2f, 0.9f, Clock);
		Swept = 1.f - Effort;
		Steer(Place + Speed.GetSafeNormal2D() * 1000.f + FVector(0.f, 0.f, 620.f), 2100.f, 130.f, DeltaSeconds);
		if (Clock > 4.f)
		{
			Go(EHunt::Circling);
		}
	}

	if (Hunt == EHunt::Diving || Hunt == EHunt::Leaving)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(HunterFloor), false, this);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Place + FVector(0.f, 0.f, 400.f), Place - FVector(0.f, 0.f, 110.f), ECC_WorldStatic, Params) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > 0.6f)
		{
			Place.Z = FMath::Max(Place.Z, Hit.ImpactPoint.Z + 110.f);
			Speed.Z = FMath::Max(Speed.Z, 0.f);
		}
	}

	// It leans into its turns.
	const FVector Force = ((Speed - Before) / DeltaSeconds).GetClampedToMaxSize(4000.f);
	Pull = FMath::Lerp(Pull, FVector(Force.X, Force.Y, 0.f), Smooth(3.f, DeltaSeconds));
	const FQuat Want = FRotationMatrix::MakeFromXZ(Speed.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector), FVector(0.f, 0.f, 1600.f) + Pull).ToQuat();
	Turn = FQuat::Slerp(Turn, Want, Smooth(7.f, DeltaSeconds)).GetNormalized();
	Bodies[0]->SetWorldLocationAndRotation(Place, Turn);
	const bool bCalling = (Hunt == EHunt::Stalking && Clock > 0.f && Clock < .48f) ||
		(Hunt == EHunt::Diving && (Clock < .42f || FVector::Dist(Place, Prey) < 1650.f));
	Gape = FMath::Lerp(Gape, bCalling ? 1.f : 0.f, Smooth(bCalling ? 11.f : 6.f, DeltaSeconds));
	Work = FMath::Lerp(Work, Effort, Smooth(3.f, DeltaSeconds));
	Fold = FMath::Lerp(Fold, Swept, Smooth(5.f, DeltaSeconds));
	Wings(0, Work, Fold);
}
