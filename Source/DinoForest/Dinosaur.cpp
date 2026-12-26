#include "Dinosaur.h"

#include "Beetle.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "FeatheredDinosaur.h"
#include "Sounds.h"
#include "TwoBoneIK.h"

namespace
{
	template <class T> T* Load(const FString& Path)
	{
		const FString Package = TEXT("/Game/Forest/") + Path;
		return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *Package) : nullptr;
	}
	float Smooth(float Rate, float DeltaSeconds) { return 1.f - FMath::Exp(-Rate * DeltaSeconds); }
}

ADinosaur::ADinosaur()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Body"));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetBoundsScale(1.4f);                   // of the rest pose: a tail and a neck go further
	RootComponent = Body;
	Way = CreateDefaultSubobject<USplineComponent>(TEXT("Way"));
	Way->SetupAttachment(Body);
	Way->SetUsingAbsoluteLocation(true);
	Way->SetUsingAbsoluteRotation(true);
	Way->SetUsingAbsoluteScale(true);
	Way->SetClosedLoop(true);
}

AGiant::AGiant()
{
	// It eats at the big limb, looks out over the valley and calls, looks at the player, eats down at the tree ferns.
	Moods = { { 13.f, -4.f, 0.f, -5.f, true, false, false }, { 7.f, 5.f, -16.f, 4.f, false, true, false }, { 7.f, -2.f, 3.f, 0.f, false, false, true },
		{ 14.f, -33.f, 24.f, 14.f, true, false, false }, { 6.f, -12.f, 16.f, 4.f, false, false, true } };
	WalkSpeed = 480.f;
	Stride = 1450.f;                              // longer, and the standing feet slip at the end of a step
}

ATriceratops::ATriceratops()
{
	Model = TEXT("Triceratops");
	// Eats at the ground, chews and looks, lifts its head and calls, watches.
	Moods = { { 9.f, -20.f, 0.f, -16.f, true, false, false }, { 5.f, 8.f, 10.f, 1.f, true, false, false }, { 6.f, 15.f, -8.f, 2.f, false, true, false }, { 5.f, 7.f, 0.f, 1.f, false, false, true } };
	HeadLift = 3.f;                               // further, and the frill cuts into the neck
	WalkSpeed = 480.f;
	Stride = 1000.f;
	Duty = 0.66f;
	FootLift = 85.f;
	Heel = 24.f;
	Bob = 7.f;
	Sway = 13.f;
	Weight = 0.55f;
	Pitch = 1.75f;
	Front = 1900.f;
	HalfWidth = 420.f;
}

AAnkylosaurus::AAnkylosaurus()
{
	Model = TEXT("Ankylosaurus");
	Moods = { { 10.f, -9.f, 0.f, -9.f, true, false, false }, { 5.f, 5.f, 14.f, 4.f, true, false, false }, { 6.f, 5.f, -10.f, 5.f, false, true, false }, { 5.f, 3.f, 0.f, 2.f, false, false, true } };
	WalkSpeed = 340.f;
	Stride = 640.f;
	Duty = 0.67f;
	FootLift = 55.f;
	Heel = 26.f;
	Bob = 5.f;
	Sway = 12.f;
	Weight = 0.4f;
	Pitch = 1.45f;
	Front = 1450.f;
	HalfWidth = 500.f;
	bSwingsTail = true;
}

