#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

class UPoseableMeshComponent;

/** What the arms need to know about the animal this frame. */
struct FArmsInput
{
	FVector Eye;                     // between the eyes
	FQuat Frame;                     // the body: X forward along the surface, Z away from it
	FQuat Look;                      // the same with the pitch of the view
	FVector Velocity;
	FVector Floor;                   // where the body touches the surface; does not bob like the eye
	USceneComponent* Support = nullptr;
	float FullSpeed = 1.f;
	float DeltaSeconds = 0.f;
	float Glide = 0.f;               // 0 to 1
	float Flap = 1.f;                // one beat of the wings, 1 when it is over
	bool bGround = false;
	bool bOutside = false;
	float Fold = 0.f;
	float Cushion = 0.f;
	FVector ShoulderShift = FVector::ZeroVector;
	float Roll = 0.f, Twist = 0.f;
	float Spread = 0.f, Stroke = 0.f, Recovery = 0.f;
	bool bCarry = false;             // runs on its hind legs and carries the arms
};

/**
 * Both arms of an animal in first person. A hand takes hold of the real surface, stays there while the body moves on, lifts
 * and reaches for the next place. In the air, while sailing and with something to eat it swings on a spring instead.
 * To pick something up, the nearer hand reaches for where it lies, closes every finger until it touches, lifts it, looks at
 * it and puts it into the mouth: the animal needs its hands to run. Giving is the same the other way round.
 * Shoulder, elbow and hand follow by inverse kinematics. Models: SK_... with the bones upper, fore, hand along +X and three
 * bones for each finger, f0a f0b f0c f1a ... (animals.py).
 */
class FArms
{
public:
	void Setup(UPoseableMeshComponent* Left, UPoseableMeshComponent* Right);
	void Update(const FArmsInput& In, const AActor* Owner);

	/** Called for each hand, or hind foot, that comes down. */
	TFunction<void(const FVector& Place)> OnStep;

	/** Picks something up. Radius: half of its thickness. Hurry: 0 takes time to look at it, 1 snatches it on the run. */
	void Take(const FTransform& Thing, float Radius, float Hurry, float Speed);
	/** Takes something out of the mouth and holds it out to Target. Hurry: 1 does it in half the time. */
	void Give(const FVector& Target, float Radius, float Hurry);
	/** Where the thing to pick up, or the mouth to feed, is now: both can move. */
	void Follow(const FTransform& Now) { Goal = Now; }
	bool IsBusy() const { return Deed != EDeed::None; }
	/** Called when the fingers have closed round it, when it has gone into the mouth, and when it has been given away. */
	TFunction<void()> OnGrip, OnMouth, OnGiven;
	bool FollowBeak(const FVector& Taker);
	void CancelGive();
	/** What the hands hold, in the world. False if there is nothing to see. */
	bool Held(FTransform& Out) const { Out = Thing; return bThing; }
	/** Size of what is held: closer to the eyes it is drawn smaller, and the fingers close round that. */
	float HeldSize = 1.f;
	/** 0 to 1: the head goes along with the hand. */
	float Bow = 0.f;

	/** What hands feel: everything solid, and moss. Named "Hand" in DefaultEngine.ini. */
	static constexpr ECollisionChannel Touch = ECC_GameTraceChannel2;

	/** Middle of the palm above the surface: how far pads and claws reach down. */
	static constexpr float PalmAbove = 6.f;

	/** Counts strides; the camera moves with it. */
	float Phase = 0.f;

private:
	enum { Upper, Fore, Palm, BoneCount, MaxFingers = 3, Quills = 14 };
	enum class EDeed { None, Take, Give };

	struct FHand
	{
		TObjectPtr<UPoseableMeshComponent> Mesh;
		float Side = 1.f;
		FTransform Rest[BoneCount];
		FName Feather[Quills];
		FTransform Shaft[Quills];
		FTransform Joint[MaxFingers][3];
		int32 Fingers = 0;
		float Close[MaxFingers][3] = {};           // degrees each joint bends to touch what is held
		float Grip = 0.f;                          // 0 as Curl says, 1 closed round it

		FVector Place = FVector::ZeroVector;       // the palm, in the world
		FQuat Turn = FQuat::Identity;
		float Curl = 0.f;

		bool bFree = true;                         // on the spring, not on a surface
		bool bPlanted = false;
		float Step = 0.f;                          // 0 lifts off, 1 lands
		float Away = 0.f;                          // 1 while the other hand works alone
		FVector From = FVector::ZeroVector;
		FQuat FromTurn = FQuat::Identity;
		TWeakObjectPtr<USceneComponent> Base;      // what it holds; can move
		FTransform OnBase;
		FVector Spring = FVector::ZeroVector;      // relative to the eye, in the frame of the body
		FVector SpringSpeed = FVector::ZeroVector;
		FVector DeedFrom = FVector::ZeroVector;    // where it was when it began to reach, seen from the eyes
		FQuat DeedTurn = FQuat::Identity;
	};

	bool Reach(const FVector& Aim, const FArmsInput& In, const AActor* Owner, float Side, FHitResult& Hit, FVector& Place, FQuat& Turn) const;
	void OnSurface(FHand& Hand, const FHand& Other, const FArmsInput& In, const AActor* Owner, float Speed);
	void OnSpring(FHand& Hand, const FArmsInput& In, float Speed);
	void Begin();
	void Advance(const FArmsInput& In);
	void Handle(FHand& Hand, const FArmsInput& In);
	void CloseRound(FHand& Hand) const;
	FVector InHand() const;
	void Pose(FHand& Hand, const FArmsInput& In);

	float Tuck = 0.f;                              // elbows drawn back, 0 to 1

	EDeed Deed = EDeed::None;
	int32 Stage = 0;
	float Part = 0.f;                              // of the stage, 0 to 1
	float Lengths[5] = {};                         // of the stages, in seconds
	int32 One = 1;                                 // the hand that does it
	float Radius = 5.f;
	FTransform Goal, Thing;
	FVector Eye = FVector::ZeroVector;             // of the last frame
	FQuat Seen = FQuat::Identity;
	bool bThing = false;
	FVector Middle = FVector::ZeroVector;          // of what is held, and how it is turned, seen from the eyes
	FVector LiftFrom = FVector::ZeroVector;
	FQuat LiftTurn = FQuat::Identity;
	FQuat Cradle = FQuat::Identity;
	FQuat InPalm = FQuat::Identity;                // it turns with the hand
	FHand Hands[2];
	FVector LastVelocity = FVector::ZeroVector;
	FVector Pull = FVector::ZeroVector;
	bool bReady = false;
};
