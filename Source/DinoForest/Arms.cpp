#include "Arms.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "TwoBoneIK.h"

namespace
{
	const TCHAR* const Names[] = { TEXT("upper"), TEXT("fore"), TEXT("hand") };
	const FVector Shoulder(1.f, 13.f, -16.f);      // from the eye; Y to the side
	const FVector Wrist(-9.f, 0.f, 3.f);           // from the palm
	constexpr float FingerHalf = 1.3f;             // half as thick as a finger

	float Smooth(float Rate, float DeltaSeconds) { return 1.f - FMath::Exp(-Rate * DeltaSeconds); }
	FVector Sided(const FVector& V, float Side) { return FVector(V.X, V.Y * Side, V.Z); }
}

void FArms::Setup(UPoseableMeshComponent* Left, UPoseableMeshComponent* Right)
{
	bReady = true;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FHand& Hand = Hands[Index];
		Hand.Mesh = Index ? Right : Left;
		Hand.Side = Index ? 1.f : -1.f;
		Hand.Spring = Sided(FVector(40.f, 14.f, -40.f), Hand.Side);
		bReady &= Hand.Mesh->GetSkinnedAsset() != nullptr;
		for (int32 Bone = 0; Bone < BoneCount && bReady; ++Bone)
		{
			Hand.Rest[Bone] = Hand.Mesh->GetBoneTransformByName(Names[Bone], EBoneSpaces::ComponentSpace);
		}
		for (int32 I = 0; I < Quills && bReady; ++I)
		{
			Hand.Feather[I] = *FString::Printf(TEXT("quill%d"), I);
			Hand.Shaft[I] = Hand.Mesh->GetBoneTransformByName(Hand.Feather[I], EBoneSpaces::ComponentSpace);
		}
		for (Hand.Fingers = 0; Hand.Fingers < MaxFingers && Hand.Mesh->GetBoneIndex(*FString::Printf(TEXT("f%da"), Hand.Fingers)) != INDEX_NONE; ++Hand.Fingers)
		{
			for (int32 Part3 = 0; Part3 < 3; ++Part3)
			{
				Hand.Joint[Hand.Fingers][Part3] = Hand.Mesh->GetBoneTransformByName(*FString::Printf(TEXT("f%d%c"), Hand.Fingers, TEXT("abc")[Part3]), EBoneSpaces::ComponentSpace);
			}
		}
	}
}

void FArms::Update(const FArmsInput& In, const AActor* Owner)
{
	if (!bReady || In.DeltaSeconds <= 0.f)
	{
		return;
	}
	const float Speed = FVector::VectorPlaneProject(In.Velocity, In.Frame.GetUpVector()).Size();
	const float Share = FMath::Clamp(Speed / In.FullSpeed, 0.f, 1.f);
	const float Before = Phase;
	if (In.bGround && Speed > 40.f)
	{
		Phase += (1.7f + 2.3f * FMath::Pow(Share, 0.7f)) * In.DeltaSeconds;
	}
	Tuck = FMath::Lerp(Tuck, In.bCarry ? 1.f : 0.f, Smooth(9.f, In.DeltaSeconds));
	const bool bSpring = !In.bGround || In.bCarry || In.Glide > 0.02f;
	Advance(In);
	if (bSpring && In.bGround && OnStep && FMath::FloorToInt(Phase * 2.f) != FMath::FloorToInt(Before * 2.f))
	{
		OnStep(In.Floor);
	}

	// What the body does pulls at arms that hang free: they stay behind, then swing after it.
	const FVector Push = (In.Velocity - LastVelocity).GetClampedToMaxSize(900.f);
	LastVelocity = In.Velocity;
	Pull = In.Frame.UnrotateVector(Push);

	for (int32 Index = 0; Index < 2; ++Index)
	{
		FHand& Hand = Hands[Index];
		const bool bHandles = Deed != EDeed::None && Index == One;
		Hand.Away = FMath::Lerp(Hand.Away, Deed != EDeed::None && !bHandles ? 1.f : 0.f, Smooth(10.f, In.DeltaSeconds));
		if (bSpring || bHandles || Hand.Away > 0.3f)
		{
			OnSpring(Hand, In, Speed);
		}
		else
		{
			OnSurface(Hand, Hands[1 - Index], In, Owner, Speed);
		}
		if (bHandles)
		{
			Handle(Hand, In);
			CloseRound(Hand);
		}
		else
		{
			Hand.Grip = FMath::Lerp(Hand.Grip, 0.f, Smooth(12.f, In.DeltaSeconds));
		}
		Pose(Hand, In);
	}
}

