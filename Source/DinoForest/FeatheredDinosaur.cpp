#include "FeatheredDinosaur.h"
#include "ForestInput.h"

#include "Beetle.h"
#include "Dinosaur.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentStreaming.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "Engine/GameViewportClient.h"
#include "FallingLeaves.h"
#include "ForestPlayerController.h"
#include "ForestSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"

const FName AFeatheredDinosaur::ClimbTag(TEXT("Climb"));

namespace
{
	constexpr float Radius = 34.f;
	constexpr float EyeHeight = 9.f;             // above the middle of the body
	constexpr float GroundSlope = 0.6f;          // a surface whose normal points up more than this is ground
	constexpr float FieldOfView = 88.f;
	constexpr float Thin = 34.f;                 // a twig: 7 cm in a world of five times life size
	constexpr float MostTurn = 2.4f;             // radians a second: faster round a branch or a trunk makes people sick
	constexpr float MostTilt = 180.f;            // degrees per second, excluding player input
	constexpr float GripRange = Radius + 10.f;
	constexpr float FallGravity = 2.f;
	constexpr float GlideGravity = 0.25f;
	constexpr float OpenLens = 2.4f;             // f-stop when it looks closely at something
	constexpr float SeatAhead = 38.f, SeatUp = 20.f;      // where the eyes go when it sits and leans over the nest

	float Smooth(float Rate, float DeltaSeconds) { return 1.f - FMath::Exp(-Rate * DeltaSeconds); }
	bool CanClimb(const FHitResult& Hit) { return Hit.Component.IsValid() && Hit.Component->ComponentHasTag(AFeatheredDinosaur::ClimbTag); }
}

AFeatheredDinosaur::AFeatheredDinosaur()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;

	// A ball: it collides the same way whichever direction is up.
	GetCapsuleComponent()->InitCapsuleSize(Radius, Radius);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(FieldOfView);
	// The arms are drawn at half the distance and half the size: they look the same, and moss and leaves never cut through them.
	Camera->SetEnableFirstPersonScale(true);
	Camera->SetFirstPersonScale(0.5f);

	const auto Arm = [this](const TCHAR* Name)
	{
		UPoseableMeshComponent* Mesh = CreateDefaultSubobject<UPoseableMeshComponent>(Name);
		Mesh->SetupAttachment(GetCapsuleComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetBoundsScale(3.f);
		Mesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		return Mesh;
	};
	LeftArm = Arm(TEXT("LeftArm"));
	RightArm = Arm(TEXT("RightArm"));
	Raptor = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Raptor"));
	Raptor->SetupAttachment(GetCapsuleComponent());
	Raptor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Raptor->SetBoundsScale(2.f);
	Raptor->SetVisibility(false);
	const auto Part = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Mesh;
	};
	HeldBeetle = Part(TEXT("HeldBeetle"), GetCapsuleComponent());
	HeldBeetle->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	Shadow = Part(TEXT("Shadow"), GetCapsuleComponent());
	Shadow->SetHiddenInGame(true);
	Shadow->SetCastHiddenShadow(true);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->GravityScale = FallGravity;
	Move->MaxAcceleration = 4600.f;
	Move->BrakingDecelerationWalking = 3000.f;
	Move->GroundFriction = 7.f;
	Move->BrakingDecelerationFalling = 200.f;
	Move->AirControl = 0.6f;
	Move->MaxStepHeight = 22.f;
	Move->SetWalkableFloorAngle(65.f);
	Move->bOrientRotationToMovement = false;
	Move->PerchRadiusThreshold = 0.f;
	Move->bEnablePhysicsInteraction = true;       // cones and pebbles roll away
	Move->bPushForceScaledToMass = true;
	Move->PushForceFactor = 2600.f;
	Move->InitialPushForceFactor = 260.f;
	Move->TouchForceFactor = 0.4f;
}

void AFeatheredDinosaur::BeginPlay()
{
	Super::BeginPlay();
	View = FRotator(0.f, GetActorRotation().Yaw, 0.f).Quaternion();
	AimRotation = View;
	EyeNow = GetActorLocation() + View.GetUpVector() * EyeHeight;

	const auto Mesh = [](const TCHAR* Name) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Forest/Props/%s"), Name), nullptr, LOAD_NoWarn); };
	const auto Bones = [](const FString& Name)
	{
		return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Forest/Bones/%s/%s/SkeletalMeshes/%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn);
	};
	LeftArm->SetSkinnedAssetAndUpdate(Bones(TEXT("SK_Claw_L")));
	RightArm->SetSkinnedAssetAndUpdate(Bones(TEXT("SK_Claw_R")));
	Raptor->SetSkinnedAssetAndUpdate(Bones(TEXT("SK_Raptor")));
	Pose.Setup(Raptor);
	Arms.Setup(LeftArm, RightArm);
	Arms.OnStep = [this](const FVector& Place)
	{
		const float Speed = GetVelocity().Size() / SprintSpeed;
		Footstep(0.25f + 0.45f * Speed);
		if (!bClimbing && Speed > 0.75f && FMath::FRand() < 0.5f)
		{
			KickLeaves(Place, 1, 260.f);
		}
	};
	Shadow->SetStaticMesh(Mesh(TEXT("SM_DinosaurShadow")));
	PlantsKnow = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Forest/Materials/MPC_Player"), nullptr, LOAD_NoWarn);
	for (TActorIterator<AFallingLeaves> It(GetWorld()); It; ++It)
	{
		Leaves = *It;
	}
	LastPlace = GetActorLocation();
	HeldBeetle->SetStaticMesh(Mesh(TEXT("SM_Beetle")));
	HeldBeetle->SetVisibility(false);
	if (const UStaticMesh* Thing = HeldBeetle->GetStaticMesh())
	{
		const FVector Extent = Thing->GetBounds().BoxExtent;
		Half = Extent.GetMin();
	}
	Crunch = LoadObject<USoundBase>(nullptr, TEXT("/Game/Forest/Sound/S_Chew0"), nullptr, LOAD_NoWarn);
	Arms.OnGrip = [this]
	{
		DipSpeed -= 26.f;
		if (IsValid(Wanted))
		{
			Wanted->Taken();
		}
		Wanted = nullptr;
	};
	Arms.OnMouth = [this]
	{
		DipSpeed += 14.f;
		if (Crunch)
		{
			UGameplayStatics::PlaySound2D(this, Crunch, 0.55f, FMath::FRandRange(1.5f, 1.8f));
		}
	};
	Arms.OnGiven = [this]
	{
		FTransform Thing;
		Arms.Held(Thing);
		if (OnGiven)
		{
			OnGiven(FTransform(Thing.GetRotation(), Thing.GetLocation(), FVector(HeldSize)));
		}
	};

	const auto Sounds = [](const TCHAR* Name, TArray<TObjectPtr<USoundBase>>& Out)
	{
		for (int32 Index = 0; Index < 6; ++Index)
		{
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Forest/Sound/%s%d"), Name, Index), nullptr, LOAD_NoWarn))
			{
				Out.Add(Sound);
			}
		}
	};
	Sounds(TEXT("S_Leaf"), LeafSteps);
	Sounds(TEXT("S_Bark"), BarkSteps);
	WingBeat = LoadObject<USoundBase>(nullptr, TEXT("/Game/Forest/Sound/S_Wing"), nullptr, LOAD_NoWarn);
}

