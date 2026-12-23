// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRGameMode.h"
#include "PWRCharacter.h"
#include "PWRHUD.h"
#include "PWRMultiplayer.h"
#include "PWRVehicle.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

APWRGameMode::APWRGameMode()
{
	DefaultPawnClass = APWRCharacter::StaticClass();
	HUDClass = APWRHUD::StaticClass();
	GameStateClass = APWRGameState::StaticClass();
}

void APWRGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	NextSpawnSlot = 0;
}

AActor* APWRGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	return Super::ChoosePlayerStart_Implementation(Player);
}

APawn* APWRGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	// Spread multiplayer spawns neatly side-by-side (2.2 m spacing) so crew never spawn inside each other
	const int32 Slot = NextSpawnSlot++;
	FTransform Adjusted = SpawnTransform;
	if (Slot > 0)
	{
		const int32 Ring = (Slot + 1) / 2;
		const float Side = (Slot % 2 == 1) ? 1.f : -1.f;
		const FVector Right = SpawnTransform.GetRotation().GetRightVector();
		Adjusted.AddToTranslation(Right * (Side * Ring * 220.f) + FVector(0.f, 0.f, 12.f));
	}
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, Adjusted);
}

void APWRGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (APWRGameState* GS = GetGameState<APWRGameState>())
	{
		if (UPWRGameInstance* GI = GetGameInstance<UPWRGameInstance>())
		{
			if (!GI->HostSessionTitle.IsEmpty())
			{
				GS->SessionName = GI->HostSessionTitle;
			}
		}
		const FString Name = (NewPlayer && NewPlayer->PlayerState) ? NewPlayer->PlayerState->GetPlayerName() : TEXT("Operator");
		if (GetWorld() && GetWorld()->GetNetMode() != NM_Standalone)
		{
			GS->MulticastChatMessage(TEXT("STATION"), TEXT(""), FString::Printf(TEXT("%s joined the shift"), *Name), true);
		}
	}
}

void APWRGameMode::Logout(AController* Exiting)
{
	if (Exiting)
	{
		if (APWRVehicle* V = Cast<APWRVehicle>(Exiting->GetPawn()))
		{
			V->ExitImmediate();
		}
		else if (APWRCharacter* C = Cast<APWRCharacter>(Exiting->GetPawn()))
		{
			if (C->IsPassengerInVehicle()) C->ServerRequestExitPassenger();
		}
		if (APWRGameState* GS = GetGameState<APWRGameState>())
		{
			const FString Name = Exiting->PlayerState ? Exiting->PlayerState->GetPlayerName() : TEXT("Operator");
			if (GetWorld() && GetWorld()->GetNetMode() != NM_Standalone)
			{
				GS->MulticastChatMessage(TEXT("STATION"), TEXT(""), FString::Printf(TEXT("%s left the shift"), *Name), true);
			}
		}
	}
	Super::Logout(Exiting);
}