bool FArms::Reach(const FVector& Aim, const FArmsInput& In, const AActor* Owner, float Side, FHitResult& Hit, FVector& Place, FQuat& Turn) const
{
	const FVector Up = In.Frame.GetUpVector(), Under = In.Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ArmReach), true, Owner);
	// Where a branch or an edge ends there is nothing to hold: then nearer to the body.
	bool bHit = false;
	for (int32 Try = 0; Try <= 4 && !bHit; ++Try)
	{
		const FVector At = FMath::Lerp(Aim, Under, Try * 0.25f);
		bHit = Owner->GetWorld()->LineTraceSingleByChannel(Hit, At + Up * 42.f, At - Up * 55.f, Touch, Params) && !Hit.bStartPenetrating;
		if (bHit && In.Support && In.Support->Mobility == EComponentMobility::Movable && Hit.GetActor() != In.Support->GetOwner())
		{
			bHit = false;
		}
	}
	const FVector Normal = bHit ? FVector(Hit.ImpactNormal) : Up;
	Place = (bHit ? FVector(Hit.ImpactPoint) : Aim) + Normal * PalmAbove;
	const FVector Fingers = In.Frame.RotateVector(FRotator(0.f, 7.f * Side, 0.f).Vector());
	Turn = FRotationMatrix::MakeFromZX(Normal, Fingers).ToQuat();
	return bHit;
}

void FArms::OnSurface(FHand& Hand, const FHand& Other, const FArmsInput& In, const AActor* Owner, float Speed)
{
	const float Share = FMath::Clamp(Speed / In.FullSpeed, 0.f, 1.f);
	const float Rate = 1.7f + 2.3f * FMath::Pow(Share, 0.7f);
	const float Stance = FMath::Lerp(0.62f, 0.36f, Share);         // part of a stride the hand is down
	// Slowly one after the other; fast nearly together, as in a gallop.
	const float Mine = FMath::Frac(Phase + (Hand.Side > 0.f ? 0.f : FMath::Lerp(0.5f, 0.16f, Share)));
	const bool bWalking = Speed > 40.f;
	const FVector Along = FVector::VectorPlaneProject(In.Velocity, In.Frame.GetUpVector());
	const FVector Floor = In.Floor;

	if (Hand.bFree)
	{
		// Back from the air: reach for the surface from wherever the hand is.
		Hand.bFree = Hand.bPlanted = false;
		Hand.Base.Reset();
		Hand.Step = 0.35f;
		Hand.From = Hand.Place;
		Hand.FromTurn = Hand.Turn;
	}
	if (Hand.bPlanted)
	{
		if (const USceneComponent* Base = Hand.Base.Get())
		{
			const FTransform Now = Hand.OnBase * Base->GetComponentTransform();
			Hand.Place = Now.GetLocation();
			Hand.Turn = Now.GetRotation();
		}
		bool bLift = bWalking && Mine >= Stance;
		if (!bWalking && Other.bPlanted)
		{
			// A resting hand moves only when it would really land somewhere else, after turning round for example.
			FHitResult Hit;
			FVector Place;
			FQuat Turn;
			Reach(Floor + In.Frame.RotateVector(Sided(FVector(63.f, 13.f, 0.f), Hand.Side)), In, Owner, Hand.Side, Hit, Place, Turn);
			bLift = FVector::Dist(Hand.Place, Place) > 26.f;
		}
		if (bLift)
		{
			Hand.bPlanted = false;
			Hand.Step = 0.f;
			Hand.From = Hand.Place;
			Hand.FromTurn = Hand.Turn;
		}
	}
	if (!Hand.bPlanted)
	{
		if (const USceneComponent* Base = Hand.Base.Get())
		{
			const FTransform Now = Hand.OnBase * Base->GetComponentTransform();
			Hand.From = Now.GetLocation();
			Hand.FromTurn = Now.GetRotation();
		}
		const bool bInTime = bWalking && Mine >= Stance;
		Hand.Step = bInTime ? FMath::Max(Hand.Step, (Mine - Stance) / (1.f - Stance)) : Hand.Step + In.DeltaSeconds / (bWalking ? 0.10f : 0.24f);
		Hand.Step = FMath::Min(Hand.Step, 1.f);

		// Where it will come down: as far ahead of the shoulder as it will be behind it when it lifts again.
		const float Left = bWalking ? (1.f - Hand.Step) * (1.f - Stance) / Rate : 0.f;
		const float Ahead = bWalking ? FMath::Min(Speed * Stance * 0.5f / Rate, 48.f) : 0.f;
		const float Front = FMath::Lerp(63.f, 34.f, FMath::Min(1.f, Speed / 350.f));
		const FVector Aim = Floor + In.Frame.RotateVector(Sided(FVector(Front, 13.f, 0.f), Hand.Side)) + Along * Left + Along.GetSafeNormal() * Ahead;
		FHitResult Hit;
		FVector Place;
		FQuat Turn;
		const bool bHit = Reach(Aim, In, Owner, Hand.Side, Hit, Place, Turn);

		const float T = Hand.Step, Arc = FMath::Sin(T * UE_PI);
		const float Way = FMath::InterpEaseInOut(0.f, 1.f, T, 1.8f);
		Hand.Place = FMath::Lerp(Hand.From, Place, Way) + In.Frame.GetUpVector() * Arc * (9.f + 13.f * Share);
		// The hand hangs from the wrist as it lifts and opens before it lands.
		const float Droop = -52.f * FMath::Sin(FMath::Min(1.f, T * 1.35f) * UE_PI) + 20.f * FMath::Sin(FMath::Clamp((T - 0.55f) / 0.45f, 0.f, 1.f) * UE_PI);
		Hand.Turn = FQuat::Slerp(Hand.FromTurn, Turn, FMath::SmoothStep(0.f, 0.8f, T)) * FRotator(Droop * (0.6f + 0.4f * Share), 0.f, 0.f).Quaternion();
		Hand.Curl = 30.f * FMath::Sin(FMath::Min(1.f, T * 1.3f) * UE_PI) - 12.f * FMath::SmoothStep(0.7f, 0.95f, T);
		if (T >= 1.f)
		{
			Hand.bPlanted = true;
			Hand.Place = Place;
			Hand.Turn = Turn;
			Hand.Base = bHit ? Hit.GetComponent() : In.Support;
			if (const USceneComponent* Base = Hand.Base.Get())
			{
				Hand.OnBase = FTransform(Turn, Place).GetRelativeTransform(Base->GetComponentTransform());
			}
			if (OnStep && bWalking)
			{
				OnStep(Place);
			}
		}
	}
	else
	{
		Hand.Curl = FMath::Lerp(Hand.Curl, -3.f, Smooth(16.f, In.DeltaSeconds));
	}
	Hand.Spring = In.Frame.UnrotateVector(Hand.Place - In.Eye);
	Hand.SpringSpeed = FVector::ZeroVector;
}

