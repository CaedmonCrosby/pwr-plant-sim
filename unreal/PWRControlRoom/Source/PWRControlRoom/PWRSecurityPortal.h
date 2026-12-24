// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRSecurityPortal.generated.h"

class UPointLightComponent;
class UAudioComponent;
class USoundWaveProcedural;

/** Carryable/equippable items shared by Player and NPCs (scanned by SAF portals!). */
namespace EPWRItem
{
	constexpr uint32 None       = 0;
	constexpr uint32 Badge      = 1 << 0; // Plant Access Badge (required for Protected Area)
	constexpr uint32 Wrench     = 1 << 1; // Heavy Steel Wrench (METAL -> triggers SAF detector)
	constexpr uint32 Radio      = 1 << 2; // Two-Way Security/Ops Radio (METAL)
	constexpr uint32 Geiger     = 1 << 3; // Radiation Survey Meter (METAL)
	constexpr uint32 Keycard    = 1 << 4; // Main Control Room Access Keycard
	constexpr uint32 Contraband = 1 << 5; // Prohibited Metallic Device (METAL + SECURITY ALARM)
}

/** Human-readable item label. */
FString PWRItemLabel(uint32 ItemBit);
/** Returns comma-separated list of all metallic items in the bitmask. */
FString PWRListMetalItems(uint32 Mask);
/** True if bitmask contains any metal item. */
inline bool PWRHasMetal(uint32 Mask)
{
	return (Mask & (EPWRItem::Wrench | EPWRItem::Radio | EPWRItem::Geiger | EPWRItem::Contraband)) != 0;
}
/** True if bitmask contains prohibited contraband. */
inline bool PWRHasProhibited(uint32 Mask)
{
	return (Mask & EPWRItem::Contraband) != 0;
}

/**
 * Interactive Security Access Facility (SAF) Walk-Through Metal Detector / Portal Monitor.
 * Scans both Player and NPC carried/equipped items in real time, flashes red/green beacon,
 * plays procedural portal alarm / clearance chime, and alerts nearby Security Officers.
 */
UCLASS()
class PWRCONTROLROOM_API APWRSecurityPortal : public AActor
{
	GENERATED_BODY()

public:
	APWRSecurityPortal();
	virtual void Tick(float Dt) override;

	/** Ensures all 4 SAF screening portals exist in the current world (idempotent). */
	static void EnsureSAFPortalsSpawned(UWorld* World);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|SAF") int32 LaneIndex = 0;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPortalFeedback(int32 Mode, float Duration);

protected:
	void ScanActor(AActor* Actor, uint32 ItemMask, const FString& ActorName, bool bIsPlayer);
	void PlayPortalTone(int32 Mode); // 0=clear chime, 1=badge buzz, 2=metal triple-beep, 3=contraband siren

	UPROPERTY() TObjectPtr<UPointLightComponent> StatusBeacon;
	UPROPERTY() TObjectPtr<UAudioComponent> AlarmAudio;
	UPROPERTY() TObjectPtr<USoundWaveProcedural> AlarmWave;

	TMap<TWeakObjectPtr<AActor>, float> ScanCooldowns;
	int32 BeaconState = 0; // 0=idle green, 1=cleared bright green, 2=metal amber/red, 3=contraband red flash
	float BeaconTimer = 0.f;
};

class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * Physical, walkable SAF Security Detention Annex & Holding Cell 01.
 * Features reinforced concrete walls, steel prison bars, an animated sliding barred cell door
 * with real collision, red/green lock beacon, steel detention bench, booking corridor, and
 * procedural pneumatic iron-bar door audio.
 */
UCLASS()
class PWRCONTROLROOM_API APWRHoldingCell : public AActor
{
	GENERATED_BODY()

public:
	APWRHoldingCell();
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Finds existing SAF Holding Cell or spawns it cleanly beside SAF Security Plaza. */
	static APWRHoldingCell* GetOrSpawn(UWorld* World);

	FVector GetCellInteriorSpawn() const;
	FVector GetGuardPostLocation() const;
	FVector GetDeskWorkLocation() const;
	FVector GetDoorLockLocation() const;
	FVector GetReleaseExitLocation() const;
	bool IsPointInsideCell(const FVector& WorldPos) const;

	void SetCellLocked(bool bLocked, bool bPlaySound = true);
	bool IsCellLocked() const { return bCellLocked; }
	void PlayBarRattleSound();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastCellDoorFeedback(bool bLocked, bool bPlaySound);

protected:
	void BuildCellGeometry();
	void UpdateLockVisuals();
	void PlayCellDoorSound(bool bLocking);

	UPROPERTY(ReplicatedUsing = OnRep_CellLocked)
	bool bCellLocked = false;
	UFUNCTION() void OnRep_CellLocked();

	UPROPERTY() TObjectPtr<USceneComponent> CellDoorPivot;
	UPROPERTY() TObjectPtr<UPointLightComponent> CellInteriorLight;
	UPROPERTY() TObjectPtr<UPointLightComponent> CorridorLight;
	UPROPERTY() TObjectPtr<UPointLightComponent> LockBeaconLight;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LockBeaconLens;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PropertyHatMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> CctvRecLed;
	UPROPERTY() TObjectPtr<UTextRenderComponent> StatusSignText;

	float DoorOpenAlpha = 1.f; // 0 = closed/locked, 1 = slid open
};