void ADinosaur::BeginPlay()
{
	Super::BeginPlay();
	Size = GetActorScale3D().X;
	Bones.Setup(Body);
	Trunk = Bones.Find(TEXT("body"));
	Head = Bones.Find(TEXT("head"));
	Jaw = Bones.Find(TEXT("jaw"));
	Tail = Bones.Row(TEXT("tail"));
	Neck = Bones.Row(TEXT("neck"));
	NeckNow.SetNumZeroed(Neck.Num());
	NeckSpeed.SetNumZeroed(Neck.Num());
	// One foot after the other, hind before front on each side, as every heavy animal walks.
	for (const TCHAR* Name : { TEXT("legHL"), TEXT("legFL"), TEXT("legHR"), TEXT("legFR") })
	{
		const TArray<int32> Row = Bones.Row(Name);
		if (Row.Num() == 3)
		{
			FLeg& Leg = Legs.AddDefaulted_GetRef();
			Leg.Offset = 1.f - 0.25f * (Legs.Num() - 1);
			for (int32 Index = 0; Index < 3; ++Index)
			{
				Leg.Bone[Index] = Row[Index];
			}
		}
	}
	if (Trunk == INDEX_NONE || Head == INDEX_NONE || Legs.Num() < 4)
	{
		SetActorTickEnabled(false);
		return;
	}
	HalfLength = 0.5f * (Bones.Joint(Legs[1].Bone[0]).X - Bones.Joint(Legs[0].Bone[0]).X) * Size;
	Along = -Behind;
	NextStop = 0;

	const FTransform Built = GetActorTransform();      // as the level was made: what sits on it was put there
	const FTransform Start = At(Along);
	HeightFront = Ground(Start.TransformPositionNoScale(FVector(HalfLength, 0.f, 0.f)));
	HeightBack = Ground(Start.TransformPositionNoScale(FVector(-HalfLength, 0.f, 0.f)));
	Walk(0.f);
	for (FLeg& Leg : Legs)
	{
		const FVector Ankle = Bones.Joint(Leg.Bone[2]);
		Leg.Place = Start.TransformPositionNoScale(FVector(Ankle.X, Ankle.Y, 0.f) * Size);
		Leg.Place.Z = Ground(Leg.Place);
		Leg.Turn = Start.GetRotation();
	}
	Phase = FMath::FRand();
	Clock = FMath::FRand() * 40.f;
	if (bFarAway)
	{
		return;
	}

	for (int32 Index = 0; Index < Bones.Num(); ++Index)
	{
		if (UStaticMesh* Mesh = Load<UStaticMesh>(FString::Printf(TEXT("Props/SM_%s_%s_Solid"), *Model, *Bones.Name(Index).ToString())))
		{
			UStaticMeshComponent* Solid = NewObject<UStaticMeshComponent>(this);
			Solid->ComponentTags.Add(Bones.Name(Index));
			Solid->SetMobility(EComponentMobility::Movable);
			Solid->SetStaticMesh(Mesh);
			Solid->SetHiddenInGame(true);
			Solid->SetCastShadow(false);
			Solid->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			Solid->ComponentTags.Add(AFeatheredDinosaur::ClimbTag);
			Solid->SetupAttachment(Body, Bones.Name(Index));
			Solid->SetRelativeTransform(Bones.Rest(Index).Inverse());
			Solid->RegisterComponent();
			Solids.Add(Solid);
		}
	}
	for (TActorIterator<ABeetle> It(GetWorld()); It; ++It)
	{
		for (UStaticMeshComponent* Solid : Solids)
		{
			if (It->ActorHasTag(Solid->ComponentTags[0]) && It->ActorHasTag(FName(*Model)))
			{
				It->SetActorTransform(It->GetActorTransform().GetRelativeTransform(Built) * GetActorTransform());
				It->AttachToComponent(Solid, FAttachmentTransformRules::KeepWorldTransform);
			}
		}
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		if (USoundBase* Any = Load<USoundBase>(FString::Printf(TEXT("Sound/S_Call%d"), Index))) { Calls.Add(Any); }
		if (USoundBase* Any = Load<USoundBase>(FString::Printf(TEXT("Sound/S_Chew%d"), Index))) { Chews.Add(Any); }
		if (USoundBase* Any = Load<USoundBase>(FString::Printf(TEXT("Sound/S_Thud%d"), Index))) { Thuds.Add(Any); }
	}
	Far = MakeRange(this, 2500.f, 40000.f);
	Near = MakeRange(this, 500.f, 7000.f);
}

// ---- the way

FTransform ADinosaur::At(float Distance) const
{
	const float Length = Way->GetSplineLength();
	if (Length < 100.f)
	{
		return FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation());
	}
	const auto Point = [this, Length](float D) { return Way->GetLocationAtDistanceAlongSpline(FMath::Fmod(FMath::Fmod(D, Length) + Length, Length), ESplineCoordinateSpace::World); };
	const FVector A = Point(Distance + HalfLength), B = Point(Distance - HalfLength);
	const FQuat Turn = FRotator(0.f, (A - B).Rotation().Yaw, 0.f).Quaternion();
	return FTransform(Turn, (A + B) * 0.5f + Turn.GetRightVector() * Aside);
}

float ADinosaur::Heading(float Distance) const
{
	const float Length = Way->GetSplineLength();
	return Length < 100.f ? GetActorRotation().Yaw : Way->GetRotationAtDistanceAlongSpline(FMath::Fmod(FMath::Fmod(Distance, Length) + Length, Length), ESplineCoordinateSpace::World).Yaw;
}

