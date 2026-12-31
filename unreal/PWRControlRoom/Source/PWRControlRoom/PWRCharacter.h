// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PWRCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class USpotLightComponent;
class UInputMappingContext;
class UInputAction;
class UStaticMeshComponent;
class UTextRenderComponent;
class APWRLadder;
class APWRVehicle;
class APWRNPC;
struct FInputActionValue;

/** Applies the shared mannequin mesh + animation blueprint to a character (player and NPCs). */
void PWRApplyMannequin(ACharacter* C, bool bQuinn);

/** Attaches a static mesh component cleanly to a skeletal bone using an exact upright Mesh-Component-Space target pose. */
void PWRAttachMeshToRefBone(USkeletalMeshComponent* Skel, UStaticMeshComponent* Comp, FName BoneName,
	const FVector& MeshSpaceLoc, const FRotator& MeshSpaceRot, const FVector& Scale = FVector::OneVector);
void PWRAttachMeshOffsetFromRefBone(USkeletalMeshComponent* Skel, UStaticMeshComponent* Comp, FName BoneName,
	const FVector& OffsetFromBoneCS, const FRotator& MeshSpaceRot, const FVector& Scale = FVector::OneVector);

/** Selectable player job roles from the Main Menu & Pause Menu. */
UENUM(BlueprintType)
enum class EPWRArrestStage : uint8
{
	None          = 0,
	Cuffing       = 1, // Officer snaps 3D cuffs on right where caught
	EscortFade    = 2, // Smooth dark transition escorting suspect into SAF Holding Cell 01
	InHoldingCell = 3, // Walkable inside locked steel-barred Holding Cell 01 with guard outside
	Released      = 4, // Cuffs unlocked, cell door slides open, walk out freely
};

UENUM(BlueprintType)
enum class EPWRPlayerRole : uint8
{
	ReactorOperator = 0,
	ShiftSupervisor = 1,
	SecurityOfficer = 2,
	HealthPhysicist = 3,
	FieldOperator   = 4,
	MaintenanceTech = 5,
	PlantVisitor    = 6,
};

struct FPWRRoleDescriptor
{
	EPWRPlayerRole Role;
	const TCHAR* Title;
	const TCHAR* ShortCode;
	const TCHAR* Clearance;
	const TCHAR* SpawnLabel;
	const TCHAR* Description;
	const TCHAR* SpawnPlace;
	const TCHAR* PrimaryUniformMat;
	const TCHAR* AccentUniformMat;
	const TCHAR* HeadwearMesh;   // nullptr = no hat/cap
	bool bWearHiVisVest;
	uint32 DefaultItemMask;
	int32 DefaultActiveSlot;
};

/** Returns the jobs the player can pick. Reactor Operator is the only selectable job. */
const TArray<FPWRRoleDescriptor>& PWRGetAllPlayerRoles();
const FPWRRoleDescriptor& PWRGetRoleDescriptor(EPWRPlayerRole Role);