void AFeatheredDinosaur::SetupPlayerInputComponent(UInputComponent* Input)
{
	const UForestInput& Keys = UForestInput::Get();
	UEnhancedInputComponent* Enhanced = CastChecked<UEnhancedInputComponent>(Input);
	Enhanced->BindAction(Keys.Move, ETriggerEvent::Triggered, this, &AFeatheredDinosaur::OnMove);
	Enhanced->BindAction(Keys.Stick, ETriggerEvent::Triggered, this, &AFeatheredDinosaur::OnStick);
	Enhanced->BindAction(Keys.Mouse, ETriggerEvent::Triggered, this, &AFeatheredDinosaur::OnLook);
	Enhanced->BindAction(Keys.Jump, ETriggerEvent::Started, this, &AFeatheredDinosaur::Leap);
	Enhanced->BindAction(Keys.Jump, ETriggerEvent::Started, this, &AFeatheredDinosaur::SetGlide, true);
	Enhanced->BindAction(Keys.Jump, ETriggerEvent::Completed, this, &AFeatheredDinosaur::SetGlide, false);

	const auto Hold = [this, Input](const FKey& Key, void (AFeatheredDinosaur::*Set)(bool))
	{
		FInputKeyBinding Down(FInputChord(Key), IE_Pressed), Up(FInputChord(Key), IE_Released);
		Down.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, [this, Set] { (this->*Set)(true); });
		Up.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, [this, Set] { (this->*Set)(false); });
		// Shift must not stop the other keys from working, whichever is pressed first.
		Down.Chord.Key = Up.Chord.Key = Key;
		// A key let go during the pause must not count as held afterwards.
		Down.bExecuteWhenPaused = Up.bExecuteWhenPaused = true;
		Input->KeyBindings.Add(Down);
		Input->KeyBindings.Add(Up);
	};
	Hold(EKeys::LeftShift, &AFeatheredDinosaur::SetSprint);
	Hold(EKeys::Gamepad_RightTrigger, &AFeatheredDinosaur::SetSprint);
	Hold(EKeys::E, &AFeatheredDinosaur::SetSniff);
	Hold(EKeys::RightMouseButton, &AFeatheredDinosaur::SetSniff);
	Hold(EKeys::Gamepad_LeftTrigger, &AFeatheredDinosaur::SetSniff);
	Input->BindKey(EKeys::C, IE_Pressed, this, &AFeatheredDinosaur::LetGo);
	Input->BindKey(EKeys::Gamepad_FaceButton_Right, IE_Pressed, this, &AFeatheredDinosaur::LetGo);
	Input->BindKey(EKeys::V, IE_Pressed, this, &AFeatheredDinosaur::ToggleView);
	Input->BindKey(EKeys::Gamepad_RightThumbstick, IE_Pressed, this, &AFeatheredDinosaur::ToggleView);
}

void AFeatheredDinosaur::OnMove(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	Run(Axis.Y, Axis.X);
}

void AFeatheredDinosaur::Run(float Forward, float Right)
{
	if (bSitting)
	{
		bKeyHeld |= FMath::Abs(Forward) + FMath::Abs(Right) > 0.3f;
		return;
	}
	const FQuat Upright = SurfaceView();
	const FVector Direction = Upright.GetForwardVector() * Forward + Upright.GetRightVector() * Right;
	Wish = Direction.GetClampedToMaxSize(1.f);
	AddMovementInput(Wish);

	// Along a branch it finds back to the top by itself; on a trunk nothing pulls.
	const float Up = BodyUp().Z;
	if (bClimbing && Up > 0.f && !Wish.IsZero())
	{
		const float Level = 1.f - FMath::Abs(Wish.Z);
		const FVector Aside = (Wish ^ BodyUp()).GetSafeNormal();
		AddMovementInput(Aside, Aside.Z * Level * FMath::SmoothStep(0.05f, 0.45f, Up) * 0.9f);
	}
}

