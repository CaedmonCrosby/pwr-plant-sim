// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PWRHUD.generated.h"

class SPWRMenuWidget;
class SWidget;
class SEditableTextBox;
class ACameraActor;

/**
 * Nuclear Plant HUD + Full-Screen Live 3D Title Screen & Pause Menu Controller:
 * - Main Menu runs live in 3D with a smooth cinematic multi-vista camera sweep across San Onofre
 *   (twin containment domes, Main Control Room, Pacific coastline, 230 kV switchyard)
 * - Esc / Tab / P pauses gameplay and opens the frosted full-height Pause Menu rail
 * - Active gameplay HUD: top-left telemetry badge, bottom-left 1-6 equipment bar,
 *   contextual [E] prompts, Ludlum Model 3 Geiger readout, security alert stars, vehicle telemetry
 */
UCLASS()
class PWRCONTROLROOM_API APWRHUD : public AHUD
{
	GENERATED_BODY()

public:
	APWRHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;

	void OpenMenu(bool bMainMenu);
	void CloseMenu();
	void ReturnToMainMenu();
	void TogglePauseMenu();
	void OpenMenuDrawer(int32 DrawerId);
	bool IsMenuOpen() const { return bMenuVisible; }
	bool IsMainMenuOpen() const { return bMenuVisible && bShowingMainMenu; }

	// In-game Station Radio / Multiplayer Chat bar ([Enter] to transmit)
	void OpenChatInput();
	void CloseChatInput();
	bool IsChatInputOpen() const { return bChatOpen; }

	// Live Main Menu cinematic camera tour controls
	void NextMenuCamera();
	void PrevMenuCamera();
	void SetMenuCameraIndex(int32 Index);
	int32 GetMenuCameraIndex() const { return MenuCameraIndex; }
	int32 GetMenuCameraCount() const;
	FString GetMenuCameraCaption() const;

	// Crisp procedural tactile UI audio (works both live & while paused)
	void PlayMenuSound(bool bConfirm = false);

	// Schedule a swapchain screenshot including full Slate UI (works even on a locked desktop)
	void RequestDelayedUIScreenshot(const FString& OutPath, float DelaySec = 5.f);
	void SetHUDHidden(bool bHide) { bHideHUD = bHide; }

private:
	void EnsureMenuCamera();
	void UpdateMenuCameraTransform(float DeltaSeconds);
	void RestorePlayerViewAndInput();

	TSharedPtr<SPWRMenuWidget> MenuWidget;
	TSharedPtr<SWidget> MenuViewportContainer;
	TSharedPtr<SWidget> ChatViewportContainer;
	TSharedPtr<SEditableTextBox> ChatInputBox;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> MenuCamera;

	bool bMenuVisible = false;
	bool bShowingMainMenu = false;
	bool bChatOpen = false;
	bool bHideHUD = false;
	int32 MenuCameraIndex = 0;
	float MenuCameraShotTime = 0.f;
	FString PendingShotPath;
	float PendingShotCountdown = -1.f;
};
