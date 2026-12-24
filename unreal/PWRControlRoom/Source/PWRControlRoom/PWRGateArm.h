// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRGateArm.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class APWRCharacter;

/**
 * Realistic interactive nuclear plant Sally Port vehicle barrier gate (NRC 10 CFR 73 dual-gate sally port).
 * - Safety-yellow motorized steel barrier housing with inspection panel & pivot hub
 * - Dual-lens Red/Green industrial traffic signal mast with sun visors
 * - 880 cm alternating reflective red/white aluminum boom arm with rubber bottom safety edge & LED warning strip
 * - Far-side steel catch fork / tip rest post on the opposite curb
 * - Driver-window-height gooseneck RFID badge reader pedestal
 * - Smooth S-curve hydraulic raise/lower easing with damped cradle settle & physical ram-breach snap!
 */
UCLASS()
class PWRCONTROLROOM_API APWRGateArm : public AActor
{
	GENERATED_BODY()

public:
	APWRGateArm();

	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static void EnsureSallyPortGatesSpawned(UWorld* World);

	/** Called when a player presses [E] near the Sally Port card reader. Returns true if handled. */
	bool TryBadgeScan(APWRCharacter* Player);

	/** Prompt string shown on HUD when player is within scan range. */
	FString GetInteractPromptFor(const APWRCharacter* Player) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Gate")
	FString GateName = TEXT("SALLY PORT BARRIER");

	/** True for the outer vehicle approach gate (y=-157), false for the inner PA gate (y=-149). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Gate")
	bool bIsOuterGate = true;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|Gate")
	bool bTargetOpen = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|Gate")
	bool bSnapped = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|Gate")
	uint8 BeaconMode = 0; // 0=Red Closed, 1=Green Open, 2=Flashing Breach

private:
	void PlayGateSFX(const TCHAR* AssetPath, float Vol = 0.85f, float Pitch = 1.0f);
	void TriggerBreach(AActor* Offender);
	void ApplyBeaconVisual();

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> ArmPivot;
	UPROPERTY() TObjectPtr<UBoxComponent> BarrierBlock;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RedLensMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> GreenLensMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ReaderLedMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BoomLedStrip;

	float ArmProgress     = 0.f; // 0 = closed horizontal, 1 = raised vertical
	float CurrentPitchDeg = 0.f; // 0 = horizontal closed, -86 = raised vertical
	float SettleBounceT   = 0.f;
	float CurrentSnapYaw  = 0.f;
	float HoldOpenTimer   = 0.f;
	float BreachResetTimer = 0.f;
	float DenyCooldown    = 0.f;
	float FlashAccum      = 0.f;
	bool  bPrevTargetOpen = false;
	uint8 LastBeaconApplied = 255;
};
