// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PWRHUD.generated.h"

/**
 * Clean GTA-style HUD:
 * - On foot: bottom-center [E] Enter / Hijack / Talk prompt
 * - Driving: bottom-right speedometer (MPH + km/h), gear, RPM bar, 4-zone + 4-wheel damage diagram, engine status
 */
UCLASS()
class PWRCONTROLROOM_API APWRHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
};
