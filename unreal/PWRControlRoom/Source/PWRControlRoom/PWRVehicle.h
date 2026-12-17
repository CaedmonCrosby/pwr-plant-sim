// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputActionValue.h"
#include "PWRVehicle.generated.h"

class UStaticMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UBoxComponent;
class ACharacter;
class UStaticMesh;

/** One wheel: raycast suspension + visual mesh. */
USTRUCT()
struct FPWRWheel
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	FVector LocalOffset = FVector::ZeroVector;
	float RestLength = 42.f;     // cm from body attach to ground when unloaded
	float Radius = 34.f;         // cm
	float Steer = 0.f;           // current steer angle (deg)
	float Spin = 0.f;            // visual spin (deg)
	float Compression = 0.f;     // 0..1
	float LastLen = 42.f;
	bool bDriven = true;
	bool bSteerable = false;
};

/**
 * Drivable plant car: raycast suspension, Pacejka-ish lateral grip, enter/exit with E.
 * AI mode follows a closed polyline (plant_routes from the manifest). Hitting a character
 * ragdolls them via APWRCharacter / APWRNPC helpers.
 */
UCLASS()
class PWRCONTROLROOM_API APWRVehicle : public APawn
{
	GENERATED_BODY()

public:
	APWRVehicle();
	virtual void Tick(float Dt) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UCameraComponent> Cam;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> HitBox;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MassKg = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float MaxSteerDeg = 32.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float EngineForceN = 9000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float BrakeForceN = 14000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Drag = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Rolling = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float SpringK = 45000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float DamperC = 4500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float Grip = 1.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float HitSpeedForRagdoll = 350.f; // cm/s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") FString Kind = TEXT("sedan");
	/** Persisted so BeginPlay can rebuild wheel meshes (editor-created comps often don't serialize). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") TObjectPtr<UStaticMesh> WheelMeshAsset;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelFrontX = 140.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelRearX = -140.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelTrackY = 77.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Vehicle") float WheelRadiusCm = 34.f;

	/** Closed AI path in UE cm. Empty = parked (player can still drive). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") TArray<FVector> AIPath;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") float AISpeed = 700.f; // cm/s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|AI") bool bAIDrive = false;

	UFUNCTION(BlueprintCallable, Category = "PWR") void Enter(APawn* Driver);
	UFUNCTION(BlueprintCallable, Category = "PWR") void Exit();
	UFUNCTION(BlueprintPure, Category = "PWR") bool IsOccupied() const { return DriverPawn != nullptr; }
	UFUNCTION(BlueprintPure, Category = "PWR") float SpeedCms() const { return Velocity.Size(); }

	UFUNCTION(BlueprintCallable, Category = "PWR") void ConfigureWheels(float FrontX, float RearX, float TrackY, float RadiusCm, UStaticMesh* WheelMesh);

protected:
	void OnThrottle(const FInputActionValue& V);
	void OnSteer(const FInputActionValue& V);
	void OnBrake(const FInputActionValue& V);
	void OnExitPressed();
	void Simulate(float Dt);
	void TickAI(float Dt);
	void ApplyHit(AActor* Other, const FVector& ImpactVel);
	UFUNCTION() void OnHitBoxOverlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

	UPROPERTY() TObjectPtr<APawn> DriverPawn;
	UPROPERTY() TArray<FPWRWheel> Wheels;
	FVector Velocity = FVector::ZeroVector;   // cm/s, world
	FVector Angular = FVector::ZeroVector;    // rad/s about up
	float ThrottleIn = 0.f, SteerIn = 0.f, BrakeIn = 0.f;
	float AI_S = 0.f;
	TArray<float> AI_Cum;
	float AI_Len = 0.f;
	float HitCooldown = 0.f;
};
