// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputActionValue.h"
#include "PWRVehicle.generated.h"

class UStaticMeshComponent;
class UProceduralMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UBoxComponent;
class USpotLightComponent;
class UPointLightComponent;
class UAudioComponent;
class USoundWaveProcedural;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class ACharacter;
class APWRCharacter;
class APWRNPC;
class APWRTraffic;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInputMappingContext;

UENUM(BlueprintType)
enum class EPWRCarAction : uint8
{
	None,
	Entering,
	Hijacking,
	Exiting,
};

/** One wheel: raycast suspension + visual mesh + bend/flat/detachment damage. */
USTRUCT()
struct FPWRWheel
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	FVector LocalOffset = FVector::ZeroVector;
	float RestLength = 24.f;     // cm suspension travel at rest
	float Radius = 34.f;         // cm tire radius
	float Steer = 0.f;           // current steer angle (deg)
	float Spin = 0.f;            // visual spin (deg)
	float Compression = 0.f;     // 0..1.5
	float LastLen = 18.f;
	float VisualLen = 18.f;      // smoothed visual suspension length (cm)
	float SlipRatio = 0.f;
	float BentDeg = 0.f;         // camber/toe wobble from corner crashes
	float Damage = 0.f;          // 0..1 (>=1 detaches wheel)
	bool bDriven = true;
	bool bSteerable = false;
	bool bGrounded = false;
	bool bDetached = false;
	FVector ContactPoint = FVector::ZeroVector;
};

/** One cached mesh section for real-time 3D vertex crumpling + scuffing. */
struct FPWRCrumpleSection
{
	int32 MaterialIndex = 0;
	bool bIsGlass = false;
	TArray<FVector> RestVerts;
	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
};

/** Lightweight physics car-part debris OR camera-facing volumetric billowing smoke/fire billboard. */
UCLASS()
class PWRCONTROLROOM_API APWRCarDebris : public AActor
{
	GENERATED_BODY()
public:
	APWRCarDebris();
	virtual void Tick(float Dt) override;

	void InitChunk(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Scale, const FVector& Vel, const FVector& AngVel, float LifeSec, bool bGravity = true);
	void InitSmokeBillboard(UMaterialInterface* Mat, float StartScale, float EndScale, const FVector& Vel, float LifeSec, float PeakFade = 0.85f, bool bIsFire = false);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Comp;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DynMat;
	FVector LinVel = FVector::ZeroVector;
	FVector RotVel = FVector::ZeroVector;
	float Life = 3.f;
	float MaxLife = 3.f;
	float Scale0 = 1.f;
	float Scale1 = 1.f;
	float PeakFade = 0.85f;
	float RollDeg = 0.f;
	float RollSpeed = 0.f;
	float CurlSeed = 0.f;
	bool bBillboard = false;
	bool bFire = false;
	bool bUseGravity = true;
};

/**
 * Full GTA-grade realistic drivable vehicle:
 * - Sculpted body + hinged swinging/detachable driver door + visible seated driver (player & NPC)
 * - Visible multi-stage break-in (window smash, door open, climb in, starter crank) & moving-car hijack (rip driver out & throw to ragdoll)
 * - High-speed 6-speed gearbox (115-155 mph), weight transfer, Pacejka slip-angle drift + counter-steer assist
 * - Devastating 3D vertex crumpling, cracked/blown windshields, broken headlights, detached doors/wheels, chain-reaction pileups
 * - Realistic speed-tiered running over players & NPCs (bump -> knock -> hood-scoop -> roof launch)
 * - Volumetric TAA-dithered billowing smoke/steam/tire-smoke/fire billboards
 * - Authentic real-time 4-stroke internal-combustion DSP engine, starter, exhaust pop, tire screech & wind audio
 */
UCLASS()
class PWRCONTROLROOM_API APWRVehicle : public APawn
{
	GENERATED_BODY()

public:
	APWRVehicle();
	virtual void Tick(float Dt) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void PawnClientRestart() override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- components
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> DoorL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> SteerWheel;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> RpmNeedle;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> SpeedNeedle;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UProceduralMeshComponent> CrumpleMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> WheelFL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> WheelFR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> WheelRL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> WheelRR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UCameraComponent> Cam;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> HitBox;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USpotLightComponent> HeadlightL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USpotLightComponent> HeadlightR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> TaillightL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> TaillightR;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> FireLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> CabinFillLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> DashGlowLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> PoliceLightRed;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> PoliceLightBlue;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UAudioComponent> EngineAudio;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UAudioComponent> SirenAudio;

