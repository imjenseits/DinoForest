#include "ForestMenu.h"

#include "FeatheredDinosaur.h"
#include "ForestPlayerController.h"
#include "ForestSettings.h"
#include "Brushes/SlateColorBrush.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ForestMenu"

namespace
{
	const FSlateColorBrush Plain(FLinearColor::White);
	const FLinearColor Amber(1.f, 0.62f, 0.2f), Dim(1.f, 1.f, 1.f, 0.35f), Shade(0.f, 0.f, 0.f, 0.62f), Chosen(1.f, 0.62f, 0.2f, 0.18f);
	constexpr double KeepSeconds = 15.0;

	FSlateFontInfo Font(int32 Size, const TCHAR* Kind = TEXT("Regular")) { return FCoreStyle::GetDefaultFontStyle(Kind, Size); }
	FText OnOff(bool bOn) { return bOn ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off"); }
	FText Percent(float Share) { return FText::AsPercent(Share); }
	float Stepped(float Now, int32 Step, float By, float Least, float Most) { return FMath::Clamp(FMath::RoundToFloat((Now + Step * By) / By) * By, Least, Most); }
}

void SForestMenu::Construct(const FArguments& Args, AForestPlayerController* InPlayer)
{
	Player = InPlayer;
	SetCanTick(true);
	Open(EPage::Pause);
}

void SForestMenu::Open(EPage NewPage)
{
	Page = NewPage;
	Rows.Reset();
	switch (Page)
	{
	case EPage::Pause: PauseRows(); break;
	case EPage::Settings: SettingsRows(); break;
	case EPage::Keep: KeepRows(); break;
	}
	Selected = -1;
	Build();
	if (Page == EPage::Pause)
	{
		Selected = 0; // Keep Play selected while loading, even though it is disabled.
	}
	else
	{
		Move(1);
	}
}

void SForestMenu::PauseRows()
{
	const auto Button = [this](const FText& Name, TFunction<void()> Do) { Rows.Add({ Name, FText(), nullptr, [Do](int32 Step) { if (Step == 0) { Do(); } } }); };
	const bool bAtStart = Player.IsValid() && Player->IsAtStart();
	Button(bAtStart ? LOCTEXT("Play", "Play") : LOCTEXT("GoOn", "Continue"), [this] { if (Player.IsValid()) { Player->CloseMenu(); } });
	Rows.Last().Enabled = [this] { return Player.IsValid() && Player->CanPlay(); };
	Rows.Add({ LOCTEXT("Perspective", "Camera (V)"), FText(),
		[this] {
			const auto* Pawn = Player.IsValid() ? Player->GetPawn<AFeatheredDinosaur>() : nullptr;
			return Pawn && Pawn->IsThirdPerson() ? LOCTEXT("Third", "Third person") : LOCTEXT("First", "First person");
		},
		[this](int32) {
			if (auto* Pawn = Player.IsValid() ? Player->GetPawn<AFeatheredDinosaur>() : nullptr) { Pawn->ToggleView(); }
		} });
	Button(LOCTEXT("Settings", "Settings"), [this] { Open(EPage::Settings); });
	if (!bAtStart)
	{
		Button(LOCTEXT("Again", "Start again"), [this] { if (Player.IsValid()) { Player->Restart(); } });
	}
	Button(LOCTEXT("Quit", "Quit"), [this] { if (Player.IsValid()) { UKismetSystemLibrary::QuitGame(Player.Get(), Player.Get(), EQuitPreference::Quit, false); } });
}

void SForestMenu::SettingsRows()
{
	UForestSettings* S = UForestSettings::Get();
	if (!S)
	{
		return;
	}
	const auto Heading = [this](const FText& Name) { FRow Row; Row.Name = Name; Row.bHeading = true; Rows.Add(Row); };
	const auto Picture = [] { return UForestSettings::CanChangePicture(); };
	const auto Level = [&](const FText& Name, const FText& Hint, int32 (UGameUserSettings::*Get)() const, void (UGameUserSettings::*Set)(int32))
	{
		Rows.Add({ Name, Hint, [S, Get] { return UForestSettings::DescribeLevel((S->*Get)()); },
			[S, Get, Set](int32 Step) { (S->*Set)(((S->*Get)() + (Step ? Step : 1) + 4) % 4); S->Changed(); }, Picture });
	};

	Heading(LOCTEXT("Picture", "Picture"));
	Rows.Add({ LOCTEXT("Detect", "Find the best settings"), LOCTEXT("DetectHint", "Measures this computer and sets quality and frame rate to match. Takes a few seconds."),
		[S] { return S->IsMeasuring() ? LOCTEXT("Measuring", "Measuring...") : FText(); },
		[S](int32 Step) { if (Step == 0) { S->Detect(); } }, Picture });
	Rows.Add({ LOCTEXT("Quality", "Quality"), LOCTEXT("QualityHint", "Everything below at once. Epic is the best picture and needs the fastest graphics chip."),
		[S] { return UForestSettings::DescribeLevel(S->GetOverallScalabilityLevel()); },
		[S](int32 Step) { const int32 Now = S->GetOverallScalabilityLevel(); S->SetOverallScalabilityLevel(Now < 0 ? 3 : (Now + (Step ? Step : 1) + 4) % 4); S->Changed(); }, Picture });
	Rows.Add({ LOCTEXT("Rate", "Frames per second"), LOCTEXT("RateHint", "More is smoother, fewer leave time for a better picture and keep the computer quieter."),
		[S] { return S->DescribeFrameLimit(); }, [S](int32 Step) { S->NextFrameLimit(Step ? Step : 1); S->Changed(); }, Picture });
	Rows.Add({ LOCTEXT("Dynamic", "Hold the frame rate"), LOCTEXT("DynamicHint", "Draws with fewer pixels for a moment when a scene is too heavy, instead of stuttering."),
		[S] { return OnOff(S->IsDynamicResolutionEnabled()); }, [S](int32) { S->SetDynamicResolutionEnabled(!S->IsDynamicResolutionEnabled()); S->Changed(); }, Picture });
	Rows.Add({ LOCTEXT("Scale", "Sharpness"), LOCTEXT("ScaleHint", "How many pixels are really drawn; the rest is calculated. Costs the most of all. Set by the game while it holds the frame rate."),
		[S] { return S->IsDynamicResolutionEnabled() ? LOCTEXT("ByItself", "Automatic") : Percent(S->ScalabilityQuality.ResolutionQuality / 100.f); },
		[S](int32 Step) { S->SetResolutionScaleValueEx(Stepped(S->ScalabilityQuality.ResolutionQuality, Step ? Step : 1, 5.f, 50.f, 100.f)); S->Changed(); },
		[S] { return UForestSettings::CanChangePicture() && !S->IsDynamicResolutionEnabled(); } });

	Heading(LOCTEXT("Details", "In detail"));
	Level(LOCTEXT("Light", "Light"), LOCTEXT("LightHint", "Light that bounces from ground and leaves. Costs a lot."), &UGameUserSettings::GetGlobalIlluminationQuality, &UGameUserSettings::SetGlobalIlluminationQuality);
	Level(LOCTEXT("Shadows", "Shadows"), LOCTEXT("ShadowsHint", "How sharp shadows are and how far away they are drawn. Costs a lot."), &UGameUserSettings::GetShadowQuality, &UGameUserSettings::SetShadowQuality);
	Level(LOCTEXT("Reflections", "Reflections"), LOCTEXT("ReflectionsHint", "On wet and smooth surfaces."), &UGameUserSettings::GetReflectionQuality, &UGameUserSettings::SetReflectionQuality);
	Level(LOCTEXT("Edges", "Smooth edges"), LOCTEXT("EdgesHint", "Reduces shimmer on leaves and feathers."), &UGameUserSettings::GetAntiAliasingQuality, &UGameUserSettings::SetAntiAliasingQuality);
	Level(LOCTEXT("Textures", "Textures"), LOCTEXT("TexturesHint", "Bark, skin and ground. Costs graphics memory, hardly any speed."), &UGameUserSettings::GetTextureQuality, &UGameUserSettings::SetTextureQuality);
	Level(LOCTEXT("Plants", "Plants"), LOCTEXT("PlantsHint", "How densely small plants grow."), &UGameUserSettings::GetFoliageQuality, &UGameUserSettings::SetFoliageQuality);
	Level(LOCTEXT("Distance", "View distance"), LOCTEXT("DistanceHint", "How far away things keep their full detail."), &UGameUserSettings::GetViewDistanceQuality, &UGameUserSettings::SetViewDistanceQuality);
	Level(LOCTEXT("Effects", "Clouds and effects"), LOCTEXT("EffectsHint", "Clouds, mist, dust and materials."), &UGameUserSettings::GetVisualEffectQuality, &UGameUserSettings::SetVisualEffectQuality);
	Level(LOCTEXT("Lens", "Lens"), LOCTEXT("LensHint", "Glow, brightness and blur of the camera."), &UGameUserSettings::GetPostProcessingQuality, &UGameUserSettings::SetPostProcessingQuality);

	Heading(LOCTEXT("Display", "Display"));
	Rows.Add({ LOCTEXT("Window", "Window"), LOCTEXT("WindowHint", "Borderless fills the display and lets you change to other apps quickly."),
		[S] { const EWindowMode::Type Mode = S->GetFullscreenMode(); return Mode == EWindowMode::Fullscreen ? LOCTEXT("Full", "Full screen") : Mode == EWindowMode::WindowedFullscreen ? LOCTEXT("Borderless", "Borderless") : LOCTEXT("Windowed", "Window"); },
		[this, S](int32 Step)
		{
			S->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode((int32(S->GetFullscreenMode()) + (Step ? Step : 1) + 3) % 3));
			if (S->GetFullscreenMode() != EWindowMode::Windowed) { S->SetScreenResolution(S->GetDesktopResolution()); }
			S->ApplyResolutionSettings(false);
			KeepUntil = FPlatformTime::Seconds() + KeepSeconds;
			Open(EPage::Keep);
		}, Picture });
	Rows.Add({ LOCTEXT("Size", "Size"), LOCTEXT("SizeHint", "Of the window or the full screen. Borderless always has the size of the display."),
		[S] { const FIntPoint Size = S->GetScreenResolution(); return FText::FromString(FString::Printf(TEXT("%d x %d"), Size.X, Size.Y)); },
		[this, S](int32 Step)
		{
			TArray<FIntPoint> Sizes;
			S->GetFullscreenMode() == EWindowMode::Windowed ? UKismetSystemLibrary::GetConvenientWindowedResolutions(Sizes) : UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
			if (Sizes.IsEmpty()) { return; }
			const int32 Now = Sizes.IndexOfByKey(S->GetScreenResolution());
			S->SetScreenResolution(Sizes[Now == INDEX_NONE ? Sizes.Num() - 1 : (Now + (Step ? Step : 1) + Sizes.Num()) % Sizes.Num()]);
			S->ApplyResolutionSettings(false);
			KeepUntil = FPlatformTime::Seconds() + KeepSeconds;
			Open(EPage::Keep);
		}, [S] { return UForestSettings::CanChangePicture() && S->GetFullscreenMode() != EWindowMode::WindowedFullscreen; } });
	Rows.Add({ LOCTEXT("VSync", "Wait for the display"), LOCTEXT("VSyncHint", "VSync: no torn pictures, but controls answer a little later."), [S] { return OnOff(S->IsVSyncEnabled()); },
		[S](int32) { S->SetVSyncEnabled(!S->IsVSyncEnabled()); S->Changed(); }, Picture });
	Rows.Add({ LOCTEXT("ShowRate", "Show frames per second"), FText(), [S] { return OnOff(S->bShowFrameRate); }, [S](int32) { S->bShowFrameRate = !S->bShowFrameRate; S->Changed(); } });

