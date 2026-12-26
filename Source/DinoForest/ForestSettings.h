#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "ForestSettings.generated.h"

UENUM()
enum class EForestFrameLimit : uint8
{
	/** The refresh rate of the display the game is on, at most 120. 60 where it cannot be read. */
	Auto,
	Fps60,
	Fps120,
	Unlimited,
	Fps30
};

/**
 * What the player can choose, saved by Unreal in GameUserSettings.ini. Quality levels are Unreal's scalability groups with the
 * changes in DefaultScalability.ini. On the first start the game measures the computer and chooses by itself.
 */
UCLASS()
class UForestSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	static UForestSettings* Get();
	/** Not in the editor, where the same calls would change the editor's own quality on this whole machine. */
	static bool CanChangePicture() { return !GIsEditor; }

	/** Draws the game without limits for a moment and sets the best quality and frame rate this computer reaches. */
	void Detect();
	bool IsMeasuring() const { return bMeasuring; }
	/** On the first start, and never again. */
	void DetectOnce();
	void NextFrameLimit(int32 Step);
	/** Applies the frame limit again if the game has moved to another display. */
	void FollowDisplay();
	/** Ten frames per second while the player is in another app: the menu needs no more, and the computer stays quiet. */
	void Rest(bool bAway);
	/** Applies and saves everything but window and resolution. */
	void Changed();

	FText DescribeFrameLimit() const;
	static FText DescribeLevel(int32 Level);

	virtual void SetToDefaults() override;
	virtual void ApplyNonResolutionSettings() override;
	virtual bool IsDynamicResolutionEnabled() const override;

	UPROPERTY(Config) bool bMotionBlur = true;
	UPROPERTY(Config) float FieldOfView = 88.f;
	UPROPERTY(Config) float LookSpeed = 1.f;
	UPROPERTY(Config) bool bInvertLook = false;
	UPROPERTY(Config) float Volume = 1.f;
	UPROPERTY(Config) bool bShowFrameRate = false;
	UPROPERTY(Config) float BestSeconds = 0.f;

	/** Volume, blur and frame rate. */
	void ApplyOwn();

protected:
	virtual float GetEffectiveFrameRateLimit() override;

private:
	void Choose(int32 Step);
	void Measure(int32 Step);
	bool MeasureFrame(float);

	TArray<float> Samples;
	int32 Skipped = 0, MeasuredStep = 0;
	bool bMeasuring = false;
	bool bResting = false;

	UPROPERTY(Config) EForestFrameLimit FrameLimit = EForestFrameLimit::Auto;
	UPROPERTY(Config) bool bDetected = false;
};
