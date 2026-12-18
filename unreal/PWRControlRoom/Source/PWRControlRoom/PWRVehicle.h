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
class ACharacter;
class UStaticMesh;
class UMaterialInterface;
class UInputMappingContext;

/** One wheel: raycast suspension + visual mesh + bend/detachment damage. */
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
	float LastLen = 24.f;
	float SlipRatio = 0.f;
	float BentDeg = 0.f;         // camber/toe wobble from corner crashes
	float Damage = 0.f;          // 0..1 (>=1 detaches wheel)
	bool bDriven = true;
	bool bSteerable = false;
	bool bGrounded = false;
	bool bDetached = false;
	FVector ContactPoint = FVector::ZeroVector;
};

/** One cached mesh section for real-time 3D vertex crumpling. */
struct FPWRCrumpleSection
{
	int32 MaterialIndex = 0;
	TArray<FVector> RestVerts;
	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
};

/** Lightweight physics debris / smoke / fire puff actor. */
UCLASS()
class PWRCONTROLROOM_API APWRCarDebris : public AActor
{
	GENERATED_BODY()
public:
	APWRCarDebris();
	virtual void Tick(float Dt) override;

	void InitChunk(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Scale, const FVector& Vel, const FVector& AngVel, float LifeSec, bool bGravity = true);
	void InitPuff(UMaterialInterface* Mat, float StartScale, float EndScale, const FVector& Vel, float LifeSec);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Comp;
	FVector LinVel = FVector::ZeroVector;
	FVector RotVel = FVector::ZeroVector;
	float Life = 3.f;
	float MaxLife = 3.f;
	float Scale0 = 1.f;
	float Scale1 = 1.f;
	bool bPuff = false;
	bool bUseGravity = true;
};