void AFeatheredDinosaur::OnLook(const FInputActionValue& Value)
{
	// On a Mac Unreal also hears the mouse while another app or window is in front (MacApplication.cpp, addGlobalMonitor).
	const UGameViewportClient* Client = GetWorld()->GetGameViewport();
	if (!FApp::HasFocus() || !Client || !Client->Viewport || !Client->Viewport->IsForegroundWindow())
	{
		return;
	}
	const FVector2D Moved = Value.Get<FVector2D>();
	const AForestPlayerController* Player = Cast<AForestPlayerController>(GetController());
	if (bAwake && Player && Player->IsMouseSteady())
	{
		Look(Moved * 2.5f);
	}
}

void AFeatheredDinosaur::OnStick(const FInputActionValue& Value)
{
	// A stick says how fast, a mouse says how far.
	Look(Value.Get<FVector2D>() * 150.f * GetWorld()->GetDeltaSeconds());
}

void AFeatheredDinosaur::Look(const FVector2D& Degrees)
{
	const UForestSettings* Settings = UForestSettings::Get();
	const float Speed = Settings ? Settings->LookSpeed : 1.f, Way = Settings && Settings->bInvertLook ? -1.f : 1.f;
	View = View * FQuat(FVector::UpVector, FMath::DegreesToRadians(Degrees.X * Speed));
	Pitch = FMath::Clamp(Pitch - Degrees.Y * Speed * Way, -80.f, 85.f);
}

bool AFeatheredDinosaur::IsInAir() const
{
	return GetCharacterMovement()->IsFalling();
}

void AFeatheredDinosaur::Sit(const FVector& Place, const FVector& Toward, const FVector& Centre)
{
	if (BodyUp().Z < GroundSlope || GetActorLocation().Z < Centre.Z - Radius)
	{
		return;
	}
	StandOn(FVector::UpVector, false);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->StopMovementImmediately();
	Move->DisableMovement();
	bSitting = true;
	bKeyHeld = bKeyFree = false;
	SitPart = 0.f;
	SitFrom = GetActorLocation();
	SitPlace = Place;
	SitCentre = Centre;
	SitLength = 0.32f + FVector::Dist(SitFrom, Place) / 900.f;
	SitLook = TurnUp(View, FVector::UpVector);
	PitchBefore = Pitch;
	const FRotator Aim = (Toward - Place - FVector(0.f, 0.f, EyeHeight + SeatUp)).Rotation();
	SitView = FRotator(0.f, Aim.Yaw, 0.f).Quaternion();
	SitPitch = Aim.Pitch;
	Footstep(0.35f);
}

void AFeatheredDinosaur::Stand()
{
	Arms.CancelGive();
	bSitting = false;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);       // finds the floor by itself
}

void AFeatheredDinosaur::UpdateSeat(float DeltaSeconds)
{
	Seated = FMath::Lerp(Seated, bSitting && SitPart > 0.5f ? 1.f : 0.f, Smooth(6.f, DeltaSeconds));
	if (!bSitting)
	{
		return;
	}
	const bool bArrived = SitPart >= 1.f;
	SitPart = FMath::Min(1.f, SitPart + DeltaSeconds / SitLength);
	const float T = FMath::SmoothStep(0.f, 1.f, SitPart);
	// Round the middle, not through whoever sits there.
	const FVector A = SitFrom - SitCentre, B = SitPlace - SitCentre;
	const float Angle = FMath::Atan2(A.Y, A.X), Turn = FMath::FindDeltaAngleRadians(Angle, FMath::Atan2(B.Y, B.X)), Now = Angle + Turn * T;
	const float Wide = FMath::Lerp(A.Size2D(), B.Size2D(), T);
	const float Hop = (18.f + 20.f * FMath::Abs(Turn)) * FMath::Sin(SitPart * UE_PI);
	if (!bArrived)
	{
		const FVector Next = SitCentre + FVector(FMath::Cos(Now) * Wide, FMath::Sin(Now) * Wide, FMath::Lerp(A.Z, B.Z, T) + Hop);
		FHitResult Hit;
		SetActorLocation(Next, true, &Hit);
		if (Hit.bBlockingHit)
		{
			Stand();
			return;
		}
		View = FQuat::Slerp(SitLook, SitView, T);
		Pitch = FMath::Lerp(PitchBefore, SitPitch, T);
		if (SitPart >= 1.f)
		{
			DipSpeed -= 60.f;
			Footstep(0.5f);
		}
	}
	else
	{
		const float Yaw = FRotator::NormalizeAxis(View.Rotator().Yaw - SitView.Rotator().Yaw);
		View = FRotator(0.f, SitView.Rotator().Yaw + FMath::Clamp(Yaw, -42.f, 42.f), 0.f).Quaternion();
		Pitch = FMath::Clamp(Pitch, -42.f, 18.f);
		if (bKeyHeld && bKeyFree)
		{
			Stand();
		}
	}
	bKeyFree |= !bKeyHeld;
	bKeyHeld = false;
}

void AFeatheredDinosaur::LookAt(const FVector& Target)
{
	const FVector Local = SurfaceView().UnrotateVector(Target - EyeNow);
	View = View * FQuat(FVector::UpVector, FMath::Atan2(Local.Y, Local.X));
	Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Z, Local.Size2D())), -80.f, 85.f);
}

bool AFeatheredDinosaur::IsOnGiant() const
{
	const UObject* Under = GetMovementBaseObject();
	return Under && Under->GetTypedOuter<ADinosaur>() != nullptr;
}

FVector AFeatheredDinosaur::BodyUp() const
{
	return -GetCharacterMovement()->GetGravityDirection();
}

