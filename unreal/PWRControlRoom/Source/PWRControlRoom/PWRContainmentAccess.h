// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRContainmentAccess.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class APWRCharacter;

/**
 * Closed, badge-controlled entry for the reactor containment buildings.
 * RCA vestibule doors stay shut until a badge scan and HP dosimetry checkout.
 * Personnel airlock doors are interlocked: one door must be shut before the other opens.
 */
UCLASS()
class PWRCONTROLROOM_API APWRContainmentAccess : public AActor
{
	GENERATED_BODY()

public:
	APWRContainmentAccess();

	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static void EnsureSpawned(UWorld* World);
	static APWRContainmentAccess* Find(UWorld* World);

	FString GetInteractPromptFor(const APWRCharacter* Player) const;
	bool TryInteract(APWRCharacter* Player);
	void EnforceContainmentBoundary(APWRCharacter* Player);

private:
	struct FDoor
	{
		UStaticMeshComponent* Mesh = nullptr;
		UBoxComponent* Block = nullptr;
		FVector ClosedLoc = FVector::ZeroVector;
		FVector OpenOffset = FVector::ZeroVector;
		float Alpha = 0.f;
		bool bWantOpen = false;
		float HoldSec = 0.f;
	};

	struct FUnit
	{
		int32 UnitNumber = 2;
		float VestX = 0.f;
		float VestY = 0.f;
		float DoorY = 0.f;
		int32 OuterVest = INDEX_NONE;
		int32 InnerVest = INDEX_NONE;
		int32 OuterLock = INDEX_NONE;
		int32 InnerLock = INDEX_NONE;
		int32 DieselDoor = INDEX_NONE;
		int32 DieselSouth = INDEX_NONE;
		int32 DieselNorth = INDEX_NONE;
		int32 DieselEast = INDEX_NONE;
	};

	void BuildDoors();
	int32 AddDoor(const FVector& ClosedLoc, const FVector& OpenOffset, const FVector& Extent, const FLinearColor& Color);
	void KeepLoaded();
	void ApplyDoor(FDoor& Door);
	void SetDoorOpen(int32 Index, bool bOpen, float HoldSec);
	bool DoorIsShut(int32 Index) const;
	bool PlayerCleared(const APWRCharacter* Player) const;
	bool RoleMayEnterRCA(const APWRCharacter* Player) const;
	void GrantClearance(APWRCharacter* Player);
	void Deny(APWRCharacter* Player, const FString& Reason);
	void Note(APWRCharacter* Player, const FString& Speaker, const FString& Text);
	int32 NearestStation(const APWRCharacter* Player, float& OutDist) const;
	bool InsideContainment(const APWRCharacter* Player, const FUnit& Unit) const;
	static FVector UE(float BX, float BY, float BZ);

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> DoorMeshes;
	UPROPERTY() TArray<TObjectPtr<UBoxComponent>> DoorBlocks;

	TArray<FDoor> Doors;
	TArray<FUnit> Units;
	TSet<TWeakObjectPtr<APWRCharacter>> ClearedPlayers;
	TMap<TWeakObjectPtr<APWRCharacter>, float> LastDenyTime;

	UPROPERTY(Replicated)
	uint32 OpenMask = 0;
};