	Heading(LOCTEXT("Eyes", "Camera and controls"));
	Rows.Add({ LOCTEXT("Wide", "Field of view"), LOCTEXT("WideHint", "A wider view helps against motion sickness."), [S] { return FText::Format(LOCTEXT("Degrees", "{0}\u00b0"), FMath::RoundToInt(S->FieldOfView)); },
		[S](int32 Step) { S->FieldOfView = Stepped(S->FieldOfView, Step ? Step : 1, 2.f, 70.f, 110.f); S->Changed(); } });
	Rows.Add({ LOCTEXT("Blur", "Motion blur"), LOCTEXT("BlurHint", "Turn it off if moving makes you feel sick."), [S] { return OnOff(S->bMotionBlur); }, [S](int32) { S->bMotionBlur = !S->bMotionBlur; S->Changed(); } });
	Rows.Add({ LOCTEXT("Speed", "Look speed"), LOCTEXT("SpeedHint", "Of mouse and stick."), [S] { return Percent(S->LookSpeed); }, [S](int32 Step) { S->LookSpeed = Stepped(S->LookSpeed, Step ? Step : 1, 0.1f, 0.2f, 3.f); S->Changed(); } });
	Rows.Add({ LOCTEXT("Invert", "Invert vertical look"), FText(), [S] { return OnOff(S->bInvertLook); }, [S](int32) { S->bInvertLook = !S->bInvertLook; S->Changed(); } });

