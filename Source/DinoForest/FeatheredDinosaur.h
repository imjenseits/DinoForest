#pragma once

#include "Arms.h"
#include "RaptorPose.h"
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "FeatheredDinosaur.generated.h"

class AFallingLeaves;
class UCameraComponent;
class UMaterialParameterCollection;
class UPoseableMeshComponent;
class USoundBase;
struct FInputActionValue;

/**
 * The player: a small feathered dinosaur. It runs on the ground and on every component tagged "Climb", up
 * trunks, around branches and onto the giants, and sails with its arms. Climbing turns Unreal's gravity for this one character towards the surface; the engine's walking
 * does the rest. The world is five times life size, so the player is about as large as a dog.
 */
UCLASS()
class DINOFOREST_API AFeatheredDinosaur : public ACharacter
{
	GENERATED_BODY()

public:
	AFeatheredDinosaur();

	static const FName ClimbTag;

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	UFUNCTION(BlueprintCallable, Category = "Player")
	void ToggleView();
	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsThirdPerson() const { return bThirdPerson; }

	/** Reaches for it, looks at it and puts it into its mouth: that is how it carries what it finds. */
	void PickUp(class ABeetle* Beetle);
	/** Takes one out of its mouth and holds it out. Call again while it does, with the place where the taker is now. Hurry: 0 to 1. */
	void Feed(const FVector& Taker, float Hurry = 0.f);
	bool FollowBeak(const FVector& Taker) { return Arms.FollowBeak(Taker); }
	/** Hops round Centre to Place, sits down and looks at Toward. It can look round a little; a movement key or Space stands it up. */
	void Sit(const FVector& Place, const FVector& Toward, const FVector& Centre);
	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsSitting() const { return bSitting; }
	/** Has arrived there. */
	bool IsSeated() const { return bSitting && SitPart >= 1.f; }
	bool IsInAir() const;
	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsBusy() const { return Arms.IsBusy(); }
	/** Called when what it holds out has been let go, with the place of the thing. */
	TFunction<void(const FTransform& Thing)> OnGiven;
	/** Something heavy put its foot down at Place. */
	void FeelStep(const FVector& Place, float Weight);
	/** Something flew into it from behind: it loses its hold and tumbles that Way. */
	void Struck(const FVector& Way);

	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsClimbing() const { return bClimbing; }
	bool IsAwake() const { return bAwake; }
	bool IsSniffing() const { return bSniffing; }
	/** In the air and has not glided long enough yet to know how. */
	bool ShouldLearnToFly() const { return GlidedFor < 1.5f && AirTime > 1.25f; }

	/** Stands or climbs on the giant. */
	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsOnGiant() const;

	/** For playtests: look at a point in the world. */
	UFUNCTION(BlueprintCallable, Category = "Player")
	void LookAt(const FVector& Target);

	/** For playtests: run in the direction of the view, 1 is forward. */
	UFUNCTION(BlueprintCallable, Category = "Player")
	void Run(float Forward, float Right);

	UFUNCTION(BlueprintCallable, Category = "Player")
	void Leap();

	/** Hold in the air to sail. */
	UFUNCTION(BlueprintCallable, Category = "Player")
	void SetGlide(bool bOn) { bGlideHeld = bOn; }

	UPROPERTY(EditAnywhere, Category = "Movement") float RunSpeed = 800.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SprintSpeed = 1350.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float ClimbFactor = 0.75f;
	UPROPERTY(EditAnywhere, Category = "Movement") float JumpUp = 980.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float LeapSpeed = 1250.f;
	/** One beat of the wings: speed upwards and forwards, and how many there are until it touches something again. */
	UPROPERTY(EditAnywhere, Category = "Movement") float FlapUp = 900.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float FlapForward = 320.f;
	UPROPERTY(EditAnywhere, Category = "Movement") int32 FlapsPerFlight = 3;

protected:
	virtual void BeginPlay() override;
	virtual void Landed(const FHitResult& Hit) override;

private:
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnStick(const FInputActionValue& Value);
	void Look(const FVector2D& Degrees);
	void OpenEyes();
	void Glide(float DeltaSeconds);
	void Flap();
	UFUNCTION(BlueprintCallable, Category = "Player")
	void SetSprint(bool bOn) { bSprinting = bOn; }
	void SetSniff(bool bOn) { bSniffing = bOn; }
	void LetGo();
	void UpdateSeat(float DeltaSeconds);
	void Stand();

