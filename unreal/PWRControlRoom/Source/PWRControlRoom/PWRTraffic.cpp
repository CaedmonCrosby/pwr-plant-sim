// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRTraffic.h"
#include "PWRVehicle.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"

APWRTraffic::APWRTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* R = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(R);
}

void APWRTraffic::BeginPlay()
{
	Super::BeginPlay();
	Init();
}

void APWRTraffic::Init()
{
	if (bInit || CarMeshes.Num() == 0)
	{
		return;
	}
	bInit = true;
	FRandomStream Rng(Seed);
	Cache.SetNum(Paths.Num());
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		const TArray<FVector>& Pts = Paths[p].Points;
		FPathCache& C = Cache[p];
		C.Cum.SetNum(Pts.Num());
		float L = 0.f;
		for (int32 i = 0; i < Pts.Num(); ++i)
		{
			if (i > 0)
			{
				L += FVector::Dist2D(Pts[i - 1], Pts[i]);
			}
			C.Cum[i] = L;
		}
		C.Len = L;
	}
	MeshCount.Init(0, CarMeshes.Num());
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		const float Len = Cache[p].Len;
		if (Len < 2000.f || Paths[p].Points.Num() < 2)
		{
			continue;
		}
		const float Gap = FMath::Max(Paths[p].Gap, 12.f) * 100.f;
		float S = Rng.FRandRange(0.f, Gap);
		while (S < Len)
		{
			FCar Car;
			Car.Path = p;
			Car.S = S;
			Car.Mesh = Rng.RandRange(0, CarMeshes.Num() - 1);
			Car.Slot = MeshCount[Car.Mesh]++;
			Cars.Add(Car);
			S += Gap * Rng.FRandRange(0.55f, 1.6f);
		}
	}
	for (int32 m = 0; m < CarMeshes.Num(); ++m)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(GetRootComponent());
		C->SetStaticMesh(CarMeshes[m]);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->bAffectDistanceFieldLighting = false;
		C->RegisterComponent();
		for (int32 i = 0; i < MeshCount[m]; ++i)
		{
			C->AddInstance(FTransform(FVector(0, 0, -100000.f)), true);
		}
		ISMs.Add(C);
	}
}

bool APWRTraffic::Eval(int32 PathIdx, float S, FVector& Pos, FRotator& Rot) const
{
	const TArray<FVector>& Pts = Paths[PathIdx].Points;
	const TArray<float>& Cum = Cache[PathIdx].Cum;
	if (Pts.Num() < 2)
	{
		return false;
	}
	int32 lo = 0, hi = Pts.Num() - 1;
	while (hi - lo > 1)
	{
		const int32 mid = (lo + hi) / 2;
		if (Cum[mid] <= S) lo = mid; else hi = mid;
	}
	const float SegL = FMath::Max(Cum[hi] - Cum[lo], 1.f);
	const float F = FMath::Clamp((S - Cum[lo]) / SegL, 0.f, 1.f);
	Pos = FMath::Lerp(Pts[lo], Pts[hi], F);
	const FVector Dir = (Pts[hi] - Pts[lo]);
	Rot = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0.f);
	return true;
}

bool APWRTraffic::FindNearestCar(const FVector& NearLoc, float MaxDist, int32& OutIdx, FVector& OutPos, FRotator& OutRot, float& OutSpeedCms, FString& OutKind) const
{
	float BestD = MaxDist;
	OutIdx = INDEX_NONE;
	for (int32 i = 0; i < Cars.Num(); ++i)
	{
		const FCar& C = Cars[i];
		if (C.bPromoted) continue;
		const float D = FVector::Dist(C.LastPos, NearLoc);
		if (D < BestD)
		{
			BestD = D;
			OutIdx = i;
			OutPos = C.LastPos;
			OutRot = C.LastRot;
			OutSpeedCms = Paths.IsValidIndex(C.Path) ? Paths[C.Path].Speed * 100.f : 1500.f;
			FString DummyColor;
			if (CarMeshes.IsValidIndex(C.Mesh) && CarMeshes[C.Mesh])
			{
				APWRVehicle::ParseCarMeshName(CarMeshes[C.Mesh]->GetName(), DummyColor, OutKind);
			}
			else
			{
				OutKind = TEXT("sedan");
			}
		}
	}
	return OutIdx != INDEX_NONE;
}