FQuat AFeatheredDinosaur::TurnUp(const FQuat& From, const FVector& NewUp)
{
	const FVector Up = From.GetUpVector();
	if ((Up | NewUp) < -0.2f)
	{
		return FRotationMatrix::MakeFromZX(NewUp, From.GetForwardVector()).ToQuat();   // from the underside of a branch: roll, do not flip over
	}
	return (FQuat::FindBetweenNormals(Up, NewUp) * From).GetNormalized();
}

FQuat AFeatheredDinosaur::SurfaceView() const
{
	return TurnUp(View, BodyUp());
}

void AFeatheredDinosaur::StandOn(const FVector& Normal, bool bClimb)
{
	if (!bClimb)
	{
		RestBase.Reset();
	}
	Hanging = bClimb && bClimbing ? Hanging : 0.f;
	bClimbing = bClimb;
	LostSurface = 0.f;
	GetCharacterMovement()->SetGravityDirection(-Normal);
}

void AFeatheredDinosaur::Leap()
{
	if (bSitting)
	{
		if (SitPart >= 1.f)
		{
			Stand();
		}
		return;
	}
	if (AirTime > 0.14f)
	{
		Flap();
		return;
	}
	const FVector Up = BodyUp();
	const FVector Look = AimRotation.GetForwardVector();
	FVector Speed;
	if (bClimbing && Up.Z < 0.75f)
	{
		// Off a trunk: away from the bark, where it looks.
		FVector Away = Look;
		if ((Away | Up) < 0.25f)
		{
			Away = (Away + Up * (0.25f - (Away | Up))).GetSafeNormal();
		}
		Speed = Away * LeapSpeed + Up * 250.f + FVector::UpVector * 520.f;
	}
	else
	{
		Speed = FVector::VectorPlaneProject(GetVelocity(), FVector::UpVector) * 1.1f + FVector::UpVector * JumpUp;
	}
	StandOn(FVector::UpVector, false);
	GrabDelay = 0.22f;
	AirTime = 1.f;
	LaunchCharacter(Speed, true, true);
	Footstep(0.6f);
}

void AFeatheredDinosaur::Flap()
{
	if (FlapsLeft <= 0 || FlapTime < 0.28f)
	{
		return;
	}
	--FlapsLeft;
	FlapTime = 0.f;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->Velocity += View.GetForwardVector().GetSafeNormal2D() * FlapForward;
	Move->Velocity.Z = FMath::Clamp(Move->Velocity.Z, 0.f, FlapUp * 0.35f) + FlapUp;
	DipSpeed -= 70.f;
	if (WingBeat)
	{
		UGameplayStatics::PlaySound2D(this, WingBeat, 0.8f, FMath::FRandRange(0.92f, 1.1f));
	}
}

void AFeatheredDinosaur::LetGo()
{
	if (bClimbing)
	{
		const FVector Up = BodyUp();
		StandOn(FVector::UpVector, false);
		GrabDelay = 0.5f;
		LaunchCharacter(Up * 150.f, true, true);
	}
}

void AFeatheredDinosaur::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	DipSpeed -= FMath::Clamp(AirTime, 0.f, 1.2f) * 170.f;
	Footstep(FMath::Clamp(AirTime, 0.2f, 1.f));
	if (AirTime > 0.45f && !CanClimb(Hit))
	{
		KickLeaves(Hit.ImpactPoint, FMath::RoundToInt(FMath::Min(AirTime, 1.5f) * 9.f), 520.f);
	}
}

bool AFeatheredDinosaur::ProbeSurface(FVector& OutNormal) const
{
	// Rays that lean inwards follow the bark around thin branches.
	const FQuat Upright = SurfaceView();
	const FVector Up = BodyUp(), Forward = Upright.GetForwardVector(), Right = Upright.GetRightVector();
	const FVector Centre = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerSurface), true, this);
	FVector Sum = FVector::ZeroVector;
	for (int32 Index = 0; Index < 9; ++Index)
	{
		const float Angle = Index * UE_TWO_PI / 8.f;
		const FVector Side = Index == 8 ? FVector::ZeroVector : Forward * FMath::Cos(Angle) + Right * FMath::Sin(Angle);
		const FVector Start = Centre + Side * Radius * 0.7f;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + (-Up - Side * 0.45f) * GripRange, ECC_Pawn, Params)
			&& CanClimb(Hit) && FVector::DistSquared(Centre, Hit.ImpactPoint) <= FMath::Square(GripRange))
		{
			Sum += Hit.ImpactNormal * (Index == 8 ? 2.f : 1.f);
		}
	}
	OutNormal = Sum.GetSafeNormal();
	return !OutNormal.IsZero();
}

bool AFeatheredDinosaur::IsThin(const FHitResult& Hit) const
{
	// Back from behind: how far away is the other side?
	FHitResult Behind;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerThin), true, this);
	const FVector From = Hit.ImpactPoint - Hit.ImpactNormal * (Thin + 1.f);
	return Hit.Component.IsValid() && Hit.Component->LineTraceComponent(Behind, From, Hit.ImpactPoint - Hit.ImpactNormal, Params)
		&& !Behind.bStartPenetrating && (Behind.ImpactNormal | Hit.ImpactNormal) < 0.f;
}

