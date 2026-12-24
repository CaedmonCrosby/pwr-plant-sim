// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PWRNPC.generated.h"

class UTextRenderComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UAudioComponent;
class USoundWave;
class UAnimSequence;
class APWRVehicle;
class APWRWeather;

UENUM(BlueprintType)
enum class EPWRRole : uint8
{
	ControlRoomOperator,
	ShiftSupervisor,
	FieldOperator,
	SecurityOfficer,
	Maintenance,
	Engineer,
	HealthPhysicist,
	Firefighter,
	Chemist,
	Visitor,
};

UENUM(BlueprintType)
enum class EPWRNPCState : uint8
{
	Routine,
	Talking,
	Annoyed,
	Hostile,
	Fleeing,
	Dodging,
	Gawking,
	SeatedDriver,
	Extinguishing,
	RoleActing,
};

USTRUCT(BlueprintType)
struct FPWRStop
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Dwell = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Activity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float FaceYaw = -999.f;
};

/**
 * GTA-grade reactive plant worker / civilian NPC:
 * - Varied appearance (skin/hair/hardhat/uniforms), patrol routes with obstacle avoidance
 * - Multi-turn Greet [E], Antagonize [Q], Melee/Shove [F] interactions with escalation (fight or flight)
 * - Active oncoming traffic dodging, crash/fire gawking, explosion/violence panic & fleeing
 * - Visible seated vehicle driver state for real GTA door-open & rip-out hijacking
 * - Plant Security Alert system (Security Officers chase, punch, and pull you out of stopped cars)
 */