void FArms::OnSpring(FHand& Hand, const FArmsInput& In, float Speed)
{
	const float Side = Hand.Side, Share = FMath::Clamp(Speed / In.FullSpeed, 0.f, 1.f);
	const float Beat = (Phase + (Side > 0.f ? 0.f : 0.5f)) * UE_TWO_PI;
	const float Fall = FMath::Clamp(-In.Velocity.Z / 1500.f, 0.f, 1.f);
	const float Time = Hand.Mesh->GetWorld()->GetTimeSeconds();

	// Leaping: forward with open hands, and down to the ground as it comes nearer.
	FVector Aim(58.f - 8.f * Fall, 15.f + 3.f * Fall, -15.f - 13.f * Fall);
	FRotator Turn(14.f - 24.f * Fall, 4.f * Side, 0.f);
	float Curl = -10.f;
	if (In.bGround)
	{
		// Folded at its sides like a running bird, palms towards each other.
		Aim = FVector(37.f + 4.f * FMath::Sin(Beat) * Share, 19.f, -23.f + 2.5f * FMath::Cos(Beat * 2.f) * Share);
		Turn = FRotator(-16.f + 7.f * FMath::Cos(Beat) * Share, -8.f * Side, 58.f * Side);
		Curl = 12.f + 4.f * FMath::Sin(Time * 0.9f + Side);
	}
	Aim += FVector(-10.f, 5.f, -17.f) * Hand.Away;        // the hand that has nothing to do goes out of the picture
	// Sailing: arms wide, the air shakes them a little.
	const float Shake = FMath::Sin(Time * 23.f + Side) * 0.7f + FMath::Sin(Time * 1.4f + Side) * 1.6f;
	const float Wide = FMath::Max(In.Glide, 1.f - FMath::SmoothStep(0.65f, 1.f, In.Flap));
	Aim = FMath::Lerp(Aim, FVector(61.f, 21.f, -17.f + Shake), Wide);
	Turn = FMath::Lerp(Turn, FRotator(4.f + Shake, 6.f * Side, -42.f * Side), Wide);      // wings in a V: so the feathers show above the arms
	Curl = FMath::Lerp(Curl, -14.f, Wide);
	const float Stroke = In.Stroke;
	Aim += FVector(-5.f * Stroke, 3.f * Stroke, 30.f * Stroke);
	Turn.Roll -= 26.f * Stroke * Side;

	const float DeltaSeconds = FMath::Min(In.DeltaSeconds, 1.f / 30.f);
	Hand.SpringSpeed += ((Sided(Aim, Side) - Hand.Spring) * 330.f - Hand.SpringSpeed * 26.f) * DeltaSeconds - Pull * 0.16f;
	Hand.Spring += Hand.SpringSpeed * DeltaSeconds;
	Hand.Spring = Hand.Spring.BoundToBox(FVector(8.f, -62.f, -52.f), FVector(76.f, 62.f, 26.f));

	Hand.Turn = FQuat::Slerp(Hand.Turn, In.Frame * Turn.Quaternion(), Smooth(15.f, In.DeltaSeconds));
	Hand.Place = In.Eye + In.Frame.RotateVector(Hand.Spring);
	Hand.Curl = FMath::Lerp(Hand.Curl, Curl, Smooth(14.f, In.DeltaSeconds));
	Hand.bFree = true;
	Hand.bPlanted = false;
}