void AFeatheredDinosaur::UpdateSurface(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bFalling = Move->IsFalling();
	const FVector Centre = GetActorLocation();
	GrabDelay = FMath::Max(0.f, GrabDelay - DeltaSeconds);
	AirTime = bFalling ? AirTime + DeltaSeconds : 0.f;
	FlapsLeft = bFalling ? FlapsLeft : FlapsPerFlight;

	const FCollisionShape Ball = FCollisionShape::MakeSphere(Radius * 0.7f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerGrab), false, this);
	const auto Sweep = [&](const FVector& Direction, FHitResult& Hit)
	{
		return GetWorld()->SweepSingleByChannel(Hit, Centre, Centre + Direction * (GripRange - Ball.GetSphereRadius()), FQuat::Identity, ECC_Pawn, Ball, Params)
			&& !Hit.bStartPenetrating;
	};
	FHitResult Hit;

	if (!bClimbing)
	{
		if (GrabDelay > 0.f)
		{
			return;
		}
		if (!bFalling && CanClimb(Move->CurrentFloor.HitResult))
		{
			StandOn(BodyUp(), true);
		}
		else
		{
			const FVector Direction = bFalling ? Move->Velocity.GetSafeNormal() : Wish.GetSafeNormal();
			bool bFound = !Direction.IsZero() && Sweep(Direction, Hit) && CanClimb(Hit);
			if (!bFound && bFalling && !Wish.IsZero())
			{
				// Already sliding along the bark: what counts is where it wants to go.
				bFound = Sweep(Wish.GetSafeNormal(), Hit) && CanClimb(Hit);
			}
			// Keep the approach velocity until Unreal lands us on a moving floor.
			if (bFound && bFalling && Hit.GetComponent()->Mobility == EComponentMobility::Movable && Move->IsWalkable(Hit))
			{
				return;
			}
			if (bFound && (bFalling || Hit.ImpactNormal.Z < GroundSlope) && !(bFalling && IsThin(Hit)))
			{
				const bool bWall = Hit.ImpactNormal.Z < GroundSlope;
				const FQuat Turn = FQuat::FindBetweenNormals(BodyUp(), Hit.ImpactNormal);
				StandOn(Hit.ImpactNormal, true);
				if (bFalling)
				{
					DipSpeed -= 90.f;
					Footstep(0.8f);
				}
				// Keep the speed along the bark instead of losing it on impact.
				const float Speed = Move->Velocity.Size();
				const FVector Along = bWall ? (Wish.IsZero() ? SurfaceView().GetForwardVector() : Turn.RotateVector(Wish)) : Move->Velocity.GetSafeNormal();
				Move->Velocity = FVector::VectorPlaneProject(Along, Hit.ImpactNormal).GetSafeNormal() * FMath::Min(Speed, SprintSpeed * ClimbFactor) * (Wish.IsZero() ? 0.2f : 1.f);
				return;
			}
		}
		if (!bClimbing)
		{
			return;
		}
	}

	// It holds on by touching: what drifts away from the bark falls.
	Hanging = bFalling ? Hanging + DeltaSeconds : 0.f;
	if (Hanging > 0.16f)
	{
		StandOn(FVector::UpVector, false);
		GrabDelay = 0.3f;
		return;
	}

	// Inner corners: the ground at the foot of a trunk, or the next branch.
	if (!Wish.IsZero() && Sweep(Wish.GetSafeNormal(), Hit))
	{
		if (!CanClimb(Hit) && Hit.ImpactNormal.Z > GroundSlope)
		{
			StandOn(FVector::UpVector, false);
			GrabDelay = 0.15f;
			return;
		}
		// Head-on only: a side branch that is just brushed must not turn it away.
		if (CanClimb(Hit) && (Hit.ImpactNormal | BodyUp()) < 0.7f && (Hit.ImpactNormal | Wish.GetSafeNormal()) < -0.6f)
		{
			StandOn(Hit.ImpactNormal, true);
			return;
		}
	}

	// At rest the same patch of skin can move. Resampling its triangles each frame made the view rock back and forth.
	const FHitResult& Floor = Move->CurrentFloor.HitResult;
	if (!bFalling && Wish.IsZero() && Move->Velocity.SizeSquared() < 1.f && CanClimb(Floor)
		&& FVector::DistSquared(Centre, Floor.ImpactPoint) <= FMath::Square(GripRange))
	{
		const FQuat Rotation = Floor.GetComponent()->GetComponentQuat();
		if (RestBase == Floor.Component)
		{
			const FQuat Turn = Rotation * RestRotation.Inverse();
			View = (Turn * View).GetNormalized();
			StandOn(Turn.RotateVector(BodyUp()).GetSafeNormal(), true);
		}
		RestBase = Floor.Component;
		RestRotation = Rotation;
		return;
	}
	RestBase.Reset();
	FVector Normal;
	if (ProbeSurface(Normal))
	{
		const FQuat Turn = FQuat::FindBetweenNormals(BodyUp(), Normal);
		StandOn(FQuat::Slerp(FQuat::Identity, Turn, Smooth(18.f, DeltaSeconds)).RotateVector(BodyUp()), true);
	}
	else if (bFalling || (LostSurface += DeltaSeconds) > 0.12f || !CanClimb(Move->CurrentFloor.HitResult)
		|| FVector::DistSquared(Centre, Move->CurrentFloor.HitResult.ImpactPoint) > FMath::Square(GripRange))
	{
		StandOn(FVector::UpVector, false);
	}
}

