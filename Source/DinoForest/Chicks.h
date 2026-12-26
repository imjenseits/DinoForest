#pragma once

#include "Bones.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Chicks.generated.h"

class USoundBase;
class USphereComponent;

/** The chicks in the nest. They doze, look at who comes, beg when there is food, and swallow what they are given. X points to the open side. */
UCLASS()
class DINOFOREST_API AChicks : public AActor
{
	GENERATED_BODY()

public:
	AChicks();
	virtual void Tick(float DeltaSeconds) override;

	/** The beak that is fed next, in the world. */
	FVector Beak() const;
	/** Between their heads. */
	FVector Middle() const { return GetActorTransform().TransformPosition(FVector(-62.f, 0.f, 48.f)); }
	/** The thing flies into that beak and is swallowed. */
	void Swallow(const FTransform& Thing);
	/** Somebody near has food for them. */
	void SetHungry(bool bOn) { bHungry = bOn; }

protected:
	virtual void BeginPlay() override;

private:
	struct FChick
	{
		FBones Bones;
		float Clock = 0.f, Up = 0.f, Open = 0.f, Gulp = 10.f, Cheep = 1.f, Blink = 2.f;
		FRotator Look = FRotator::ZeroRotator;
	};

	static constexpr int32 Count = 3;
	FTransform Place(int32 Index) const;

	UPROPERTY() TArray<TObjectPtr<UPoseableMeshComponent>> Bodies;
	UPROPERTY() TArray<TObjectPtr<USphereComponent>> Solids;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Food;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Cheeps;
	UPROPERTY() TObjectPtr<USoundBase> Crunch;

	TArray<FChick> Chicks;
	int32 Next = 0;
	int32 Eater = 0;
	float FlightTime = 0.2f;
	float Flight = 1.f;                          // of the food into the beak, 0 to 1
	FTransform From;
	bool bHungry = false;
};
