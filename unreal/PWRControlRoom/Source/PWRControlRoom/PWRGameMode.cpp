// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRGameMode.h"
#include "PWRCharacter.h"

APWRGameMode::APWRGameMode()
{
	DefaultPawnClass = APWRCharacter::StaticClass();
}