	Heading(LOCTEXT("Sound", "Sound"));
	Rows.Add({ LOCTEXT("Volume", "Volume"), FText(), [S] { return Percent(S->Volume); }, [S](int32 Step) { S->Volume = Stepped(S->Volume, Step ? Step : 1, 0.1f, 0.f, 1.f); S->Changed(); } });
	Rows.Add({ LOCTEXT("Back", "Back"), FText(), nullptr, [this](int32 Step) { if (Step == 0) { Back(); } } });
}

void SForestMenu::KeepRows()
{
	Rows.Add({ LOCTEXT("Keep", "Keep this picture"), FText(), nullptr, [this](int32 Step)
	{
		UForestSettings* S = UForestSettings::Get();
		if (Step == 0 && S)
		{
			S->ConfirmVideoMode();
			S->SaveSettings();
			Open(EPage::Settings);
		}
	} });
	Rows.Add({ LOCTEXT("Undo", "Go back to the old one"), FText(), nullptr, [this](int32 Step) { if (Step == 0) { Back(); } } });
}

void SForestMenu::Back()
{
	if (Page == EPage::Keep)
	{
		if (UForestSettings* S = UForestSettings::Get())
		{
			S->RevertVideoMode();
			S->ApplyResolutionSettings(false);
			S->SaveSettings();
		}
		Open(EPage::Settings);
	}
	else if (Page == EPage::Settings)
	{
		Open(EPage::Pause);
	}
	else if (Player.IsValid() && !Player->IsAtStart())
	{
		Player->CloseMenu();
	}
}

