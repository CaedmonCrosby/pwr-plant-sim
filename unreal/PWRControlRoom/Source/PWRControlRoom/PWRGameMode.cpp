// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRGameMode.h"
#include "PWRCharacter.h"
#include "PWRHUD.h"
#include "PWRMultiplayer.h"
#include "PWRVehicle.h"
#include "PWRElevator.h"
#include "EngineUtils.h"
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

void APWRGameMode::StartPlay()
{
	Super::StartPlay();

	UWorld* W = GetWorld();
	if (!W) return;

	// 1) Spawn the real-life working 3-stop Control Room Elevator (L0 Lobby <-> L1 Relay <-> L2 Main Control Room)
	APWRElevator::GetOrSpawnControlElevator(W);

	// 2) Ensure at least 2 active Plant Security Police Interceptors patrol site roads (uniformed Security Officer drivers!)
	int32 PoliceCount = 0;
	for (TActorIterator<APWRVehicle> It(W); It; ++It)
	{
		if (It->Kind.Equals(TEXT("police"), ESearchCase::IgnoreCase))
		{
			++PoliceCount;
		}
	}
	if (PoliceCount < 2)
	{
		// Outer site perimeter patrol loop in UE cm (X_ue = Xm*100, Y_ue = -Ym*100, Z_ue = 1015 cm)
		TArray<FVector> PatrolLoop = {
			FVector(-7400.f,  17200.f, 1015.f), // Gate / SAF West Blvd
			FVector(-7400.f,   4500.f, 1015.f), // West Blvd North
			FVector(-7400.f,  -8500.f, 1015.f), // West Blvd South
			FVector(-7400.f, -15000.f, 1015.f), // South Access Turn
			FVector( 1500.f, -15000.f, 1015.f), // South Plant Road
			FVector( 1500.f,  15500.f, 1015.f), // East Spine back to SAF
		};
		const FTransform Spawns[2] = {
			FTransform(FRotator(0.f, -90.f, 0.f), FVector(-7400.f, 15200.f, 1020.f)),
			FTransform(FRotator(0.f,  90.f, 0.f), FVector(-7400.f, -4200.f, 1020.f)),
		};
		for (int32 i = PoliceCount; i < 2; ++i)
		{
			if (APWRVehicle* Cruiser = APWRVehicle::SpawnDrivableCar(W, Spawns[i], TEXT("car_black"), TEXT("police")))
			{
				Cruiser->AIPath = PatrolLoop;
				Cruiser->AISpeed = 1100.f;
				Cruiser->bAIDrive = true;
				Cruiser->bHasNPCDriver = true;
			}
		}
	}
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