void FArms::Take(const FTransform& What, float Half, float Hurry, float Speed)
{
	Deed = EDeed::Take;
	Stage = 0;
	Part = 0.f;
	Goal = What;
	Radius = Half;
	bThing = false;
	// reach, close the fingers, lift, look at it, into the mouth
	// Close by the time the body has covered most of the 96-unit overlap.
	const float ReachTime = FMath::Clamp(74.f / FMath::Max(Speed, 1.f), 0.05f, 0.29f);
	const float Times[] = { ReachTime * 0.69f, ReachTime * 0.31f, FMath::Lerp(0.34f, 0.20f, Hurry), FMath::Lerp(0.75f, 0.03f, Hurry), FMath::Lerp(0.24f, 0.15f, Hurry) };
	FMemory::Memcpy(Lengths, Times, sizeof(Times));
	Begin();
}

void FArms::Give(const FVector& Target, float Half, float Hurry)
{
	Deed = EDeed::Give;
	Stage = 0;
	Part = 0.f;
	Goal = FTransform(Target);
	Radius = Half;
	bThing = false;
	// to the mouth, hold it, hold it out, wait, let go and draw back
	const float Quick = FMath::Lerp(1.f, 0.55f, Hurry), Times[] = { 0.24f * Quick, 0.08f * Quick, 0.34f * Quick, 0.12f * Quick, 0.20f * Quick };
	FMemory::Memcpy(Lengths, Times, sizeof(Times));
	Begin();
}

void FArms::Begin()
{
	const FVector Local = Seen.UnrotateVector(Goal.GetLocation() - Eye);
	One = Local.Y < 0.f ? 0 : 1;
	Cradle = FRotator(0.f, One ? 90.f : -90.f, 158.f).Quaternion();
	for (FHand& Hand : Hands)
	{
		Hand.DeedFrom = Seen.UnrotateVector(Hand.Place - Eye);
		Hand.DeedTurn = Seen.Inverse() * Hand.Turn;
	}
}

bool FArms::FollowBeak(const FVector& Taker)
{
	if (Deed != EDeed::Give) { return false; }
	Goal.SetLocation(Taker);
	return true;
}

void FArms::CancelGive()
{
	if (Deed == EDeed::Give)
	{
		Deed = EDeed::None;
		bThing = false;
	}
}