void SForestMenu::Move(int32 Step)
{
	for (int32 Try = 0; Try < Rows.Num(); ++Try)
	{
		Selected = (Selected + Step + Rows.Num()) % FMath::Max(1, Rows.Num());
		if (CanUse(Selected))
		{
			break;
		}
	}
	if (List.IsValid() && Lines.IsValidIndex(Selected) && Page == EPage::Settings)
	{
		List->ScrollDescendantIntoView(Lines[Selected], true, EDescendantScrollDestination::IntoView, 60.f);
	}
}

void SForestMenu::Use(int32 Index, int32 Step)
{
	if (CanUse(Index))
	{
		const TFunction<void(int32)> Change = Rows[Index].Change;        // opening a page replaces the rows
		Change(Step);
	}
}

TSharedRef<SWidget> SForestMenu::MakeRow(int32 Index)
{
	const FRow& Row = Rows[Index];
	if (Row.bHeading)
	{
		return SNew(SBox).Padding(FMargin(18.f, 26.f, 0.f, 6.f))[ SNew(STextBlock).Text(Row.Name).Font(Font(13, TEXT("Bold"))).ColorAndOpacity(Amber) ];
	}
	const auto Colour = [this, Index] { return FSlateColor(!CanUse(Index) ? Dim : Index == Selected ? Amber : FLinearColor::White); };
	const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ SNew(STextBlock).Text(Row.Name).Font(Font(Page == EPage::Settings ? 17 : 26)).ColorAndOpacity_Lambda(Colour) ];
	if (Row.Value)
	{
		const auto Arrow = [this, Index, Colour](const TCHAR* Sign, int32 Step) -> TSharedRef<SWidget>
		{
			return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsFocusable(false).ContentPadding(FMargin(14.f, 2.f))
				.OnClicked_Lambda([this, Index, Step] { Selected = Index; Use(Index, Step); return FReply::Handled().SetUserFocus(AsShared()); })
				[ SNew(STextBlock).Text(FText::FromString(Sign)).Font(Font(17, TEXT("Bold"))).ColorAndOpacity_Lambda(Colour) ];
		};
		Line->AddSlot().AutoWidth()[ Arrow(TEXT("<"), -1) ];
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(190.f)[ SNew(STextBlock).Justification(ETextJustify::Center).Text_Lambda([Value = Row.Value] { return Value(); }).Font(Font(17)).ColorAndOpacity_Lambda(Colour) ] ];
		Line->AddSlot().AutoWidth()[ Arrow(TEXT(">"), 1) ];
	}
	return SNew(SBorder).BorderImage(&Plain).Padding(FMargin(18.f, Page == EPage::Settings ? 5.f : 9.f))
		.BorderBackgroundColor_Lambda([this, Index] { return FSlateColor(Index == Selected ? Chosen : FLinearColor::Transparent); })
		.OnMouseMove_Lambda([this, Index](const FGeometry&, const FPointerEvent& Event) { if (CanUse(Index) && !Event.GetCursorDelta().IsNearlyZero()) { Selected = Index; } return FReply::Unhandled(); })
		.OnMouseButtonDown_Lambda([this, Index](const FGeometry&, const FPointerEvent& Event)
		{
			if (Event.GetEffectingButton() == EKeys::LeftMouseButton) { Selected = Index; Use(Index, 0); }
			return FReply::Handled().SetUserFocus(AsShared());
		})[ Line ];
}

