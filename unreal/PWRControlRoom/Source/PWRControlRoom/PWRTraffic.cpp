// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRTraffic.h"
#include "PWRVehicle.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

static constexpr float kMinCarSpacingCm = 780.f;   // 7.8m center-to-center (~2.8m bumper clearance)
static constexpr float kCarBodyLenCm    = 500.f;   // ~5.0m average car length
static constexpr int32 kMaxPromotedCars = 12;      // cap live promoted highway vehicles for smooth FPS
// Traffic cars that are not promoted have no collision, so anything this close must be promoted even past the cap.
static constexpr float kMustPromoteCm   = 2200.f;
static constexpr int32 kMaxPromotedNear = 32;
static constexpr float kRejoinDistCm    = 11000.f; // promoted cars go back to being lightweight beyond this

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

	// Inject new high-variety vehicle classes (coupe, muscle, police, compact) into live highway & plant traffic!
	static const TCHAR* ExtraTrafficMeshes[] = {
		TEXT("car_car_red_coupe"), TEXT("car_car_blue_coupe"), TEXT("car_car_orange_coupe"),
		TEXT("car_car_black_muscle"), TEXT("car_car_red_muscle"), TEXT("car_car_orange_muscle"),
		TEXT("car_car_black_police"),
		TEXT("car_car_teal_compact"), TEXT("car_car_yellow_compact"), TEXT("car_car_red_compact"),
	};
	for (const TCHAR* MName : ExtraTrafficMeshes)
	{
		const FString Path = FString::Printf(TEXT("/Game/PWRSite/Meshes/%s.%s"), MName, MName);
		if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path))
		{
			CarMeshes.AddUnique(M);
		}
	}
	FRandomStream Rng(Seed);

	Cache.SetNum(Paths.Num());
	LaneObstacles.SetNum(Paths.Num());
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		const TArray<FVector>& Pts = Paths[p].Points;
		FPathCache& C = Cache[p];
		C.Cum.SetNum(Pts.Num());
		C.Bounds = FBox2D(ForceInit);
		float L = 0.f;
		for (int32 i = 0; i < Pts.Num(); ++i)
		{
			C.Bounds += FVector2D(Pts[i].X, Pts[i].Y);
			if (i > 0)
			{
				L += FVector::Dist2D(Pts[i - 1], Pts[i]);
			}
			C.Cum[i] = L;
		}
		C.Len = L;
		C.bIsHighway = (Paths[p].Speed >= 22.f);
	}

	BuildLaneTopology();

	TArray<int32> RoadMeshIndices;
	for (int32 m = 0; m < CarMeshes.Num(); ++m)
	{
		if (!CarMeshes[m]) continue;
		FString DummyC, MKind;
		APWRVehicle::ParseCarMeshName(CarMeshes[m]->GetName(), DummyC, MKind);
		if (MKind != TEXT("cart") && !CarMeshes[m]->GetName().Contains(TEXT("cart"), ESearchCase::IgnoreCase))
		{
			RoadMeshIndices.Add(m);
		}
	}
	if (RoadMeshIndices.Num() == 0)
	{
		for (int32 m = 0; m < CarMeshes.Num(); ++m) RoadMeshIndices.Add(m);
	}

	MeshCount.Init(0, CarMeshes.Num());
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		const float Len = Cache[p].Len;
		if (Len < 2000.f || Paths[p].Points.Num() < 2)
		{
			continue;
		}
		const float Gap = FMath::Max(Paths[p].Gap, 18.f) * 100.f;
		float S = Rng.FRandRange(900.f, Gap);
		while (S < Len - 900.f)
		{
			FCar Car;
			Car.Path = p;
			Car.S = S;
			Car.Mesh = RoadMeshIndices[Rng.RandRange(0, RoadMeshIndices.Num() - 1)];
			Car.Slot = MeshCount[Car.Mesh]++;

			// Realistic individual driver speed spread & vehicle-type factor!
			FString DummyColor, Kind = TEXT("sedan");
			if (CarMeshes.IsValidIndex(Car.Mesh) && CarMeshes[Car.Mesh])
			{
				APWRVehicle::ParseCarMeshName(CarMeshes[Car.Mesh]->GetName(), DummyColor, Kind);
			}
			float KindMult = 1.0f;
			if (Kind == TEXT("van")) KindMult = 0.88f;
			else if (Kind == TEXT("pickup")) KindMult = 0.94f;
			else if (Kind == TEXT("suv")) KindMult = 0.98f;
			else if (Kind == TEXT("sedan")) KindMult = 1.06f;
			else if (Kind == TEXT("hatch")) KindMult = 1.03f;

			// Highway speed variety (e.g. 58..86 mph on I-5 -> natural overtaking & lane changes!)
			const float BaseSpdCms = Paths[p].Speed * 100.f * (Cache[p].bIsHighway ? 1.12f : 1.0f);
			Car.DesiredSpeed = FMath::Clamp(BaseSpdCms * KindMult * Rng.FRandRange(0.84f, 1.20f), 850.f, 4100.f);
			Car.CurSpeed = Car.DesiredSpeed * Rng.FRandRange(0.88f, 1.0f);
			Car.TimeHeadway = Rng.FRandRange(1.25f, 2.05f);
			Car.MaxAccel = Rng.FRandRange(230.f, 340.f);
			Car.ComfDecel = Rng.FRandRange(340.f, 480.f);
			Car.LaneChangeCooldown = Rng.FRandRange(1.5f, 6.0f);

			Cars.Add(Car);
			S += FMath::Max(kMinCarSpacingCm * 1.45f, Gap * Rng.FRandRange(0.60f, 1.55f));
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
		C->SetCullDistances(60000, 115000);
		C->RegisterComponent();
		for (int32 i = 0; i < MeshCount[m]; ++i)
		{
			C->AddInstance(FTransform(FVector(0, 0, -100000.f)), true);
		}
		ISMs.Add(C);
	}
}

