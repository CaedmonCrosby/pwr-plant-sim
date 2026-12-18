// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRGameMode.h"
#include "PWRCharacter.h"
#include "PWRHUD.h"

APWRGameMode::APWRGameMode()
{
	DefaultPawnClass = APWRCharacter::StaticClass();
	HUDClass = APWRHUD::StaticClass();
}