void SForestMenu::Build()
{
	Lines.Reset();
	const TSharedRef<SScrollBox> Box = SAssignNew(List, SScrollBox).ScrollBarVisibility(Page == EPage::Settings ? EVisibility::Visible : EVisibility::Collapsed);
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const TSharedRef<SWidget> Line = MakeRow(Index);
		Lines.Add(Line);
		Box->AddSlot()[ Line ];
	}
	const auto Title = [this]
	{
		return Page == EPage::Pause ? (Player.IsValid() && Player->IsAtStart() ? LOCTEXT("Name", "Dino Forest") : LOCTEXT("Paused", "Paused")) : Page == EPage::Settings ? LOCTEXT("SettingsTitle", "Settings")
			: FText::Format(LOCTEXT("KeepTitle", "Keep it?  {0}"), FMath::Max(0, FMath::CeilToInt(KeepUntil - FPlatformTime::Seconds())));
	};
	const auto Hint = [this]
	{
		if (Page == EPage::Pause)
		{
			if (Player.IsValid() && !Player->CanPlay())
			{
				return LOCTEXT("Preparing", "Preparing the forest… Play will light up when it’s ready.");
			}
			return PLATFORM_MAC ? LOCTEXT("AwayMac", "Your mouse is free. Cmd+Tab changes to other apps, the game waits.") : LOCTEXT("Away", "Your mouse is free. Alt+Tab changes to other apps, the game waits.");
		}
		if (Page != EPage::Settings || !Rows.IsValidIndex(Selected))
		{
			return FText();
		}
		return UForestSettings::CanChangePicture() ? Rows[Selected].Hint : LOCTEXT("InEditor", "Picture and display can be changed in the finished game, not in Unreal's editor.");
	};
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SImage).Image(&Plain).ColorAndOpacity(Shade) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			// Darker behind the settings: small text on bright leaves cannot be read. The picture stays visible beside it.
			SNew(SBorder).BorderImage(&Plain).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, Page == EPage::Settings ? 0.72f : 0.f)).Padding(FMargin(28.f, 24.f))
			[
			SNew(SBox).WidthOverride(Page == EPage::Settings ? 820.f : 540.f).MaxDesiredHeight(860.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(18.f, 0.f, 0.f, 18.f)[ SNew(STextBlock).Text_Lambda(Title).Font(Font(38, TEXT("Light"))).ColorAndOpacity(FLinearColor::White) ]
				+ SVerticalBox::Slot().FillHeight(1.f)[ Box ]
				+ SVerticalBox::Slot().AutoHeight().Padding(18.f, 16.f, 18.f, 0.f)[ SNew(SBox).MinDesiredHeight(44.f)[ SNew(STextBlock).Text_Lambda(Hint).Font(Font(13)).AutoWrapText(true).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.7f)) ] ]
			]
			]
		]
	];
}

void SForestMenu::Tick(const FGeometry& Geometry, const double Time, const float DeltaSeconds)
{
	SCompoundWidget::Tick(Geometry, Time, DeltaSeconds);
	if (UForestSettings* Settings = UForestSettings::Get())
	{
		Settings->Rest(!FApp::HasFocus());
	}
	if (Page == EPage::Keep && FPlatformTime::Seconds() > KeepUntil)
	{
		Back();
	}
}

FReply SForestMenu::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return FReply::Handled().SetUserFocus(AsShared());           // a click beside the list must not take the keys away
}

FReply SForestMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	const auto Is = [&Key](std::initializer_list<FKey> Keys) { for (const FKey& One : Keys) { if (Key == One) { return true; } } return false; };
	if (Is({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up })) { Move(-1); }
	else if (Is({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down })) { Move(1); }
	else if (Is({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left })) { Use(Selected, -1); }
	else if (Is({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right })) { Use(Selected, 1); }
	else if (!Event.IsRepeat() && Is({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom })) { Use(Selected, 0); }
	else if (!Event.IsRepeat() && Is({ EKeys::Escape, EKeys::P, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_Special_Right })) { Back(); }
	else { return FReply::Unhandled(); }
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