float ADinosaur::Ground(const FVector& Place) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DinosaurGround), false, this);
	const bool bGround = GetWorld()->LineTraceSingleByObjectType(Hit, Place + FVector::UpVector * 350.f, Place - FVector::UpVector * 900.f, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	return bGround ? Hit.ImpactPoint.Z : Place.Z;
}

bool ADinosaur::IsBlocked() const
{
	const auto InFront = [this](const FVector& Place, float More, float Wide)
	{
		const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Place);
		return Local.X > HalfLength * 0.5f && Local.X < (Front + More) * Size && FMath::Abs(Local.Y) < Wide * Size && Local.Z < 700.f * Size && Local.Z > -300.f;
	};
	const ACharacter* Pawn = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Pawn && !Cast<AFeatheredDinosaur>(Pawn)->IsOnGiant() && InFront(Pawn->GetActorLocation(), 250.f, HalfWidth + 60.f))
	{
		return true;
	}
	for (TActorIterator<ADinosaur> It(GetWorld()); It; ++It)
	{
		if (*It != this && !It->bFarAway && InFront(It->GetActorLocation(), It->Front * 0.45f, HalfWidth) && (It->GetActorForwardVector() | GetActorForwardVector()) > 0.3f)
		{
			return true;
		}
	}
	return false;
}

void ADinosaur::Walk(float DeltaSeconds)
{
	const float Length = Way->GetSplineLength(), Ease = WalkSpeed * 0.55f;
	float Want = Length > 100.f ? WalkSpeed : 0.f;
	bWary = !bFarAway && IsBlocked();
	if (StopLeft > 0.f)
	{
		StopLeft -= DeltaSeconds;
		Want = 0.f;
	}
	else if (Length > 100.f && Stops.Num())
	{
		// Along counts from the first animal of the herd: all stop at the same time.
		const FDinosaurStop& Stop = Stops[NextStop % Stops.Num()];
		const float Left = Stop.Along + (NextStop / Stops.Num()) * Length - (Along + Behind);
		Want = FMath::Min(Want, FMath::Sqrt(2.f * Ease * FMath::Max(0.f, Left)));
		if (Left < 6.f)
		{
			StopLeft = Stop.Seconds;
			Mood = Stop.Mood % FMath::Max(1, Moods.Num());
			MoodTime = 0.f;
			++NextStop;
		}
		else
		{
			Want = FMath::Max(Want, 25.f);
		}
	}
	if (bWary)
	{
		Want = 0.f;
	}
	Speed = FMath::FInterpConstantTo(Speed, Want, DeltaSeconds, Ease * (bWary ? 2.f : 1.f));
	Along += Speed * DeltaSeconds;
	StrideNow = Stride * FMath::Lerp(0.5f, 1.f, FMath::Min(1.f, Speed / WalkSpeed));
	Phase += Speed / (StrideNow * Size) * DeltaSeconds;

	const FTransform Now = At(Along);
	const FVector A = Now.TransformPositionNoScale(FVector(HalfLength, 0.f, 0.f)), B = Now.TransformPositionNoScale(FVector(-HalfLength, 0.f, 0.f));
	const float Follow = DeltaSeconds > 0.f ? Smooth(2.2f, DeltaSeconds) : 1.f;
	HeightFront = FMath::Lerp(HeightFront, Ground(A), Follow);
	HeightBack = FMath::Lerp(HeightBack, Ground(B), Follow);
	const float Slope = FMath::RadiansToDegrees(FMath::Atan2(HeightFront - HeightBack, 2.f * HalfLength));
	const FVector Middle(Now.GetLocation().X, Now.GetLocation().Y, 0.5f * (HeightFront + HeightBack));
	SetActorLocationAndRotation(Middle, FRotator(Slope, Now.Rotator().Yaw, 0.f));
}

// ---- the body

