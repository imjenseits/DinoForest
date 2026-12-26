#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ForestHUD.generated.h"

/** Beetle count, the way home, the scent of beetles while sniffing, hints and the end of the round. */
UCLASS()
class DINOFOREST_API AForestHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	/** X and Y from 0 to 1 across the screen. Align 0 left, 0.5 centre, 1 right. */
	void Say(const FText& Text, float X, float Y, float Size, float Align, const FLinearColor& Colour = FLinearColor::White);
	void Mark(const FVector& Place, const FLinearColor& Colour);

	float Frame = 1.f / 60.f;                    // seconds one takes, smoothed
	bool bHasRidden = false;                     // knows that the giant can be climbed
};
