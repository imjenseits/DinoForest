#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Beetle.generated.h"

/**
 * A beetle the player picks up by touching it. It crawls about near its place and rests in between; its legs move in the
 * material M_Beetle, at the speed it really has. A tag names the bone of the giant it sits on.
 */
UCLASS()
class DINOFOREST_API ABeetle : public AActor
{
	GENERATED_BODY()

public:
	ABeetle();
	static constexpr float ForestEdge = 16000.f; // inner face of the four walls
	virtual void Tick(float DeltaSeconds) override;

	/** The hand has closed round it: it counts, sounds and is gone from the world. */
	void Taken();
	void Release(const FVector& Player);
	FTransform GetThing() const { return Mesh->GetComponentTransform(); }
	UStaticMesh* GetModel() const { return Mesh->GetStaticMesh(); }
	/** Legs in the air: for one that is held. */
	static void Struggle(UStaticMeshComponent* Beetle);

protected:
	virtual void BeginPlay() override;
	virtual void NotifyActorBeginOverlap(AActor* Other) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<class USphereComponent> Reach;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Mesh;

	void NewGoal();
	void TryPickup(AActor* Other);

	FVector Home = FVector::ZeroVector, Goal = FVector::ZeroVector;      // as seen from what it sits on, which can walk
	bool bSettled = false, bCaught = false;
	float RetryWithin = MAX_flt;
	float Speed = 0.f, Rest = 0.f, Walked = 0.f, Phase = 0.f;
};
