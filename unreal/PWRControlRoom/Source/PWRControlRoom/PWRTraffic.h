// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRTraffic.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class APWRVehicle;

/** One traffic lane: a polyline in UE world space (cm) that cars follow in order. */
USTRUCT(BlueprintType)
struct FPWRTrafficPath
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FVector> Points;
	/** metres per second */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Speed = 25.f;
	/** average gap between cars in metres */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Gap = 60.f;
};

/**
 * Intelligent multi-lane highway & road traffic simulator:
 * - Auto-discovers parallel multi-lane carriageways (e.g. 4-lane I-5 NB & SB)
 * - Intelligent Driver Model (IDM) car-following: realistic speed spread, smooth braking,
 *   full stops behind wrecks or player vehicles, and strict non-overlap clamping (NEVER drives through cars!)
 * - MOBIL lane changing & overtaking: cars smoothly change into open left/right lanes to pass
 *   slower traffic, stopped cars, or highway wrecks with realistic merge steering & safety gap checks
 * - Seamless 42m promotion to full-physics APWRVehicle near the player so highway cars physically
 *   steer, change lanes, brake, honk, crash, and can be hijacked!
 */
UCLASS()
class PWRCONTROLROOM_API APWRTraffic : public AActor
{
	GENERATED_BODY()

public:
	APWRTraffic();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Traffic") TArray<FPWRTrafficPath> Paths;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Traffic") TArray<TObjectPtr<UStaticMesh>> CarMeshes;
	/** Cars further than this (cm) from the player are not simulated visually (hidden by scale 0) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Traffic") float DrawDistance = 115000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Traffic") int32 Seed = 1234;

	/** Find the closest live moving traffic car within MaxDist cm. */
	bool FindNearestCar(const FVector& NearLoc, float MaxDist, int32& OutIdx, FVector& OutPos, FRotator& OutRot, float& OutSpeedCms, FString& OutKind) const;
	/** Convert a moving traffic car into a real drivable/crashable APWRVehicle at its exact position & velocity. */
	APWRVehicle* PromoteCarToVehicle(int32 CarIdx);

	// ---- Highway lane topology & query helpers used by promoted APWRVehicle AI
	bool EvalLane(int32 PathIdx, float S, FVector& OutPos, FRotator& OutRot, float* OutLen = nullptr) const;
	float ProjectOntoLane(int32 PathIdx, const FVector& WorldPos, float HintS = -1.f) const;
	int32 GetLeftLane(int32 PathIdx) const;
	int32 GetRightLane(int32 PathIdx) const;
	float GetLaneSpeedCms(int32 PathIdx) const;
	bool IsLaneSlotClear(int32 PathIdx, float S, float OwnSpeedCms, const AActor* IgnoreActor = nullptr) const;
	int32 FindBestOpenLane(int32 CurPathIdx, float S, float OwnSpeedCms, const AActor* IgnoreActor = nullptr) const;
	/** Gap (cm, center-to-center along the lane) to the nearest car ahead: ISM traffic AND live APWRVehicles (minus IgnoreActor). */
	float FindLeaderInLane(int32 PathIdx, float S, int32 SkipCarIdx, const AActor* IgnoreActor, float& OutLeaderSpeed, bool& OutIsStoppedObs) const;

protected:
	struct FCar
	{
		int32 Path = 0;
		float S = 0.f;                // distance along current lane (cm)
		float CurSpeed = 2400.f;      // current speed (cm/s)
		float DesiredSpeed = 2800.f;  // driver's preferred cruise speed (cm/s)
		float TimeHeadway = 1.6f;     // IDM desired time gap (s)
		float MaxAccel = 260.f;       // cm/s^2
		float ComfDecel = 380.f;      // cm/s^2
		float LaneChangeCooldown = 0.f;

		// Smooth S-curve lane change state
		bool bChangingLane = false;
		int32 TargetPath = INDEX_NONE;
		float TargetS = 0.f;
		float LaneChangeT = 0.f;      // 0..1
		float LaneChangeDur = 2.1f;

		int32 Mesh = 0;
		int32 Slot = 0;               // instance index inside the mesh's ISM
		bool bPromoted = false;
		TWeakObjectPtr<APWRVehicle> Live; // the solid vehicle standing in for this car while promoted
		FVector LastPos = FVector::ZeroVector;
		FRotator LastRot = FRotator::ZeroRotator;
	};

	struct FPathCache
	{
		TArray<float> Cum;            // cumulative length (cm)
		float Len = 0.f;
		FBox2D Bounds = FBox2D(ForceInit);
		int32 LeftLane = INDEX_NONE;  // faster adjacent lane on driver's left (-RightVec)
		int32 RightLane = INDEX_NONE; // slower adjacent lane on driver's right (+RightVec)
		bool bIsHighway = false;
	};

	struct FLiveObs
	{
		FVector Pos;
		FVector Vel;
		float SpeedCms;
		const AActor* Actor;
	};

	struct FProjectedObs
	{
		float S;
		float SpeedCms;
		const AActor* Actor;
	};

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> ISMs;
	TArray<FCar> Cars;
	TArray<FPathCache> Cache;
	TArray<int32> MeshCount;
	TArray<FLiveObs> LiveObstacles;
	TArray<TArray<FProjectedObs>> LaneObstacles; // per-path projected live APWRVehicles
	bool bInit = false;
	uint32 TrafficFrame = 0;

	void Init();
	void BuildLaneTopology();
	void RefreshLiveObstacles();
	bool TryRejoinTraffic(FCar& Car);
	bool OverlapsLiveVehicle(const FVector& Pos, const FRotator& Rot) const;
	bool Eval(int32 PathIdx, float S, FVector& Pos, FRotator& Rot) const;
	bool CheckTargetLaneSafe(int32 TargetPathIdx, float TargetS, float OwnSpeed, int32 SkipCarIdx, float& OutTargetGap, float& OutTargetLeaderSpd) const;
};