void APWRTraffic::BuildLaneTopology()
{
	// Auto-discover parallel same-direction highway lanes (e.g. I-5 4-lane NB & SB)
	const int32 N = Paths.Num();
	for (int32 a = 0; a < N; ++a)
	{
		if (Cache[a].Len < 5000.f) continue;
		FVector PosA;
		FRotator RotA;
		if (!Eval(a, Cache[a].Len * 0.5f, PosA, RotA)) continue;
		const FVector FwdA = RotA.Vector().GetSafeNormal2D();
		const FVector RightA(-FwdA.Y, FwdA.X, 0.f); // UE +Right = Up x Fwd

		float BestLeftD = 540.f;
		float BestRightD = 540.f;
		int32 BestLeft = INDEX_NONE;
		int32 BestRight = INDEX_NONE;

		for (int32 b = 0; b < N; ++b)
		{
			if (b == a || Cache[b].Len < 5000.f) continue;
			if (FMath::Abs(Cache[a].Len - Cache[b].Len) > Cache[a].Len * 0.12f) continue;

			const float Sb = ProjectOntoLane(b, PosA, Cache[b].Len * 0.5f);
			FVector PosB;
			FRotator RotB;
			if (!Eval(b, Sb, PosB, RotB)) continue;

			const FVector FwdB = RotB.Vector().GetSafeNormal2D();
			if (FVector::DotProduct(FwdA, FwdB) < 0.94f) continue; // opposite direction or crossing

			const FVector Diff = PosB - PosA;
			if (FMath::Abs(Diff.Z) > 250.f) continue;
			const float Lat = FVector::DotProduct(Diff, RightA);
			const float AbsLat = FMath::Abs(Lat);
			if (AbsLat < 220.f || AbsLat > 540.f) continue;

			if (Lat < 0.f && AbsLat < BestLeftD)
			{
				BestLeftD = AbsLat;
				BestLeft = b;
			}
			else if (Lat > 0.f && AbsLat < BestRightD)
			{
				BestRightD = AbsLat;
				BestRight = b;
			}
		}

		Cache[a].LeftLane = BestLeft;
		Cache[a].RightLane = BestRight;
	}
}

