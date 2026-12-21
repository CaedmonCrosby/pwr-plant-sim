// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PWRCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
class UStaticMeshComponent;
struct FInputActionValue;

/** Applies the shared mannequin mesh + animation blueprint to a character (player and NPCs). */
void PWRApplyMannequin(ACharacter* C, bool bQuinn);

/**
 * Player character: first / third person (V), WASD + mouse, Shift sprint, Space jump, C crouch,
 * automatic climb / vault over ledges (hold or press Space near a wall), E interact.
 * Input assets are created at runtime so no Blueprint / input asset setup is required.
 */
UCLASS()
class PWRCONTROLROOM_API APWRCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APWRCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

	// ---- tunables
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float WalkSpeed = 330.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float SprintSpeed = 720.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float CrouchSpeed = 170.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float JumpVelocity = 520.f;
	/** Tallest obstacle (cm above the feet) the player can climb / vault. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float MaxClimbHeight = 290.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Camera") float ThirdPersonArm = 330.f;

	UFUNCTION(BlueprintCallable, Category = "PWR") void SetFirstPerson(bool bFirst);
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsMantling() const { return bMantling; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsRagdolling() const { return bRagdoll; }
	/** Knock the player into a physics ragdoll for DurationSec, then recover standing. */
	UFUNCTION(BlueprintCallable, Category = "PWR") void PWRRagdoll(FVector Impulse, float DurationSec = 6.f);
	/** Called when a hostile NPC / Security Officer punches the player. */
	void ReceiveNPCMeleeHit(AActor* Attacker, const FVector& Impulse);
	/** Called when a vehicle strikes the player (real speed-proportional health damage!). */
	void ReceiveVehicleHit(float ImpactSpeedCms, const FVector& Impulse, float RagdollDur, bool bShoveOnly);

	/** Bitmask of EPWRItem flags currently carried/equipped by player (toggle with keys 1-6). */
	uint32 GetEquippedItemMask() const { return EquippedItemMask; }
	void ToggleItem(uint32 ItemBit);
	float GetPlayerHealth() const { return PlayerHealth; }

	// ---- console commands (open with ` in -game)
	/** Teleport using Blender plant coordinates in metres (x east, y north, z up). */
	UFUNCTION(Exec) void PWRTp(float X, float Y, float Z);
	/** Teleport to a named place: gate, control, cont1, cont2, turb1, turb2, fuel1, fuel2, switchyard, beach, aerial. */
	UFUNCTION(Exec) void PWRGo(const FString& Place);
	/** Teleport + set camera heading: yaw (0 = east, -90 = north in plant coords), pitch. */
	UFUNCTION(Exec) void PWRTpv(float X, float Y, float Z, float Yaw, float Pitch);
	UFUNCTION(Exec) void PWRLook(float Yaw, float Pitch);
	/** 1 = first person, 0 = third person */
	UFUNCTION(Exec) void PWRCam(int32 First);
	/** Set the clock, e.g. PWRTime 17.5 */
	UFUNCTION(Exec) void PWRTime(float Hours);
	/** Game minutes per real second (0 freezes the clock) */
	UFUNCTION(Exec) void PWRTimeSpeed(float MinutesPerSecond);
	/** Presets: clear, cloudy, rain, storm, fog */
	UFUNCTION(Exec) void PWRWeather(const FString& Preset);
	/** Like PWRWeather but jumps instantly (no blend) */
	UFUNCTION(Exec) void PWRWeatherNow(const FString& Preset);
	/** PWRExp <minDay> <minNight> <max>: auto-exposure EV100 limits (debug) */
	UFUNCTION(Exec) void PWRExp(float MinDay, float MinNight, float Max);
	UFUNCTION(Exec) void PWRFly();
	UFUNCTION(Exec) void PWRPos();
	/** Spawn a fresh drivable car in front of you: sedan, hatch, suv, pickup, van */
	UFUNCTION(Exec) void PWRCar(const FString& Kind = TEXT("sedan"));
	/** Repair the nearest car */
	UFUNCTION(Exec) void PWRRepair();
	/** Test crash on nearest car (launches it into a wall/car at speed) */
	UFUNCTION(Exec) void PWRCrashTest(float SpeedCms = 3200.f);

	/** Prompt shown on HUD when near any enterable/hijackable car or talkable NPC. */
	FString GetInteractPrompt() const;

protected:
	void BuildInput();
	void OnMove(const FInputActionValue& V);
	void OnLook(const FInputActionValue& V);
	void OnJumpPressed();
	void OnJumpReleased();
	void OnSprintOn() { bSprintHeld = true; }
	void OnSprintOff() { bSprintHeld = false; }
	void OnCrouchPressed();
	void OnToggleCamera();
	void OnInteract();
	void OnAntagonize();
	void OnMelee();

	bool FindLedge(FVector& OutTarget, float& OutHeight, FVector& OutFacing) const;
	bool TryMantle();
	void TickMantle(float Dt);
	void EndMantle();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UCameraComponent> Cam;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Hat;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Hair;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> HandProp;

	void ApplyPlayerLook();
	void UpdateHandPropVisual();
	uint32 EquippedItemMask = 0;
	float PlayerHealth = 100.f;
	float HealthRegenDelay = 0.f;

	UPROPERTY() TObjectPtr<UInputMappingContext> IMC;
	UPROPERTY() TObjectPtr<UInputAction> IA_Move;
	UPROPERTY() TObjectPtr<UInputAction> IA_Look;
	UPROPERTY() TObjectPtr<UInputAction> IA_Jump;
	UPROPERTY() TObjectPtr<UInputAction> IA_Sprint;
	UPROPERTY() TObjectPtr<UInputAction> IA_Crouch;
	UPROPERTY() TObjectPtr<UInputAction> IA_Cam;
	UPROPERTY() TObjectPtr<UInputAction> IA_Interact;
	UPROPERTY() TObjectPtr<UInputAction> IA_Antagonize;
	UPROPERTY() TObjectPtr<UInputAction> IA_Melee;
	float MeleeCooldown = 0.f;

	bool bFirstPerson = false;
	bool bSprintHeld = false;
	bool bJumpHeld = false;
	bool bFlying = false;

	// mantle state
	bool bMantling = false;
	float MantleT = 0.f, MantleDur = 0.6f;
	FVector MantleStart, MantleEnd;
	float MantleCooldown = 0.f;
	FRotator MantleFace;
	float TargetFov = 90.f;

	bool bRagdoll = false;
	float RagdollLeft = 0.f;
};