void ADinosaur::MoveBody(float DeltaSeconds)
{
	const float Share = Speed / WalkSpeed, Beat = Phase * UE_TWO_PI;
	const float Hip = Bones.Joint(Legs[0].Bone[0]).Z;
	Bones.Turn(0, FRotator::ZeroRotator);
	// Breathing, and the weight that goes from one leg to the other. Walking, it rises and falls twice in a stride and sways once.
	const float Transfer = FMath::Sin(Beat + .5f) + .13f * FMath::Sin(3.f * Beat + 1.5f);
	const float Load = FMath::Cos(Beat * 2.f + .7f) - .21f * FMath::Cos(Beat * 4.f + .9f);
	const FVector Shift(4.f * FMath::Sin(Clock * .31f) * (1.f - Share) + Bob * .48f * FMath::Sin(2.f * Beat) * Share,
		Sway * (.65f * FMath::Sin(Clock * .39f) * (1.f - Share) - Transfer * Share),
		3.f * FMath::Sin(Clock * .9f) + Bob * Load * Share - .022f * Hip * Share - Sag);
	Bones.Turn(Trunk, FRotator(0.25f * FMath::Sin(Clock * 0.9f) + 0.7f * FMath::Sin(Beat * 2.f) * Share, 1.3f * FMath::Sin(Beat + 1.2f) * Share, 1.5f * FMath::Sin(Beat + 0.5f) * Share), Shift);

	const float Base = Heading(Along - HalfLength);
	float Last = 0.f, Back = HalfLength;
	for (int32 Index = 0; Index < Tail.Num(); ++Index)
	{
		// It is drawn along the way the hips went, and swings against the steps.
		Back += Index + 1 < Tail.Num() ? FVector::Dist(Bones.Joint(Tail[Index]), Bones.Joint(Tail[Index + 1])) * Size : 0.f;
		const float Drawn = FMath::Clamp(FRotator::NormalizeAxis(Heading(Along - Back) - Base) * 0.75f, -70.f, 70.f);
		const float Swung = bSwingsTail && Swing < 1.3f ? SwingSide * 24.f * (Swing < 0.42f ? -FMath::SmoothStep(0.f, 0.42f, Swing) : FMath::Cos((Swing - 0.42f) / 0.88f * UE_PI * 1.5f + UE_PI) * (1.3f - Swing) / 0.88f) : 0.f;
		Bones.Turn(Tail[Index], FRotator(1.1f * FMath::Sin(Clock * 0.55f - Index * 0.6f) + 0.8f * FMath::Sin(Beat * 2.f - Index * 0.7f) * Share,
			Drawn - Last + (1.f + 0.5f * Index) * (1.6f * FMath::Sin(Clock * 0.5f - Index * 0.7f) + 2.0f * FMath::Sin(Beat - Index * 0.55f) * Share) + Swung, 0.f));
		Last = Drawn;
	}
}