/**
 * Full-featured GTA-style drivable vehicle:
 * - 4-wheel raycast suspension with anti-roll, pitch/dive, 6-speed auto gearbox, drift handbrake, off-road capable
 * - 3D vertex crumpling on crashes, car-to-car momentum transfer, wheel bending & detachment, flying debris, smoke, fire & explosion
 * - Working headlights, brake lights, horn, 3 camera modes, procedural RPM engine/crash/horn audio
 * - Moving-car hijacking with ejected NPC driver & high-speed bail-out ragdoll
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

	// ---- components (DefaultSubobjects so wheels & lights always render & serialize)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Body;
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
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UAudioComponent> EngineAudio;

	// ---- vehicle tuning
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MassKg = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MaxSteerDeg = 36.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float EngineForceN = 14500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float BrakeForceN = 22000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MaxSpeedCms = 5600.f; // ~200 km/h
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Drag = 0.34f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Rolling = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float SpringK = 58000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float DamperC = 6800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Grip = 1.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float HitSpeedForRagdoll = 300.f; // cm/s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FString Kind = TEXT("sedan");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FString ColorName = TEXT("car_white");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") TObjectPtr<UStaticMesh> WheelMeshAsset;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelFrontX = 144.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelRearX = -142.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelTrackY = 79.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelRadiusCm = 33.5f;

	/** Closed AI path in UE cm. Empty = parked (player can still drive). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") TArray<FVector> AIPath;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") float AISpeed = 850.f; // cm/s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") bool bAIDrive = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") bool bHasNPCDriver = false;

	// ---- runtime telemetry & damage state (read by HUD)
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") int32 CurrentGear = 1; // -1=R, 0=N, 1..6
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") float EngineRPM = 850.f;
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") float EngineHealth = 1.f; // 1=new, 0=dead
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") float BodyHealth = 1.f;
	float ZoneDamage[4] = {0.f, 0.f, 0.f, 0.f}; // 0=Front,1=Rear,2=Left,3=Right
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") bool bOnFire = false;
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") bool bWrecked = false;
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") bool bHeadlightsOn = false;
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") bool bBraking = false;
	UPROPERTY(BlueprintReadOnly, Category = "PWR|State") bool bHandbraking = false;

	UFUNCTION(BlueprintCallable, Category = "PWR") void Enter(APawn* Driver);
	UFUNCTION(BlueprintCallable, Category = "PWR") void Hijack(APawn* Hijacker);
	UFUNCTION(BlueprintCallable, Category = "PWR") void Exit();
	UFUNCTION(BlueprintCallable, Category = "PWR") void RepairCar();
	UFUNCTION(BlueprintCallable, Category = "PWR") void LaunchCrashTest(float SpeedCms = 3400.f);
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsOccupied() const { return DriverPawn != nullptr; }
	UFUNCTION(BlueprintPure, Category = "PWR") float SpeedCms() const { return Velocity.Size(); }
	UFUNCTION(BlueprintPure, Category = "PWR") float SpeedMph() const { return Velocity.Size() * 0.0223694f; }
	UFUNCTION(BlueprintPure, Category = "PWR") float SpeedKmh() const { return Velocity.Size() * 0.036f; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsMoving() const { return Velocity.Size2D() > 140.f || bAIDrive; }
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsWheelDetached(int32 Idx) const { return Wheels.IsValidIndex(Idx) ? Wheels[Idx].bDetached : false; }
	UFUNCTION(BlueprintPure, Category = "PWR") float GetWheelDamage(int32 Idx) const { return Wheels.IsValidIndex(Idx) ? Wheels[Idx].Damage : 0.f; }
	FVector GetVelocityVec() const { return Velocity; }
	void SetVelocityVec(const FVector& V) { Velocity = V; }

	UFUNCTION(BlueprintCallable, Category = "PWR") void ConfigureWheels(float FrontX, float RearX, float TrackY, float RadiusCm, UStaticMesh* WheelMesh);
	void ApplyKindTuning();

	/** Helper to spawn a fully-configured drivable car anywhere (used by traffic promotion, HISM promotion, PWRCar). */
	static APWRVehicle* SpawnDrivableCar(UWorld* World, const FTransform& XF, const FString& InColor, const FString& InKind, const FVector& InitialVel = FVector::ZeroVector);
	/** Parse "car_car_red_suv" or "carb_car_red_suv" into Color="car_red", Kind="suv". */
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

	void SimulateSubstep(float SubDt);
	void ResolveWorldCollisions(float SubDt);
	void ResolveVehicleCollisions(float SubDt);
	void TickAI(float Dt);
	void TickGearboxAndAudio(float Dt);
	void TickVFXAndFire(float Dt);
	void TickCamera(float Dt);

	void ApplyCrashDamage(const FVector& WorldHitPoint, const FVector& WorldNormal, float ImpactSpeedCms);
	bool EnsureCrumpleMesh();
	void DeformBodyAt(const FVector& LocalPoint, const FVector& LocalNormal, float Severity);
	void DetachWheel(int32 WheelIdx, const FVector& ImpulseDir);
	void ShatterGlass();
	void TriggerExplosion();
	void EjectNPCDriver(const FVector& EjectDir);

	void SpawnSparks(const FVector& WorldLoc, const FVector& Normal, int32 Count);
	void SpawnDebrisChunks(const FVector& WorldLoc, const FVector& Normal, int32 Count, bool bGlass = false);
	void SpawnSmokePuff(const FVector& WorldLoc, bool bFirePuff = false, bool bDark = false);
	void PlayProceduralOneShot(int32 SoundType, float Intensity = 1.f); // 0=crash, 1=horn, 2=glass, 3=explosion

	void ApplyHit(AActor* Other, const FVector& ImpactVel);
	UFUNCTION() void OnHitBoxOverlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

	UPROPERTY() TObjectPtr<APawn> DriverPawn;
	UPROPERTY() TArray<FPWRWheel> Wheels;
	UPROPERTY() TObjectPtr<UInputMappingContext> VehicleIMC;
	UPROPERTY() TObjectPtr<USoundWaveProcedural> EngineWave;

	TArray<FPWRCrumpleSection> CrumpleSections;
	bool bCrumpleInit = false;
	bool bGlassShattered = false;

	FVector Velocity = FVector::ZeroVector;   // cm/s, world
	FVector AngularVel = FVector::ZeroVector; // rad/s (X=roll, Y=pitch, Z=yaw) in local frame
	float ThrottleIn = 0.f, SteerIn = 0.f, HandbrakeIn = 0.f;
	float ShiftCooldown = 0.f;
	float CrashCooldown = 0.f;
	float HitCooldown = 0.f;
	float SmokeAccum = 0.f;
	float FireTimer = 0.f;
	float UpsideDownTimer = 0.f;
	float CamIdleTimer = 0.f;
	float CamShakeMag = 0.f;
	float EnginePhase = 0.f;
	float EnginePhase2 = 0.f;
	int32 CamMode = 0; // 0=close chase, 1=far chase, 2=hood/driver
	FVector HullHalfExtents = FVector(235.f, 92.f, 58.f);

	float AI_S = 0.f;
	TArray<float> AI_Cum;
	float AI_Len = 0.f;
};
