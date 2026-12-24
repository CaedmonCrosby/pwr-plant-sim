// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "PWRCharacter.h"

class APWRHUD;
class SBox;
class SBorder;
class SVerticalBox;
class SEditableTextBox;

/**
 * Full-Screen Studio-Grade Title Screen & Pause Menu (NOT a floating modal pop-up!):
 * - Main Menu: Flush-left frosted architectural navigation rail over a 100% live 3D cinematic
 *   San Onofre camera tour (twin containment domes, Main Control Room, Pacific coastline, switchyard)
 * - Pause Menu: Subtle full-viewport frosted pause wash with the same flush-left rail & side drawers
 * - Interactive side drawers (Roles, Facility Travel, Live Time/Weather Sliders, Display/FOV/GPU, Controls)
 *   leave the right side of the 3D scene open so live lighting/weather changes transform before your eyes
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
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void RefreshMode(bool bMainMenu);
	void SetActiveDrawer(int32 DrawerId);

private:
	// Layout builders
	TSharedRef<SWidget> BuildRootLayout();
	TSharedRef<SWidget> BuildLeftVignette();
	TSharedRef<SWidget> BuildLeftRail();
	TSharedRef<SWidget> BuildBottomBar();
	TSharedRef<SWidget> BuildDrawerShell();
	TSharedRef<SWidget> BuildRolesDrawer();
	TSharedRef<SWidget> BuildMultiplayerDrawer();
	TSharedRef<SWidget> BuildTravelDrawer();
	TSharedRef<SWidget> BuildEnvironmentDrawer();
	TSharedRef<SWidget> BuildGraphicsDrawer();
	TSharedRef<SWidget> BuildControlsDrawer();
	TSharedRef<SWidget> BuildCameraPill();

	void RebuildAll();
	void RefreshMultiplayerLists();
	void ToggleDrawer(int32 DrawerId);
	void SelectRole(EPWRPlayerRole Role);

	// Actions
	FReply OnPrimaryActionClicked();
	FReply OnDeployRoleClicked();
	FReply OnResumeClicked();
	FReply OnReturnToMainMenuClicked();
	FReply OnQuitClicked();
	FReply OnHostShiftClicked();
	FReply OnToggleHostPublicClicked();
	FReply OnRefreshOnlineRoomsClicked();
	FReply OnDirectJoinClicked();
	FReply OnJoinLanSessionClicked(FString Address);
	FReply OnLeaveMultiplayerClicked();
	FReply OnCopyLanAddressClicked();
	FReply OnTravelClicked(FString PlaceCode);
	FReply OnTimeClicked(float Hours);
	FReply OnTimeSpeedClicked(float Speed);
	FReply OnWeatherClicked(FString Preset);
	FReply OnGraphicsPresetClicked(int32 PresetIdx);
	FReply OnAutoDetectGraphicsClicked();
	FReply OnUpscalerModeClicked(int32 ModeIdx);
	FReply OnToggleCameraClicked();
	FReply OnToggleFpsClicked();
	void OnTimeSliderChanged(float Norm01);
	void OnFovSliderChanged(float Norm01);
	void OnResScaleSliderChanged(float Norm01);

	// Live data getters
	FText GetLiveStatusText() const;
	FText GetMultiplayerHintText() const;
	FText GetShortClockText() const;
	FText GetLargeClockText() const;
	FText GetCameraCaptionText() const;
	FText GetRoleSubText() const;
	FText GetFovValueText() const;
	FText GetResScaleValueText() const;
	float GetTimeSliderValue() const;
	float GetFovSliderValue() const;
	float GetResScaleSliderValue() const;
	void PlayClick(bool bConfirm = false) const;
	void PlayHover() const;
	void PlaySound(uint8 SoundType) const;
	EPWRPlayerRole ResolveDeployRole() const;

	// Settings tab builders
	TSharedRef<SWidget> BuildSettingsDrawer();
	TSharedRef<SWidget> BuildVideoSettingsTab();
	TSharedRef<SWidget> BuildAudioSettingsTab();
	TSharedRef<SWidget> BuildGameplaySettingsTab();

	// Settings callbacks
	void OnMasterVolChanged(float V);
	void OnVoiceVolChanged(float V);
	void OnSfxVolChanged(float V);
	void OnAmbientVolChanged(float V);
	void OnMouseSensChanged(float V);
	FReply OnSelectPlayerVoiceClicked(FString ProfileCode);
	FReply OnSelectRandomRoleClicked();
	FReply OnSelectFpsCapClicked(int32 Cap);
	FReply OnToggleVSyncClicked();
	FReply OnToggleMotionBlurClicked();
	FReply OnToggleInvertYClicked();
	FReply OnToggleSubtitlesClicked();
	FReply OnToggleAutoPauseClicked();
	FReply OnToggleDefaultFirstPersonClicked();

	TWeakObjectPtr<APWRHUD> OwnerHUD;
	TSharedPtr<SBox> RootHost;
	TSharedPtr<SEditableTextBox> CallsignBox;
	TSharedPtr<SEditableTextBox> SessionTitleBox;
	TSharedPtr<SEditableTextBox> DirectJoinBox;
	TSharedPtr<SVerticalBox> OnlineSessionsBox;
	TSharedPtr<SVerticalBox> LanSessionsBox;
	TSharedPtr<SVerticalBox> CrewRosterBox;

	bool bIsMainMenu = true;
	int32 ActiveDrawer = 0; // 0=Closed, 1=Roles, 2=Travel, 3=Time&Weather, 4=Settings, 5=Controls, 6=Multiplayer
	int32 ActiveSettingsTab = 0; // 0=Video, 1=Audio, 2=Gameplay
	float MpRefreshAccum = 0.f;
	bool bCopiedAddressFlash = false;
	bool bUseRandomRole = true;
	EPWRPlayerRole SelectedRole = EPWRPlayerRole::FieldOperator;
	int32 ActiveGraphicsPreset = 1; // 0=Low, 1=Balanced (Default), 2=High, 3=Ultra
	int32 ActiveUpscalerMode = 1;   // 0=Native(100%), 1=Quality(67%), 2=Balanced(58%), 3=Perf(50%), 4=UltraPerf(38%)
	float CurrentFovDeg = 90.f;
	float CurrentResScalePct = 67.f;
	FString ActiveWeatherPreset = TEXT("clear");
	float ActiveTimeSpeed = 0.5f;
	bool bFpsShown = false;
};
