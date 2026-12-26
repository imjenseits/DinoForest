#pragma once

#include "Bones.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Dinosaur.generated.h"

class USoundAttenuation;
class USoundBase;
class USplineComponent;

/** A place on the way where an animal stays for a while. */
USTRUCT(BlueprintType)
struct FDinosaurStop
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dinosaur") float Along = 0.f;        // units from the start of the way
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dinosaur") float Seconds = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dinosaur") int32 Mood = 0;           // what it does first
};

/**
 * An animal on four legs that follows a closed way, stops to eat, looks round and calls. There is no animation asset: a foot
 * stays where it stands on the ground until its turn comes, then swings to where the animal will be; knees follow by inverse
 * kinematics. Tail and neck bend along the way. Every bone carries an invisible solid piece of the skin, so the player can
 * climb on it and rides along. Models: SK_... with the bones feet, body, tail0 .., neck0 .., head, jaw, lids, and legHL0-2,
 * legFL0-2, legHR0-2, legFR0-2; solids SM_..._BONE_Solid.
 */
UCLASS(Abstract)
class DINOFOREST_API ADinosaur : public AActor
{
	GENERATED_BODY()

public:
	ADinosaur();
	virtual void Tick(float DeltaSeconds) override;

	/** The way, a closed loop on the ground, and where on it this animal starts. A herd has one way and the same stops. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dinosaur") TObjectPtr<USplineComponent> Way;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dinosaur") TArray<FDinosaurStop> Stops;
	/** How far behind the first animal of its herd it walks, and how far to the side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dinosaur") float Behind = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dinosaur") float Aside = 0.f;
	/** Out in the valley: not solid, not heard, and it does not care about the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dinosaur") bool bFarAway = false;

	UFUNCTION(BlueprintPure, Category = "Dinosaur") float GetSpeed() const { return Speed; }
	/** Greatest distance, in units, of a standing foot as it is drawn from the place it holds, since the last call. For tests. */
	UFUNCTION(BlueprintCallable, Category = "Dinosaur") float TakeSlip() { const float Out = Slip; Slip = 0.f; return Out; }

protected:
	struct FMood
	{
		float Seconds, NeckPitch, NeckYaw, HeadPitch;
		bool bChew, bCall, bWatch;
	};

	virtual void BeginPlay() override;

	/** What makes one kind different from another; lengths in units of the model at full size. */
	FString Model = TEXT("Giant");               // SK_Giant, SM_Giant_..._Solid
	TArray<FMood> Moods;
	float WalkSpeed = 500.f;
	float Stride = 1500.f;                       // from one step of a foot to its next
	float Duty = 0.68f;                          // part of a stride a foot is on the ground
	float FootLift = 130.f;
	float Heel = 14.f;                           // degrees the foot rolls over its toes
	float Bob = 12.f, Sway = 16.f;               // of the body while it walks
	float Weight = 1.f;                          // of its steps, to hear and feel
	float Pitch = 1.f;                           // of its voice
	float Front = 2600.f, HalfWidth = 500.f;     // room it needs
	float HeadLift = 40.f;                       // degrees the head can tip back on the neck
	bool bSwingsTail = false;                    // at whoever comes near it from behind

private:
	struct FLeg
	{
		int32 Bone[3];
		float Offset = 0.f;                      // part of the stride
		bool bDown = true;
		float Step = 1.f;                        // 0 lifts off, 1 lands
		FVector Place, From;                     // the sole, in the world
		FQuat Turn, FromTurn;
		float Roll = 0.f;
	};

	FTransform At(float Along) const;
	float Heading(float Along) const;
	float Ground(const FVector& Place) const;
	bool IsBlocked() const;
	void Walk(float DeltaSeconds);
	void MoveBody(float DeltaSeconds);
	void MoveHead(float DeltaSeconds);
	void MoveLegs(float DeltaSeconds);
	void SwingTail(float DeltaSeconds);
	void Call(float Volume);
	void Sound(const TArray<TObjectPtr<USoundBase>>& Any, const FVector& Place, float Volume, float SoundPitch, USoundAttenuation* Range) const;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPoseableMeshComponent> Body;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Solids;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Calls;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Chews;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Thuds;
	UPROPERTY() TObjectPtr<USoundAttenuation> Far;
	UPROPERTY() TObjectPtr<USoundAttenuation> Near;

	FBones Bones;
	int32 Trunk = INDEX_NONE, Head = INDEX_NONE, Jaw = INDEX_NONE;
	TArray<int32> Tail, Neck;
	TArray<FLeg> Legs;
	float Size = 1.f;
	float HalfLength = 500.f;                    // from the middle of the body to hip and shoulder
	float HeightFront = 0.f, HeightBack = 0.f;

	float Along = 0.f;
	float Speed = 0.f;
	float Phase = 0.f;                           // counts strides
	float StrideNow = 1500.f;                    // slow steps are short ones
	float StopLeft = 0.f;
	int32 NextStop = 0;
	bool bWary = false;

	int32 Mood = 0;
	float MoodTime = 0.f;
	float Clock = 0.f;
	float Blink = 3.f;
	float Voice = 0.f;
	float ChewPhase = 0.f;
	float Swing = 10.f;                          // seconds since the tail began to swing
	float SwingSide = 1.f;
	bool bHit = false;
	TArray<FVector2D> NeckNow, NeckSpeed;        // pitch and yaw of each joint in degrees, and how fast they change
	FRotator HeadNow = FRotator::ZeroRotator;
	float JawNow = 0.f;
	float Slip = 0.f;
	float Sag = 0.f;                             // the body goes down so that every standing foot reaches its place
};

UCLASS()
class DINOFOREST_API AGiant : public ADinosaur
{
	GENERATED_BODY()

public:
	AGiant();
};

UCLASS()
class DINOFOREST_API ATriceratops : public ADinosaur
{
	GENERATED_BODY()

public:
	ATriceratops();
};

UCLASS()
class DINOFOREST_API AAnkylosaurus : public ADinosaur
{
	GENERATED_BODY()

public:
	AAnkylosaurus();
};