void ADinosaur::MoveHead(float DeltaSeconds)
{
	static const FMood Strolling = { 9.f, 1.f, 0.f, 0.f, false, false, false }, Watching = { 9.f, 3.f, 0.f, 0.f, false, false, true };
	const bool bStands = StopLeft > 0.f && Moods.Num();
	const float Before = MoodTime;
	MoodTime += DeltaSeconds;
	if (bStands && MoodTime > Moods[Mood].Seconds)
	{
		MoodTime = 0.f;
		Mood = (Mood + 1) % Moods.Num();
	}
	const FMood& Now = bWary ? Watching : bStands ? Moods[Mood] : Strolling;
	if (Now.bCall && Before < 3.f && MoodTime >= 3.f)
	{
		Call(1.f);
	}

	const float Share = Speed / WalkSpeed, Beat = Phase * UE_TWO_PI;
	const float Count = FMath::Max(1, Neck.Num());
	const float Ahead = FMath::Clamp(FRotator::NormalizeAxis(Heading(Along + HalfLength * 2.2f) - Heading(Along + HalfLength)), -45.f, 45.f) * Share;
	for (int32 Index = 0; Index < Neck.Num(); ++Index)
	{
		// The base of the neck leads, the head follows later.
		const FVector2D Aim((Now.NeckPitch + 2.6f * FMath::Sin(Clock * 0.9f - Index * 0.35f) + 3.f * FMath::Sin(Beat * 2.f - 0.8f - Index * 0.25f) * Share) / Count,
			(Now.NeckYaw + Ahead + 3.2f * FMath::Sin(Clock * 0.53f - Index * 0.4f)) / Count);
		FMath::CriticallyDampedSmoothing(NeckNow[Index], NeckSpeed[Index], Aim, FVector2D::ZeroVector, DeltaSeconds, (Count > 4.f ? 1.5f : 0.8f) + 0.12f * Index);
		Bones.Turn(Neck[Index], FRotator(NeckNow[Index].X, NeckNow[Index].Y, 0.f));
	}

	FRotator Look(Now.HeadPitch + 0.8f * FMath::Sin(Clock * 1.3f) - 1.4f * FMath::Sin(Beat * 2.f - 1.4f) * Share, 0.f, 0.f);
	const ACharacter* Pawn = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const UPrimitiveComponent* Under = Pawn ? Cast<UPrimitiveComponent>(Pawn->GetMovementBaseObject()) : nullptr;
	const bool bRider = Under && Under->GetOwner() == this;      // looking at its own back would throw the rider off
	if (!bRider && !bStands)
	{
		const float Notice = FMath::SmoothStep(.15f, .79f, FMath::Sin(Clock * .91f));
		Look.Yaw += 12.f * Notice * FMath::Sin(Clock * .44f);
		Look.Roll += 4.f * Notice;
		Look.Pitch -= 4.f * Notice;
	}
	if (Now.bWatch && Pawn && !bRider && !bFarAway)
	{
		// Its eyes are at the sides: it turns one of them to the player, not the nose.
		const FVector Place = Body->GetComponentTransform().InverseTransformPosition(Pawn->GetActorLocation());
		const FVector Local = (Neck.Num() ? Bones.Moved(Neck.Last()) : Bones.Moved(Trunk)).InverseTransformPosition(Place) - Bones.Joint(Head);
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
		Look.Yaw = bWary ? FMath::Clamp(Angle, -24.f, 24.f) : FMath::Clamp(Angle - (Angle > 0.f ? 48.f : -48.f), -34.f, 34.f);
		Look.Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Z, Local.Size2D())), -18.f, 14.f);
		Look.Roll = Angle > 0.f ? 6.f : -6.f;
	}
	Look.Pitch = FMath::Min(Look.Pitch, HeadLift);
	HeadNow = FMath::Lerp(HeadNow, Look, Smooth(1.8f, DeltaSeconds));
	Bones.Turn(Head, HeadNow);

	const float Chewed = ChewPhase;
	const FVector Mouth = Jaw != INDEX_NONE ? Body->GetBoneLocationByName(Bones.Name(Jaw), EBoneSpaces::WorldSpace) : GetActorLocation();
	ChewPhase += Now.bChew && MoodTime > 1.8f ? DeltaSeconds * 5.2f * FMath::Sqrt(Pitch) : 0.f;
	if (FMath::FloorToInt(ChewPhase / UE_TWO_PI) != FMath::FloorToInt(Chewed / UE_TWO_PI))
	{
		Sound(Chews, Mouth, 0.7f, FMath::FRandRange(0.85f, 1.1f), Near);
	}
	Voice = FMath::Max(0.f, Voice - DeltaSeconds);
	const float Chew = FMath::Max(0.f, FMath::Sin(ChewPhase));
	const float Open = Voice > 0.f ? 15.f * FMath::Sin(Voice / 2.4f * UE_PI) : 1.f + 7.f * Chew;
	JawNow = FMath::Lerp(JawNow, Open, Smooth(12.f, DeltaSeconds));
	Bones.Turn(Jaw, FRotator(-JawNow, Voice > 0.f ? 0.f : 1.6f * FMath::Sin(ChewPhase + 1.f), 0.f));

	Blink -= DeltaSeconds;
	if (Blink < -0.32f)
	{
		Blink = FMath::FRandRange(1.5f, 6.f);
	}
	const float Shut = Blink < 0.f ? FMath::Sin(-Blink / 0.32f * UE_PI) : 0.f;
	for (const bool bRight : { false, true })
	{
		const float Sign = bRight ? 1.f : -1.f;
		Bones.Turn(Bones.Find(bRight ? TEXT("lidR") : TEXT("lidL")), FRotator(0.f, 0.f, Sign * (-42.f + 62.f * Shut)));
		Bones.Turn(Bones.Find(bRight ? TEXT("lowR") : TEXT("lowL")), FRotator(0.f, 0.f, Sign * (46.f - 28.f * Shut)));
	}
}

// ---- the legs

