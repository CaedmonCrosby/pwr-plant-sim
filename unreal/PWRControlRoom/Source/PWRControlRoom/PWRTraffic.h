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
 * Moving traffic on the real road network: cars (instanced static meshes) drive along lane polylines and wrap to the
 * start when they reach the end. Any moving traffic car can be hijacked (GTA style) or crashed into (promotes to a
 * full-physics APWRVehicle on the spot!).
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
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Traffic") float DrawDistance = 300000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Traffic") int32 Seed = 1234;

	/** Find the closest live moving traffic car within MaxDist cm. */
	bool FindNearestCar(const FVector& NearLoc, float MaxDist, int32& OutIdx, FVector& OutPos, FRotator& OutRot, float& OutSpeedCms, FString& OutKind) const;
	/** Convert a moving traffic car into a real drivable/crashable APWRVehicle at its exact position & velocity. */
	APWRVehicle* PromoteCarToVehicle(int32 CarIdx);

protected:
	struct FCar
	{
		int32 Path = 0;
		float S = 0.f;      // distance along path (cm)
		int32 Mesh = 0;
		int32 Slot = 0;     // instance index inside the mesh's ISM
		bool bPromoted = false;
		FVector LastPos = FVector::ZeroVector;
		FRotator LastRot = FRotator::ZeroRotator;
	};
	struct FPathCache
	{
		TArray<float> Cum; // cumulative length (cm)
		float Len = 0.f;
	};
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> ISMs;
	TArray<FCar> Cars;
	TArray<FPathCache> Cache;
	TArray<int32> MeshCount;
	bool bInit = false;

	void Init();
	bool Eval(int32 PathIdx, float S, FVector& Pos, FRotator& Rot) const;
};
