// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRTraffic.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"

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
				L += FVector::Dist2D(Pts[i - 1], Pts[i]) + FMath::Abs(Pts[i].Z - Pts[i - 1].Z) * 0.f;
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
	// binary search for the segment containing S
	int32 lo = 0, hi = Pts.Num() - 1;
	while (hi - lo > 1)
	{
		const int32 mid = (lo + hi) / 2;
		if (Cum[mid] <= S) lo = mid; else hi = mid;
	}
	const float SegL = FMath::Max(Cum[hi] - Cum[lo], 1.f);
	const float F = FMath::Clamp((S - Cum[lo]) / SegL, 0.f, 1.f);
	Pos = FMath::Lerp(Pts[lo], Pts[hi], F);
	// look a little ahead so the heading eases through bends
	const FVector Dir = (Pts[hi] - Pts[lo]);
	Rot = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0.f);
	return true;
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
	for (FCar& Car : Cars)
	{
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
			Tf[Car.Mesh][Car.Slot] = FTransform(Rot, Pos, FVector::OneVector);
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