UCLASS()
class PWRCONTROLROOM_API APWRNPC : public ACharacter
{
	GENERATED_BODY()

public:
	APWRNPC();
	virtual void Tick(float Dt) override;
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") EPWRRole JobRole = EPWRRole::FieldOperator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") FString PersonName = TEXT("Worker");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") TArray<FPWRStop> Stops;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") bool bPingPong = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") float PaceSpeed = 155.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") bool bFemale = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") int32 SkinTone = -1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") int32 HairStyle = -1;

	UPROPERTY(ReplicatedUsing = OnRep_NPCState, BlueprintReadOnly, Category = "PWR") EPWRNPCState State = EPWRNPCState::Routine;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR") float Health = 100.f;
	UPROPERTY(BlueprintReadOnly, Category = "PWR") bool bBrave = false;
	/** Bitmask of EPWRItem flags carried/equipped by this NPC (scanned by SAF portals!). */
	uint32 CarriedItems = 0;

	UFUNCTION() void OnRep_NPCState();

	UFUNCTION(BlueprintPure, Category = "PWR") FString GetSpeech() const;
	UFUNCTION(BlueprintPure, Category = "PWR") FString GetRoleTitle() const;
	UFUNCTION(BlueprintPure, Category = "PWR") FString GetActivity() const;
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsRagdolling() const { return bRagdoll; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsSeatedInCar() const { return State == EPWRNPCState::SeatedDriver; }

	/** [E] Greet / Talk to NPC (context-aware multi-turn GTA conversation). */
	UFUNCTION(BlueprintCallable, Category = "PWR") FString TalkToPlayer(AActor* Player);
	/** [Q] Antagonize / Provoke NPC (escalates into warning -> fight or flight!). */
	UFUNCTION(BlueprintCallable, Category = "PWR") FString AntagonizeByPlayer(AActor* Player);
	/** [F] / LMB Melee strike or shove against NPC. */
	UFUNCTION(BlueprintCallable, Category = "PWR") void ReceiveMeleeHit(AActor* Attacker, const FVector& Impulse, float Damage = 28.f);
	/** Real speed-proportional vehicle impact damage to pedestrian (car takes zero damage!). */
	void ReceiveVehicleHit(AActor* Vehicle, const FVector& Impulse, float ImpactSpeedCms);
	/** React when a SAF walk-through portal detector alarms on Subject. */
	void OnSecurityPortalAlarm(AActor* Subject, const FVector& PortalLoc, bool bProhibited, const FString& DetectedItems);
	/** Put NPC into full physics ragdoll (car hit, hijack throw, knockout). */
	UFUNCTION(BlueprintCallable, Category = "PWR") void PWRRagdoll(FVector Impulse, float DurationSec = 6.f);

	/** Assign this Security Officer to guard the SAF Holding Cell while a suspect is detained. */
	void AssignDetentionGuard(AActor* Detainee, const FVector& PostLoc, float DurationSec,
		const FVector& DeskLoc = FVector::ZeroVector, const FVector& DoorLoc = FVector::ZeroVector);
	/** Command the detention officer to leave the booking computer, walk to the cell door lock, and unlock it. */
	void CommandGuardUnlockCell();
	/** Release officer from holding-cell guard duty back to normal patrol. */
	void ReleaseDetentionGuard();
	/** Speak a security detention line clearly to the detained suspect. */
	void SayDetentionLine(const FString& Line, const FColor& Col = FColor(115, 205, 255), float Dur = 4.5f);
	/** Speak a REAL VOICED neural audio clip + crisp HUD subtitle to the detained suspect! */
	void SpeakDetentionVoiced(const FString& LineId, const FString& DisplayText, class APWRCharacter* Detainee, float Dur = 6.0f, bool bPlay2DFallback = false);
	/** Speak a fresh varied detention/arrest line using this officer's real neural voice profile (zero overlap!). */
	void SpeakDetentionVoicedVariant(const TCHAR* Prefix, int32 Count, const TCHAR* const* Texts, class APWRCharacter* Detainee, float Dur = 6.0f, bool bPlay2DFallback = false);
	/** Speak a police pursuit / restricted zone callout cleanly through the global speech coordinator. */
	void SpeakPriorityLine(const FString& LineId, const FString& DisplayText, const FColor& Col = FColor(135, 210, 255), float Dur = 4.8f);
	const FString& GetVoiceProfile() const { return VoiceProfile; }
	static void ClaimArrestLead(APWRNPC* Officer);
	static bool IsArrestLeadOrAvailable(const APWRNPC* Officer);

	/** Seat this NPC visibly inside a vehicle's driver seat (for AI cars & live GTA hijacks). */
	void SetSeatedInVehicle(APWRVehicle* Car);
	/** Detach from seat during hijack pull-out animation (position driven by vehicle). */
	void BeginHijackPullOut();
	/** Release into asphalt ragdoll after being ripped out of a car, remembering the hijacker! */
	void FinishHijackThrow(const FVector& Impulse, AActor* Hijacker);

	/** React to a nearby world event (0=crash, 1=fire/explosion, 2=crime/hijack/hit-and-run, 3=horn). */
	void OnWorldEvent(const FVector& Origin, int32 EventType, AActor* SourceActor);

	/** Broadcast an event to all NPCs within Radius and update Plant Security Alert if crime. */
	static void BroadcastWorldEvent(UWorld* World, const FVector& Origin, float Radius, int32 EventType, AActor* SourceActor = nullptr);

	/** Global Plant Security Alert level (0..3 stars) for HUD & security response. */
	static int32 GetSecurityAlertLevel();
	static void AddSecurityAlert(int32 Delta);
	static void ClearSecurityAlert();
	static void TickGlobalAlert(float Dt, bool bSecuritySeesPlayer);

protected:
	void ApplyLook();
	void SetupRoleProp();
	void PlayRoleAnim(const TCHAR* AssetPath, bool bLoop);
	void StopRoleAnim();
	void TickRoleDwellBehavior(float Dt);
	void UpdateTag();
	FVector AvoidSteer(const FVector& DesiredDir) const;
	bool CheckOncomingTraffic(FVector& OutDodgeDir) const;
	void SayLine(const FString& Text, const FColor& Col = FColor::White, float Dur = 4.2f);
	void SpeakVoiced(const FString& LineId, const FString& DisplayText, const FColor& Col = FColor::White, float Dur = 4.2f, bool bShowOnScreen = true, bool bPriority = false);
	void TickPlayerBumpAndSocialAwareness(float Dt);
	void FaceActor(AActor* Target, float Dt, float Rate = 8.f);

	UPROPERTY() TObjectPtr<UTextRenderComponent> Tag;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hat;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hair;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> SafetyGlasses;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Vest;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> DutyBelt;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ChestBadge;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ToolProp;
	UPROPERTY() TObjectPtr<UPointLightComponent> CameraFlash;
	UPROPERTY() TObjectPtr<UAudioComponent> VoiceAudio;

	float PrevNPCYaw = 0.f;
	float SmoothedNPCLean = 0.f;

	TWeakObjectPtr<AActor> DetentionTarget;
	FVector DetentionPostLoc = FVector::ZeroVector;
	FVector DetentionDeskLoc = FVector::ZeroVector;
	FVector DetentionDoorLoc = FVector::ZeroVector;
	float DetentionGuardTimer = 0.f;
	float DetentionPhaseElapsed = 0.f;
	float DeskTypingSoundTimer = 0.f;
	bool bSpokeComputerLine = false;
	int32 DetentionPhase = 0; // 0=BriefAtBars, 1=WorkingAtDeskComputer, 2=WalkingToUnlockDoor

	FString VoiceProfile = TEXT("m0");
	float VoicePitch = 1.f;
	float BumpCooldown = 0.f;
	int32 BumpCount = 0;
	float BumpDecayTimer = 0.f;
	float PersonalSpaceTimer = 0.f;
	float SpaceCooldown = 0.f;
	float ClimbReactCooldown = 0.f;
	float ContrabandSpotCooldown = 0.f;
	float RainBarkCooldown = 0.f;
	TWeakObjectPtr<APWRWeather> CachedWeather;

	int32 StopIdx = 0;
	int32 Dir = 1;
	float DwellLeft = 0.f;
	bool bDwelling = false;
	bool bPlayingRoleAnim = false;
	float RoleActionTimer = 0.f;
	float RoleInteractCooldown = 0.f;
	float FlashTimer = 0.f;
	float BaseDwellYaw = 0.f;
	float StuckT = 0.f;
	FVector LastPos = FVector::ZeroVector;

	UPROPERTY(Replicated) bool bRagdoll = false;
	float RagdollLeft = 0.f;

	float StateTimer = 0.f;
	int32 Annoyance = 0;
	int32 GreetCount = 0;
	float AttackCooldown = 0.f;
	float BarkCooldown = 0.f;
	float TrafficScanAccum = 0.f;
	FVector DangerOrigin = FVector::ZeroVector;
	FVector DodgeDir = FVector::ZeroVector;

	TWeakObjectPtr<AActor> FocusTarget;
	TWeakObjectPtr<AActor> PendingGrudge;
	TWeakObjectPtr<APWRVehicle> SeatedVehicle;
	TWeakObjectPtr<APWRVehicle> TargetFireCar;
	mutable int32 LineSalt = 0;
};
