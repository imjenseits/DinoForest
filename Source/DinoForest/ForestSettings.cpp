#include "ForestSettings.h"

#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GenericPlatform/GenericWindow.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "DinoForest.h"
#include "RenderTimer.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#if PLATFORM_MAC
#include "Mac/CocoaThread.h"
#endif

#define LOCTEXT_NAMESPACE "ForestSettings"

namespace
{
	constexpr float FallbackRate = 60.f;
	constexpr float HighestAutoRate = 120.f;
	constexpr int32 EpicQuality = 3;
	constexpr float MeasuredScale = 67.f;      // percent of the pixels in each direction

	void SetCVar(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Variable->Set(Value, ECVF_SetByGameSetting);
		}
	}

	/** Refresh rate of the display the game window is on, 0 if unknown. */
	float DisplayRefreshRate()
	{
#if PLATFORM_MAC
		const TSharedPtr<SWindow> Window = GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		const TSharedPtr<FGenericWindow> Native = Window ? Window->GetNativeWindow() : nullptr;
		if (void* Handle = Native ? Native->GetOSWindowHandle() : nullptr)
		{
			return MainThreadReturn(^{ return (float)((NSWindow*)Handle).screen.maximumFramesPerSecond; });
		}
#endif
		return 0.f;
	}
}

UForestSettings* UForestSettings::Get()
{
	return Cast<UForestSettings>(GEngine->GetGameUserSettings());
}

void UForestSettings::SetToDefaults()
{
	Super::SetToDefaults();
	bUseDynamicResolution = true;
	bUseVSync = true;
	FullscreenMode = EWindowMode::WindowedFullscreen;
	FrameLimit = EForestFrameLimit::Auto;
	bMotionBlur = true;
	FieldOfView = 88.f;
	LookSpeed = Volume = 1.f;
	bInvertLook = bShowFrameRate = false;
}

bool UForestSettings::IsDynamicResolutionEnabled() const
{
	return Super::IsDynamicResolutionEnabled() && !FParse::Param(FCommandLine::Get(), TEXT("nolimit"));      // bench.sh sets its own
}

float UForestSettings::GetEffectiveFrameRateLimit()
{
	if (FParse::Param(FCommandLine::Get(), TEXT("nolimit")))      // for Art/scripts/bench.sh
	{
		return 0.f;
	}
	switch (FrameLimit)
	{
	case EForestFrameLimit::Fps30:
		return 30.f;
	case EForestFrameLimit::Fps60:
		return 60.f;
	case EForestFrameLimit::Fps120:
		return 120.f;
	case EForestFrameLimit::Unlimited:
		return 0.f;
	default:
		const float Rate = DisplayRefreshRate();
		return Rate > 0.f ? FMath::Min(Rate, HighestAutoRate) : FallbackRate;
	}
}

void UForestSettings::Detect()
{
	if (CanChangePicture() && !bMeasuring)
	{
		bMeasuring = true;
		Measure(0);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UForestSettings::MeasureFrame));
	}
}

/** The real picture without any limit. Unreal's own benchmark cannot do this: on Apple's chips it reports a thousand times their speed. */
void UForestSettings::Measure(int32 Step)
{
	MeasuredStep = Step;
	Choose(Step);
	ScalabilityQuality.ResolutionQuality = MeasuredScale;
	Scalability::SetQualityLevels(ScalabilityQuality);
	SetFrameRateLimitCVar(0.f);
	SetCVar(TEXT("r.VSync"), 0.f);
	SetCVar(TEXT("r.DynamicRes.OperationMode"), 0.f);
	Samples.Reset();
	Skipped = 0;
}

/** 0 is the best picture. The first step down is only the bounced light: it costs the most, and each of its levels halves that (Epic's Lumen guide). */
void UForestSettings::Choose(int32 Step)
{
	SetOverallScalabilityLevel(FMath::Min(EpicQuality, EpicQuality + 1 - Step));
	if (Step == 1)
	{
		SetGlobalIlluminationQuality(EpicQuality - 1);
	}
}