void ADinosaur::MoveLegs(float DeltaSeconds)
{
	const bool bWalks = Speed > 20.f;
	const float Cycle = StrideNow * Size / FMath::Max(Speed, 60.f);
	const FTransform Space = Body->GetComponentTransform();
	const auto Home = [this](const FLeg& Leg, const FTransform& From)
	{
		const FVector Ankle = Bones.Joint(Leg.Bone[2]);
		return From.TransformPositionNoScale(FVector(Ankle.X, Ankle.Y * 0.93f, 0.f) * Size);
	};
	float Lower = 0.f;
	bool bOneUp = Legs.ContainsByPredicate([](const FLeg& Leg) { return !Leg.bDown; });

	for (int32 Index = 0; Index < Legs.Num(); ++Index)
	{
		FLeg& Leg = Legs[Index];
		const FVector Hip = Bones.Joint(Leg.Bone[0]), Knee = Bones.Joint(Leg.Bone[1]), Ankle = Bones.Joint(Leg.Bone[2]);
		const float Mine = FMath::Frac(Phase + Leg.Offset);
		float Roll = 0.f;
		if (Leg.bDown)
		{
			const bool bTurn = bWalks && Mine >= Duty;
			// Standing still it puts right only a foot that is far from where it belongs, one at a time.
			const bool bPutRight = !bWalks && !bOneUp && FVector::Dist2D(Leg.Place, Home(Leg, At(Along))) > Hip.Z * 0.13f * Size;
			if (bTurn || bPutRight)
			{
				Leg.bDown = false;
				bOneUp = true;
				Leg.Step = 0.f;
				Leg.From = Leg.Place;
				Leg.FromTurn = Leg.Turn;
			}
			Roll = bWalks ? Heel * FMath::SmoothStep(Duty - 0.17f, Duty, Mine) : 0.f;
		}
		if (!Leg.bDown)
		{
			const bool bInTime = bWalks && Mine >= Duty;
			Leg.Step = bInTime ? FMath::Max(Leg.Step, (Mine - Duty) / (1.f - Duty)) : Leg.Step + DeltaSeconds / FMath::Min(1.1f, (1.f - Duty) * Stride * Size / WalkSpeed);
			Leg.Step = FMath::Min(Leg.Step, 1.f);
			// It lands where the hip will be in the middle of the time the foot then stands.
			const float Until = bWalks ? Speed * Cycle * ((1.f - Leg.Step) * (1.f - Duty) + Duty * 0.5f) : 0.f;
			const FTransform There = At(Along + Until);
			FVector Goal = Home(Leg, There);
			Goal.Z = GetActorLocation().Z;
			Goal.Z = Ground(Goal);
			const float T = Leg.Step, Way01 = FMath::InterpEaseInOut(0.f, 1.f, T, 1.7f);
			Leg.Place = FMath::Lerp(Leg.From, Goal, Way01);
			Leg.Place.Z += FootLift * Size * FMath::Pow(FMath::Sin(FMath::Pow(T, 0.8f) * UE_PI), 1.2f) * (bWalks ? 1.f : 0.6f);
			Leg.Turn = FQuat::Slerp(Leg.FromTurn, There.GetRotation(), Way01);
			Roll = Heel * (1.f - FMath::SmoothStep(0.f, 0.5f, T)) + Heel * 0.9f * FMath::Sin(FMath::Min(1.f, T * 1.6f) * UE_PI) - 7.f * FMath::Sin(FMath::Clamp((T - 0.6f) / 0.4f, 0.f, 1.f) * UE_PI);
			if (T >= 1.f)
			{
				Leg.bDown = true;
				Leg.Place = Goal;
				if (!bFarAway)
				{
					Sound(Thuds, Goal, 0.35f + 0.65f * Weight * Size, FMath::FRandRange(0.9f, 1.1f) / FMath::Lerp(0.75f, 1.05f, Weight), Near);
					if (AFeatheredDinosaur* Player = Cast<AFeatheredDinosaur>(UGameplayStatics::GetPlayerPawn(this, 0)))
					{
						Player->FeelStep(Goal, Weight * Size);
					}
				}
			}
		}
		Leg.Roll = FMath::Lerp(Leg.Roll, Roll, DeltaSeconds > 0.f ? Smooth(18.f, DeltaSeconds) : 1.f);

		// The foot rolls over its toes.
		const float Toe = Ankle.Z * 1.05f;
		const FVector Raised = FVector(Toe, 0.f, 0.f) + FRotator(-Leg.Roll, 0.f, 0.f).RotateVector(FVector(-Toe, 0.f, Ankle.Z));
		const FVector Target = Space.InverseTransformPosition(Leg.Place + Leg.Turn.RotateVector(Raised * Size));
		FVector Root = Bones.Moved(Trunk).TransformPosition(Hip);
		if (Index % 2)
		{
			Root.X += 0.14f * (Target.X - Ankle.X);      // the shoulder blade slides along
		}
		const FVector Hint = Root + Bones.Moved(Trunk).TransformVector((Knee - Hip) + FVector((Knee.X - 0.5f * (Hip.X + Ankle.X)) * 6.f, 0.f, 0.f));
		FVector Middle, End;
		AnimationCore::SolveTwoBoneIK(Root, Root + FVector::DownVector, Target, Hint, Target, Middle, End, FVector::Dist(Hip, Knee), FVector::Dist(Knee, Ankle), false, 1.0, 1.0);
		if (Leg.bDown)
		{
			const float Longest = 0.995f * (FVector::Dist(Hip, Knee) + FVector::Dist(Knee, Ankle));
			Lower = FMath::Max(Lower, Sag + Root.Z - Target.Z - FMath::Sqrt(FMath::Max(0.f, FMath::Square(Longest) - (Root - Target).SizeSquared2D())));
			Slip = FMath::Max(Slip, float(FVector::Dist(End, Target)) * Size);      // the leg is too short to hold on to its place
		}

		const FQuat Trunks = Bones.Moved(Trunk).GetRotation();
		const auto Aimed = [&Trunks](const FVector& Rest, const FVector& Now) { return FQuat::FindBetweenVectors(Trunks.RotateVector(Rest), Now) * Trunks; };
		Bones.Put(Leg.Bone[0], Root, Aimed(Knee - Hip, Middle - Root));
		Bones.Put(Leg.Bone[1], Middle, Aimed(Ankle - Knee, End - Middle));
		Bones.Put(Leg.Bone[2], End, Space.GetRotation().Inverse() * Leg.Turn * FRotator(-Leg.Roll, 0.f, 0.f).Quaternion());
	}
	Lower = FMath::Min(Lower, 0.12f * Bones.Joint(Legs[0].Bone[0]).Z);
	Sag = FMath::Lerp(Sag, Lower, Smooth(Lower > Sag ? 30.f : 2.5f, DeltaSeconds));
}