bool APWRTraffic::Eval(int32 PathIdx, float S, FVector& Pos, FRotator& Rot) const
{
	if (!Paths.IsValidIndex(PathIdx)) return false;
	const TArray<FVector>& Pts = Paths[PathIdx].Points;
	const TArray<float>& Cum = Cache[PathIdx].Cum;
	if (Pts.Num() < 2) return false;

	const float Len = Cache[PathIdx].Len;
	if (Len > 1.f)
	{
		S = FMath::Fmod(S, Len);
		if (S < 0.f) S += Len;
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
	const float Horiz = FMath::Max(1.f, Dir.Size2D());
	const float PitchDeg = FMath::RadiansToDegrees(FMath::Atan2(Dir.Z, Horiz));
	Rot = FRotator(FMath::Clamp(PitchDeg, -18.f, 18.f), FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0.f);
	return true;
}

bool APWRTraffic::EvalLane(int32 PathIdx, float S, FVector& OutPos, FRotator& OutRot, float* OutLen) const
{
	if (!Cache.IsValidIndex(PathIdx)) return false;
	if (OutLen) *OutLen = Cache[PathIdx].Len;
	return Eval(PathIdx, S, OutPos, OutRot);
}

float APWRTraffic::ProjectOntoLane(int32 PathIdx, const FVector& WorldPos, float HintS) const
{
	if (!Paths.IsValidIndex(PathIdx) || !Cache.IsValidIndex(PathIdx)) return 0.f;
	const TArray<FVector>& Pts = Paths[PathIdx].Points;
	const TArray<float>& Cum = Cache[PathIdx].Cum;
	const int32 NumPts = Pts.Num();
	if (NumPts < 2) return 0.f;

	int32 StartIdx = 0;
	int32 EndIdx = NumPts - 2;

	// If we have a HintS, search locally around it first (O(1) fast path!)
	if (HintS >= 0.f && Cache[PathIdx].Len > 1.f)
	{
		float WHint = FMath::Fmod(HintS, Cache[PathIdx].Len);
		if (WHint < 0.f) WHint += Cache[PathIdx].Len;
		int32 lo = 0, hi = NumPts - 1;
		while (hi - lo > 1)
		{
			const int32 mid = (lo + hi) / 2;
			if (Cum[mid] <= WHint) lo = mid; else hi = mid;
		}
		StartIdx = FMath::Max(0, lo - 28);
		EndIdx = FMath::Min(NumPts - 2, lo + 28);
	}

	float BestDistSq = FLT_MAX;
	float BestS = (HintS >= 0.f) ? HintS : 0.f;

	auto ScanRange = [&](int32 I0, int32 I1)
	{
		for (int32 i = I0; i <= I1; ++i)
		{
			const FVector2D A(Pts[i].X, Pts[i].Y);
			const FVector2D B(Pts[i + 1].X, Pts[i + 1].Y);
			const FVector2D P(WorldPos.X, WorldPos.Y);
			const FVector2D AB = B - A;
			const float LenSq = AB.SizeSquared();
			const float T = (LenSq > 1.f) ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / LenSq, 0.f, 1.f) : 0.f;
			const FVector2D Closest = A + AB * T;
			const float DSq = FVector2D::DistSquared(P, Closest);
			if (DSq < BestDistSq)
			{
				BestDistSq = DSq;
				BestS = Cum[i] + FMath::Sqrt(LenSq) * T;
			}
		}
	};

	ScanRange(StartIdx, EndIdx);

	// Fallback full scan if local window missed (e.g. wrap-around or big jump)
	if (HintS >= 0.f && BestDistSq > 1200.f * 1200.f)
	{
		ScanRange(0, NumPts - 2);
	}
	return BestS;
}

int32 APWRTraffic::GetLeftLane(int32 PathIdx) const
{
	return Cache.IsValidIndex(PathIdx) ? Cache[PathIdx].LeftLane : INDEX_NONE;
}

int32 APWRTraffic::GetRightLane(int32 PathIdx) const
{
	return Cache.IsValidIndex(PathIdx) ? Cache[PathIdx].RightLane : INDEX_NONE;
}

float APWRTraffic::GetLaneSpeedCms(int32 PathIdx) const
{
	if (!Paths.IsValidIndex(PathIdx)) return 2400.f;
	return Paths[PathIdx].Speed * 100.f * (Cache.IsValidIndex(PathIdx) && Cache[PathIdx].bIsHighway ? 1.12f : 1.0f);
}

void APWRTraffic::RefreshLiveObstacles()
{
	LiveObstacles.Reset();
	for (TArray<FProjectedObs>& LO : LaneObstacles) LO.Reset();

	UWorld* W = GetWorld();
	if (!W) return;

	for (TActorIterator<APWRVehicle> It(W); It; ++It)
	{
		APWRVehicle* V = *It;
		if (!V) continue;
		FLiveObs Obs;
		Obs.Pos = V->GetActorLocation();
		Obs.Vel = V->GetVelocityVec();
		Obs.SpeedCms = Obs.Vel.Size2D();
		Obs.Actor = V;
		LiveObstacles.Add(Obs);

		const FVector2D P2(Obs.Pos.X, Obs.Pos.Y);
		for (int32 p = 0; p < Paths.Num(); ++p)
		{
			if (Cache[p].Len < 1000.f) continue;
			if (!Cache[p].Bounds.ExpandBy(600.f).IsInside(P2)) continue;

			const float S = ProjectOntoLane(p, Obs.Pos, -1.f);
			FVector LPos;
			FRotator LRot;
			if (Eval(p, S, LPos, LRot))
			{
				if (FVector::DistSquared2D(LPos, Obs.Pos) < 235.f * 235.f && FMath::Abs(LPos.Z - Obs.Pos.Z) < 260.f)
				{
					const FVector LaneFwd = LRot.Vector().GetSafeNormal2D();
					const float AlongSpd = FMath::Max(0.f, FVector::DotProduct(Obs.Vel, LaneFwd));
					LaneObstacles[p].Add({S, AlongSpd, V});
				}
			}
		}
	}
}

