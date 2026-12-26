#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AForestPlayerController;
class SScrollBox;

/** Pause and settings. Works with mouse, keyboard and gamepad: up and down choose, left and right change, Enter confirms, Esc goes back. */
class SForestMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForestMenu) {}
	SLATE_END_ARGS()

	void OpenSettings() { Open(EPage::Settings); }
	void Construct(const FArguments& Args, AForestPlayerController* InPlayer);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void Tick(const FGeometry& Geometry, const double Time, const float DeltaSeconds) override;

private:
	enum class EPage { Pause, Settings, Keep };

	struct FRow
	{
		FText Name, Hint;
		TFunction<FText()> Value;                // empty: a button
		TFunction<void(int32)> Change;           // -1 or 1; 0 when pressed
		TFunction<bool()> Enabled;
		bool bHeading = false;
	};

	void Open(EPage NewPage);
	void Build();
	void PauseRows();
	void SettingsRows();
	void KeepRows();
	void Move(int32 Step);
	void Use(int32 Index, int32 Step);
	bool CanUse(int32 Index) const { return Rows.IsValidIndex(Index) && !Rows[Index].bHeading && (!Rows[Index].Enabled || Rows[Index].Enabled()); }
	void Back();
	TSharedRef<SWidget> MakeRow(int32 Index);

	TWeakObjectPtr<AForestPlayerController> Player;
	EPage Page = EPage::Pause;
	TArray<FRow> Rows;
	TArray<TSharedPtr<SWidget>> Lines;
	TSharedPtr<SScrollBox> List;
	int32 Selected = 0;
	double KeepUntil = 0.0;                      // a new window size goes back by itself: the player may not see anything
};