/** What is held moves on a path seen from the eyes; the hands follow it. */
void FArms::Advance(const FArmsInput& In)
{
	Eye = In.Eye;
	Seen = In.Look;
	const float Want = Deed == EDeed::Take && Stage < 2 ? 1.f : Deed == EDeed::Give && (Stage == 2 || Stage == 3) ? 0.7f : 0.f;
	Bow = FMath::Lerp(Bow, Want, Smooth(Want > Bow ? 13.f : 7.f, In.DeltaSeconds));
	if (Deed == EDeed::None)
	{
		return;
	}
	Part += In.DeltaSeconds / Lengths[Stage];
	while (Part >= 1.f && Deed != EDeed::None)
	{
		const float Rest = (Part - 1.f) * Lengths[Stage];
		if (Deed == EDeed::Take && Stage == 1)
		{
			Part = 1.f; // pose the closed hand at the beetle before deciding whether it caught it
			break;
		}
		if (++Stage > 4)
		{
			const bool bTaken = Deed == EDeed::Take;
			Deed = EDeed::None;
			bThing = false;
			if (bTaken && OnMouth) { OnMouth(); }
			return;
		}
		Part = Rest / Lengths[Stage];
		if (Deed == EDeed::Give)
		{
			bThing = Stage < 4;
			if (Stage == 1)
			{
				InPalm = Cradle;
			}
			if (Stage == 4 && OnGiven) { OnGiven(); }
		}
	}

	const float S = One ? 1.f : -1.f, T = FMath::Clamp(Part, 0.f, 1.f);
	const FVector Show(45.f, 3.5f * S, -5.5f);
	const FVector Mouth(19.f, 0.f, -25.f);
	if (Deed == EDeed::Take)
	{
		if (Stage < 2)
		{
			Middle = In.Look.UnrotateVector(Goal.GetLocation() - In.Eye);
		}
		else if (Stage == 2)
		{
			// Up in an arc, a little too far, and back: it has weight.
			const float Way = 1.f - FMath::Pow(1.f - T, 3.f) * FMath::Cos(T * 2.6f);
			Middle = FMath::Lerp(LiftFrom, Show, Way) + FVector(-3.f, 0.f, 2.f) * FMath::Sin(T * UE_PI);
			InPalm = FQuat::Slerp(LiftTurn, Cradle, FMath::SmoothStep(.04f, .98f, T));
		}
		else if (Stage == 3)
		{
			Middle = Show + FVector(-2.f, S * 2.f, 1.4f) * FMath::Sin(T * UE_PI);
		}
		else
		{
			const float Way = T * T * (2.f - T);
			Middle = FMath::Lerp(Show, Mouth, Way);
		}
	}
	else
	{
		const FVector To = In.Look.UnrotateVector(Goal.GetLocation() - In.Eye);
		const FVector Offer = To.GetSafeNormal() * FMath::Min(To.Size() - 14.f, 72.f);
		const float Way = Stage < 2 ? 0.f : Stage == 2 ? FMath::InterpEaseInOut(0.f, 1.f, T, 2.2f) : 1.f;
		Middle = FMath::Lerp(Mouth, Offer, Way) + FVector(0.f, 0.f, 5.f * FMath::Sin(Way * UE_PI));
	}
	Thing = FTransform(Goal.GetRotation(), In.Eye + In.Look.RotateVector(Middle));
}