APWRVehicle* APWRTraffic::PromoteCarToVehicle(int32 CarIdx)
{
	if (!Cars.IsValidIndex(CarIdx) || Cars[CarIdx].bPromoted)
	{
		return nullptr;
	}
	FCar& C = Cars[CarIdx];
	C.bPromoted = true;
	if (ISMs.IsValidIndex(C.Mesh) && ISMs[C.Mesh])
	{
		ISMs[C.Mesh]->UpdateInstanceTransform(C.Slot, FTransform(FRotator::ZeroRotator, FVector(0, 0, -100000.f), FVector::ZeroVector), true, true, true);
	}
	FString Color = TEXT("car_white"), Kind = TEXT("sedan");
	if (CarMeshes.IsValidIndex(C.Mesh) && CarMeshes[C.Mesh])
	{
		APWRVehicle::ParseCarMeshName(CarMeshes[C.Mesh]->GetName(), Color, Kind);
	}
	const float Spd = Paths.IsValidIndex(C.Path) ? Paths[C.Path].Speed * 100.f : 1500.f;
	const FTransform XF(C.LastRot, C.LastPos + FVector(0, 0, 8.f), FVector::OneVector);
	APWRVehicle* V = APWRVehicle::SpawnDrivableCar(GetWorld(), XF, Color, Kind, C.LastRot.Vector() * Spd);
	if (V)
	{
		V->bHasNPCDriver = true;
		V->bTrafficPromoted = true;
	}
	return V;
}

void APWRTraffic::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bInit)
	{
		Init();
		if (!bInit) return;
	}
	Dt = FMath::Min(Dt, 0.1f);
	TArray<TArray<FTransform>> Tf;
	Tf.SetNum(CarMeshes.Num());
	for (int32 m = 0; m < CarMeshes.Num(); ++m)
	{
		Tf[m].SetNum(MeshCount[m]);
	}

	// Promote highway traffic cars near the player (whether driving OR on foot!) so:
	// - Driving near traffic causes full-physics highway pileups
	// - Walking into highway traffic genuinely lets speeding cars honk, brake & RUN YOU OVER!
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bHasPlayer = (PlayerPawn != nullptr);
	const FVector PlayerLoc = bHasPlayer ? PlayerPawn->GetActorLocation() : FVector::ZeroVector;
	const float PromoteRadSq = (Cast<APWRVehicle>(PlayerPawn) != nullptr) ? (750.f * 750.f) : (1050.f * 1050.f);

	for (int32 idx = 0; idx < Cars.Num(); ++idx)
	{
		FCar& Car = Cars[idx];
		if (Car.bPromoted)
		{
			Tf[Car.Mesh][Car.Slot] = FTransform(FRotator::ZeroRotator, FVector(0, 0, -100000.f), FVector::ZeroVector);
			continue;
		}
		const FPWRTrafficPath& P = Paths[Car.Path];
		Car.S += P.Speed * 100.f * Dt;
		const float Len = Cache[Car.Path].Len;
		if (Car.S >= Len)
		{
			Car.S -= Len;
		}
		FVector Pos;
		FRotator Rot;
		if (Eval(Car.Path, Car.S, Pos, Rot))
		{
			Car.LastPos = Pos;
			Car.LastRot = Rot;
			if (bHasPlayer && FVector::DistSquared(Pos, PlayerLoc) < PromoteRadSq)
			{
				PromoteCarToVehicle(idx);
				Tf[Car.Mesh][Car.Slot] = FTransform(FRotator::ZeroRotator, FVector(0, 0, -100000.f), FVector::ZeroVector);
			}
			else
			{
				Tf[Car.Mesh][Car.Slot] = FTransform(Rot, Pos, FVector::OneVector);
			}
		}
	}
	for (int32 m = 0; m < ISMs.Num(); ++m)
	{
		if (Tf[m].Num() > 0)
		{
			ISMs[m]->BatchUpdateInstancesTransforms(0, Tf[m], true, true, true);
		}
	}
}
