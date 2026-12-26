#include "RaptorPose.h"

#include "Arms.h"
#include "Engine/World.h"
#include "TwoBoneIK.h"

void FRaptorPose::Setup(UPoseableMeshComponent* Mesh)
{
	Bones.Setup(Mesh);
	Pelvis = Bones.Find(TEXT("pelvis"));
	Breast = Bones.Find(TEXT("breast"));
	Skull = Bones.Find(TEXT("skull"));
	Jaw = Bones.Find(TEXT("jaw"));
	Eyes[0] = Bones.Find(TEXT("eye_l"));
	Eyes[1] = Bones.Find(TEXT("eye_r"));
	Tail = Bones.Row(TEXT("tail"));
	Legs[0] = { Bones.Find(TEXT("hip_l")), Bones.Find(TEXT("knee_l")), Bones.Find(TEXT("hock_l")), Bones.Find(TEXT("toes_l")), {} };
	Legs[1] = { Bones.Find(TEXT("hip_r")), Bones.Find(TEXT("knee_r")), Bones.Find(TEXT("hock_r")), Bones.Find(TEXT("toes_r")), {} };
}

void FRaptorPose::Prepare(FArmsInput& In, float Phase, float Lean, float Time, bool bBusy)
{
	const auto Ease = [&In](float Rate) { return 1.f - FMath::Exp(-Rate * In.DeltaSeconds); };
	const auto Pulse = [](float T, float Start, float Top, float End, float Rest)
	{
		return FMath::SmoothStep(Start, Top, T) - FMath::SmoothStep(End, Rest, T);
	};
	const float Lift = Pulse(In.Flap, 0.f, .2f, .22f, .46f);
	const float Drive = Pulse(In.Flap, .39f, .63f, .65f, .99f);
	Stroke = FMath::Lerp(Stroke, Lift - Drive, Ease(38.f));
	In.Stroke = Stroke;
	In.Recovery = Pulse(In.Flap, .66f, .82f, .84f, 1.f) + Lift * .42f;
	In.Spread = FMath::Max(In.Glide, Pulse(In.Flap, 0.f, .17f, .65f, 1.f));
	if (!In.bOutside)
	{
		for (FLeg& Leg : Legs) { Leg.Base.Reset(); }
		return;
	}

	const float Speed = In.Frame.UnrotateVector(In.Velocity).Size2D();
	Run = FMath::Lerp(Run, In.bGround ? FMath::Clamp(Speed / In.FullSpeed, 0.f, 1.f) : 0.f, Ease(14.f));
	if (In.bGround) { Impact = FMath::Max(Impact, Descent); }
	Descent = In.bGround ? 0.f : FMath::Clamp(-float(In.Velocity.Z) / 1100.f, 0.f, 1.f);
	Impact *= 1.f - Ease(9.f);
	Trail = FMath::Lerp(Trail, Lean + 4.f * Stroke, Ease(5.f));
	const float Beat = Phase * UE_TWO_PI;
	const float Idle = In.Fold * (1.f - FMath::SmoothStep(.02f, .5f, Run));
	const float T = FMath::Fmod(Time, 9.7f);
	Glance = Idle * (24.f * Pulse(T, .55f, .78f, 1.6f, 2.f) - 21.f * Pulse(T, 2.8f, 3.1f, 4.f, 4.45f)
		+ 32.f * Pulse(T, 4.68f, 4.94f, 5.85f, 6.31f) - 29.f * Pulse(T, 7.5f, 7.72f, 8.58f, 8.96f));
	Inspect = Idle * (Pulse(T, 1.55f, 1.94f, 2.23f, 2.63f) + Pulse(T, 5.42f, 5.79f, 6.f, 6.54f));
	Breath = FMath::Sin(3.2f * Time + .37f * FMath::Sin(Time * 1.19f));
	Weight = Idle * (2.9f * FMath::Sin(1.7f * Time) + .8f * FMath::Sin(.73f * Time)) + 3.6f * Run * FMath::Sin(Beat);
	In.Roll = Lean - Weight * 1.2f;
	In.Twist = Run * 3.5f * FMath::Cos(Beat) + Glance * .04f;
	const float Free = bBusy ? 0.f : 1.f;
	In.ShoulderShift = FVector(Inspect * 4.f + Run * 3.f - Stroke * 2.f + 2.5f * Idle, Weight * .68f + Glance * .055f,
		In.Fold * (1.6f - Run * 6.f) + Idle * 4.5f + Breath * .95f - Inspect * 4.f - 3.8f * Stroke - 6.f * Impact) * Free;
	In.Twist *= Free;
	In.Roll *= Free;
}