void FArms::Handle(FHand& Hand, const FArmsInput& In)
{
	const float Side = Hand.Side, T = FMath::Clamp(Part, 0.f, 1.f);
	const FVector Up = In.Frame.GetUpVector();
	const FVector Item = In.Eye + In.Look.RotateVector(Middle);
	const FVector Ahead = FVector::VectorPlaneProject(Item - In.Eye, Up).GetSafeNormal(UE_SMALL_NUMBER, In.Frame.GetForwardVector());

	// Down to it from above. In front of the face the palm points a little upwards: then the feathers hang down behind it and hide nothing. Roll + is palm inwards.
	const FQuat Down = FRotationMatrix::MakeFromZX(Up, Ahead).ToQuat() * FRotator(-30.f, -8.f * Side, 24.f * Side).Quaternion();
	const FQuat Before = In.Look * FRotator(63.f, -25.f * Side, 145.f * Side).Quaternion();
	const FQuat ToMouth = In.Look * FRotator(52.f, -58.f * Side, 98.f * Side).Quaternion();
	const FQuat Out = FRotationMatrix::MakeFromXZ(Item - In.Eye, Up).ToQuat() * FRotator(6.f, 0.f, 112.f * Side).Quaternion();
	const auto Hold = [this](const FVector& Centre, const FQuat& Turn) { return Centre - Turn.RotateVector(InHand()); };

	FQuat Turn = Before;
	float Grip = 1.f;
	if (Deed == EDeed::Take && Stage == 0)
	{
		// Quick at first, then it slows down above the thing with open fingers.
		const float Way = 1.f - FMath::Pow(1.f - T, 2.4f);
		const FVector From = In.Eye + In.Look.RotateVector(Hand.DeedFrom);
		Turn = FQuat::Slerp(In.Look * Hand.DeedTurn, Down, FMath::SmoothStep(0.f, 0.85f, T));
		const FVector Open = Hold(Item, Turn) + Turn.GetUpVector() * 7.f * (1.f - FMath::SmoothStep(0.7f, 1.f, T));
		Hand.Place = FMath::Lerp(From, Open, Way) + Up * 7.f * FMath::Sin(Way * UE_PI);
		Hand.Curl = FMath::Lerp(Hand.Curl, -22.f, Smooth(24.f, In.DeltaSeconds));
		Hand.Grip = FMath::Max(0.f, Hand.Grip - In.DeltaSeconds * 8.f);
		Hand.Turn = Turn;
	}
	else if (Deed == EDeed::Give && (Stage == 0 || Stage == 4))
	{
		if (Stage == 0)
		{
			Turn = FQuat::Slerp(In.Look * Hand.DeedTurn, ToMouth, FMath::SmoothStep(0.f, 0.9f, T));
			Hand.Place = FMath::Lerp(In.Eye + In.Look.RotateVector(Hand.DeedFrom), Hold(Item, Turn), FMath::InterpEaseInOut(0.f, 1.f, T, 2.f));
			Hand.Turn = Turn;
			Hand.Grip = FMath::SmoothStep(0.6f, 1.f, T);
		}
		else
		{
			// Lets go: fingers open first, then the hand goes home.
			const FVector Rest = Hand.Place;
			Hand.Place = FMath::Lerp(Hold(Item, Out), Rest, FMath::InterpEaseInOut(0.f, 1.f, T, 2.f));
			Hand.Turn = FQuat::Slerp(Out, Hand.Turn, FMath::SmoothStep(0.2f, 1.f, T));
			Hand.Grip = 1.f - FMath::SmoothStep(0.f, 0.35f, T);
			Hand.Curl = -16.f;
		}
	}
	else
	{
		if (Deed == EDeed::Take)
		{
			Grip = Stage == 1 ? FMath::InterpEaseInOut(0.f, 1.f, T, 1.6f) : 1.f;
			Turn = Stage == 1 ? Down : Stage == 2 ? FQuat::Slerp(In.Look * Hand.DeedTurn, Before, FMath::SmoothStep(0.f, 0.9f, T)) : Stage == 3 ? Before : FQuat::Slerp(Before, ToMouth, T);
			if (Stage == 1)
			{
				Hand.DeedTurn = In.Look.Inverse() * Down;
				InPalm = Down.Inverse() * Goal.GetRotation();
			}
			if (Stage == 3)
			{
				// It rolls it a little between the fingers.
				const float Shift = FMath::Sin(T * UE_PI);
				Turn = Turn * FRotator(17.f * Shift, 9.f * Shift * Side, 8.f * FMath::Sin(T * UE_TWO_PI)).Quaternion();
			}
		}
		else
		{
			Turn = Stage == 1 ? ToMouth : FQuat::Slerp(ToMouth, Out, Stage == 2 ? FMath::SmoothStep(0.f, 1.f, T) : 1.f);
		}
		Hand.Turn = Turn;
		Hand.Place = Hold(Item, Turn);
		Hand.Curl = -6.f;
		Hand.Grip = Grip;
	}
	if (bThing)
	{
		Thing.SetRotation(Hand.Turn * InPalm);          // it turns with the hand that holds it
	}
	Hand.Spring = In.Frame.UnrotateVector(Hand.Place - In.Eye);
	Hand.SpringSpeed = FVector::ZeroVector;
}

FVector FArms::InHand() const
{
	const float Roll = Deed == EDeed::Give ? 1.f : Stage < 2 ? 0.f : Stage == 2 ? FMath::SmoothStep(.04f, .98f, Part) : 1.f;
	return FVector(3.f - 4.f * Roll, 0.f, -(Radius * HeldSize + 2.f) + Roll);
}

void FArms::CloseRound(FHand& Hand) const
{
	const FVector Ball = Hand.Rest[Palm].GetLocation() - Wrist + InHand();
	const FVector Shell = FVector(18.5f, 9.7f, 5.9f) * HeldSize + FVector(FingerHalf);
	const auto Local = [&](FVector P) { return (InPalm.UnrotateVector(P - Ball) - FVector(-1.f, 0.f, 1.1f) * HeldSize) / Shell; };
	const float Claw[MaxFingers] = { 6.f, 6.6f, 5.4f };
	for (int32 Finger = 0; Finger < Hand.Fingers; ++Finger)
	{
		const FTransform* Joint = Hand.Joint[Finger];
		const FVector Along = Joint[1].GetLocation() - Joint[0].GetLocation();
		const FQuat Way(FVector::UpVector, FMath::Atan2(Along.Y, Along.X));
		const float Length = Along.Size() / .42f;
		const FVector Links[] = { Along, Joint[2].GetLocation() - Joint[1].GetLocation(), Way.RotateVector(FRotator(-38.f, 0.f, 0.f).Vector()) * (.25f * Length) };
		const FVector Hook = Way.RotateVector(FRotator(-76.f, 0.f, 0.f).Vector()) * Claw[Finger];
		// Check the whole curve: the hook can reach the shell before the pad does.
		const auto Clears = [&](float Bend)
		{
			const float Angles[] = { Bend, Bend * 1.65f + 14.f, Bend * 2.f + 19.f, Bend * 2.f + 19.f };
			FVector From = Joint[0].GetLocation();
			FVector Start = Local(From);
			for (int32 I = 0; I < 4; ++I)
			{
				const FQuat Turn = Way * FRotator(-Angles[I], 0.f, 0.f).Quaternion() * Way.Inverse();
				From += Turn.RotateVector(I == 3 ? Hook : Links[I]);
				const FVector End = Local(From);
				if (FMath::PointDistToSegment(FVector::ZeroVector, Start, End) < 1.f)
				{
					return false;
				}
				Start = End;
			}
			return true;
		};
		float Open = -32.f, Closed = 70.f;
		for (int32 I = 0; I < 8; ++I)
		{
			const float Mid = (Open + Closed) * .5f;
			if (Clears(Mid)) { Open = Mid; }
			else { Closed = Mid; }
		}
		Hand.Close[Finger][0] = Open;
		Hand.Close[Finger][1] = Open * .65f + 14.f;
		Hand.Close[Finger][2] = Open * .35f + 5.f;
	}
}