/** Whoever comes near the club from behind is swept away. */
void ADinosaur::SwingTail(float DeltaSeconds)
{
	Swing += DeltaSeconds;
	AFeatheredDinosaur* Player = Cast<AFeatheredDinosaur>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || Tail.IsEmpty())
	{
		return;
	}
	const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Player->GetActorLocation());
	if (Swing > 5.f && !Player->IsOnGiant() && Local.X < -HalfLength && Local.X > -2700.f * Size && FMath::Abs(Local.Y) < 900.f * Size && FMath::Abs(Local.Z) < 500.f)
	{
		Swing = 0.f;
		SwingSide = Local.Y > 0.f ? 1.f : -1.f;
		bHit = false;
	}
	const FVector Club = Body->GetBoneLocationByName(Bones.Name(Tail.Last()), EBoneSpaces::WorldSpace);
	if (!bHit && Swing > 0.42f && Swing < 1.f && FVector::Dist(Club, Player->GetActorLocation()) < 330.f * Size)
	{
		bHit = true;
		const FVector Off = GetActorRightVector() * SwingSide - GetActorForwardVector() * 0.5f;
		Player->LaunchCharacter(Off.GetSafeNormal() * 1500.f + FVector::UpVector * 750.f, true, true);
		Sound(Thuds, Club, 1.f, 1.3f, Near);
	}
}

// ---- all of it

void ADinosaur::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Clock += DeltaSeconds;
	Walk(DeltaSeconds);
	if (bSwingsTail && !bFarAway)
	{
		SwingTail(DeltaSeconds);
	}
	MoveBody(DeltaSeconds);
	MoveHead(DeltaSeconds);
	MoveLegs(DeltaSeconds);
}

void ADinosaur::Sound(const TArray<TObjectPtr<USoundBase>>& Any, const FVector& Place, float Volume, float SoundPitch, USoundAttenuation* Range) const
{
	if (Any.Num() && !bFarAway)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Any[FMath::RandHelper(Any.Num())], Place, Volume, SoundPitch, 0.f, Range);
	}
}

void ADinosaur::Call(float Volume)
{
	Sound(Calls, Body->GetBoneLocationByName(Bones.Name(Head), EBoneSpaces::WorldSpace), Volume, Pitch / Size * FMath::FRandRange(0.92f, 1.06f), Far);
	Voice = 2.4f;
}
