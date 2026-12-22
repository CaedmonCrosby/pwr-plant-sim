// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "PWRCharacter.h"

class APWRHUD;

/**
 * Studio-grade Slate Main Menu & Pause Menu for the PWR Nuclear Generating Station Simulator:
 * - Role Selection (7 plant roles with authentic spawns, uniforms, clearance & starting equipment)
 * - Facility Quick Travel (12 key plant locations including MCR, Containment, Turbine, Fuel, Switchyard)
 * - Environment Controls (Time of Day, Time Speed, Weather Presets)
 * - Graphics & Performance Presets (Low / Balanced / High / Ultra live scalability + FPS & Camera toggle)
 * - Controls & Field Operations Guide
 * - Fully mouse-interactive even while simulation is paused (UGameplayStatics::SetGamePaused)
 */
class SPWRMenuWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPWRMenuWidget)
		: _OwnerHUD(nullptr)
		, _bIsMainMenu(true)
	{}
		SLATE_ARGUMENT(APWRHUD*, OwnerHUD)
		SLATE_ARGUMENT(bool, bIsMainMenu)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	void RefreshMode(bool bMainMenu);

private:
	TSharedRef<SWidget> BuildHeader();
	TSharedRef<SWidget> BuildSidebar();
	TSharedRef<SWidget> BuildActiveTabContent();
	TSharedRef<SWidget> BuildRolesTab();
	TSharedRef<SWidget> BuildTravelTab();
	TSharedRef<SWidget> BuildEnvironmentTab();
	TSharedRef<SWidget> BuildGraphicsTab();
	TSharedRef<SWidget> BuildControlsTab();
	TSharedRef<SWidget> BuildFooter();

	void RebuildContentArea();
	void SelectTab(int32 NewTab);
	void SelectRole(EPWRPlayerRole Role);
	FReply OnDeployClicked();
	FReply OnResumeClicked();
	FReply OnQuitClicked();
	FReply OnTravelClicked(FString PlaceCode);
	FReply OnTimeClicked(float Hours);
	FReply OnTimeSpeedClicked(float Speed);
	FReply OnWeatherClicked(FString Preset);
	FReply OnGraphicsPresetClicked(int32 PresetIdx);
	FReply OnToggleCameraClicked();
	FReply OnToggleFpsClicked();

	FText GetClockText() const;
	FText GetRoleBadgeText() const;

	TWeakObjectPtr<APWRHUD> OwnerHUD;
	TSharedPtr<SBox> ContentHost;
	TSharedPtr<SBox> SidebarHost;
	TSharedPtr<SBox> FooterHost;
	bool bIsMainMenu = true;
	int32 ActiveTab = 0; // 0=Roles, 1=Quick Travel, 2=Environment, 3=Graphics, 4=Controls
	EPWRPlayerRole SelectedRole = EPWRPlayerRole::FieldOperator;
	int32 ActiveGraphicsPreset = 2; // 0=Low, 1=Balanced, 2=High, 3=Ultra
};