/**
 * Player character:
 * - First / third person (V), WASD + mouse, Shift sprint, Space jump/vault, C crouch
 * - Toggleable high-CRI tactical Flashlight (T)
 * - Realistic 3D equipped items (1-6) visible in BOTH 1st-person view-model and 3rd-person hand/chest sockets
 * - Climbable industrial ladders (E near APWRLadder, W/S climb with rung audio, Space dismount)
 * - Player assignment is Reactor Operator, with the control-room uniform and spawn
 * - Realistic procedural body lean, acceleration pitch, breathing sway & surface-aware footsteps
 * - Main Menu & Pause Menu (Esc / Tab / P)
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
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- tunables
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float WalkSpeed = 325.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float SprintSpeed = 700.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float CrouchSpeed = 168.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float JumpVelocity = 510.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Movement") float MaxClimbHeight = 290.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Camera") float ThirdPersonArm = 315.f;

	UFUNCTION(BlueprintCallable, Category = "PWR") void SetFirstPerson(bool bFirst);
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsFirstPerson() const { return bFirstPerson; }
	UFUNCTION(BlueprintCallable, Category = "PWR") void SetCameraFOV(float NewFovDeg);
	UFUNCTION(BlueprintPure, Category = "PWR") float GetCameraFOV() const;
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsMantling() const { return bMantling; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsOnLadder() const { return bOnLadder; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsRagdolling() const { return bRagdoll; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsArrested() const { return bArrested; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsHandcuffed() const { return ArrestStage == EPWRArrestStage::Cuffing || ArrestStage == EPWRArrestStage::EscortFade || ArrestStage == EPWRArrestStage::InHoldingCell; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsWearingPrisonClothes() const { return bWearingPrisonClothes; }
	UFUNCTION(BlueprintPure, Category = "PWR") EPWRArrestStage GetArrestStage() const { return ArrestStage; }
	APWRNPC* GetDetainingOfficer() const { return DetainingOfficer.Get(); }
	float GetArrestTimer() const { return ArrestTimer; }
	float GetArrestStageTotal() const { return ArrestStageTotal; }
	float GetEscortFadeAlpha() const;
	bool HasCooperatedWithGuard() const { return bCooperatedWithGuard; }
	const FString& GetArrestReason() const { return ArrestReason; }
	const FString& GetConfiscatedSummary() const { return ConfiscatedSummary; }
	void SetOfficerSubtitle(const FString& Speaker, const FString& Text, float DurationSec);
	const FString& GetOfficerSubtitleSpeaker() const { return OfficerSubtitleSpeaker; }
	const FString& GetOfficerSubtitleText() const { return OfficerSubtitleText; }
	float GetOfficerSubtitleTimer() const { return OfficerSubtitleTimer; }
	void SpeakPlayerLine(const FString& Prefix, const TCHAR* const* Lines, int32 Count, float Dur = 3.2f);
	FString GetPlayerVoiceProfile() const;
	void TriggerArrest(APWRNPC* ArrestingOfficer, const FString& Reason);
	UFUNCTION(Exec) void PWRArrestTest();
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsFlashlightOn() const { return bFlashlightOn; }
	UFUNCTION(BlueprintCallable, Category = "PWR") void ToggleFlashlight();
	UFUNCTION(BlueprintCallable, Category = "PWR") void SetFlashlight(bool bEnable, bool bPlaySound = true);

	/** Apply one of the 7 nuclear plant job roles (uniform, gear, clearance, optional teleport to work station). */
	UFUNCTION(BlueprintCallable, Category = "PWR") void ApplyPlayerRole(EPWRPlayerRole NewRole, bool bTeleportToSpawn = true);
	UFUNCTION(BlueprintPure, Category = "PWR") EPWRPlayerRole GetPlayerRole() const { return CurrentRole; }
	UFUNCTION(BlueprintPure, Category = "PWR") FString GetPlayerCallsign() const { return PlayerCallsign; }
	UFUNCTION(BlueprintCallable, Category = "PWR") void SetPlayerCallsign(const FString& NewCallsign);
	void UpdateOverheadNameTag();

	// ---- Multiplayer Server RPCs (zero-backend Listen Server sync)
	UFUNCTION(Server, Reliable) void ServerSetPlayerRole(EPWRPlayerRole NewRole, bool bTeleportToSpawn);
	UFUNCTION(Server, Reliable) void ServerSetPlayerCallsign(const FString& NewCallsign);
	UFUNCTION(Server, Reliable) void ServerSelectOrToggleSlot(int32 Slot1To6);
	UFUNCTION(Server, Reliable) void ServerToggleItem(uint32 ItemBit);
	UFUNCTION(Server, Reliable) void ServerSetFlashlight(bool bEnable);
	UFUNCTION(Server, Reliable) void ServerTeleportToPlace(const FString& Place);
	UFUNCTION(Server, Reliable) void ServerContainmentInteract();
	UFUNCTION(Server, Reliable) void ServerRequestEnterVehicle(APWRVehicle* Vehicle, bool bHijack);
	UFUNCTION(Server, Reliable) void ServerRequestExitPassenger();
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsPassengerInVehicle() const { return PassengerVehicle != nullptr; }
	void EnterPassengerSeat(APWRVehicle* Vehicle, int32 SeatIdx);
	void ExitPassengerSeat(const FVector& ExitLoc, const FRotator& ExitRot, float VehicleSpeedCms);
	UFUNCTION() void OnRep_PassengerSeat();
	UFUNCTION(Server, Reliable) void ServerInteractNPC(APWRNPC* NPC, int32 ActionType, FVector Impulse);
	UFUNCTION(Server, Reliable) void ServerHitPlayer(APWRCharacter* TargetPlayer, FVector Impulse, float Damage, bool bHeavyKnockdown);
	UFUNCTION(Server, Unreliable) void ServerPlayActionAnim(const FString& AssetPath, float Duration, float PlayRate, bool bLoop);
	UFUNCTION(NetMulticast, Unreliable) void MulticastPlayActionAnim(const FString& AssetPath, float Duration, float PlayRate, bool bLoop);
	UFUNCTION(NetMulticast, Unreliable) void MulticastPlayHitEffect(FVector HitLoc, bool bHeavy);
	void ReceivePlayerMeleeHit(APWRCharacter* Attacker, const FVector& Impulse, float Damage, bool bHeavyKnockdown);
	UFUNCTION(Server, Reliable) void ServerSendChat(const FString& Message);
	UFUNCTION(Server, Reliable) void ServerSetTimeOfDay(float Hours);
	UFUNCTION(Server, Reliable) void ServerSetTimeSpeed(float MinutesPerSecond);
	UFUNCTION(Server, Reliable) void ServerSetWeatherPreset(const FString& Preset, bool bSnap);
	UFUNCTION(Server, Reliable) void ServerSpawnCar(const FString& Kind);

	UFUNCTION() void OnRep_PlayerRole();
	UFUNCTION() void OnRep_EquippedState();
	UFUNCTION() void OnRep_Flashlight();
	UFUNCTION() void OnRep_PlayerCallsign();

	/** Knock the player into a physics ragdoll for DurationSec, then recover standing. */
	UFUNCTION(BlueprintCallable, Category = "PWR") void PWRRagdoll(FVector Impulse, float DurationSec = 6.f);
	void ReceiveNPCMeleeHit(AActor* Attacker, const FVector& Impulse);
	void ReceiveVehicleHit(float ImpactSpeedCms, const FVector& Impulse, float RagdollDur, bool bShoveOnly);
	void ApplyPlayerDamage(float Amount, const FString& Cause, const FVector& Impulse = FVector::ZeroVector);
	void TriggerDeath(const FString& Cause, const FVector& Impulse = FVector::ZeroVector);
	void RespawnFromDeath();
	virtual void Landed(const FHitResult& Hit) override;

	/** Bitmask of EPWRItem flags currently carried/equipped by player (toggle with keys 1-6). */
	uint32 GetEquippedItemMask() const { return EquippedItemMask; }
	int32 GetActiveItemSlot() const { return ActiveItemSlot; }
	void SelectOrToggleSlot(int32 Slot1To6);
	void ToggleItem(uint32 ItemBit);
	float GetPlayerHealth() const { return PlayerHealth; }
	bool IsDead() const { return bIsDead; }
	const FString& GetDeathCause() const { return DeathCause; }
	float GetDeathRespawnTimer() const { return DeathRespawnTimer; }
	float GetRadiationMremHr() const { return CurrentDoseRateMremHr; }
	const FString& GetRadiationZoneName() const { return CurrentRadZoneName; }
	bool IsGeigerActive() const;

	// ---- console commands
	UFUNCTION(Exec) void PWRTp(float X, float Y, float Z);
	UFUNCTION(Exec) void PWRGo(const FString& Place);
	UFUNCTION(Exec) void PWRTpv(float X, float Y, float Z, float Yaw, float Pitch);
	UFUNCTION(Exec) void PWRLook(float Yaw, float Pitch);
	UFUNCTION(Exec) void PWRCam(int32 First);
	UFUNCTION(Exec) void PWRTime(float Hours);
	UFUNCTION(Exec) void PWRTimeSpeed(float MinutesPerSecond);
	UFUNCTION(Exec) void PWRWeather(const FString& Preset);
	UFUNCTION(Exec) void PWRWeatherNow(const FString& Preset);
	UFUNCTION(Exec) void PWRExp(float MinDay, float MinNight, float Max);
	UFUNCTION(Exec) void PWRFly();
	UFUNCTION(Exec) void PWRPos();
	UFUNCTION(Exec) void PWRCar(const FString& Kind = TEXT("sedan"));
	UFUNCTION(Exec) void PWRCabinTest(const FString& Kind = TEXT("sedan"), float LookYaw = 0.f, float LookPitch = -7.f, float PreviewRpm = 2400.f, float PreviewMph = 52.f);
	UFUNCTION(Exec) void PWRRepair();
	UFUNCTION(Exec) void PWRCrashTest(float SpeedCms = 3200.f);
	UFUNCTION(Exec) void PWRFlashlight();
	UFUNCTION(Exec) void PWRRole(const FString& RoleName);
	UFUNCTION(Exec) void PWRMenu();
	UFUNCTION(Exec) void PWRMainMenu();
	UFUNCTION(Exec) void PWRMenuPage(int32 Page = 0);
	UFUNCTION(Exec) void PWRMenuCam(int32 CamIdx = 0);
	UFUNCTION(Exec) void PWRShotUI(const FString& OutPath, float DelaySec = 6.f);
	UFUNCTION(Exec) void PWRCloseMenu();
	UFUNCTION(Exec) void PWRHideHands(int32 Hide = 1);
	UFUNCTION(Exec) void PWRHideHUD(int32 Hide = 1);
	UFUNCTION(Exec) void PWRHost(const FString& SessionName = TEXT("San Onofre Shift"));
	UFUNCTION(Exec) void PWRJoin(const FString& Address = TEXT("127.0.0.1:7777"));
	UFUNCTION(Exec) void PWRLeave();
	UFUNCTION(Exec) void PWRChat(const FString& Message);

	/** Prompt shown on HUD when near any ladder, enterable/hijackable car, or talkable NPC. */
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
	void OnToggleFlashlight();
	void OnTogglePause();
	void OnInteract();
	void OnAntagonize();
	void OnMelee();
	void OnShove();