void AFeatheredDinosaur::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	OpenEyes();
	UpdateSeat(DeltaSeconds);
	const FQuat Before = View;
	if (!bSitting)
	{
		UpdateSurface(DeltaSeconds);
	}
	Glide(DeltaSeconds);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed = GetVelocity().Size(), Turned = FMath::Acos(FMath::Clamp(UpBefore | BodyUp(), -1.f, 1.f));
	UpBefore = BodyUp();
	const float Now = bClimbing && !Move->IsFalling() && Speed > 40.f && DeltaSeconds > 0.f ? FMath::Min(Turned / (Speed * DeltaSeconds), 1.f / Radius) : 0.f;
	Bend = bClimbing ? FMath::Lerp(Bend, Now, Smooth(Now > Bend ? 20.f : 4.f, DeltaSeconds)) : 0.f;
	Move->MaxWalkSpeed = FMath::Min((bSprinting ? SprintSpeed : RunSpeed) * (bClimbing ? ClimbFactor : 1.f), MostTurn / FMath::Max(Bend, 0.0001f));
	if (bClimbing && !Move->IsFalling())
	{
		Move->Velocity = Move->Velocity.GetClampedToMaxSize(FMath::Max(Move->MaxWalkSpeed, Speed - 6000.f * DeltaSeconds));
	}

	const FQuat Upright = TurnUp(View, BodyUp());
	const FQuat Target = FQuat::Slerp(View, Upright, Smooth(9.f, DeltaSeconds));
	const float Far = FMath::RadiansToDegrees(Before.AngularDistance(Target));
	View = FQuat::Slerp(Before, Target, FMath::Min(1.f, MostTilt * DeltaSeconds / FMath::Max(Far, 0.001f))).GetNormalized();
	SetActorRotation(SurfaceView());
	UpdateCamera(DeltaSeconds);
	Wish = FVector::ZeroVector;
}

/** The first frames of a level take long, while everything is set up: black until they come evenly, then the picture fades in. */
void AFeatheredDinosaur::OpenEyes()
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (bAwake || !Player || !Player->PlayerCameraManager)
	{
		return;
	}
	const float Took = FApp::GetDeltaTime();
	Asleep += Took;
	Steady = Took < 0.045f ? Steady + 1 : 0;
	// Light, brightness and sharp textures need a moment too, or they change while one looks.
	const bool bSharp = IStreamingManager::Get().GetNumWantingResources() == 0 || Asleep > 2.5f;
	const bool bReady = (Steady >= 24 && Asleep > 1.f && bSharp) || Asleep > 5.f;
	UForestSettings* Settings = UForestSettings::Get();
	if (bReady && Settings)
	{
		Settings->DetectOnce();      // while it is still black
	}
	bAwake = bReady && !(Settings && Settings->IsMeasuring());
	if (bAwake)
	{
		UE_LOG(LogTemp, Display, TEXT("Eyes open after %.2f s"), Asleep);
		Player->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.9f, FLinearColor::Black, true);
	}
	else
	{
		Player->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, true);
	}
}

void AFeatheredDinosaur::Glide(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bOn = bGlideHeld && !bClimbing && Move->IsFalling() && Move->Velocity.Z < 150.f;
	if (!Move->IsFalling())
	{
		bCheckedHeight = false;
	}
	if (bOn && !bCheckedHeight && AirTime > 0.3f)
	{
		bCheckedHeight = true;
		const FVector Here = GetActorLocation();
		if (!GetWorld()->LineTraceTestByChannel(Here, Here - FVector::UpVector * 1250.f, ECC_Pawn, FCollisionQueryParams(SCENE_QUERY_STAT(GlideHeight), false, this)))
		{
			SlowFlight = 0.55f;
		}
	}
	if (SlowFlight > 0.f)
	{
		SlowFlight = bOn ? FMath::Max(0.f, SlowFlight - float(FApp::GetDeltaTime())) : 0.f;
		const float Ease = FMath::Sin(UE_PI * SlowFlight / 0.55f);
		UGameplayStatics::SetGlobalTimeDilation(this, 1.f - 0.28f * Ease * Ease);
	}
	Move->GravityScale = bOn ? GlideGravity : FallGravity;
	Gliding = FMath::Lerp(Gliding, bOn ? 1.f : 0.f, Smooth(7.f, DeltaSeconds));
	GlidedFor += bOn ? DeltaSeconds : 0.f;
	FlapTime += DeltaSeconds;
	if (bOn)
	{
		// Looking down makes it faster and steeper, looking up slower and flatter.
		const float Dive = FMath::Clamp(-Pitch / 60.f, -0.4f, 1.f);
		const FVector Aim = View.GetForwardVector().GetSafeNormal2D() * (1250.f + 700.f * Dive) + FVector::UpVector * (-230.f - 900.f * FMath::Max(0.f, Dive));
		Move->Velocity = FMath::Lerp(Move->Velocity, Aim, Smooth(2.6f, DeltaSeconds));
	}
}