	// Real-time reflective rearview/side mirrors & live moving GPS map screen (bound directly onto mesh slots in 1st-person!)
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> RearMirrorCapture;
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> SideMirrorLCapture;
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> SideMirrorRCapture;
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> GpsMapCapture;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RearMirrorMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SideMirrorLMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SideMirrorRMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GpsMapMID;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> RearMirrorRT;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> SideMirrorLRT;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> SideMirrorRRT;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> GpsMapRT;

	// ---- vehicle tuning
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MassKg = 1480.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MaxSteerDeg = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float EngineForceN = 21500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float BrakeForceN = 28500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MaxSpeedCms = 6800.f; // ~152 mph
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Drag = 0.30f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Rolling = 135.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float SpringK = 58000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float DamperC = 6800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Grip = 1.32f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FString Kind = TEXT("sedan");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FString ColorName = TEXT("car_white");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") TObjectPtr<UStaticMesh> WheelMeshAsset;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelFrontX = 145.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelRearX = -143.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelTrackY = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelRadiusCm = 34.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") bool bIsElectricCart = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FVector SteerWheelRelPos = FVector(71.f, -38.f, 92.8f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FVector DriverEyeRelPos = FVector(23.f, -38.f, 121.9f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FVector TachNeedleRelPos = FVector(87.4f, -48.07f, 101.29f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FVector SpeedNeedleRelPos = FVector(87.4f, -27.93f, 101.29f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") TObjectPtr<UStaticMesh> SteerWheelMeshAsset;

	/** Closed AI path in UE cm. Empty = parked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") TArray<FVector> AIPath;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") float AISpeed = 1150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") bool bAIDrive = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") bool bHasNPCDriver = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") bool bTrafficPromoted = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") bool bWorkStopDuty = false;

	// ---- runtime telemetry & damage state
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") int32 CurrentGear = 1; // -1=R, 0=N, 1..6
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") float EngineRPM = 820.f;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") float EngineHealth = 1.f;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") float BodyHealth = 1.f;
	float ZoneDamage[4] = {0.f, 0.f, 0.f, 0.f}; // 0=Front,1=Rear,2=Left,3=Right
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") bool bOnFire = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") bool bWrecked = false;
	UPROPERTY(ReplicatedUsing = OnRep_Headlights, BlueprintReadOnly, Category = "PWR|State") bool bHeadlightsOn = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") bool bBraking = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") bool bHandbraking = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") float EnergyLevel = 1.0f; // 0..1 Fuel (cars) or Battery (EUCs)
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") bool bIsRecharging = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") bool bSirenActive = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|State") EPWRCarAction ActionState = EPWRCarAction::None;

	UFUNCTION() void OnRep_Headlights();
	UFUNCTION(Server, Unreliable) void ServerSetVehicleInput(float InThrottle, float InSteer, float InHandbrake);
	UFUNCTION(Server, Reliable) void ServerToggleHeadlights();
	UFUNCTION(Server, Reliable) void ServerHonkHorn();
	UFUNCTION(NetMulticast, Unreliable) void MulticastPlayHorn();
	UFUNCTION(Server, Reliable) void ServerFlipVehicle();
	UFUNCTION(Server, Reliable) void ServerExitVehicle();

	UFUNCTION(BlueprintCallable, Category = "PWR") void Enter(APawn* Driver);
	UFUNCTION(BlueprintCallable, Category = "PWR") void Hijack(APawn* Hijacker);
	UFUNCTION(BlueprintCallable, Category = "PWR") bool EnterAsPassenger(APWRCharacter* Passenger);
	UFUNCTION(BlueprintCallable, Category = "PWR") void ExitPassenger(APWRCharacter* Passenger);
	UFUNCTION(BlueprintCallable, Category = "PWR") void Exit();
	void ExitImmediate();
	UFUNCTION(BlueprintCallable, Category = "PWR") void RepairCar();
	UFUNCTION(BlueprintCallable, Category = "PWR") void LaunchCrashTest(float SpeedCms = 4200.f);
	void YankDriverOutByNPC(APWRNPC* Attacker);
	void BindToTrafficLane(APWRTraffic* InTraffic, int32 InPathIdx, float InS, float InDesiredSpeedCms);
	/** True only when the human player is the one driving (used so AI/traffic collisions never count as crimes). */
	bool IsPlayerDriven() const;
	bool WasRecentlyPlayerDriven() const;
	/** Called by Fire Brigade NPCs spraying a burning vehicle; returns true once fire is extinguished. */
	bool ExtinguishFire(float Dt);
	/** Squash a standing mannequin into a seated occupant (or restore it) so it never pokes through the roof. */
	static void SetCharacterSeatedVisuals(ACharacter* Ch, bool bSeated);

	UFUNCTION(BlueprintPure, Category = "PWR") bool IsOccupied() const { return DriverPawn != nullptr || ActionState != EPWRCarAction::None; }
	UFUNCTION(BlueprintPure, Category = "PWR") int32 GetMaxPassengers() const { return (bIsElectricCart || Kind == TEXT("cart")) ? 1 : 3; }
	UFUNCTION(BlueprintPure, Category = "PWR") int32 GetPassengerCount() const;
	UFUNCTION(BlueprintPure, Category = "PWR") bool HasFreePassengerSeat() const;
	int32 FindFreePassengerSeat() const;
	FVector GetPassengerSeatLocalPos(int32 SeatIdx) const;
	bool IsPassenger(const AActor* Actor) const;
	UFUNCTION(BlueprintPure, Category = "PWR") float SpeedCms() const { return Velocity.Size(); }
	UFUNCTION(BlueprintPure, Category = "PWR") float SpeedMph() const { return Velocity.Size() * 0.0223694f; }
	UFUNCTION(BlueprintPure, Category = "PWR") float SpeedKmh() const { return Velocity.Size() * 0.036f; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsMoving() const { return Velocity.Size2D() > 120.f || bAIDrive || bHasNPCDriver; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsWheelDetached(int32 Idx) const { return Wheels.IsValidIndex(Idx) ? Wheels[Idx].bDetached : false; }
	UFUNCTION(BlueprintPure, Category = "PWR") float GetWheelDamage(int32 Idx) const { return Wheels.IsValidIndex(Idx) ? Wheels[Idx].Damage : 0.f; }
	FVector GetVelocityVec() const { return Velocity; }
	void SetVelocityVec(const FVector& V) { Velocity = V; }
	FVector GetDriverSeatLocalPos() const;
	FVector GetDriverDoorStandLocalPos() const;

	UFUNCTION(BlueprintCallable, Category = "PWR") void ConfigureWheels(float FrontX, float RearX, float TrackY, float RadiusCm, UStaticMesh* WheelMesh);
	void ApplyKindTuning();
	/** Instantly seat driver in closed 1st-person cabin camera for deterministic cockpit QA inspection. */
	void EnterCabinImmediate(APawn* Driver, float LookYawDeg = 0.f, float LookPitchDeg = -7.f, float PreviewRpm = -1.f, float PreviewMph = -1.f);

	static APWRVehicle* SpawnDrivableCar(UWorld* World, const FTransform& XF, const FString& InColor, const FString& InKind, const FVector& InitialVel = FVector::ZeroVector);
	static bool ParseCarMeshName(const FString& MeshName, FString& OutColor, FString& OutKind);

protected:
	void OnThrottle(const FInputActionValue& V);
	void OnSteer(const FInputActionValue& V);
	void OnBrake(const FInputActionValue& V);
	void OnLook(const FInputActionValue& V);
	void OnExitPressed();
	void OnHornPressed();
	void OnLightsPressed();
	void OnCamPressed();
	void OnFlipPressed();
	void OnPausePressed();

	void StartEngineAudio(bool bWithStarterCrank);
	void StopAllEngineAudio();
	bool IsEngineAudioPlaying() const;
	void EnsureNPCDriver();
	void SeatDriverVisibly(APawn* Driver);
	void ComputeCleanExitTransform(FVector& OutLoc, FRotator& OutRot, bool bPreferRightSide = false) const;

	void TickCarAction(float Dt);
	void TickDoor(float Dt);
	void SimulateSubstep(float SubDt);
	void ResolveWorldCollisions(float SubDt);
	void ResolveVehicleCollisions(float SubDt);
	void ResolvePedestrianHits(float SubDt);
	void TickAI(float Dt);
	void TickTrafficPromotedAI(float Dt);
	void TickPoliceAI(float Dt);
	void TickFuelAndBattery(float Dt);
	void TickPoliceSirenAndLights(float Dt);
	void ApplyCamMode(int32 NewMode);
	void EnsureMirrorsAndGpsSetup();
	void TickMirrorsAndGps(float Dt);
	bool TryBreakWeakProp(const FHitResult& Hit, float ClosingCms);

	void TickGearboxAndAudio(float Dt);
	void TickVFXAndFire(float Dt);
	void TickCockpitVisuals(float Dt);
	void TickCamera(float Dt);

	void ApplyCrashDamage(const FVector& WorldHitPoint, const FVector& WorldNormal, float ImpactSpeedCms);
	bool EnsureCrumpleMesh();
	void DeformBodyAt(const FVector& LocalPoint, const FVector& LocalNormal, float Severity);
	void DetachWheel(int32 WheelIdx, const FVector& ImpulseDir);
	void DetachDriverDoor(const FVector& ImpulseDir);
	void CrackWindshield();
	void ShatterGlass();
	void TriggerExplosion();

	void SpawnSparks(const FVector& WorldLoc, const FVector& Normal, int32 Count);
	void SpawnDebrisChunks(const FVector& WorldLoc, const FVector& Normal, int32 Count, bool bGlass = false);
	// Type: 0=white radiator steam, 1=black oil smoke, 2=fire flame, 3=tire burnout smoke
	void SpawnVolumetricPuff(const FVector& WorldLoc, int32 PuffType, float SizeMult = 1.f);
	// 0=crash, 1=horn, 2=glass, 3=explosion, 4=door_slam, 5=door_open, 6=body_thud, 7=punch_shove
	void PlayProceduralOneShot(int32 SoundType, float Intensity = 1.f);

	void ApplyPedestrianHit(AActor* Other, const FVector& ImpactVel, const FVector& ContactPt);

	UPROPERTY(Replicated) TObjectPtr<APawn> DriverPawn;
	UPROPERTY(Replicated) TArray<TObjectPtr<APWRCharacter>> PassengerPawns;
	UPROPERTY() TObjectPtr<APWRNPC> SeatedNPCDriver;
	UPROPERTY() TObjectPtr<APWRNPC> HijackVictim;
	UPROPERTY() TArray<FPWRWheel> Wheels;
	UPROPERTY() TObjectPtr<UInputMappingContext> VehicleIMC;
	UPROPERTY() TObjectPtr<USoundWaveProcedural> EngineWave;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> RealEngineLayers;
	UPROPERTY() TObjectPtr<UAudioComponent> StarterAudio;

	TArray<FPWRCrumpleSection> CrumpleSections;
	TMap<TWeakObjectPtr<AActor>, float> VictimCooldowns;
	bool bCrumpleInit = false;
	bool bGlassCracked = false;
	bool bGlassShattered = false;
	bool bDoorDetached = false;
	bool bHeadlightBrokenL = false;
	bool bHeadlightBrokenR = false;
	bool bTaillightBrokenL = false;
	bool bTaillightBrokenR = false;
	bool bLocked = false;
	bool bBrokeWindowThisAction = false;
	bool bOpenedDoorThisAction = false;
	bool bPulledVictimThisAction = false;
	bool bThrewVictimThisAction = false;

	FVector HullHalfExtents = FVector(240.f, 94.f, 58.f);
	FVector DoorHingeLocal = FVector(93.f, -91.f, 0.f);
	float DoorAngleDeg = 0.f;
	UPROPERTY(Replicated) float DoorTargetDeg = 0.f;
	float DoorAngVel = 0.f;
	float DoorAutoCloseTimer = 0.f;

	float ActionTimer = 0.f;
	FVector ActionStartRelLoc = FVector::ZeroVector;
	FVector VictimSeatWorld = FVector::ZeroVector;

	float ThrottleIn = 0.f;
	float BrakeIn = 0.f;          // Dedicated service brake (used by AI so braking never triggers reverse)
	float SteerIn = 0.f;
	float HandbrakeIn = 0.f;
	float SmoothedThrottle = 0.f;
	float SmoothedSteer = 0.f;
	float PhysicsAccum = 0.f;
	float ReverseHoldTimer = 0.f;
	bool bInReverseDrive = false;
	bool bBrakeStopLatched = false; // S brakes to 0 and holds stopped until S is released and pressed again!
	bool bWantFirstPersonOnSeat = false;
	float ReverseCamTimer = 0.f;
	float RoadRumblePhase = 0.f;

	// Police Interceptor AI state (patrol, high-speed pursuit, PIT takedowns, dismount & arrest)
	bool bIsPoliceCruiser = false;
	bool bPolicePursuing = false;
	bool bPoliceDismounted = false;
	float PoliceCalloutTimer = 0.f;
	float PolicePitTimer = 0.f;
	float MirrorCaptureAccum = 0.f;
	bool bMirrorsInit = false;
	bool bMirrorsBound = false;

	UPROPERTY(Replicated) FVector Velocity = FVector::ZeroVector;
	FVector AngularVel = FVector::ZeroVector;
	float CrashCooldown = 0.f;
	float ShiftCooldown = 0.f;
	float FireTimer = 0.f;
	float SmokeAccum = 0.f;
	float UpsideDownTimer = 0.f;
	FVector LastSafeGroundPos = FVector::ZeroVector;
	bool bHasSafeGroundPos = false;
	float CamShakeMag = 0.f;
	float CamIdleTimer = 0.f;
	float LastPlayerDriveTime = -100.f;
	float CamPullback = 0.f;
	int32 CamMode = 0; // 0=close chase, 1=far chase, 2=1st-person interior cabin view
	float CabinLookYaw = 0.f;
	float CabinLookPitch = -7.f;
	bool bCabinPreviewHold = false;
	float PreviewNeedleRpm = -1.f;
	float PreviewNeedleMph = -1.f;
	float SmoothNeedleRpmDeg = -130.f;
	float SmoothNeedleMphDeg = -130.f;
	bool bDisplayDynInit = false;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> DisplayDynMats;
	UPROPERTY(Replicated) float CurrentSteerVisual = 0.f;
	float ReverseBeepTimer = 0.f;

	// Purposeful Utility Cart work-stop state (worker steps out, inspects equipment, boards & drives on!)
	float WorkStopTimer = 0.f;
	float WorkStopCooldown = 0.f;
	int32 LastWorkStopWP = -1;
	bool bWorkerOutInspecting = false;
	FVector WorkInspectTarget = FVector::ZeroVector;

	// DSP Engine Audio state
	int32 NumCylinders = 4;
	float StarterTimer = 0.f;
	float ExhaustPopTimer = 0.f;
	float EnginePhase = 0.f;
	float ScreechPhase1 = 0.f;
	float ScreechPhase2 = 0.f;
	float LpState1 = 0.f;
	float LpState2 = 0.f;
	float FormantY1 = 0.f;
	float FormantY2 = 0.f;
	float NoiseLp = 0.f;
	float WindLp = 0.f;
	uint32 RngState = 2463534242u;

	// AI path cache & smart highway lane state
	TArray<float> AI_Cum;
	float AI_Len = 0.f;
	float AI_S = 0.f;
	float AIHonkCooldown = 0.f;
	float AILateralOffset = 0.f;
	float AIStuckTimer = 0.f;
	float AIReverseTimer = 0.f;
	float AILaneChangeCooldown = 0.f;
	float TrafficDespawnTimer = 0.f;
	float FireExtinguishProgress = 0.f;
	TWeakObjectPtr<APWRTraffic> TrafficOwner;
	int32 TrafficPathIdx = INDEX_NONE;
	float TrafficS = 0.f;
	float TrafficDesiredSpeed = 2800.f;
};