void FArms::Pose(FHand& Hand, const FArmsInput& In)
{
	const FVector Up = In.Frame.GetUpVector();
	const float Side = Hand.Side;
	const float Time = Hand.Mesh->GetWorld()->GetTimeSeconds();
	const float Swing = FMath::Sin(Phase * UE_TWO_PI - .6f) * Side * Tuck;
	const FVector Motion = In.ShoulderShift + FVector(-In.Twist * Side, 0.f, -In.Roll * .23f * Side);
	FVector Root = In.Eye + FQuat::Slerp(In.Frame, In.Look, 0.9f).RotateVector(Sided(Shoulder, Hand.Side));
	Root += In.Frame.RotateVector(Motion);
	const FVector At[] = { Hand.Rest[Upper].GetLocation(), Hand.Rest[Fore].GetLocation(), Hand.Rest[Palm].GetLocation() };
	const double UpperLength = FVector::Dist(At[0], At[1]), ForeLength = FVector::Dist(At[1], At[2]);

	FQuat PalmTurn = Hand.Turn;
	FVector Target = Hand.Place + PalmTurn.RotateVector(Wrist);
	FVector Pole = FMath::Lerp(FVector(-14.f, 30.f, -20.f), FVector(-34.f, 22.f, 2.f), Tuck);
	if (In.bOutside && Deed == EDeed::None && !In.bGround)
	{
		const float Gust = 2.8f * FMath::Sin(Time * 3.8f + Side) + 1.4f * FMath::Sin(Time * 7.3f - Side);
		const float Elevation = 5.f + 43.f * In.Stroke + Gust - In.Roll * Side;
		const float Sweep = 79.f + 11.f * In.Stroke + 9.f * In.Recovery + Gust;
		const FVector Wing = FRotator(Elevation, Sweep * Side, 0.f).Vector() * (66.f - 15.f * In.Recovery);
		Target = FMath::Lerp(Target, Root + In.Frame.RotateVector(Wing), In.Spread);
		Pole = FMath::Lerp(Pole, FVector(-38.f, 15.f, 9.f + 28.f * In.Recovery), In.Spread);
		const FRotator Fan(Elevation - 19.f * In.Recovery, Side * (Sweep + 9.f), Side * (6.f - 16.f * In.Stroke));
		PalmTurn = FQuat::Slerp(PalmTurn, In.Frame * Fan.Quaternion(), In.Spread);
	}
	const FVector Hint = Root + In.Frame.RotateVector(Sided(Pole, Side));
	FVector Elbow, End;
	AnimationCore::SolveTwoBoneIK(Root, Root + FVector::DownVector, Target, Hint, Target, Elbow, End, UpperLength, ForeLength, false, 1.0, 1.0);
	float Fold = In.Fold;
	if (Deed != EDeed::None)
	{
		Fold *= Stage == 0 ? 1.f - FMath::SmoothStep(0.f, 1.f, Part) : 0.f;
	}
	if (Fold > 0.f)
	{
		const FVector Breast = In.Eye + In.Frame.RotateVector(FVector(4.f, Side * 13.f, 2.f + In.Cushion) + Motion);
		const float Settle = 1.2f * FMath::Sin(Time * 2.7f + Side * .4f) + 3.f * Swing;
		Root = FMath::Lerp(Root, Breast, Fold);
		Elbow = FMath::Lerp(Elbow, Breast + In.Frame.RotateVector(FVector(-33.f, Side * (6.f + Swing), 1.f + Settle)), Fold);
		End = FMath::Lerp(End, Breast + In.Frame.RotateVector(FVector(2.f, Side * (7.f + Swing), -6.f - Settle)), Fold);
		PalmTurn = FQuat::Slerp(PalmTurn, In.Frame * FRotator(-83.f - 2.f * Settle, Side * 9.f, Side * 85.f).Quaternion(), Fold);
	}
	if (&Hand == &Hands[One] && Deed == EDeed::Take && Stage == 1 && Part >= 1.f)
	{
		const FVector Grip = End + PalmTurn.RotateVector(InHand() - Wrist);
		if (FVector::Dist(Grip, Goal.GetLocation()) > Radius)
		{
			Deed = EDeed::None;
		}
		else
		{
			Stage = 2;
			Part = 0.f;
			LiftFrom = Middle;
			LiftTurn = InPalm;
			bThing = true;
			if (OnGrip) { OnGrip(); }
		}
	}

	Hand.Mesh->SetWorldLocationAndRotation(Root, FQuat::Identity);
	const FVector Back = PalmTurn.GetUpVector();
	const FQuat Turns[] = {
		FRotationMatrix::MakeFromXZ(Elbow - Root, Up).ToQuat(),
		FRotationMatrix::MakeFromXZ(End - Elbow, FMath::Lerp(Up + Back, Back, Fold)).ToQuat(),
		PalmTurn };
	const FVector Places[] = { Root, Elbow, End };
	for (int32 Bone = 0; Bone < BoneCount; ++Bone)
	{
		const FTransform Moved(Turns[Bone], Places[Bone] - Root - Turns[Bone].RotateVector(At[Bone]));
		Hand.Mesh->SetBoneTransformByName(Names[Bone], Hand.Rest[Bone] * Moved, EBoneSpaces::ComponentSpace);
	}

	const FQuat Folded = In.Frame * FRotator(-13.f - 4.f * Swing, 0.f, Side * 82.f).Quaternion();
	for (int32 I = 0; I < Quills; ++I)
	{
		const float K = float(I) / (Quills - 1);
		const int32 Parent = Hand.Shaft[I].GetLocation().X < At[Palm].X ? Fore : Palm;
		const FVector Pivot = Places[Parent] - Root + Turns[Parent].RotateVector(Hand.Shaft[I].GetLocation() - At[Parent]);
		const float Bend = (In.Recovery * 19.f - In.Stroke * 9.f + 2.f * FMath::Sin(11.f * Time - K * 3.f)) * In.Spread;
		const FQuat Fan = FQuat::Slerp(Turns[Parent], Folded, Fold);
		const FQuat Turn = Fan * FRotator(Bend, Side * Fold * (20.f + 44.f * K * K), 0.f).Quaternion();
		const FTransform Moved(Turn, Pivot - Turn.RotateVector(Hand.Shaft[I].GetLocation()));
		Hand.Mesh->SetBoneTransformByName(Hand.Feather[I], Hand.Shaft[I] * Moved, EBoneSpaces::ComponentSpace);
	}
	const float Share[] = { 0.62f, 0.45f, 0.30f };
	for (int32 Finger = 0; Finger < Hand.Fingers; ++Finger)
	{
		const FTransform* Joint = Hand.Joint[Finger];
		const FVector Along = Joint[1].GetLocation() - Joint[0].GetLocation();
		const FQuat Way(FVector::UpVector, FMath::Atan2(Along.Y, Along.X));
		// Not all at once: one finger after the other, and never quite still.
		const float Grip = FMath::SmoothStep(0.10f * Finger, 0.70f + 0.10f * Finger, Hand.Grip);
		const float Alive = 1.6f * FMath::Sin(Time * 1.3f + Finger * 1.9f + Hand.Side);
		FVector Place = End + PalmTurn.RotateVector(Joint[0].GetLocation() - At[Palm]);
		FQuat Turn = PalmTurn;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float Curl = FMath::Lerp(Hand.Curl, 34.f + 8.f * Swing, Fold);
			const float Bend = FMath::Lerp((Curl + Alive) * Share[Index], Hand.Close[Finger][Index], Grip);
			Turn = Turn * Way * FRotator(-Bend, 0.f, 0.f).Quaternion() * Way.Inverse();
			const FVector Pivot = Joint[Index].GetLocation();
			const FTransform Moved(Turn, Place - Root - Turn.RotateVector(Pivot));
			Hand.Mesh->SetBoneTransformByName(*FString::Printf(TEXT("f%d%c"), Finger, TEXT("abc")[Index]), Joint[Index] * Moved, EBoneSpaces::ComponentSpace);
			if (Index < 2)
			{
				Place += Turn.RotateVector(Joint[Index + 1].GetLocation() - Pivot);
			}
		}
	}
}
