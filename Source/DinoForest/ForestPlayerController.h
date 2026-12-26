#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ForestPlayerController.generated.h"

/** Keys that are not the animal's: restart and pause. Everything else is in the menu. Has the mouse only while somebody plays. */
UCLASS()
class DINOFOREST_API AForestPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Forest") void OpenMenu();
	/** For tests. */
	UFUNCTION(BlueprintCallable, Category = "Forest") void OpenSettings();
	UFUNCTION(BlueprintCallable, Category = "Forest") void CloseMenu();
	/** Goes black first: nobody sees the picture stand still while the level loads. */
	void Restart();
	bool IsMenuOpen() const { return Menu.IsValid(); }
	/** The round starts when the player chooses Play. */
	bool IsAtStart() const { return bAtStart; }
	/** Only PlayerTick pauses the start menu, after the picture has faded in. */
	bool CanPlay() const { return !bAtStart || IsPaused(); }
	/** False for a moment after the mouse was caught: that counts as one long move. */
	bool IsMouseSteady() const { return FPlatformTime::Seconds() - CaughtAt > 0.2; }

protected:
	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void CatchMouse();
	bool IsInFront() const;

	bool bAtStart = false;
	double CaughtAt = 0.0;
	bool bLeaving = false;
	TSharedPtr<class SForestMenu> Menu;
};