float APWRTraffic::FindLeaderInLane(int32 PathIdx, float S, int32 SkipCarIdx, const AActor* IgnoreActor, float& OutLeaderSpeed, bool& OutIsStoppedObs) const
{
	OutLeaderSpeed = 99999.f;
	OutIsStoppedObs = false;
	if (!Cache.IsValidIndex(PathIdx)) return 999999.f;
	const float Len = Cache[PathIdx].Len;
	if (Len < 100.f) return 999999.f;

	float BestGap = 999999.f;

	// 1) Other ISM traffic cars in this lane (or merging into this lane!)
	for (int32 i = 0; i < Cars.Num(); ++i)
	{
		if (i == SkipCarIdx) continue;
		const FCar& O = Cars[i];
		if (O.bPromoted) continue;

		float OtherS = -1.f;
		if (O.Path == PathIdx)
		{
			OtherS = O.S;
		}
		else if (O.bChangingLane && O.TargetPath == PathIdx)
		{
			OtherS = O.TargetS;
		}
		else
		{
			continue;
		}

		float DS = OtherS - S;
		if (DS < 0.f) DS += Len;
		if (DS > 10.f && DS < BestGap)
		{
			BestGap = DS;
			OutLeaderSpeed = O.CurSpeed;
			OutIsStoppedObs = (O.CurSpeed < 220.f);
		}
	}

	// 2) Live APWRVehicle actors (player car, highway wrecks, promoted traffic cars!)
	if (LaneObstacles.IsValidIndex(PathIdx))
	{
		for (const FProjectedObs& Obs : LaneObstacles[PathIdx])
		{
			if (Obs.Actor == IgnoreActor) continue;
			float DS = Obs.S - S;
			if (DS < 0.f) DS += Len;
			if (DS > 10.f && DS < BestGap)
			{
				BestGap = DS;
				OutLeaderSpeed = Obs.SpeedCms;
				OutIsStoppedObs = (Obs.SpeedCms < 280.f);
			}
		}
	}

	return BestGap;
}

bool APWRTraffic::CheckTargetLaneSafe(int32 TargetPathIdx, float TargetS, float OwnSpeed, int32 SkipCarIdx, float& OutTargetGap, float& OutTargetLeaderSpd) const
{
	OutTargetGap = 999999.f;
	OutTargetLeaderSpd = 99999.f;
	if (!Cache.IsValidIndex(TargetPathIdx)) return false;
	const float Len = Cache[TargetPathIdx].Len;
	if (Len < 100.f) return false;

	const float MinFrontClear = FMath::Max(1600.f, OwnSpeed * 0.72f + kCarBodyLenCm);
	const float MinRearClear  = FMath::Max(1400.f, OwnSpeed * 0.45f + kCarBodyLenCm);

	// Check all ISM traffic cars in or entering TargetPathIdx
	for (int32 i = 0; i < Cars.Num(); ++i)
	{
		if (i == SkipCarIdx) continue;
		const FCar& O = Cars[i];
		if (O.bPromoted) continue;

		float OtherS = -1.f;
		if (O.Path == TargetPathIdx) OtherS = O.S;
		else if (O.bChangingLane && O.TargetPath == TargetPathIdx) OtherS = O.TargetS;
		else continue;

		float SignedDS = OtherS - TargetS;
		if (SignedDS > Len * 0.5f) SignedDS -= Len;
		else if (SignedDS < -Len * 0.5f) SignedDS += Len;

		if (SignedDS >= 0.f)
		{
			if (SignedDS < MinFrontClear) return false;
			if (SignedDS < OutTargetGap)
			{
				OutTargetGap = SignedDS;
				OutTargetLeaderSpd = O.CurSpeed;
			}
		}
		else
		{
			const float RearDist = -SignedDS;
			const float ClosingRear = FMath::Max(0.f, O.CurSpeed - OwnSpeed);
			const float ReqRear = MinRearClear + ClosingRear * 2.1f;
			if (RearDist < ReqRear) return false;
		}
	}

	// Check all live APWRVehicle actors in TargetPathIdx (NEVER cut into player car or highway wreck!)
	if (LaneObstacles.IsValidIndex(TargetPathIdx))
	{
		for (const FProjectedObs& Obs : LaneObstacles[TargetPathIdx])
		{
			float SignedDS = Obs.S - TargetS;
			if (SignedDS > Len * 0.5f) SignedDS -= Len;
			else if (SignedDS < -Len * 0.5f) SignedDS += Len;

			if (SignedDS >= 0.f)
			{
				if (SignedDS < MinFrontClear + 400.f) return false;
				if (SignedDS < OutTargetGap)
				{
					OutTargetGap = SignedDS;
					OutTargetLeaderSpd = Obs.SpeedCms;
				}
			}
			else
			{
				const float RearDist = -SignedDS;
				const float ClosingRear = FMath::Max(0.f, Obs.SpeedCms - OwnSpeed);
				if (RearDist < MinRearClear + 450.f + ClosingRear * 2.4f) return false;
			}
		}
	}

	return true;
}