void AFeatheredDinosaur::UpdateCamera(float DeltaSeconds)
{
	const bool bFalling = GetCharacterMovement()->IsFalling();
	const float Stride = bFalling ? 0.f : FMath::Clamp(GetVelocity().Size() / SprintSpeed, 0.f, 1.f);
	const FVector Up = View.GetUpVector(), Place = GetActorLocation();

	// Small steps and roots: the body jumps up, the head follows softly.
	const float Rise = (Place - LastPlace) | Up;
	LastPlace = Place;
	// A moving animal carries the whole body. Lagging behind its rise pulls planted hands out of reach.
	Bump = bFalling || bSitting || IsOnGiant() || FMath::Abs(Rise) > 60.f ? 0.f : FMath::Clamp(Bump + Rise - ((GetVelocity() | Up) * DeltaSeconds), -16.f, 16.f);
	Bump *= FMath::Exp(-13.f * DeltaSeconds);
	DipSpeed += (-Dip * 190.f - DipSpeed * 17.f) * DeltaSeconds;
	Dip = FMath::Clamp(Dip + DipSpeed * DeltaSeconds, -20.f, 10.f);

	// It leans into turns.
	const FVector Heading = View.GetForwardVector();
	const float Turned = DeltaSeconds > 0.f ? FMath::RadiansToDegrees(((LastHeading ^ Heading) | Up)) / DeltaSeconds : 0.f;
	LastHeading = Heading;
	const float Aside = (GetVelocity() | View.GetRightVector()) / SprintSpeed;
	Lean = FMath::Lerp(Lean, FMath::Clamp(Turned * 0.014f * (Stride + Gliding * 2.f) + Aside * 2.2f, -9.f, 9.f), Smooth(6.f, DeltaSeconds));

	const float Beat = Arms.Phase * UE_TWO_PI, Time = GetWorld()->GetTimeSeconds();
	const FVector Bob(0.f, FMath::Sin(Beat) * 1.1f * Stride, FMath::Sin(Beat + 0.8f) * 3.6f * Stride + FMath::Sin(Time * 1.9f) * 0.35f);
	const FQuat Nod = FRotator(Pitch + FMath::Cos(Beat + 0.8f) * 1.1f * Stride + Dip * 0.25f, 0.f, Lean + FMath::Sin(Beat) * 0.5f * Stride).Quaternion();
	// A heavy step nearby shakes the ground.
	Tremble *= FMath::Exp(-5.f * DeltaSeconds);
	const FVector Shake(0.f, FMath::Sin(Time * 61.f) * Tremble * 1.2f, FMath::Sin(Time * 47.f) * Tremble * 3.2f);
	// The head goes along with the hand that picks something up.
	const float Bow = Arms.Bow;
	EyeNow = Place + View.RotateVector(FVector(5.f * Bow + SeatAhead * Seated, 0.f, EyeHeight + SeatUp * Seated + Dip - Bump - 5.f * Bow) + Bob + Shake);
	AimRotation = View * Nod * FRotator(-6.f * Bow, 0.f, 0.f).Quaternion();
	PlaceCamera(DeltaSeconds);

	const UForestSettings* Settings = UForestSettings::Get();
	const float Wide = (Settings ? Settings->FieldOfView : FieldOfView) + (bSprinting ? 7.f * Stride : 0.f) + (bFalling ? 4.f : 0.f) + Gliding * 5.f;
	Camera->SetFieldOfView(FMath::Lerp(Camera->FieldOfView, Wide, Smooth(6.f, DeltaSeconds)));
	UpdateArms(DeltaSeconds);
	if (PlantsKnow)
	{
		UKismetMaterialLibrary::SetVectorParameterValue(this, PlantsKnow, TEXT("Player"), FLinearColor(Place.X, Place.Y, Place.Z, 1.f));
	}
}

void AFeatheredDinosaur::ToggleView()
{
	bThirdPerson = !bThirdPerson;
	CameraReach = 1.f;
}

