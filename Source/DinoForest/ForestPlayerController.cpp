#include "ForestPlayerController.h"
#include "ForestInput.h"

#include "Camera/PlayerCameraManager.h"
#include "DinoForest.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "FeatheredDinosaur.h"
#include "ForestMenu.h"
#include "ForestSettings.h"
#include "InputMappingContext.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace
{
	bool bStartMenuShown = false;                // once per start of the app, not after every restart of the round

	/** Tests and benchmarks: nobody is there to press Play, and the mouse belongs to whoever works beside them. */
	bool IsTest() { return GIsEditor || FApp::IsUnattended(); }
}

void AForestPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsTest() && !bStartMenuShown)
	{
		bStartMenuShown = bAtStart = true;
		OpenMenu();
	}
	else
	{
		CatchMouse();
	}
}

void AForestPlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (bAtStart && Menu && PlayerCameraManager && !PlayerCameraManager->bEnableFading && !IsPaused())
	{
		const AFeatheredDinosaur* Player = GetPawn<AFeatheredDinosaur>();
		if (Player && Player->IsAwake() && SetPause(true))
		{
			UE_LOG(LogDinoForest, Display, TEXT("Start menu paused after fade"));
		}
	}
	// Another app, Spotlight or another window is in front: the game waits and gives the mouse back.
	if (!IsTest() && !Menu && !IsInFront())
	{
		OpenMenu();
	}
}

bool AForestPlayerController::IsInFront() const
{
	static const bool bOffscreen = FParse::Param(FCommandLine::Get(), TEXT("RenderOffScreen"));
	const UGameViewportClient* Client = GetWorld()->GetGameViewport();
	// Not Slate's IsActive(): that says yes until the app has been in front once.
	return !bOffscreen && FApp::HasFocus() && Client && Client->Viewport && Client->Viewport->IsForegroundWindow();
}

void AForestPlayerController::CatchMouse()
{
	if (!FApp::IsUnattended() && IsInFront())        // never out of the hands of somebody who works in another app
	{
		SetShowMouseCursor(false);
		SetInputMode(FInputModeGameOnly());
		CaughtAt = FPlatformTime::Seconds();
		UE_LOG(LogDinoForest, Display, TEXT("Mouse caught"));
	}
}

void AForestPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(UForestInput::Get().Keys, 0);
	}

	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &AForestPlayerController::Restart);
	for (const FKey& Key : { EKeys::P, EKeys::Escape, EKeys::Gamepad_Special_Right })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &AForestPlayerController::OpenMenu);
	}
	if (UForestSettings* Settings = UForestSettings::Get())
	{
		Settings->ApplyOwn();
		// The window can be moved to a display with another refresh rate at any time.
		FTimerHandle Timer;
		GetWorldTimerManager().SetTimer(Timer, Settings, &UForestSettings::FollowDisplay, 2.f, true, 0.f);
	}
}

void AForestPlayerController::OpenMenu()
{
	UGameViewportClient* Client = GetWorld()->GetGameViewport();
	if (bLeaving || Menu || !Client)
	{
		return;
	}
	if (!bAtStart)
	{
		SetPause(true);
	}
	Menu = SNew(SForestMenu, this);
	Client->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Menu).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	SetShowMouseCursor(true);
	UE_LOG(LogDinoForest, Display, TEXT("Menu open, mouse free"));
}

void AForestPlayerController::OpenSettings()
{
	OpenMenu();
	if (Menu)
	{
		Menu->OpenSettings();
	}
}

void AForestPlayerController::CloseMenu()
{
	if (!Menu || (!bLeaving && !CanPlay()))
	{
		return;
	}
	if (UGameViewportClient* Client = GetWorld()->GetGameViewport())
	{
		Client->RemoveViewportWidgetContent(Menu.ToSharedRef());
	}
	Menu.Reset();
	if (UForestSettings* Settings = UForestSettings::Get())
	{
		Settings->Rest(false);
	}
	bAtStart = false;
	SetPause(false);
	if (!bLeaving)
	{
		CatchMouse();
		FlushPressedKeys();
	}
}

void AForestPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	bLeaving = true;
	CloseMenu();
	Super::EndPlay(Reason);
}

void AForestPlayerController::Restart()
{
	if (bLeaving)
	{
		return;
	}
	bLeaving = true;
	CloseMenu();
	SetIgnoreMoveInput(true);
	constexpr float Seconds = 0.3f;
	if (PlayerCameraManager)
	{
		PlayerCameraManager->StartCameraFade(0.f, 1.f, Seconds, FLinearColor::Black, true, true);
	}
	FTimerHandle Timer;
	GetWorldTimerManager().SetTimer(Timer, this, &APlayerController::RestartLevel, Seconds + 0.05f, false);
}
