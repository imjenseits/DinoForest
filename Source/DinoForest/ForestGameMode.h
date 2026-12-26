#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ForestGameMode.generated.h"

/** The rules: find every beetle and bring them home to the chicks in the giant tree, all at once or a few at a time. */
UCLASS()
class DINOFOREST_API AForestGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AForestGameMode();

	virtual void Tick(float DeltaSeconds) override;
	void BeetleFound() { ++Found; }
	/** The player loses one it carries. It falls down a few steps away and crawls on. */
	UFUNCTION(BlueprintCallable, Category = "Forest") void Drop(FVector Knockback = FVector::ZeroVector);
	/** How many of them have been fed to the chicks. */
	UFUNCTION(BlueprintPure, Category = "Forest") int32 GetBrought() const { return Brought; }

	UFUNCTION(BlueprintPure, Category = "Forest") int32 GetFound() const { return Found; }
	UFUNCTION(BlueprintPure, Category = "Forest") int32 GetTotal() const { return Total; }
	UFUNCTION(BlueprintPure, Category = "Forest") bool IsHome() const { return bHome; }
	UFUNCTION(BlueprintPure, Category = "Forest") float GetBestSeconds() const { return BestSeconds; }
	float GetTimeAtHome() const { return TimeAtHome; }
	float GetSeconds() const { return Seconds; }
	/** The chicks in their nest, null if the level has none. */
	const class AChicks* GetNest() const { return Chicks; }

protected:
	virtual void BeginPlay() override;

private:
	void Given(const FTransform& Thing);
	/** A place on the edge of the nest from where the player sees all chicks. */
	bool FindSeat(const class AFeatheredDinosaur* Player, FVector& Out) const;

	UPROPERTY() TObjectPtr<AChicks> Chicks;
	int32 Brought = 0;
	float Pause = 0.f;
	int32 Found = 0;
	int32 Total = 0;
	float Seconds = 0.f;
	float BestSeconds = 0.f;
	float TimeAtHome = 0.f;
	bool bHome = false;
	bool bGiving = false;
	bool bWasSitting = false;
	bool bStoodUp = false;                       // and does not want to sit down again before it has been away
	int32 InARow = 0;
};
