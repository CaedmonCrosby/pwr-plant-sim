// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRElevator.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UTextRenderComponent;
class UAudioComponent;
class APWRCharacter;

UENUM(BlueprintType)
enum class EPWRElevatorState : uint8
{
	IdleClosed = 0,
	OpeningDoors,
	DoorsOpen,
	ClosingDoors,
	Moving,
};

/**
 * Real-life working 3-stop Control Building Elevator (L0 Lobby <-> L1 Relay <-> L2 Main Control Room):
 * - Brushed stainless-steel cab with floor, wood-panel walls, ceiling, handrail, warm cab light & mirror panel
 * - Real sliding inner cab doors + synchronized outer landing doors on all 3 floors
 * - Exterior hall call panels on L0, L1, L2 + interior Car Operating Panel (COP) with floor selector
 * - Live glowing floor indicator display, studio arrival chime, button click, door swoosh & smooth motor hum
 */
UCLASS()
class PWRCONTROLROOM_API APWRElevator : public AActor
{
	GENERATED_BODY()

public:
	APWRElevator();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	/** Spawn or return the Control Building Main Control Room Elevator at its architectural shaft. */
	static APWRElevator* GetOrSpawnControlElevator(UWorld* World);

	/** Contextual HUD prompt when player is near any hall call button or inside the cab. */
	FString GetInteractPromptForPlayer(const FVector& PlayerLoc) const;

	/** Handle player pressing [E] at a landing call button or inside the elevator cab. */
	bool HandlePlayerInteract(APWRCharacter* Player);

	/** Call elevator to a specific floor index (0 = L0 Lobby, 1 = L1 Relay, 2 = L2 Main Control Room). */
	void RequestFloor(int32 FloorIdx);

protected:
	void BuildElevatorGeometry();
	void UpdateDoorsVisual(float OpenAlpha);
	void UpdateFloorIndicators();
	void PlayElevatorSfx(const TCHAR* AssetName, const FVector& Loc, float Vol = 0.85f);
	int32 GetNearestLandingFloor(const FVector& WorldLoc) const;
	bool IsPointInsideCab(const FVector& WorldLoc) const;

	// Floor elevations in cm relative to Actor root (L0=0, L1=550, L2=1100 -> world Z=1000, 1550, 2100)
	float FloorOffsetsZ[3] = { 0.f, 550.f, 1100.f };
	const TCHAR* FloorNames[3] = { TEXT("L0  LOBBY"), TEXT("L1  RELAY / OPS"), TEXT("L2  MAIN CONTROL ROOM") };

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> CabRoot;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> CabDoorL;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> CabDoorR;
	UPROPERTY() TObjectPtr<UPointLightComponent> CabLight;
	UPROPERTY() TObjectPtr<UTextRenderComponent> CabFloorText;
	UPROPERTY() TObjectPtr<UAudioComponent> MotorAudio;

	// Outer landing doors & digital floor indicators on L0, L1, L2
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> LandingDoorL;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> LandingDoorR;
	UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> LandingFloorText;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> HallCallGlow;

	EPWRElevatorState State = EPWRElevatorState::IdleClosed;
	int32 CurrentFloor = 0;
	int32 TargetFloor = 0;
	int32 QueuedFloor = INDEX_NONE;
	float CabZ = 0.f;           // Current cab height offset relative to L0 (cm)
	float CabVelZ = 0.f;
	float DoorOpenAlpha = 0.f;  // 0=closed, 1=fully open
	float StateTimer = 0.f;
	bool bBuilt = false;
};