	FVector BodyUp() const;
	/** The view turned upright on the current surface, without the smoothing of the camera. */
	FQuat SurfaceView() const;
	static FQuat TurnUp(const FQuat& From, const FVector& NewUp);

	void UpdateSurface(float DeltaSeconds);
	bool ProbeSurface(FVector& OutNormal) const;
	void StandOn(const FVector& Normal, bool bClimb);
	/** What was hit is a twig: too thin to land on in flight. */
	bool IsThin(const FHitResult& Hit) const;
	void UpdateCamera(float DeltaSeconds);
	void PlaceCamera(float DeltaSeconds);
	void UpdateArms(float DeltaSeconds);
	void Focus(const FVector* Thing, float DeltaSeconds);
	void Footstep(float Volume);
	void KickLeaves(const FVector& Place, int32 Count, float Speed);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPoseableMeshComponent> Raptor;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPoseableMeshComponent> LeftArm;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPoseableMeshComponent> RightArm;
	/** Not drawn, but it throws the shadow of the whole animal. */
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Shadow;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> HeldBeetle;

	UPROPERTY() TObjectPtr<class ABeetle> Wanted;
	UPROPERTY() TObjectPtr<USoundBase> Crunch;
	UPROPERTY() TObjectPtr<AFallingLeaves> Leaves;
	/** Tells the plants where the animal is, so that they bend away. */
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> PlantsKnow;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> LeafSteps;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> BarkSteps;
	UPROPERTY() TObjectPtr<USoundBase> WingBeat;

	/** Heading and upright of the view; its up axis follows the surface smoothly. */
	FQuat View = FQuat::Identity;
	FQuat AimRotation = FQuat::Identity;
	bool bThirdPerson = false;
	float CameraReach = 1.f;
	float Fold = 0.f;
	float Cushion = 0.f;
	FRaptorPose Pose;
	float Pitch = 0.f;
	FVector Wish = FVector::ZeroVector;

	bool bClimbing = false;
	bool bRunsUpright = false;   // on its hind legs, the hands off the ground
	bool bSprinting = false;
	bool bSniffing = false;
	bool bGlideHeld = false;
	float Gliding = 0.f;
	float GlidedFor = 0.f;       // seconds, since the start
	bool bCheckedHeight = false;
	float SlowFlight = 0.f;
	int32 FlapsLeft = 0;
	float FlapTime = 10.f;       // since the last beat
	float GrabDelay = 0.f;
	float LostSurface = 0.f;
	float Hanging = 0.f;         // seconds it has held on to something without touching it
	float Bend = 0.f;            // how fast the surface turns under it, in radians for each unit it moves
	FVector UpBefore = FVector::UpVector;
	TWeakObjectPtr<UPrimitiveComponent> RestBase;
	FQuat RestRotation = FQuat::Identity;
	float AirTime = 0.f;

	FArms Arms;
	FVector EyeNow = FVector::ZeroVector;
	FVector LastPlace = FVector::ZeroVector;
	FVector LastHeading = FVector::ZeroVector;
	bool bSitting = false;
	bool bKeyHeld = false, bKeyFree = false;     // it came running: only a key pressed anew stands it up
	float SitPart = 0.f, SitLength = 1.f;        // of the hop to the seat, 0 to 1, and its seconds
	float Seated = 0.f;          // the head leans forward, 0 to 1
	FVector SitFrom, SitPlace, SitCentre;
	FQuat SitLook = FQuat::Identity, SitView = FQuat::Identity;      // the view before and on the seat
	float SitPitch = 0.f, PitchBefore = 0.f;
	float Bump = 0.f;            // how far the eye still has to follow the body up or down
	float Lean = 0.f;
	float Dip = 0.f;
	float DipSpeed = 0.f;
	float Tremble = 0.f;
	float HeldSize = 1.f;
	float Calm = 0.f;            // 1 took it at rest, 0 snatched it on the run
	float Focused = 0.f;         // on what it holds, 0 to 1: the background blurs
	bool bAwake = false;         // the picture has faded in
	int32 Steady = 0;            // even frames in a row
	float Asleep = 0.f;
	float Half = 9.f;            // half the thickness of what it finds
};