public:
	/** Play a real motion-captured UE5 Mannequin action animation (punch, shove, hit-react, car entry) and auto-restore ABP_Unarmed. */
	void PlayActionAnim(const TCHAR* AssetPath, float Duration, float PlayRate = 1.0f, bool bLoop = false);
	void StopActionAnim();

protected:

	bool FindLedge(FVector& OutTarget, float& OutHeight, FVector& OutFacing) const;
	bool TryMantle();
	void TickMantle(float Dt);
	void EndMantle();

	// Ladder climbing
	APWRLadder* FindReachableLadder() const;
	void StartLadderClimb(APWRLadder* Ladder);
	void TickLadderClimb(float Dt);
	void ExitLadder(bool bTopExit);

	// Realistic procedural movement, spatialized industrial ambience & live Geiger counter
	void TickProceduralBodyMotion(float Dt);
	void TickFirstPersonViewModel(float Dt);
	void TickIndustrialAmbience(float Dt);
	void TickGeigerCounter(float Dt);
	void PlayGeigerClick(float Intensity01);
	void PlayFootstepSound(bool bMetalRung = false);
	void PlayFlashlightClick();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UCameraComponent> Cam;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpotLightComponent> Flashlight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Hat;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Hair;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> SafetyGlasses;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Vest;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> DutyBelt;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> ChestBadge;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> HandProp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> HandPropL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> FPHandPropR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> FPHandPropL;
	// 3D Metallic Handcuffs (visible in BOTH 3rd-person on wrists AND 1st-person view-model!)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> CuffRingL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> CuffRingR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> CuffChain;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> FPCuffRingL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> FPCuffRingR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> FPCuffChain;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> FPPrisonSleeveL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> FPPrisonSleeveR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UTextRenderComponent> OverheadNameTag;

	void ApplyPlayerLook();
	void UpdateHandPropVisual();
	void UpdateHandcuffsVisual();
	void TickHandcuffs(float Dt);
	void TickArrestSequence(float Dt);
	void PlayHandcuffSound(bool bUnlocking = false);
	void DismissMenusForTeleport();

	UPROPERTY(ReplicatedUsing = OnRep_PlayerRole) EPWRPlayerRole CurrentRole = EPWRPlayerRole::ReactorOperator;
	UPROPERTY(ReplicatedUsing = OnRep_EquippedState) uint32 EquippedItemMask = 0;
	UPROPERTY(ReplicatedUsing = OnRep_EquippedState) int32 ActiveItemSlot = 2; // 1..6, 0=none
	UPROPERTY(ReplicatedUsing = OnRep_Flashlight) bool bFlashlightOn = false;
	UPROPERTY(Replicated) float PlayerHealth = 100.f;
	UPROPERTY(Replicated) bool bIsDead = false;
	UPROPERTY(Replicated) FString DeathCause;
	UPROPERTY(ReplicatedUsing = OnRep_PlayerCallsign) FString PlayerCallsign = TEXT("Operator");
	float HealthRegenDelay = 0.f;
	float DeathRespawnTimer = 0.f;
	float PeakFallSpeedCms = 0.f;
	float DrownTimer = 0.f;
	float IndoorCheckTimer = 0.f;
	bool bCachedIndoors = false;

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
	UPROPERTY() TObjectPtr<UInputAction> IA_Shove;
	UPROPERTY() TObjectPtr<UInputAction> IA_Flashlight;
	UPROPERTY() TObjectPtr<UInputAction> IA_Pause;
	float MeleeCooldown = 0.f;
	int32 PunchComboIdx = 0;
	float PunchComboResetTimer = 0.f;
	float ActionAnimTimer = 0.f;
	bool bPlayingActionAnim = false;
	float CameraPunchRecoil = 0.f;

	bool bFirstPerson = false;
	bool bSprintHeld = false;
	bool bJumpHeld = false;
	bool bFlying = false;

	// Mantle state
	bool bMantling = false;
	float MantleT = 0.f, MantleDur = 0.6f;
	FVector MantleStart, MantleEnd;
	float MantleCooldown = 0.f;
	FRotator MantleFace;
	float TargetFov = 90.f;

	// Ladder state
	UPROPERTY(Replicated) bool bOnLadder = false;
	UPROPERTY(ReplicatedUsing = OnRep_PassengerSeat) TObjectPtr<APWRVehicle> PassengerVehicle;
	UPROPERTY(ReplicatedUsing = OnRep_PassengerSeat) int32 PassengerSeatIndex = -1;
	UPROPERTY(Replicated) bool bArrested = false;
	UPROPERTY(ReplicatedUsing = OnRep_ArrestState) EPWRArrestStage ArrestStage = EPWRArrestStage::None;
	UPROPERTY(ReplicatedUsing = OnRep_ArrestState) bool bWearingPrisonClothes = false;
	UPROPERTY(Replicated) float ArrestTimer = 0.f;
	UPROPERTY(Replicated) float ArrestStageTotal = 0.f;
	UPROPERTY(Replicated) FString ArrestReason;
	UPROPERTY(Replicated) FString ConfiscatedSummary;
	UPROPERTY(Replicated) bool bCooperatedWithGuard = false;
	bool bEscortTransferred = false;
	bool bSeizedContraband = false;
	float BarRattleCooldown = 0.f;
	FString OfficerSubtitleSpeaker;
	FString OfficerSubtitleText;
	float OfficerSubtitleTimer = 0.f;
	UPROPERTY() TObjectPtr<class UAudioComponent> PlayerVoiceAudio;
	FString PlayerVoiceProfile;
	FString LastPlayerLineId;
	FTimerHandle PendingNPCReplyTimer;
	TWeakObjectPtr<APWRNPC> DetainingOfficer;
	TWeakObjectPtr<class APWRHoldingCell> ActiveHoldingCell;
	UFUNCTION() void OnRep_ArrestState();
	TWeakObjectPtr<APWRLadder> ActiveLadder;
	float LadderClimbZ = 0.f;
	float LadderInputVert = 0.f;
	float LadderRungAccum = 0.f;
	float LadderCooldown = 0.f;

	// Procedural body & view-model realism state
	float SmoothedLeanRoll = 0.f;
	float SmoothedAccelPitch = 0.f;
	float PrevForwardSpeed = 0.f;
	float PrevActorYaw = 0.f;
	float FootstepAccum = 0.f;
	float WalkBobPhase = 0.f;
	float EquipRaiseAlpha = 1.f;
	float LookSwayX = 0.f;
	float LookSwayY = 0.f;
	FVector BaseFPRLoc = FVector(42.f, 22.f, -18.f);
	FRotator BaseFPRRot = FRotator(6.f, -14.f, 0.f);
	FVector BaseFPRScale = FVector(1.f);

	// Real studio-recorded spatialized ambient soundscape loops + live Geiger-Mueller survey meter
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> AmbienceAudio;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> AmbienceHvacAudio;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> AmbienceOceanAudio;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> AmbienceWindAudio;
	UPROPERTY(Transient) TObjectPtr<class USoundWaveProcedural> AmbienceWave;
	double AmbPhase60 = 0.0;
	double AmbPhase48 = 0.0;
	double AmbPhaseSurf = 0.0;
	float AmbNoiseLP = 0.f;
	float AmbNoiseLP2 = 0.f;
	uint32 AmbRng = 0x51A7F00Du;
	float ZoneTurbine = 0.f, ZoneSwitchyard = 0.f, ZoneMCR = 0.f, ZoneContainment = 0.f, ZoneOcean = 0.f, ZoneBreeze = 0.35f;

	float CurrentDoseRateMremHr = 0.015f;
	FString CurrentRadZoneName = TEXT("NATURAL BACKGROUND");
	float GeigerNextClickSec = 0.4f;

	bool bRagdoll = false;
	float RagdollLeft = 0.f;
};
