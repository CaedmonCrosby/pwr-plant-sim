// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PWRHUD.generated.h"

class SPWRMenuWidget;
class SWidget;

/**
 * Nuclear Plant HUD + Main Menu & Pause Menu Controller:
 * - Launches cleanly into the Role-Selection Main Menu (can be skipped via -nomenu or teleport commands)
 * - Esc / Tab / P truly pauses the entire simulation (SetGamePaused) and opens the interactive Pause Menu
 * - Active gameplay HUD: top-left role/clock/flashlight badge, bottom-left 1-6 equipment bar,
 *   contextual [E] prompts (ladders, cars, NPCs), GTA security alert stars, and vehicle telemetry panel
 */
UCLASS()
class PWRCONTROLROOM_API APWRHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void DrawHUD() override;

	void OpenMenu(bool bMainMenu);
	void CloseMenu();
	void TogglePauseMenu();
	bool IsMenuOpen() const { return bMenuVisible; }

private:
	TSharedPtr<SPWRMenuWidget> MenuWidget;
	TSharedPtr<SWidget> MenuViewportContainer;
	bool bMenuVisible = false;
	bool bShowingMainMenu = false;
};
