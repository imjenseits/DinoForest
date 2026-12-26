#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FallingLeaves.generated.h"

/** Single leaves that sail down around the player. */
UCLASS()
class DINOFOREST_API AFallingLeaves : public AActor
{
	GENERATED_BODY()

public:
	AFallingLeaves();
	virtual void Tick(float DeltaSeconds) override;

	/** Throws a few leaves up from a place on the ground. */
	void Kick(const FVector& Place, const FVector& Along, int32 HowMany, float Speed);

	UPROPERTY(EditAnywhere, Category = "Leaves") int32 Count = 70;
	UPROPERTY(EditAnywhere, Category = "Leaves") float Reach = 3000.f;
	UPROPERTY(EditAnywhere, Category = "Leaves") TObjectPtr<UMaterialInterface> Material;

protected:
	virtual void BeginPlay() override;

private:
	struct FLeaf
	{
		FVector Place;
		float Speed, Turn, Swing, Size;
		FVector Thrown = FVector::ZeroVector;
	};

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<class UInstancedStaticMeshComponent> Mesh;
	TArray<FLeaf> Leaves;
	TArray<FTransform> Poses;
	int32 Next = 0;
};
