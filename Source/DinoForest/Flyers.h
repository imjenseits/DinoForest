#pragma once

#include "Bones.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Flyers.generated.h"

class AFeatheredDinosaur;
class UInstancedStaticMeshComponent;
class USoundAttenuation;
class USoundBase;

/**
 * Pterosaurs that circle over the valley. Now and then the first of them hunts the player, once that one carries a beetle: it comes
 * out of the sun, so that its shadow passes over the ground first, and dives. It cannot see who is under a fern or behind something
 * solid, and does not dare to come near the giants. Who is hit falls and drops a beetle.
 */
UCLASS()
class DINOFOREST_API AFlyers : public AActor
{
	GENERATED_BODY()

public:
	AFlyers();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Flyers") int32 Count = 6;
	UPROPERTY(EditAnywhere, Category = "Flyers") float Circle = 13000.f;
	/** Off for tests that must not be disturbed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flyers") bool bHunts = true;

	/** It is after the player and near enough to see anything. */
	UFUNCTION(BlueprintPure, Category = "Flyers") bool IsHunting() const { return (Hunt == EHunt::Stalking && Clock > 0.f) || Hunt == EHunt::Diving; }
	/** It sees the player. Only while it hunts. */
	UFUNCTION(BlueprintPure, Category = "Flyers") bool CanSee() const { return bSees; }
	/** How often it has begun. */
	int32 GetHunts() const { return Hunts; }
	/** For tests: now, whatever the player carries. */
	UFUNCTION(BlueprintCallable, Category = "Flyers") void Begin();
	/** For tests: where it is, and what it does. */
	UFUNCTION(BlueprintPure, Category = "Flyers") FVector GetHunter() const { return Place; }
	UFUNCTION(BlueprintPure, Category = "Flyers") int32 GetStage() const { return int32(Hunt); }

protected:
	virtual void BeginPlay() override;

private:
	enum class EHunt : uint8 { Circling, Stalking, Diving, Leaving };

	/** Where one of them is on its circle. */
	FTransform Orbit(int32 Index, float Time) const;
	/** Fold: 0 spread, 1 swept back. */
	void Wings(int32 Index, float Work, float Fold);

	void TickHunter(float DeltaSeconds);
	void Steer(const FVector& Target, float WantedSpeed, float DegreesPerSecond, float DeltaSeconds);
	void Go(EHunt Next);
	bool Sees(const AFeatheredDinosaur* Player) const;
	void Cry(float Pitch) const;

	UPROPERTY() TArray<TObjectPtr<UPoseableMeshComponent>> Bodies;
	TArray<FBones> Rigs;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Covers;      // ferns and cycads
	UPROPERTY() TObjectPtr<USoundBase> Scream;
	UPROPERTY() TObjectPtr<USoundBase> Rush;
	UPROPERTY() TObjectPtr<USoundAttenuation> Range;

	EHunt Hunt = EHunt::Circling;
	FVector Sun = FVector(0.f, 0.f, -1.f);       // the way its light goes
	FVector Place = FVector::ZeroVector, Speed = FVector::ZeroVector, Pull = FVector::ZeroVector;
	FQuat Turn = FQuat::Identity;
	FVector Offset = FVector::ZeroVector;        // from its circle, on the way back to it
	float Back = 1.f, BackTime = 1.f;
	float Clock = 0.f;                           // seconds in this part of the hunt, in reach of the player
	float Unseen = 0.f;
	float Wait = 45.f;
	float Work = 0.f, Fold = 0.f;
	float Gape = 0.f;
	int32 Hunts = 0;
	bool bSees = false;
};