void FRaptorPose::Update(const AActor& Owner, const FArmsInput& In, const FVector& Shoulders, float Phase, float Lean, float Pitch, float Seated)
{
	if (!Bones.Num()) { return; }
	const FTransform Frame = Owner.GetActorTransform();
	const float Time = Owner.GetWorld()->GetTimeSeconds();
	const float Beat = Phase * UE_TWO_PI;
	const FVector Velocity = Frame.InverseTransformVectorNoScale(In.Velocity);
	const float Rise = 4.f + In.Cushion + In.Fold * (8.f - 8.5f * Run) + .6f * Breath
		- 3.7f * Run * FMath::Cos(2.f * Beat - .72f) - 8.f * Seated - 4.f * In.Glide - 8.f * Impact;
	Bones.Turn(Pelvis, FRotator(1.8f * Inspect + Stroke * 4.f, -In.Twist, Lean * .45f + Weight),
		FVector(Seated * 19.f + In.Fold * 3.f - Inspect * 2.f, Weight, Rise));
	const FVector Chest = Frame.InverseTransformPosition(Shoulders);
	Bones.Put(Breast, Chest, FRotator(-Pitch * .12f - 5.f * In.Fold - Inspect * 17.f - 12.f * Run + 2.f * Breath + 6.f * Stroke,
		Glance * .32f + In.Twist, In.Roll).Quaternion());
	const FVector Neck = Bones.Moved(Breast).TransformPosition(Bones.Joint(Skull));
	const float Nod = Pitch * .52f - Inspect * 22.f + 1.7f * FMath::Sin(Time * 2.f) - 2.f * Stroke;
	Bones.Put(Skull, Neck, FRotator(Nod, Glance + Lean, Lean * .38f - Glance * .23f + Inspect * 9.f).Quaternion());
	Bones.Turn(Jaw, FRotator(-5.f * Run - 2.f * (1.f + Breath) - 5.f * Inspect, 0.f, 0.f));
	const float Blink = 1.f - FMath::SmoothStep(.025f, .105f, FMath::Abs(FMath::Fmod(Time + .27f * FMath::Sin(Time), 3.37f) - 1.24f));
	for (int32 I = 0; I < 2; ++I)
	{
		Bones.Turn(Eyes[I], FRotator::ZeroRotator, FVector(0.f, (I ? -2.35f : 2.35f) * Blink, 0.f));
	}
	for (int32 I = 0; I < Tail.Num(); ++I)
	{
		const float Sway = 1.8f * FMath::Sin(Time * 2.3f - I * .55f) + Run * 2.2f * FMath::Sin(Beat - I * .43f);
		const float Flex = .85f * FMath::Sin(Time * 1.9f - I * .4f) - Inspect * 1.7f + .8f * In.Fold - Trail * .42f;
		Bones.Turn(Tail[I], FRotator(Flex, Sway - Lean * .85f + Glance * .047f, 0.f));
	}

	const FVector Along = Velocity.GetSafeNormal2D();
	const FVector Up = Frame.GetUnitAxis(EAxis::Z);
	const float Speed = Velocity.Size2D();
	const float Stride = Speed / (1.7f + 2.3f * FMath::Pow(FMath::Min(1.f, Speed / In.FullSpeed), .7f));
	const float Stance = FMath::Min(.56f, 36.f / FMath::Max(Stride, 1.f));
	for (int32 I = 0; I < 2; ++I)
	{
		FLeg& Leg = Legs[I];
		const FVector Hip = Bones.Moved(Pelvis).TransformPosition(Bones.Joint(Leg.Hip));
		const float Side = I ? 1.f : -1.f;
		const float Step = FMath::Frac(Phase + .5f * I);
		const float Swing = FMath::Clamp((Step - Stance) / (1.f - Stance), 0.f, 1.f);
		const float Reach = Swing > 0.f ? FMath::SmoothStep(.12f, .86f, Swing) - .5f : .5f - Step / Stance;
		const float Lift = FMath::Sin(UE_PI * Swing) * (1.2f - .4f * Swing) * 19.f * Run;
		FVector Foot = Bones.Joint(Leg.Toes) + Along * (Reach * Stance * Stride);
		Foot += FVector((2.f + 4.f * Side) * In.Fold * (1.f - Run), -Side * 3.f * In.Fold, 0.f);
		FQuat Sole = FQuat::Identity;
		if (In.bGround)
		{
			const bool bPlant = Speed < 12.f || Swing <= 0.f;
			if (!bPlant) { Leg.Base.Reset(); }
			const FVector At = Frame.TransformPosition(Foot);
			FHitResult Hit;
			if (const USceneComponent* Base = Leg.Base.Get())
			{
				const FTransform Now = Leg.Contact * Base->GetComponentTransform();
				if (FVector::DistSquared(Now.GetLocation(), At + Up * In.Cushion) < FMath::Square(14.f))
				{
					Foot = Frame.InverseTransformPosition(Now.GetLocation());
					Sole = Frame.GetRotation().Inverse() * Now.GetRotation();
				}
				else { Leg.Base.Reset(); }
			}
			if (!Leg.Base.IsValid() && Owner.GetWorld()->LineTraceSingleByChannel(Hit, At + Up * (32.f + In.Cushion), At - Up * 19.f, FArms::Touch,
				FCollisionQueryParams(SCENE_QUERY_STAT(RaptorFoot), true, &Owner)) && !Hit.bStartPenetrating && (Hit.ImpactNormal | Up) > 0.45f)
			{
				Foot = Frame.InverseTransformPosition(Hit.ImpactPoint + Hit.ImpactNormal * 2.f);
				Sole = FQuat::FindBetweenNormals(FVector::UpVector, Frame.InverseTransformVectorNoScale(Hit.ImpactNormal));
				if (bPlant)
				{
					Leg.Base = Hit.GetComponent();
					Leg.Contact = (FTransform(Sole, Foot) * Frame).GetRelativeTransform(Leg.Base->GetComponentTransform());
				}
			}
			Foot.Z += Lift;
			Sole *= FRotator(-Lift * 2.3f, 0.f, 0.f).Quaternion();
		}
		else
		{
			Leg.Base.Reset();
			Foot = Bones.Joint(Leg.Toes) + FVector(-9.f - 15.f * In.Spread + Side * 3.f, Side * 9.f * In.Spread, 10.f + 15.f * In.Spread - 5.f * Stroke);
			Sole = FRotator(-64.f - 74.f * In.Spread - 12.f * Stroke, 0.f, 0.f).Quaternion();
		}
		const FVector Thigh = Bones.Joint(Leg.Knee) - Bones.Joint(Leg.Hip);
		const FVector Shin = Bones.Joint(Leg.Hock) - Bones.Joint(Leg.Knee);
		const FVector Ankle = Bones.Joint(Leg.Toes) - Bones.Joint(Leg.Hock);
		const FVector Target = Foot - FRotator(-22.f * In.Fold - Lift - 80.f * In.Spread, 0.f, 0.f).RotateVector(Ankle);
		FVector Knee, Hock;
		AnimationCore::SolveTwoBoneIK(Hip, Bones.Joint(Leg.Knee), Target, Hip + FVector(50.f, 0.f, 0.f), Target,
			Knee, Hock, Thigh.Size(), Shin.Size(), false, 1., 1.);
		Bones.Put(Leg.Hip, Hip, FQuat::FindBetweenVectors(Thigh, Knee - Hip));
		Bones.Put(Leg.Knee, Knee, FQuat::FindBetweenVectors(Shin, Hock - Knee));
		const FQuat AnkleTurn = FQuat::FindBetweenVectors(Ankle, Foot - Hock);
		Bones.Put(Leg.Hock, Hock, AnkleTurn);
		Bones.Put(Leg.Toes, Hock + AnkleTurn.RotateVector(Ankle), Sole);
	}
}