bool APWRTraffic::IsLaneSlotClear(int32 PathIdx, float S, float OwnSpeedCms, const AActor* IgnoreActor) const
{
	if (!Cache.IsValidIndex(PathIdx)) return false;
	const float Len = Cache[PathIdx].Len;
	if (Len < 100.f) return false;

	const float MinFront = FMath::Max(1750.f, OwnSpeedCms * 0.78f + kCarBodyLenCm);
	const float MinRear  = FMath::Max(1450.f, OwnSpeedCms * 0.45f + kCarBodyLenCm);

	for (const FCar& O : Cars)
	{
		if (O.bPromoted) continue;
		float OtherS = -1.f;
		if (O.Path == PathIdx) OtherS = O.S;
		else if (O.bChangingLane && O.TargetPath == PathIdx) OtherS = O.TargetS;
		else continue;

		float SignedDS = OtherS - S;
		if (SignedDS > Len * 0.5f) SignedDS -= Len;
		else if (SignedDS < -Len * 0.5f) SignedDS += Len;

		if (SignedDS >= 0.f && SignedDS < MinFront) return false;
		if (SignedDS < 0.f && -SignedDS < MinRear + FMath::Max(0.f, O.CurSpeed - OwnSpeedCms) * 2.0f) return false;
	}

	if (LaneObstacles.IsValidIndex(PathIdx))
	{
		for (const FProjectedObs& Obs : LaneObstacles[PathIdx])
		{
			if (Obs.Actor == IgnoreActor) continue;
			float SignedDS = Obs.S - S;
			if (SignedDS > Len * 0.5f) SignedDS -= Len;
			else if (SignedDS < -Len * 0.5f) SignedDS += Len;

			if (SignedDS >= 0.f && SignedDS < MinFront + 350.f) return false;
			if (SignedDS < 0.f && -SignedDS < MinRear + 400.f + FMath::Max(0.f, Obs.SpeedCms - OwnSpeedCms) * 2.2f) return false;
		}
	}
	return true;
}

int32 APWRTraffic::FindBestOpenLane(int32 CurPathIdx, float S, float OwnSpeedCms, const AActor* IgnoreActor) const
{
	if (!Cache.IsValidIndex(CurPathIdx)) return INDEX_NONE;
	const int32 Cands[2] = { Cache[CurPathIdx].LeftLane, Cache[CurPathIdx].RightLane };
	FVector CurPos;
	FRotator CurRot;
	if (!Eval(CurPathIdx, S, CurPos, CurRot)) return INDEX_NONE;

	for (int32 Cand : Cands)
	{
		if (Cand == INDEX_NONE) continue;
		const float CandS = ProjectOntoLane(Cand, CurPos, S);
		if (IsLaneSlotClear(Cand, CandS, OwnSpeedCms, IgnoreActor))
		{
			return Cand;
		}
	}
	return INDEX_NONE;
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
			OutSpeedCms = C.CurSpeed;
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
	const float Spd = FMath::Max(100.f, C.CurSpeed);
	FVector SpawnLoc = C.LastPos + FVector(0, 0, 2.f);
	if (UWorld* W = GetWorld())
	{
		FHitResult RoadHit;
		FCollisionQueryParams RQ(SCENE_QUERY_STAT(PWRTrafficPromote), false, this);
		if (W->LineTraceSingleByChannel(RoadHit, C.LastPos + FVector(0, 0, 120.f), C.LastPos - FVector(0, 0, 180.f), ECC_WorldStatic, RQ)
			&& RoadHit.ImpactNormal.Z > 0.55f)
		{
			SpawnLoc.Z = RoadHit.ImpactPoint.Z + 1.5f;
		}
	}
	const FTransform XF(C.LastRot, SpawnLoc, FVector::OneVector);
	APWRVehicle* V = APWRVehicle::SpawnDrivableCar(GetWorld(), XF, Color, Kind, C.LastRot.Vector() * Spd);
	C.Live = V;
	if (V)
	{
		const int32 ActivePath = C.bChangingLane ? C.TargetPath : C.Path;
		const float ActiveS = C.bChangingLane ? C.TargetS : C.S;
		V->BindToTrafficLane(this, ActivePath, ActiveS, C.DesiredSpeed);
	}
	return V;
}

bool APWRTraffic::TryRejoinTraffic(FCar& Car)
{
	APWRVehicle* V = Car.Live.Get();
	if (!V || !V->CanRejoinTraffic() || !Paths.IsValidIndex(V->GetTrafficPathIdx())) return false;

	const FVector Loc = V->GetActorLocation();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const APawn* P = PC ? PC->GetPawn() : nullptr;
		if (P && FVector::DistSquared2D(P->GetActorLocation(), Loc) < FMath::Square(kRejoinDistCm)) return false;
	}

	const int32 Path = V->GetTrafficPathIdx();
	const float S = ProjectOntoLane(Path, Loc, -1.f);
	FVector Pos;
	FRotator Rot;
	// Wait until it is centred in its lane so the swap is not visible as a sideways jump
	if (!Eval(Path, S, Pos, Rot) || FVector::DistSquared2D(Pos, Loc) > 80.f * 80.f) return false;

	Car.Path = Path;
	Car.S = S;
	Car.CurSpeed = V->GetVelocityVec().Size2D();
	Car.bChangingLane = false;
	Car.TargetPath = INDEX_NONE;
	Car.LaneChangeT = 0.f;
	Car.LaneChangeCooldown = 4.f;
	Car.LastPos = Pos;
	Car.LastRot = Rot;
	Car.bPromoted = false;
	Car.Live.Reset();
	V->DestroyWithDriver();
	return true;
}