void AFeatheredDinosaur::PlaceCamera(float DeltaSeconds)
{
	FVector Location = EyeNow;
	FQuat Rotation = AimRotation;
	bool bOutside = false;
	if (bThirdPerson)
	{
		const FVector Pivot = GetActorLocation() + View.GetUpVector() * EyeHeight;
		const FQuat Orbit = View * FRotator(Pitch * 0.85f - 14.f, 0.f, 0.f).Quaternion();
		const FVector Offset = Orbit.RotateVector(FVector(-265.f, 52.f, 24.f));
		FHitResult Hit;
		GetWorld()->SweepSingleByChannel(Hit, Pivot, Pivot + Offset, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(16.f), FCollisionQueryParams(SCENE_QUERY_STAT(RaptorCamera), false, this));
		// Retract immediately. In a tight gap use the eyes until the camera clears the tail again.
		CameraReach = FMath::Min(Hit.Time, FMath::Lerp(CameraReach, 1.f, Smooth(5.f, DeltaSeconds)));
		bOutside = CameraReach > (Raptor->IsVisible() ? 0.55f : 0.70f);
		if (bOutside)
		{
			Location = Pivot + Offset * CameraReach;
			Rotation = Orbit;
		}
	}
	if (bOutside != Raptor->IsVisible())
	{
		Raptor->SetVisibility(bOutside);
		Shadow->SetCastShadow(!bOutside);
		const auto Type = bOutside ? EFirstPersonPrimitiveType::None : EFirstPersonPrimitiveType::FirstPerson;
		LeftArm->SetFirstPersonPrimitiveType(Type);
		RightArm->SetFirstPersonPrimitiveType(Type);
		HeldBeetle->SetFirstPersonPrimitiveType(Type);
		Focused = 0.f;
		if (APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
	}
	Camera->SetWorldLocationAndRotation(Location, Rotation);
}

void AFeatheredDinosaur::UpdateArms(float DeltaSeconds)
{
	FArmsInput In;
	In.Eye = EyeNow;
	In.Frame = View;
	In.Look = AimRotation;
	In.Velocity = GetVelocity();
	In.Floor = GetActorLocation() - View.GetUpVector() * Radius;
	In.FullSpeed = SprintSpeed * (bClimbing ? ClimbFactor : 1.f);
	In.DeltaSeconds = DeltaSeconds;
	In.Glide = Gliding;
	In.Flap = FMath::Min(1.f, FlapTime / 0.55f);
	In.bGround = !GetCharacterMovement()->IsFalling();
	In.bOutside = Raptor->IsVisible();
	const bool bFold = In.bGround && !Arms.IsBusy() && !bSitting && BodyUp().Z > 0.7f;
	Fold = FMath::Lerp(Fold, bFold ? 1.f : 0.f, Smooth(bFold ? 12.f : 26.f, DeltaSeconds));
	if (In.bOutside)
	{
		FHitResult Hit;
		const FVector Up = BodyUp();
		const FVector Centre = GetActorLocation();
		const bool bSoft = In.bGround && GetWorld()->LineTraceSingleByChannel(Hit, Centre + Up * 12.f, Centre - Up * Radius,
			FArms::Touch, FCollisionQueryParams(SCENE_QUERY_STAT(Plumage), true, this));
		Cushion = FMath::Lerp(Cushion, bSoft ? FMath::Clamp(Radius + 12.f - Hit.Distance, 0.f, 22.f) : 0.f, Smooth(16.f, DeltaSeconds));
		In.Cushion = Cushion;
		In.Fold = Fold;
	}
	In.Support = In.bGround ? GetCharacterMovement()->CurrentFloor.HitResult.GetComponent() : nullptr;
	bRunsUpright = !bClimbing && In.Velocity.Size() > (bRunsUpright ? 90.f : 240.f);
	In.bCarry = bRunsUpright;
	if (IsValid(Wanted))
	{
		Arms.Follow(Wanted->GetThing());
	}
	FTransform Thing;
	if (Arms.Held(Thing))
	{
		HeldSize = FMath::Lerp(HeldSize, 0.72f, Smooth(9.f, DeltaSeconds));
	}
	Arms.HeldSize = HeldSize;
	Pose.Prepare(In, Arms.Phase, Lean, GetWorld()->GetTimeSeconds(), Arms.IsBusy());
	Arms.Update(In, this);
	if (Raptor->IsVisible())
	{
		const FVector Shoulders = (LeftArm->GetComponentLocation() + RightArm->GetComponentLocation()) * 0.5;
		Pose.Update(*this, In, Shoulders, Arms.Phase, Lean, Pitch, Seated);
	}
	if (Wanted && !Arms.IsBusy())
	{
		if (IsValid(Wanted)) { Wanted->Release(GetActorLocation()); }
		Wanted = nullptr;
	}

	const bool bHeld = Arms.Held(Thing);
	HeldBeetle->SetVisibility(bHeld);
	if (bHeld)
	{
		HeldBeetle->SetWorldTransform(FTransform(Thing.GetRotation(), Thing.GetLocation(), FVector(HeldSize)));
		ABeetle::Struggle(HeldBeetle);
	}
	const FVector Place = Thing.GetLocation();
	Focus(bHeld && !bSitting && !Raptor->IsVisible() ? &Place : nullptr, DeltaSeconds);
}

/** Eyes on the thing in the hand, null: on everything. */
void AFeatheredDinosaur::Focus(const FVector* Thing, float DeltaSeconds)
{
	Focused = FMath::Lerp(Focused, Thing ? Calm : 0.f, Smooth(Thing ? 7.f : 5.f, DeltaSeconds));
	FPostProcessSettings& Lens = Camera->PostProcessSettings;
	Lens.bOverride_DepthOfFieldFocalDistance = Lens.bOverride_DepthOfFieldFstop = true;
	Lens.DepthOfFieldFstop = OpenLens / FMath::Max(Focused, 0.05f);
	if (Focused < 0.05f)
	{
		Lens.DepthOfFieldFocalDistance = 0.f;      // off: costs nothing
	}
	else if (Thing)
	{
		// What is drawn as first person stands nearer than it looks.
		Lens.DepthOfFieldFocalDistance = FVector::Dist(*Thing, EyeNow) * Camera->FirstPersonScale;
	}
}

void AFeatheredDinosaur::KickLeaves(const FVector& Place, int32 Count, float Speed)
{
	if (Leaves)
	{
		Leaves->Kick(Place, GetVelocity() * 0.35f, Count, Speed);
	}
}

void AFeatheredDinosaur::PickUp(ABeetle* Beetle)
{
	Wanted = Beetle;
	HeldSize = 1.f;
	const float Hurry = FMath::Clamp(GetVelocity().Size() / RunSpeed, 0.f, 1.f);
	Calm = 1.f - FMath::SmoothStep(0.1f, 0.7f, Hurry);
	Arms.Take(Beetle->GetThing(), Half, Hurry, GetVelocity().Size());
}

void AFeatheredDinosaur::Feed(const FVector& Taker, float Hurry)
{
	HeldSize = 0.72f;
	Arms.Give(Taker, Half, Hurry);
}

void AFeatheredDinosaur::FeelStep(const FVector& Place, float Weight)
{
	const float Near = FMath::Clamp(1.f - FVector::Dist(Place, GetActorLocation()) / 4200.f, 0.f, 1.f);
	Tremble = FMath::Max(Tremble, Near * Near * Weight);
}

void AFeatheredDinosaur::Struck(const FVector& Way)
{
	StandOn(FVector::UpVector, false);
	GrabDelay = 0.6f;
	LaunchCharacter(Way * 760.f + FVector::UpVector * 520.f, true, true);
	Tremble = 2.2f;
	DipSpeed -= 170.f;
	Lean += (Way | View.GetRightVector()) > 0.f ? 16.f : -16.f;
	if (WingBeat)
	{
		UGameplayStatics::PlaySound2D(this, WingBeat, 1.f, 0.6f);
	}
	Footstep(1.f);
}

void AFeatheredDinosaur::Footstep(float Volume)
{
	const TArray<TObjectPtr<USoundBase>>& Steps = bClimbing ? BarkSteps : LeafSteps;
	if (Steps.Num())
	{
		UGameplayStatics::PlaySound2D(this, Steps[FMath::RandHelper(Steps.Num())], Volume, FMath::FRandRange(0.88f, 1.14f));
	}
}