bool UForestSettings::MeasureFrame(float)
{
	constexpr int32 Settle = 20, Count = 40;
	if (++Skipped <= Settle)
	{
		return true;
	}
	// The display can hold frames back even without a limit, so what counts is the work in them.
	const float Frame = FApp::GetDeltaTime() * 1000.f, Chip = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	const float Work = FMath::Max3(Chip, FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime));
	Samples.Add(Chip > 0.f ? FMath::Min(Frame, Work) : Frame);
	if (Samples.Num() < Count)
	{
		return true;
	}
	Samples.Sort();
	const float Median = Samples[Count / 2];
	// Half of the work grows with the number of pixels (4K on an M4 Pro: 45.9 ms at 67%, 35.5 ms at 50%).
	const auto At = [Median](float Scale) { return Median * (0.5f + 0.5f * FMath::Square(Scale / MeasuredScale)); };
	// Half is enough on a 4K display, on a small one that would be soft: 1080 rows, if possible.
	const FViewport* Viewport = GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
	const float Least = At(FMath::Clamp(108000.f / FMath::Max(1, Viewport ? Viewport->GetSizeXY().Y : 1080), 50.f, MeasuredScale));
	UE_LOG(LogDinoForest, Display, TEXT("Settings: step %d takes %.1f ms at %.0f%% (graphics %.1f, frame %.1f), %.1f at the least"), MeasuredStep, Median, MeasuredScale, Chip, Frame, Least);
	if (Least > 1000.f / 30.f && MeasuredStep <= EpicQuality)
	{
		Measure(MeasuredStep + 1);
		return true;
	}

	const float Rate = DisplayRefreshRate();
	const int32 Reached = Least < 1000.f / 120.f ? 120 : Least < 1000.f / 60.f ? 60 : 30;
	FrameLimit = Rate > 0.f && Reached >= Rate ? EForestFrameLimit::Auto : Reached == 120 ? EForestFrameLimit::Fps120 : Reached == 60 ? EForestFrameLimit::Fps60 : EForestFrameLimit::Fps30;
	Choose(MeasuredStep);
	SetDynamicResolutionEnabled(true);
	bMeasuring = false;
	bDetected = true;
	UE_LOG(LogDinoForest, Display, TEXT("Settings: chose step %d, %s"), MeasuredStep, *DescribeFrameLimit().ToString());
	Changed();
	return false;
}

void UForestSettings::DetectOnce()
{
	if (!bDetected && !FParse::Param(FCommandLine::Get(), TEXT("nolimit")))
	{
		Detect();
	}
}

void UForestSettings::Rest(bool bAway)
{
	if (bAway != bResting && CanChangePicture() && !bMeasuring && !FParse::Param(FCommandLine::Get(), TEXT("nolimit")))
	{
		bResting = bAway;
		SetFrameRateLimitCVar(bAway ? 10.f : GetEffectiveFrameRateLimit());
	}
}

void UForestSettings::FollowDisplay()
{
	if (!bResting && CanChangePicture() && !bMeasuring && GetEffectiveFrameRateLimit() != GEngine->GetMaxFPS())
	{
		ApplyOwn();
	}
}

void UForestSettings::NextFrameLimit(int32 Step)
{
	static constexpr EForestFrameLimit Order[] = { EForestFrameLimit::Auto, EForestFrameLimit::Fps30, EForestFrameLimit::Fps60, EForestFrameLimit::Fps120, EForestFrameLimit::Unlimited };
	constexpr int32 Count = UE_ARRAY_COUNT(Order);
	int32 Now = 0;
	while (Now < Count - 1 && Order[Now] != FrameLimit)
	{
		++Now;
	}
	FrameLimit = Order[(Now + Step + Count) % Count];
}

void UForestSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();
	ApplyOwn();
}

void UForestSettings::ApplyOwn()
{
	if (FAudioDeviceHandle Audio = GEngine->GetMainAudioDevice())
	{
		Audio->SetTransientPrimaryVolume(Volume);
	}
	SetCVar(TEXT("r.MotionBlur.Amount"), bMotionBlur ? -1.f : 0.f);
	if (CanChangePicture() && !bMeasuring)
	{
		const float Limit = GetEffectiveFrameRateLimit(), Rate = DisplayRefreshRate();
		SetFrameRateLimitCVar(bResting ? 10.f : Limit);
		// The resolution gives way before the frame rate does.
		SetCVar(TEXT("r.DynamicRes.OperationMode"), 1.f);
		SetCVar(TEXT("r.DynamicRes.FrameTimeBudget"), 1000.f / (Limit > 0.f ? Limit : Rate > 0.f ? Rate : FallbackRate));
		SetCVar(TEXT("r.DynamicRes.MinScreenPercentage"), 50.f);      // Epic: less than half only above 4K
	}
}

void UForestSettings::Changed()
{
	if (bMeasuring)
	{
		return;
	}
	if (CanChangePicture())
	{
		ApplyNonResolutionSettings();
		SaveSettings();
	}
	else
	{
		ApplyOwn();
		SaveConfig();
	}
}

FText UForestSettings::DescribeLevel(int32 Level)
{
	static const FText Names[] = { LOCTEXT("Low", "Low"), LOCTEXT("Medium", "Medium"), LOCTEXT("High", "High"), LOCTEXT("Epic", "Epic") };
	return Level >= 0 && Level <= EpicQuality ? Names[Level] : LOCTEXT("Custom", "Custom");
}

FText UForestSettings::DescribeFrameLimit() const
{
	switch (FrameLimit)
	{
	case EForestFrameLimit::Fps30:
		return FText::AsNumber(30);
	case EForestFrameLimit::Fps60:
		return FText::AsNumber(60);
	case EForestFrameLimit::Fps120:
		return FText::AsNumber(120);
	case EForestFrameLimit::Unlimited:
		return LOCTEXT("Unlimited", "No limit");
	default:
		const float Rate = DisplayRefreshRate();
		return FText::Format(LOCTEXT("Auto", "Display ({0})"), FText::AsNumber(FMath::RoundToInt(Rate > 0.f ? FMath::Min(Rate, HighestAutoRate) : FallbackRate)));
	}
}

#undef LOCTEXT_NAMESPACE