bool APWRTraffic::OverlapsLiveVehicle(const FVector& Pos, const FRotator& Rot) const
{
	const FVector Fwd = Rot.Vector().GetSafeNormal2D();
	for (const FLiveObs& LO : LiveObstacles)
	{
		const FVector D = LO.Pos - Pos;
		// A car alongside in the next lane is about 3.6 m away sideways and is not an overlap
		if (FMath::Abs(D.X * Fwd.X + D.Y * Fwd.Y) < 560.f && FMath::Abs(D.Y * Fwd.X - D.X * Fwd.Y) < 235.f && FMath::Abs(D.Z) < 250.f)
		{
			return true;
		}
	}
	return false;
}

void APWRTraffic::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bInit)
	{
		Init();
		if (!bInit) return;
	}
	Dt = FMath::Min(Dt, 0.05f);

	// Snapshot live APWRVehicles (player, wrecks, promoted traffic) so I-5 cars NEVER drive through them!
	RefreshLiveObstacles();

	int32 ActivePromotedCount = 0;
	for (const FLiveObs& LO : LiveObstacles)
	{
		if (const APWRVehicle* V = Cast<APWRVehicle>(LO.Actor))
		{
			if (V->bTrafficPromoted) ++ActivePromotedCount;
		}
	}

	TArray<TArray<FTransform>> Tf;
	Tf.SetNum(CarMeshes.Num());
	for (int32 m = 0; m < CarMeshes.Num(); ++m)
	{
		Tf[m].SetNum(MeshCount[m]);
	}

	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bHasPlayer = (PlayerPawn != nullptr);
	const FVector PlayerLoc = bHasPlayer ? PlayerPawn->GetActorLocation() : FVector::ZeroVector;
	// Promote highway cars 42m around the player so they physically brake, honk, change lanes & crash!
	const float PromoteRadSq = 4200.f * 4200.f;
	const float DrawDistSq = FMath::Square(FMath::Min(DrawDistance, 115000.f));
	const float MidLodSq = 18000.f * 18000.f;   // 180 m: full IDM/MOBIL every frame
	const float FarLodSq = 48000.f * 48000.f;   // 480 m: 2x step; beyond 480 m: 4x lightweight cruise
	++TrafficFrame;

	for (int32 idx = 0; idx < Cars.Num(); ++idx)
	{
		FCar& Car = Cars[idx];
		if (Car.bPromoted)
		{
			Tf[Car.Mesh][Car.Slot] = TryRejoinTraffic(Car)
				? FTransform(Car.LastRot, Car.LastPos, FVector::OneVector)
				: FTransform(FRotator::ZeroRotator, FVector(0, 0, -100000.f), FVector::ZeroVector);
			continue;
		}

		// Distance-based CPU throttling for distant highway traffic (preserves full 60Hz+ fidelity within 180 m!)
		const float DistSqToPlayer = (bHasPlayer && Car.LastPos.SizeSquared() > 10.f)
			? FVector::DistSquared2D(Car.LastPos, PlayerLoc)
			: 0.f;
		const bool bVeryFar = (DistSqToPlayer > FarLodSq);
		const bool bMidFar = (!bVeryFar && DistSqToPlayer > MidLodSq);
		if (bVeryFar && ((TrafficFrame + uint32(idx)) & 3u) != 0u)
		{
			// Skip 3 out of 4 frames for cars > 480 m away; keep existing transform or cull beyond DrawDistance
			Tf[Car.Mesh][Car.Slot] = (DistSqToPlayer > DrawDistSq)
				? FTransform(FRotator::ZeroRotator, FVector(0, 0, -100000.f), FVector::ZeroVector)
				: FTransform(Car.LastRot, Car.LastPos, FVector::OneVector);
			continue;
		}
		if (bMidFar && ((TrafficFrame + uint32(idx)) & 1u) != 0u)
		{
			Tf[Car.Mesh][Car.Slot] = FTransform(Car.LastRot, Car.LastPos, FVector::OneVector);
			continue;
		}
		const float CarDt = bVeryFar ? (Dt * 4.f) : (bMidFar ? (Dt * 2.f) : Dt);

		Car.LaneChangeCooldown = FMath::Max(0.f, Car.LaneChangeCooldown - CarDt);

		// ---- 1) Intelligent Driver Model (IDM) longitudinal speed control
		float LeaderSpd = 99999.f;
		bool bStoppedObs = false;
		const float RawCenterGap = bVeryFar ? 99999.f : FindLeaderInLane(Car.Path, Car.S, idx, nullptr, LeaderSpd, bStoppedObs);

		// If mid-lane-change, ALSO respect any leader in the target lane!
		float EffectiveGap = RawCenterGap;
		if (!bVeryFar && Car.bChangingLane && Cache.IsValidIndex(Car.TargetPath))
		{
			float TgtSpd = 99999.f;
			bool bTgtStop = false;
			const float TgtGap = FindLeaderInLane(Car.TargetPath, Car.TargetS, idx, nullptr, TgtSpd, bTgtStop);
			if (TgtGap < EffectiveGap)
			{
				EffectiveGap = TgtGap;
				LeaderSpd = TgtSpd;
				bStoppedObs = bTgtStop;
			}
		}

		// Cross-path spatial check: only run O(N) scan within 200 m of player (huge CPU win!)
		if (!bMidFar && !bVeryFar && Car.LastPos.SizeSquared() > 10.f)
		{
			const FVector MyFwd = Car.LastRot.Vector().GetSafeNormal2D();
			for (int32 j = 0; j < Cars.Num(); ++j)
			{
				if (j == idx || Cars[j].bPromoted || Cars[j].Path == Car.Path) continue;
				const FVector Delta = Cars[j].LastPos - Car.LastPos;
				if (Delta.SizeSquared2D() > 1600.f * 1600.f || FMath::Abs(Delta.Z) > 200.f) continue;
				const float Along = FVector::DotProduct(Delta, MyFwd);
				if (Along > 120.f && Along < EffectiveGap)
				{
					const float Lat = FMath::Abs(Delta.X * (-MyFwd.Y) + Delta.Y * MyFwd.X);
					if (Lat < 245.f)
					{
						EffectiveGap = Along;
						LeaderSpd = FMath::Max(0.f, FVector::DotProduct(Cars[j].LastRot.Vector() * Cars[j].CurSpeed, MyFwd));
						bStoppedObs = (LeaderSpd < 200.f);
					}
				}
			}
		}

		const float NetGap = FMath::Max(10.f, EffectiveGap - kCarBodyLenCm);
		const float V = FMath::Max(0.f, Car.CurSpeed);
		const float V0 = FMath::Max(400.f, Car.DesiredSpeed);
		const float DeltaV = V - LeaderSpd;

		// IDM desired minimum spacing s* = s0 + v*T + (v*dv)/(2*sqrt(a*b))
		const float S0 = 320.f; // 3.2m clean bumper-to-bumper stop gap
		const float SStar = S0 + FMath::Max(0.f, V * Car.TimeHeadway + (V * DeltaV) / (2.f * FMath::Sqrt(Car.MaxAccel * Car.ComfDecel)));
		const float FreeTerm = 1.f - FMath::Pow(V / V0, 4.f);
		const float IntTerm = (EffectiveGap < 18000.f) ? FMath::Square(SStar / NetGap) : 0.f;
		float Accel = Car.MaxAccel * (FreeTerm - IntTerm);
		Accel = FMath::Clamp(Accel, -980.f, Car.MaxAccel);

		// Emergency brake when very close to a stopped car or wreck!
		if (EffectiveGap < kMinCarSpacingCm + 380.f && (bStoppedObs || DeltaV > 80.f))
		{
			Accel = FMath::Min(Accel, -980.f);
		}

		Car.CurSpeed = FMath::Clamp(Car.CurSpeed + Accel * CarDt, 0.f, V0 * 1.08f);

		// ---- 2) Smart MOBIL Multi-Lane Overtaking & Wreck-Avoidance Lane Changing!
		if (!bVeryFar && !Car.bChangingLane && Car.LaneChangeCooldown <= 0.f && Cache.IsValidIndex(Car.Path))
		{
			const bool bImpeded = (EffectiveGap < 8500.f) && (LeaderSpd < Car.DesiredSpeed * 0.88f || bStoppedObs);
			// Also allow faster cars in slow right lanes to seek open passing lanes, or slow cars to cruise right
			const int32 LeftL = Cache[Car.Path].LeftLane;
			const int32 RightL = Cache[Car.Path].RightLane;

			if (bImpeded && (LeftL != INDEX_NONE || RightL != INDEX_NONE))
			{
				int32 ChosenLane = INDEX_NONE;
				float ChosenS = 0.f;
				float BestScore = -1.f;

				// Prefer passing on the Left (fast lane), fallback to Right if blocked/wrecked
				const int32 Cands[2] = { LeftL, RightL };
				const float PrefBonus[2] = { 1.18f, 1.0f };

				for (int32 c = 0; c < 2; ++c)
				{
					const int32 TL = Cands[c];
					if (TL == INDEX_NONE) continue;
					const float TS = ProjectOntoLane(TL, Car.LastPos, Car.S);
					float TGap = 0.f, TLSpd = 0.f;
					if (CheckTargetLaneSafe(TL, TS, Car.CurSpeed, idx, TGap, TLSpd))
					{
						// Only change lanes if target lane is genuinely clearer or faster!
						const bool bClearlyBetter = bStoppedObs
							? (TGap > EffectiveGap + 1200.f)
							: ((TGap > EffectiveGap + 1500.f) && (TLSpd > LeaderSpd + 160.f || TGap > 9000.f));
						if (bClearlyBetter)
						{
							const float Score = FMath::Min(TGap, 14000.f) * PrefBonus[c];
							if (Score > BestScore)
							{
								BestScore = Score;
								ChosenLane = TL;
								ChosenS = TS;
							}
						}
					}
				}

				if (ChosenLane != INDEX_NONE)
				{
					Car.bChangingLane = true;
					Car.TargetPath = ChosenLane;
					Car.TargetS = ChosenS;
					Car.LaneChangeT = 0.f;
					Car.LaneChangeDur = FMath::Clamp(2.3f - (Car.CurSpeed / 3800.f) * 0.55f, 1.55f, 2.5f);
					Car.LaneChangeCooldown = 5.5f;
				}
			}
		}

		// ---- 3) Advance S with STRICT non-penetration safety clamp (NEVER phases through leader!)
		float Step = Car.CurSpeed * CarDt;
		if (EffectiveGap < 99999.f)
		{
			const float MaxSafeStep = FMath::Max(0.f, EffectiveGap - kMinCarSpacingCm);
			if (Step > MaxSafeStep)
			{
				Step = MaxSafeStep;
				Car.CurSpeed = FMath::Min(Car.CurSpeed, FMath::Max(0.f, LeaderSpd));
			}
		}

		const float Len = Cache[Car.Path].Len;
		Car.S += Step;
		if (Car.S >= Len)
		{
			Car.S -= Len;
		}

		// ---- 4) Evaluate 3D world pose (with smooth S-curve merge interpolation if changing lanes!)
		FVector Pos = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		bool bValidPose = false;

		if (Car.bChangingLane && Cache.IsValidIndex(Car.TargetPath))
		{
			const float TLen = Cache[Car.TargetPath].Len;
			Car.TargetS += Step;
			if (Car.TargetS >= TLen) Car.TargetS -= TLen;

			Car.LaneChangeT += CarDt / FMath::Max(0.5f, Car.LaneChangeDur);
			const float Alpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(Car.LaneChangeT, 0.f, 1.f));

			FVector Pos0, Pos1;
			FRotator Rot0, Rot1;
			if (Eval(Car.Path, Car.S, Pos0, Rot0) && Eval(Car.TargetPath, Car.TargetS, Pos1, Rot1))
			{
				Pos = FMath::Lerp(Pos0, Pos1, Alpha);
				// Compute realistic steering yaw into the lane-change S-curve!
				const FVector MergeDelta = Pos - Car.LastPos;
				if (MergeDelta.SizeSquared2D() > 4.f)
				{
					const float MergeYaw = FMath::RadiansToDegrees(FMath::Atan2(MergeDelta.Y, MergeDelta.X));
					Rot = FRotator(FMath::Lerp(Rot0.Pitch, Rot1.Pitch, Alpha), MergeYaw, 0.f);
				}
				else
				{
					Rot = FMath::Lerp(Rot0, Rot1, Alpha);
				}
				bValidPose = true;
			}

			if (Car.LaneChangeT >= 1.f)
			{
				Car.Path = Car.TargetPath;
				Car.S = Car.TargetS;
				Car.bChangingLane = false;
				Car.TargetPath = INDEX_NONE;
				Car.LaneChangeT = 0.f;
			}
		}
		else
		{
			bValidPose = Eval(Car.Path, Car.S, Pos, Rot);
		}

		if (bValidPose)
		{
			Car.LastPos = Pos;
			Car.LastRot = Rot;

			const float PlayerDistSq = bHasPlayer ? FVector::DistSquared(Pos, PlayerLoc) : BIG_NUMBER;
			const int32 PromoteCap = (PlayerDistSq < FMath::Square(kMustPromoteCm)) ? kMaxPromotedNear : kMaxPromotedCars;
			if (PlayerDistSq < PromoteRadSq && ActivePromotedCount < PromoteCap)
			{
				// Make sure we don't spawn a promoted vehicle overlapping an existing live vehicle!
				if (!OverlapsLiveVehicle(Pos, Rot))
				{
					if (PromoteCarToVehicle(idx))
					{
						++ActivePromotedCount;
						Tf[Car.Mesh][Car.Slot] = FTransform(FRotator::ZeroRotator, FVector(0, 0, -100000.f), FVector::ZeroVector);
						continue;
					}
				}
			}

			const bool bVisible = (!bHasPlayer || FVector::DistSquared2D(Pos, PlayerLoc) <= DrawDistSq);
			Tf[Car.Mesh][Car.Slot] = bVisible
				? FTransform(Rot, Pos, FVector::OneVector)
				: FTransform(FRotator::ZeroRotator, FVector(0, 0, -100000.f), FVector::ZeroVector);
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
