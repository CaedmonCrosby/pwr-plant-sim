// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRVehicle.h"
#include "PWRCharacter.h"
#include "PWRSeatedAnimInstance.h"
#include "PWRNPC.h"
#include "PWRTraffic.h"
#include "PWRHUD.h"
#include "PWRWeather.h"
#include "ProceduralMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "Engine/StaticMesh.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif
#include "StaticMeshResources.h"
#include "Rendering/PositionVertexBuffer.h"
#include "Rendering/StaticMeshVertexBuffer.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"
#include "UObject/StrongObjectPtr.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"
#include "Net/UnrealNetwork.h"

static int32 GActiveDebrisCount = 0;

// Pre-loaded & GC-rooted vehicle engine waves so parked cars play instantly with zero async stream-cache delay!
static TMap<FString, TStrongObjectPtr<USoundWave>> GPreloadedEngineWaves;
static bool GEngineAudioPreloaded = false;

static void PreloadVehicleEngineAudioOnce()
{
	if (GEngineAudioPreloaded) return;
	GEngineAudioPreloaded = true;

	static const TCHAR* Packs[4] = { TEXT("eng_i4"), TEXT("eng_v8"), TEXT("eng_sport"), TEXT("eng_ev") };
	for (const TCHAR* Pack : Packs)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			const FString Key = FString::Printf(TEXT("%s_%d"), Pack, i);
			const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Vehicles/%s.%s"), *Key, *Key);
			if (USoundWave* W = LoadObject<USoundWave>(nullptr, *Path))
			{
				W->bLooping = true;
				W->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
				W->OverrideLoadingBehavior(ESoundWaveLoadingBehavior::RetainOnLoad);
				GPreloadedEngineWaves.Add(Key, TStrongObjectPtr<USoundWave>(W));
			}
		}
	}
	if (USoundWave* StarterW = LoadObject<USoundWave>(nullptr, TEXT("/Game/PWRSite/Audio/Vehicles/car_starter.car_starter")))
	{
		StarterW->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
		StarterW->OverrideLoadingBehavior(ESoundWaveLoadingBehavior::RetainOnLoad);
		GPreloadedEngineWaves.Add(TEXT("car_starter"), TStrongObjectPtr<USoundWave>(StarterW));
	}
}

static UMaterialInterface* LoadCarMI(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
}

static UStaticMesh* LoadCarMesh(const FString& Name)
{
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Meshes/%s.%s"), *Name, *Name));
#if WITH_EDITOR
	if (M && M->IsCompiling())
	{
		FStaticMeshCompilingManager::Get().FinishCompilation({ M });
	}
#endif
	return M;
}

// ============================================================================
// APWRCarDebris (Car-part chunks + Volumetric Billowing Smoke/Fire Billboards)
// ============================================================================

APWRCarDebris::APWRCarDebris()
{
	PrimaryActorTick.bCanEverTick = true;
	Comp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DebrisMesh"));
	RootComponent = Comp;
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetCastShadow(false);
}

void APWRCarDebris::InitChunk(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Scale, const FVector& Vel, const FVector& AngVel, float LifeSec, bool bGravity)
{
	if (Mesh) Comp->SetStaticMesh(Mesh);
	if (Mat) Comp->SetMaterial(0, Mat);
	SetActorScale3D(Scale);
	LinVel = Vel;
	RotVel = AngVel;
	Life = MaxLife = LifeSec;
	bBillboard = false;
	bUseGravity = bGravity;
	Comp->SetCastShadow(Scale.GetMax() > 0.28f);
	++GActiveDebrisCount;
}

void APWRCarDebris::InitSmokeBillboard(UMaterialInterface* Mat, float StartScale, float EndScale, const FVector& Vel, float LifeSec, float InPeakFade, bool bIsFire)
{
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane) Comp->SetStaticMesh(Plane);
	if (Mat)
	{
		DynMat = UMaterialInstanceDynamic::Create(Mat, this);
		if (DynMat)
		{
			DynMat->SetScalarParameterValue(TEXT("Fade"), 0.08f);
			Comp->SetMaterial(0, DynMat);
		}
		else
		{
			Comp->SetMaterial(0, Mat);
		}
	}
	Scale0 = StartScale;
	Scale1 = EndScale;
	PeakFade = InPeakFade;
	SetActorScale3D(FVector(StartScale));
	LinVel = Vel;
	RollDeg = FMath::FRandRange(0.f, 360.f);
	RollSpeed = FMath::FRandRange(-42.f, 42.f);
	CurlSeed = FMath::FRandRange(0.f, 100.f);
	Life = MaxLife = LifeSec;
	bBillboard = true;
	bFire = bIsFire;
	bUseGravity = false;
	Comp->SetCastShadow(false);
	++GActiveDebrisCount;
}

void APWRCarDebris::Tick(float Dt)
{
	Super::Tick(Dt);
	Life -= Dt;
	if (Life <= 0.f)
	{
		GActiveDebrisCount = FMath::Max(0, GActiveDebrisCount - 1);
		Destroy();
		return;
	}
	if (bBillboard)
	{
		const float A = 1.f - (Life / FMath::Max(0.01f, MaxLife));
		// Smooth ease-out expansion + wispy curl turbulence + buoyant rise + coastal wind drift
		const float Ease = 1.f - (1.f - A) * (1.f - A);
		const float S = FMath::Lerp(Scale0, Scale1, Ease);
		SetActorScale3D(FVector(S));

		const float T = GetWorld()->GetTimeSeconds() + CurlSeed;
		const FVector Curl(FMath::Sin(T * 2.1f) * 32.f + 22.f, FMath::Cos(T * 1.7f) * 32.f, bFire ? 135.f : 52.f);
		LinVel = FMath::VInterpTo(LinVel, Curl, Dt, bFire ? 2.4f : 1.5f);
		AddActorWorldOffset(LinVel * Dt, false);

		// Smooth fade-in then volumetric dissolve to 0
		if (DynMat)
		{
			const float FadeIn = FMath::Clamp(A / 0.14f, 0.f, 1.f);
			const float FadeOut = FMath::Pow(FMath::Clamp(1.f - (A - 0.18f) / 0.82f, 0.f, 1.f), bFire ? 1.3f : 1.6f);
			DynMat->SetScalarParameterValue(TEXT("Fade"), PeakFade * FadeIn * FadeOut);
		}

		// Face active camera (Plane normal is +Z) + gentle swirling roll
		RollDeg += RollSpeed * Dt;
		if (APlayerCameraManager* CM = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FVector ToCam = (CM->GetCameraLocation() - GetActorLocation()).GetSafeNormal();
			if (!ToCam.IsNearlyZero())
			{
				FQuat BaseQ = FRotationMatrix::MakeFromZ(ToCam).ToQuat();
				FQuat RollQ(ToCam, FMath::DegreesToRadians(RollDeg));
				SetActorRotation(RollQ * BaseQ);
			}
		}
		return;
	}

	// Solid bouncing car-part debris
	if (bUseGravity) LinVel.Z -= 981.f * Dt;
	const FVector Cur = GetActorLocation();
	const FVector Next = Cur + LinVel * Dt;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRDebris), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Cur, Next, ECC_WorldStatic, Q))
	{
		SetActorLocation(Hit.ImpactPoint + Hit.ImpactNormal * 6.f);
		LinVel = FMath::GetReflectionVector(LinVel, Hit.ImpactNormal) * 0.40f;
		LinVel.X *= 0.78f;
		LinVel.Y *= 0.78f;
		RotVel *= 0.62f;
	}
	else
	{
		SetActorLocation(Next);
	}
	AddActorLocalRotation(FRotator(RotVel.Y * Dt, RotVel.Z * Dt, RotVel.X * Dt));
}

// ============================================================================
// Static Helpers
// ============================================================================

bool APWRVehicle::ParseCarMeshName(const FString& MeshName, FString& OutColor, FString& OutKind)
{
	if (MeshName.Contains(TEXT("van")))
	{
		OutColor = TEXT("car_white");
		OutKind = TEXT("van");
		return true;
	}
	FString S = MeshName;
	if (S.StartsWith(TEXT("carb_"))) S = S.Mid(5);
	else if (S.StartsWith(TEXT("cardoor_"))) S = S.Mid(8);
	else if (S.StartsWith(TEXT("car_"))) S = S.Mid(4);

	int32 LastU = INDEX_NONE;
	if (S.FindLastChar(TEXT('_'), LastU) && LastU > 0)
	{
		OutColor = S.Left(LastU);
		OutKind = S.Mid(LastU + 1);
		if (!OutColor.StartsWith(TEXT("car_"))) OutColor = TEXT("car_white");
		return true;
	}
	OutColor = TEXT("car_white");
	OutKind = TEXT("sedan");
	return false;
}

APWRVehicle* APWRVehicle::SpawnDrivableCar(UWorld* World, const FTransform& XF, const FString& InColor, const FString& InKind, const FVector& InitialVel)
{
	if (!World) return nullptr;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APWRVehicle* Car = World->SpawnActor<APWRVehicle>(APWRVehicle::StaticClass(), XF, SP);
	if (!Car) return nullptr;
	Car->ColorName = InColor.IsEmpty() ? TEXT("car_white") : InColor;
	Car->Kind = InKind.IsEmpty() ? TEXT("sedan") : InKind;
	UStaticMesh* BodyMesh = LoadCarMesh(FString::Printf(TEXT("carb_%s_%s"), *Car->ColorName, *Car->Kind));
	if (!BodyMesh) BodyMesh = LoadCarMesh(TEXT("carb_car_white_sedan"));
	if (BodyMesh) Car->Body->SetStaticMesh(BodyMesh);

	Car->ApplyKindTuning();
	UStaticMesh* WMesh = LoadCarMesh(FString::Printf(TEXT("wheel_%s"), *Car->Kind));
	if (!WMesh) WMesh = LoadCarMesh(TEXT("wheel_sedan"));
	Car->ConfigureWheels(Car->WheelFrontX, Car->WheelRearX, Car->WheelTrackY, Car->WheelRadiusCm, WMesh);
	Car->Velocity = InitialVel;
	return Car;
}

// ============================================================================
// Constructor & Tuning
// ============================================================================

APWRVehicle::APWRVehicle()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(45.f);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetSimulatePhysics(false);
	Body->SetCollisionObjectType(ECC_Vehicle);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	// Solid car body! Players CANNOT walk through or push a 1.5-ton parked car!
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCastShadow(true);

	DoorL = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorL"));
	DoorL->SetupAttachment(Body);
	DoorL->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DoorL->SetCastShadow(true);

	SteerWheel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SteerWheel"));
	SteerWheel->SetupAttachment(Body);
	SteerWheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SteerWheel->SetCastShadow(true);

	auto MakeNeedleComp = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* N = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		N->SetupAttachment(Body);
		N->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		N->SetCastShadow(false);
		return N;
	};
	RpmNeedle   = MakeNeedleComp(TEXT("RpmNeedle"));
	SpeedNeedle = MakeNeedleComp(TEXT("SpeedNeedle"));

	CrumpleMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CrumpleMesh"));
	CrumpleMesh->SetupAttachment(Body);
	CrumpleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrumpleMesh->SetVisibility(false);
	CrumpleMesh->SetCastShadow(true);

	auto MakeWheelComp = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* W = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		W->SetupAttachment(Body);
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->SetCastShadow(true);
		return W;
	};
	WheelFL = MakeWheelComp(TEXT("WheelFL"));
	WheelFR = MakeWheelComp(TEXT("WheelFR"));
	WheelRL = MakeWheelComp(TEXT("WheelRL"));
	WheelRR = MakeWheelComp(TEXT("WheelRR"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Body);
	HitBox->SetBoxExtent(FVector(240.f, 96.f, 70.f));
	HitBox->SetRelativeLocation(FVector(0, 0, 72.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision); // Swept bumper math handles pedestrian hits cleanly!

	auto MakeHeadlight = [this](const TCHAR* Name, float Y) -> USpotLightComponent*
	{
		USpotLightComponent* L = CreateDefaultSubobject<USpotLightComponent>(Name);
		L->SetupAttachment(Body);
		L->SetRelativeLocation(FVector(238.f, Y, 72.f));
		L->SetRelativeRotation(FRotator(-6.f, 0.f, 0.f));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(16000.f);
		L->SetAttenuationRadius(7500.f);
		L->SetInnerConeAngle(18.f);
		L->SetOuterConeAngle(44.f);
		L->SetLightColor(FLinearColor(1.0f, 0.96f, 0.88f));
		L->SetCastShadows(false);
		L->MaxDrawDistance = 14000.f;
		L->MaxDistanceFadeRange = 2500.f;
		L->SetVisibility(false);
		return L;
	};
	HeadlightL = MakeHeadlight(TEXT("HeadlightL"), -62.f);
	HeadlightR = MakeHeadlight(TEXT("HeadlightR"), 62.f);

	auto MakeTaillight = [this](const TCHAR* Name, float Y) -> UPointLightComponent*
	{
		UPointLightComponent* L = CreateDefaultSubobject<UPointLightComponent>(Name);
		L->SetupAttachment(Body);
		L->SetRelativeLocation(FVector(-245.f, Y, 78.f));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f);
		L->SetAttenuationRadius(210.f);
		L->SetLightColor(FLinearColor(1.0f, 0.06f, 0.03f));
		L->SetCastShadows(false);
		L->MaxDrawDistance = 7500.f;
		L->MaxDistanceFadeRange = 1500.f;
		return L;
	};
	TaillightL = MakeTaillight(TEXT("TaillightL"), -64.f);
	TaillightR = MakeTaillight(TEXT("TaillightR"), 64.f);

	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(Body);
	FireLight->SetRelativeLocation(FVector(165.f, 0.f, 118.f));
	FireLight->SetIntensityUnits(ELightUnits::Candelas);
	FireLight->SetIntensity(0.f);
	FireLight->SetAttenuationRadius(2200.f);
	FireLight->SetLightColor(FLinearColor(1.0f, 0.40f, 0.06f));
	FireLight->SetCastShadows(false);
	FireLight->MaxDrawDistance = 12000.f;
	FireLight->MaxDistanceFadeRange = 2200.f;

	// Physically plausible soft skylight-bounce & night ambient fill (active ONLY in local 1st-person cabin view!)
	CabinFillLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CabinFillLight"));
	CabinFillLight->SetupAttachment(Body);
	CabinFillLight->SetRelativeLocation(FVector(50.f, 0.f, 134.f));
	CabinFillLight->SetIntensityUnits(ELightUnits::Candelas);
	CabinFillLight->SetIntensity(0.f);
	CabinFillLight->SetAttenuationRadius(240.f);
	CabinFillLight->SetSourceRadius(36.f);
	CabinFillLight->SetSoftSourceRadius(42.f);
	CabinFillLight->SetLightColor(FLinearColor(0.92f, 0.96f, 1.0f));
	CabinFillLight->SetCastShadows(false);
	CabinFillLight->MaxDrawDistance = 1200.f;
	CabinFillLight->MaxDistanceFadeRange = 300.f;
	CabinFillLight->SetVisibility(false);

	DashGlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("DashGlowLight"));
	DashGlowLight->SetupAttachment(Body);
	DashGlowLight->SetRelativeLocation(FVector(76.f, -20.f, 102.f));
	DashGlowLight->SetIntensityUnits(ELightUnits::Candelas);
	DashGlowLight->SetIntensity(0.f);
	DashGlowLight->SetAttenuationRadius(135.f);
	DashGlowLight->SetSourceRadius(16.f);
	DashGlowLight->SetSoftSourceRadius(24.f);
	DashGlowLight->SetLightColor(FLinearColor(0.55f, 0.84f, 1.0f));
	DashGlowLight->SetCastShadows(false);
	DashGlowLight->MaxDrawDistance = 800.f;
	DashGlowLight->MaxDistanceFadeRange = 200.f;
	DashGlowLight->SetVisibility(false);

	EngineAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("EngineAudio"));
	EngineAudio->SetupAttachment(Body);
	EngineAudio->bAutoActivate = false;
	EngineAudio->bAllowSpatialization = true;

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(Body);
	Boom->TargetArmLength = 540.f;
	Boom->bUsePawnControlRotation = true;
	Boom->bEnableCameraLag = true;
	Boom->CameraLagSpeed = 14.f;
	Boom->CameraLagMaxDistance = 85.f;
	Boom->bEnableCameraRotationLag = true;
	Boom->CameraRotationLagSpeed = 11.f;
	Boom->SocketOffset = FVector(0, 0, 128.f);
	Boom->SetRelativeLocation(FVector(0, 0, 76.f));
	Boom->bDoCollisionTest = true;
	Boom->ProbeSize = 16.f;

	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(Boom);
	Cam->FieldOfView = 86.f;
}

FVector APWRVehicle::GetDriverSeatLocalPos() const
{
	if (Kind == TEXT("cart") || bIsElectricCart) return FVector(-14.00f, -29.16f, 82.00f);
	if (Kind == TEXT("pickup"))  return FVector(24.19f, -38.50f, 107.68f);
	if (Kind == TEXT("van"))     return FVector(84.33f, -47.75f, 112.58f);
	if (Kind == TEXT("suv"))     return FVector(12.71f, -41.25f, 98.97f);
	if (Kind == TEXT("hatch"))   return FVector(3.42f,  -29.84f, 72.12f);
	if (Kind == TEXT("compact")) return FVector(-3.77f, -35.10f, 61.14f);
	if (Kind == TEXT("coupe"))   return FVector(3.92f,  -36.46f, 71.40f);
	if (Kind == TEXT("muscle"))  return FVector(1.75f,  -36.32f, 71.73f);
	if (Kind == TEXT("police"))  return FVector(1.75f,  -36.32f, 71.73f);
	return FVector(13.79f, -37.30f, 71.04f); // sedan (Lincoln MKZ 2020)
}

FVector APWRVehicle::GetDriverDoorStandLocalPos() const
{
	const FVector Seat = GetDriverSeatLocalPos();
	return FVector(Seat.X + 8.f, -HullHalfExtents.Y - 62.f, 94.f);
}

int32 APWRVehicle::GetPassengerCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<APWRCharacter>& P : PassengerPawns)
	{
		if (IsValid(P)) ++Count;
	}
	return Count;
}

int32 APWRVehicle::FindFreePassengerSeat() const
{
	const int32 MaxP = GetMaxPassengers();
	for (int32 i = 0; i < MaxP; ++i)
	{
		if (!PassengerPawns.IsValidIndex(i) || !IsValid(PassengerPawns[i]))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

bool APWRVehicle::HasFreePassengerSeat() const
{
	return !bWrecked && FindFreePassengerSeat() != INDEX_NONE;
}

FVector APWRVehicle::GetPassengerSeatLocalPos(int32 SeatIdx) const
{
	const FVector DriverSeat = GetDriverSeatLocalPos();
	// Seat 0: Front-Right passenger (mirror Y)
	if (SeatIdx == 0)
	{
		return FVector(DriverSeat.X, -DriverSeat.Y, DriverSeat.Z);
	}
	// Seat 1: Rear-Left passenger
	const float RearOffsetX = (Kind == TEXT("pickup")) ? -66.f : ((Kind == TEXT("van")) ? -88.f : -76.f);
	if (SeatIdx == 1)
	{
		return FVector(DriverSeat.X + RearOffsetX, DriverSeat.Y, DriverSeat.Z);
	}
	// Seat 2: Rear-Right passenger
	return FVector(DriverSeat.X + RearOffsetX, -DriverSeat.Y, DriverSeat.Z);
}

bool APWRVehicle::IsPassenger(const AActor* Actor) const
{
	if (!Actor) return false;
	for (const TObjectPtr<APWRCharacter>& P : PassengerPawns)
	{
		if (P == Actor) return true;
	}
	return false;
}

bool APWRVehicle::EnterAsPassenger(APWRCharacter* Passenger)
{
	if (!Passenger || bWrecked || IsPassenger(Passenger) || Passenger == DriverPawn) return false;
	const int32 SeatIdx = FindFreePassengerSeat();
	if (SeatIdx == INDEX_NONE) return false;
	if (PassengerPawns.Num() <= SeatIdx)
	{
		PassengerPawns.SetNumZeroed(SeatIdx + 1);
	}
	PassengerPawns[SeatIdx] = Passenger;
	Passenger->EnterPassengerSeat(this, SeatIdx);
	PlayProceduralOneShot(4, 0.85f); // Door close thud
	return true;
}

void APWRVehicle::ExitPassenger(APWRCharacter* Passenger)
{
	if (!Passenger) return;
	int32 FoundIdx = INDEX_NONE;
	for (int32 i = 0; i < PassengerPawns.Num(); ++i)
	{
		if (PassengerPawns[i] == Passenger)
		{
			FoundIdx = i;
			PassengerPawns[i] = nullptr;
			break;
		}
	}
	if (FoundIdx == INDEX_NONE) return;

	FVector ExitLoc;
	FRotator ExitRot;
	// Front-right (0) and Rear-right (2) prefer right side; Rear-left (1) prefers left side
	const bool bPreferRight = (FoundIdx == 0 || FoundIdx == 2);
	ComputeCleanExitTransform(ExitLoc, ExitRot, bPreferRight);
	Passenger->ExitPassengerSeat(ExitLoc, ExitRot, Velocity.Size2D());
	PlayProceduralOneShot(4, 0.85f);
}

void APWRVehicle::ApplyKindTuning()
{
	if (Kind == TEXT("cart") || bIsElectricCart)
	{
		bIsElectricCart = true;
		Kind = TEXT("cart");
		bLocked = false; // Open-cab plant electric utility cart (Tevy CC0 3D cart)
		MassKg = 680.f; EngineForceN = 9200.f; BrakeForceN = 15500.f; MaxSpeedCms = 1280.f; Grip = 1.48f;
		WheelFrontX = 88.56f; WheelRearX = -89.64f; WheelTrackY = 50.76f; WheelRadiusCm = 24.84f;
		HullHalfExtents = FVector(135.0f, 67.0f, 96.1f);
		DoorHingeLocal = FVector(52.f, -66.f, 0.f);
		SteerWheelRelPos  = FVector(42.00f, -29.16f, 96.00f);
		DriverEyeRelPos   = FVector(-30.00f, -29.16f, 144.00f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 0;
	}
	else if (Kind == TEXT("hatch"))
	{
		MassKg = 1240.f; EngineForceN = 19200.f; BrakeForceN = 26000.f; MaxSpeedCms = 6480.f; Grip = 1.40f;
		WheelFrontX = 126.00f; WheelRearX = -138.00f; WheelTrackY = 77.50f; WheelRadiusCm = 31.60f;
		HullHalfExtents = FVector(214.9f, 96.9f, 58.5f);
		DoorHingeLocal = FVector(87.00f, -90.50f, 0.f);
		SteerWheelRelPos  = FVector(39.42f, -29.84f, 94.12f);
		DriverEyeRelPos   = FVector(-8.58f, -29.84f, 116.12f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 4;
	}
	else if (Kind == TEXT("suv"))
	{
		MassKg = 2050.f; EngineForceN = 27500.f; BrakeForceN = 34000.f; MaxSpeedCms = 6100.f; Grip = 1.32f;
		WheelFrontX = 160.10f; WheelRearX = -135.01f; WheelTrackY = 82.62f; WheelRadiusCm = 40.14f;
		HullHalfExtents = FVector(279.4f, 114.6f, 81.5f);
		DoorHingeLocal = FVector(102.81f, -94.65f, 0.f);
		SteerWheelRelPos  = FVector(56.71f, -41.25f, 118.97f);
		DriverEyeRelPos   = FVector(0.71f,  -41.25f, 142.97f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 6;
	}
	else if (Kind == TEXT("pickup"))
	{
		MassKg = 2400.f; EngineForceN = 32000.f; BrakeForceN = 38000.f; MaxSpeedCms = 5950.f; Grip = 1.30f;
		WheelFrontX = 165.99f; WheelRearX = -158.00f; WheelTrackY = 82.07f; WheelRadiusCm = 38.99f;
		HullHalfExtents = FVector(265.6f, 102.7f, 72.8f);
		DoorHingeLocal = FVector(92.90f, -90.80f, 0.f);
		SteerWheelRelPos  = FVector(58.19f, -38.50f, 129.68f);
		DriverEyeRelPos   = FVector(12.19f, -38.50f, 151.68f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 8; // Deep V8 rumble!
	}
	else if (Kind == TEXT("van"))
	{
		MassKg = 2200.f; EngineForceN = 23000.f; BrakeForceN = 32000.f; MaxSpeedCms = 5150.f; Grip = 1.24f;
		WheelFrontX = 173.91f; WheelRearX = -155.63f; WheelTrackY = 75.39f; WheelRadiusCm = 33.44f;
		HullHalfExtents = FVector(296.5f, 108.2f, 102.7f);
		DoorHingeLocal = FVector(151.44f, -86.07f, 0.f);
		SteerWheelRelPos  = FVector(124.33f, -47.75f, 126.58f);
		DriverEyeRelPos   = FVector(72.33f,  -47.75f, 156.58f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 6;
	}
	else if (Kind == TEXT("coupe")) // Sleek 2-door GT Sports Coupe (Mercedes C-Class Coupe 2020)
	{
		MassKg = 1420.f; EngineForceN = 29500.f; BrakeForceN = 36000.f; MaxSpeedCms = 7550.f; Grip = 1.62f;
		WheelFrontX = 151.51f; WheelRearX = -126.08f; WheelTrackY = 78.59f; WheelRadiusCm = 33.69f;
		HullHalfExtents = FVector(233.2f, 99.6f, 58.1f);
		DoorHingeLocal = FVector(86.15f, -82.08f, 0.f);
		SteerWheelRelPos  = FVector(45.92f, -36.46f, 90.40f);
		DriverEyeRelPos   = FVector(-8.08f, -36.46f, 115.40f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 6;
	}
	else if (Kind == TEXT("muscle")) // Classic V8 Muscle Car (Dodge Charger 2020)
	{
		MassKg = 1740.f; EngineForceN = 33500.f; BrakeForceN = 33000.f; MaxSpeedCms = 7100.f; Grip = 1.38f;
		WheelFrontX = 154.65f; WheelRearX = -137.56f; WheelTrackY = 77.95f; WheelRadiusCm = 33.56f;
		HullHalfExtents = FVector(251.0f, 99.5f, 61.4f);
		DoorHingeLocal = FVector(93.19f, -89.61f, 0.f);
		SteerWheelRelPos  = FVector(41.75f, -36.32f, 97.73f);
		DriverEyeRelPos   = FVector(-10.25f, -36.32f, 115.73f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 8;
	}
	else if (Kind == TEXT("police")) // Plant Security / Police Interceptor V8 Cruiser (Dodge Charger Police 2020)
	{
		MassKg = 1980.f; EngineForceN = 34000.f; BrakeForceN = 38000.f; MaxSpeedCms = 7200.f; Grip = 1.50f;
		WheelFrontX = 154.65f; WheelRearX = -137.56f; WheelTrackY = 77.95f; WheelRadiusCm = 33.56f;
		HullHalfExtents = FVector(262.2f, 100.0f, 65.5f);
		DoorHingeLocal = FVector(93.19f, -89.61f, 0.f);
		SteerWheelRelPos  = FVector(41.75f, -36.32f, 97.73f);
		DriverEyeRelPos   = FVector(-10.25f, -36.32f, 115.73f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 8;
	}
	else if (Kind == TEXT("compact")) // Nimble modern urban compact hatch (Mini Cooper S 2021)
	{
		MassKg = 1080.f; EngineForceN = 17500.f; BrakeForceN = 24500.f; MaxSpeedCms = 5900.f; Grip = 1.46f;
		WheelFrontX = 120.53f; WheelRearX = -144.34f; WheelTrackY = 79.01f; WheelRadiusCm = 32.70f;
		HullHalfExtents = FVector(227.7f, 108.6f, 71.0f);
		DoorHingeLocal = FVector(66.42f, -89.73f, 0.f);
		SteerWheelRelPos  = FVector(30.23f, -35.10f, 89.14f);
		DriverEyeRelPos   = FVector(-15.77f, -35.10f, 105.14f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 4;
	}
	else // sedan (Lincoln MKZ 2020)
	{
		MassKg = 1480.f; EngineForceN = 23500.f; BrakeForceN = 30000.f; MaxSpeedCms = 6850.f; Grip = 1.40f;
		WheelFrontX = 147.18f; WheelRearX = -138.86f; WheelTrackY = 79.65f; WheelRadiusCm = 35.95f;
		HullHalfExtents = FVector(244.6f, 101.9f, 61.0f);
		DoorHingeLocal = FVector(95.95f, -87.41f, 0.f);
		SteerWheelRelPos  = FVector(55.79f, -37.30f, 91.04f);
		DriverEyeRelPos   = FVector(1.79f,  -37.30f, 115.04f);
		TachNeedleRelPos  = FVector::ZeroVector;
		SpeedNeedleRelPos = FVector::ZeroVector;
		NumCylinders = 4;
	}

	// Equilibrium spring stiffness (UE kg*cm/s^2) with 0.72 near-critical damping ratio (buttery smooth, zero bounce!)
	SpringK = (MassKg * 981.f) / (4.f * 0.25f);
	const float RestL = bIsElectricCart ? 14.f : ((Kind == TEXT("suv") || Kind == TEXT("pickup")) ? 28.f : 22.f);
	DamperC = 2.f * 0.72f * FMath::Sqrt((SpringK / RestL) * (MassKg * 0.25f));

	if (DoorL)
	{
		if (bIsElectricCart)
		{
			DoorL->SetVisibility(false);
		}
		else
		{
			UStaticMesh* DMesh = LoadCarMesh(FString::Printf(TEXT("cardoor_%s_%s"), *ColorName, *Kind));
			if (!DMesh) DMesh = LoadCarMesh(FString::Printf(TEXT("cardoor_car_white_%s"), *Kind));
			if (!DMesh) DMesh = LoadCarMesh(TEXT("cardoor_car_white_sedan"));
			if (DMesh) DoorL->SetStaticMesh(DMesh);
			DoorL->SetRelativeLocation(DoorHingeLocal);
			DoorL->SetRelativeRotation(FRotator(0.f, DoorAngleDeg, 0.f));
			DoorL->SetVisibility(!bDoorDetached);
		}
	}
	if (SteerWheel)
	{
		UStaticMesh* SWMesh = SteerWheelMeshAsset;
		if (!SWMesh) SWMesh = LoadCarMesh(FString::Printf(TEXT("steerwheel_%s"), *Kind));
		if (!SWMesh) SWMesh = LoadCarMesh(TEXT("steerwheel_sedan"));
		if (SWMesh)
		{
			SteerWheel->SetStaticMesh(SWMesh);
			SteerWheel->SetRelativeLocation(SteerWheelRelPos);
			SteerWheel->SetRelativeRotation(FRotator(bIsElectricCart ? -53.13f : -18.f, 0.f, 0.f));
			SteerWheel->SetVisibility(true);
		}
	}
	if (RpmNeedle && SpeedNeedle)
	{
		if (bIsElectricCart || TachNeedleRelPos.IsNearlyZero())
		{
			RpmNeedle->SetVisibility(false);
			SpeedNeedle->SetVisibility(false);
		}
		else if (UStaticMesh* NMesh = LoadCarMesh(TEXT("gauge_needle")))
		{
			RpmNeedle->SetStaticMesh(NMesh);
			RpmNeedle->SetRelativeLocation(TachNeedleRelPos);
			RpmNeedle->SetRelativeRotation(FRotator(0.f, 0.f, -130.f));
			RpmNeedle->SetVisibility(true);

			SpeedNeedle->SetStaticMesh(NMesh);
			SpeedNeedle->SetRelativeLocation(SpeedNeedleRelPos);
			SpeedNeedle->SetRelativeRotation(FRotator(0.f, 0.f, -130.f));
			SpeedNeedle->SetVisibility(true);
		}
	}
	if (CabinFillLight)
	{
		CabinFillLight->SetRelativeLocation(FVector(DriverEyeRelPos.X + 28.f, 0.f, DriverEyeRelPos.Z + 10.f));
	}
	if (DashGlowLight)
	{
		DashGlowLight->SetRelativeLocation(SteerWheelRelPos + FVector(10.f, 20.f, 8.f));
	}
	if (HeadlightL && HeadlightR)
	{
		HeadlightL->SetRelativeLocation(FVector(HullHalfExtents.X - 4.f, -HullHalfExtents.Y * 0.65f, bIsElectricCart ? 60.f : 74.f));
		HeadlightR->SetRelativeLocation(FVector(HullHalfExtents.X - 4.f, HullHalfExtents.Y * 0.65f, bIsElectricCart ? 60.f : 74.f));
	}
	if (TaillightL && TaillightR)
	{
		TaillightL->SetRelativeLocation(FVector(-HullHalfExtents.X - 6.f, -HullHalfExtents.Y * 0.68f, bIsElectricCart ? 62.f : 78.f));
		TaillightR->SetRelativeLocation(FVector(-HullHalfExtents.X - 6.f, HullHalfExtents.Y * 0.68f, bIsElectricCart ? 62.f : 78.f));
	}
}

void APWRVehicle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRVehicle, DriverPawn);
	DOREPLIFETIME(APWRVehicle, PassengerPawns);
	DOREPLIFETIME(APWRVehicle, CurrentGear);
	DOREPLIFETIME(APWRVehicle, EngineRPM);
	DOREPLIFETIME(APWRVehicle, EngineHealth);
	DOREPLIFETIME(APWRVehicle, BodyHealth);
	DOREPLIFETIME(APWRVehicle, bOnFire);
	DOREPLIFETIME(APWRVehicle, bWrecked);
	DOREPLIFETIME(APWRVehicle, bHeadlightsOn);
	DOREPLIFETIME(APWRVehicle, bBraking);
	DOREPLIFETIME(APWRVehicle, bHandbraking);
	DOREPLIFETIME(APWRVehicle, ActionState);
	DOREPLIFETIME(APWRVehicle, DoorTargetDeg);
	DOREPLIFETIME(APWRVehicle, Velocity);
	DOREPLIFETIME(APWRVehicle, CurrentSteerVisual);
}

void APWRVehicle::OnRep_Headlights()
{
	if (HeadlightL) HeadlightL->SetVisibility(bHeadlightsOn && !bWrecked && !bHeadlightBrokenL);
	if (HeadlightR) HeadlightR->SetVisibility(bHeadlightsOn && !bWrecked && !bHeadlightBrokenR);
}

void APWRVehicle::ServerSetVehicleInput_Implementation(float InThrottle, float InSteer, float InHandbrake)
{
	ThrottleIn = FMath::Clamp(InThrottle, -1.f, 1.f);
	SteerIn = FMath::Clamp(InSteer, -1.f, 1.f);
	HandbrakeIn = FMath::Clamp(InHandbrake, 0.f, 1.f);
}

void APWRVehicle::ServerToggleHeadlights_Implementation()
{
	bHeadlightsOn = !bHeadlightsOn;
	OnRep_Headlights();
}

void APWRVehicle::ServerHonkHorn_Implementation()
{
	MulticastPlayHorn();
	APWRNPC::BroadcastWorldEvent(GetWorld(), GetActorLocation(), 1400.f, 3, this);
}

void APWRVehicle::MulticastPlayHorn_Implementation()
{
	PlayProceduralOneShot(1, 1.f);
}

void APWRVehicle::ServerFlipVehicle_Implementation()
{
	OnFlipPressed();
}

void APWRVehicle::ServerExitVehicle_Implementation()
{
	if (ActionState == EPWRCarAction::None) Exit();
}

void APWRVehicle::BeginPlay()
{
	Super::BeginPlay();
	PreloadVehicleEngineAudioOnce();
	RngState = 2463534242u ^ GetTypeHash(GetName());
	bLocked = ((RngState % 100) < 48); // ~48% of parked cars are locked -> break-in window smash!

	if (Body && Body->GetStaticMesh())
	{
		FString ParsedColor, ParsedKind;
		if (ParseCarMeshName(Body->GetStaticMesh()->GetName(), ParsedColor, ParsedKind))
		{
			ColorName = ParsedColor;
			if (Kind.IsEmpty()) Kind = ParsedKind;
		}
	}
	ApplyKindTuning();
	UStaticMesh* WMesh = WheelMeshAsset;
	if (!WMesh) WMesh = LoadCarMesh(FString::Printf(TEXT("wheel_%s"), *Kind));
	if (!WMesh) WMesh = LoadCarMesh(TEXT("wheel_sedan"));
	ConfigureWheels(WheelFrontX, WheelRearX, WheelTrackY, WheelRadiusCm, WMesh);

	if (AIPath.Num() >= 2)
	{
		AI_Cum.SetNum(AIPath.Num());
		AI_Cum[0] = 0.f;
		for (int32 i = 1; i < AIPath.Num(); ++i)
		{
			AI_Cum[i] = AI_Cum[i - 1] + FVector::Dist(AIPath[i - 1], AIPath[i]);
		}
		AI_Len = AI_Cum.Last() + FVector::Dist(AIPath.Last(), AIPath[0]);
		float BestDist = FLT_MAX;
		for (int32 i = 0; i < AIPath.Num(); ++i)
		{
			const float D = FVector::Dist2D(GetActorLocation(), AIPath[i]);
			if (D < BestDist) { BestDist = D; AI_S = AI_Cum[i]; }
		}
		bAIDrive = true;
		bHasNPCDriver = true;
		AISpeed = bIsElectricCart ? FMath::Clamp(AISpeed, 360.f, 540.f) : FMath::Max(AISpeed, 850.f);
		if (bIsElectricCart) bWorkStopDuty = true;
		if (HasAuthority())
		{
			EnsureNPCDriver();
		}
	}
}

void APWRVehicle::ConfigureWheels(float FrontX, float RearX, float TrackY, float RadiusCm, UStaticMesh* WheelMesh)
{
	WheelFrontX = FrontX;
	WheelRearX = RearX;
	WheelTrackY = TrackY;
	WheelRadiusCm = RadiusCm;
	WheelMeshAsset = WheelMesh;
	Wheels.Reset();

	const FVector Offs[4] = {
		FVector(FrontX, -TrackY, RadiusCm), // FL
		FVector(FrontX,  TrackY, RadiusCm), // FR
		FVector(RearX,  -TrackY, RadiusCm), // RL
		FVector(RearX,   TrackY, RadiusCm), // RR
	};
	UStaticMeshComponent* Comps[4] = {WheelFL, WheelFR, WheelRL, WheelRR};
	const bool Steer[4] = {true, true, false, false};

	for (int32 i = 0; i < 4; ++i)
	{
		FPWRWheel W;
		W.LocalOffset = Offs[i];
		W.Radius = RadiusCm;
		W.RestLength = bIsElectricCart ? 14.f : ((Kind == TEXT("suv") || Kind == TEXT("pickup")) ? 28.f : 22.f);
		W.LastLen = W.RestLength * 0.75f;
		W.VisualLen = W.LastLen;
		W.bSteerable = Steer[i];
		W.bDriven = true;
		W.Mesh = Comps[i];
		if (Comps[i])
		{
			if (WheelMesh) Comps[i]->SetStaticMesh(WheelMesh);
			Comps[i]->SetRelativeLocation(Offs[i]);
			Comps[i]->SetRelativeRotation(FRotator(0.f, (Offs[i].Y > 0.f) ? 180.f : 0.f, 0.f));
			Comps[i]->SetVisibility(true);
		}
		Wheels.Add(W);
	}
}

void APWRVehicle::EnsureNPCDriver()
{
	if (SeatedNPCDriver || DriverPawn || bWrecked) return;
	UWorld* W = GetWorld();
	if (!W) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APWRNPC* N = W->SpawnActor<APWRNPC>(APWRNPC::StaticClass(), GetActorTransform().TransformPosition(GetDriverSeatLocalPos()), GetActorRotation(), SP);
	if (N)
	{
		static const TCHAR* Names[] = {TEXT("Carlos"), TEXT("Devon"), TEXT("Maya"), TEXT("Trevor"), TEXT("Sonia"), TEXT("Greg"), TEXT("Elena"), TEXT("Marcus")};
		N->PersonName = Names[FMath::RandHelper(8)];
		N->JobRole = bIsElectricCart
			? ((FMath::RandHelper(2) == 0) ? EPWRRole::FieldOperator : EPWRRole::Maintenance)
			: ((FMath::RandHelper(3) == 0) ? EPWRRole::FieldOperator : EPWRRole::Engineer);
		N->SetSeatedInVehicle(this);
		SeatedNPCDriver = N;
		bHasNPCDriver = true;
	}
}

// ============================================================================
// Input
// ============================================================================

void APWRVehicle::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	if (UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(Input))
	{
		auto Neg = [this]()
		{
			UInputModifierNegate* N = NewObject<UInputModifierNegate>(this);
			N->bX = N->bY = N->bZ = true;
			return N;
		};
		auto MakeAxis = [this](EInputActionValueType Type)
		{
			UInputAction* A = NewObject<UInputAction>(this);
			A->ValueType = Type;
			return A;
		};

		UInputAction* Throttle = MakeAxis(EInputActionValueType::Axis1D);
		UInputAction* Steer = MakeAxis(EInputActionValueType::Axis1D);
		UInputAction* Handbrake = MakeAxis(EInputActionValueType::Axis1D);
		UInputAction* Look = MakeAxis(EInputActionValueType::Axis2D);
		UInputAction* ExitA = MakeAxis(EInputActionValueType::Boolean);
		UInputAction* HornA = MakeAxis(EInputActionValueType::Boolean);
		UInputAction* LightsA = MakeAxis(EInputActionValueType::Boolean);
		UInputAction* CamA = MakeAxis(EInputActionValueType::Boolean);
		UInputAction* FlipA = MakeAxis(EInputActionValueType::Boolean);
		UInputAction* PauseA = MakeAxis(EInputActionValueType::Boolean);
		PauseA->bTriggerWhenPaused = true;

		VehicleIMC = NewObject<UInputMappingContext>(this);
		VehicleIMC->MapKey(Throttle, EKeys::W);
		VehicleIMC->MapKey(Throttle, EKeys::S).Modifiers.Add(Neg());
		VehicleIMC->MapKey(Steer, EKeys::D);
		VehicleIMC->MapKey(Steer, EKeys::A).Modifiers.Add(Neg());
		VehicleIMC->MapKey(Handbrake, EKeys::SpaceBar);
		VehicleIMC->MapKey(Look, EKeys::Mouse2D);
		VehicleIMC->MapKey(ExitA, EKeys::E);
		VehicleIMC->MapKey(HornA, EKeys::H);
		VehicleIMC->MapKey(LightsA, EKeys::L);
		VehicleIMC->MapKey(CamA, EKeys::V);
		VehicleIMC->MapKey(FlipA, EKeys::R);
		VehicleIMC->MapKey(PauseA, EKeys::Escape);
		VehicleIMC->MapKey(PauseA, EKeys::Tab);
		VehicleIMC->MapKey(PauseA, EKeys::P);

		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (PC->IsLocalController())
			{
				if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
				{
					Sub->AddMappingContext(VehicleIMC, 2);
				}
			}
		}
		E->BindAction(Throttle, ETriggerEvent::Triggered, this, &APWRVehicle::OnThrottle);
		E->BindAction(Throttle, ETriggerEvent::Completed, this, &APWRVehicle::OnThrottle);
		E->BindAction(Throttle, ETriggerEvent::Canceled, this, &APWRVehicle::OnThrottle);
		E->BindAction(Steer, ETriggerEvent::Triggered, this, &APWRVehicle::OnSteer);
		E->BindAction(Steer, ETriggerEvent::Completed, this, &APWRVehicle::OnSteer);
		E->BindAction(Steer, ETriggerEvent::Canceled, this, &APWRVehicle::OnSteer);
		E->BindAction(Handbrake, ETriggerEvent::Triggered, this, &APWRVehicle::OnBrake);
		E->BindAction(Handbrake, ETriggerEvent::Completed, this, &APWRVehicle::OnBrake);
		E->BindAction(Handbrake, ETriggerEvent::Canceled, this, &APWRVehicle::OnBrake);
		E->BindAction(Look, ETriggerEvent::Triggered, this, &APWRVehicle::OnLook);
		E->BindAction(ExitA, ETriggerEvent::Started, this, &APWRVehicle::OnExitPressed);
		E->BindAction(HornA, ETriggerEvent::Started, this, &APWRVehicle::OnHornPressed);
		E->BindAction(LightsA, ETriggerEvent::Started, this, &APWRVehicle::OnLightsPressed);
		E->BindAction(CamA, ETriggerEvent::Started, this, &APWRVehicle::OnCamPressed);
		E->BindAction(FlipA, ETriggerEvent::Started, this, &APWRVehicle::OnFlipPressed);
		E->BindAction(PauseA, ETriggerEvent::Started, this, &APWRVehicle::OnPausePressed);
	}
}

void APWRVehicle::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (VehicleIMC)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (PC->IsLocalController())
			{
				if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
				{
					Sub->AddMappingContext(VehicleIMC, 2);
				}
			}
		}
	}
}

void APWRVehicle::OnThrottle(const FInputActionValue& V)
{
	ThrottleIn = V.Get<float>();
	if (!HasAuthority()) ServerSetVehicleInput(ThrottleIn, SteerIn, HandbrakeIn);
}
void APWRVehicle::OnSteer(const FInputActionValue& V)
{
	SteerIn = V.Get<float>();
	if (!HasAuthority()) ServerSetVehicleInput(ThrottleIn, SteerIn, HandbrakeIn);
}
void APWRVehicle::OnBrake(const FInputActionValue& V)
{
	HandbrakeIn = V.Get<float>();
	if (!HasAuthority()) ServerSetVehicleInput(ThrottleIn, SteerIn, HandbrakeIn);
}
void APWRVehicle::OnLook(const FInputActionValue& V)
{
	const FVector2D D = V.Get<FVector2D>();
	if (D.SizeSquared() > 0.001f)
	{
		if (CamMode == 2)
		{
			// Smooth 1st-person cabin free-look (check side mirrors, gauges, shifter, headliner & door cards!)
			bCabinPreviewHold = false;
			CabinLookYaw   = FMath::Clamp(CabinLookYaw + D.X * 1.35f, -125.f, 125.f);
			CabinLookPitch = FMath::Clamp(CabinLookPitch + D.Y * 1.05f, -34.f, 32.f);
		}
		else
		{
			AddControllerYawInput(D.X * 0.65f);
			AddControllerPitchInput(-D.Y * 0.55f);
		}
		CamIdleTimer = 0.f;
	}
}

void APWRVehicle::OnPausePressed()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
		{
			HUD->TogglePauseMenu();
		}
	}
}

void APWRVehicle::OnExitPressed()
{
	if (!HasAuthority())
	{
		ServerExitVehicle();
		return;
	}
	if (ActionState == EPWRCarAction::None) Exit();
}

void APWRVehicle::OnHornPressed()
{
	if (!HasAuthority())
	{
		ServerHonkHorn();
		return;
	}
	MulticastPlayHorn();
	APWRNPC::BroadcastWorldEvent(GetWorld(), GetActorLocation(), 1400.f, 3, this);
}

void APWRVehicle::OnLightsPressed()
{
	if (!HasAuthority())
	{
		ServerToggleHeadlights();
		return;
	}
	bHeadlightsOn = !bHeadlightsOn;
	OnRep_Headlights();
}

void APWRVehicle::OnCamPressed()
{
	CamMode = (CamMode + 1) % 3;
	if (CamMode == 0)
	{
		Boom->bUsePawnControlRotation = true;
		Boom->bEnableCameraLag = true;
		Boom->bEnableCameraRotationLag = true;
		Boom->bDoCollisionTest = true;
		Boom->TargetArmLength = bIsElectricCart ? 390.f : 540.f;
		Boom->SocketOffset = FVector(0, 0, bIsElectricCart ? 105.f : 128.f);
		Boom->SetRelativeLocation(FVector(0, 0, 76.f));
		Boom->SetRelativeRotation(FRotator::ZeroRotator);
		if (Cam) Cam->SetRelativeRotation(FRotator::ZeroRotator);
		if (DriverPawn) DriverPawn->SetActorHiddenInGame(false);
	}
	else if (CamMode == 1)
	{
		Boom->bUsePawnControlRotation = true;
		Boom->bEnableCameraLag = true;
		Boom->bEnableCameraRotationLag = true;
		Boom->bDoCollisionTest = true;
		Boom->TargetArmLength = bIsElectricCart ? 560.f : 760.f;
		Boom->SocketOffset = FVector(0, 0, 165.f);
		Boom->SetRelativeLocation(FVector(0, 0, 86.f));
		Boom->SetRelativeRotation(FRotator::ZeroRotator);
		if (Cam) Cam->SetRelativeRotation(FRotator::ZeroRotator);
		if (DriverPawn) DriverPawn->SetActorHiddenInGame(false);
	}
	else // True 1st-person driver cabin interior view (dashboard, live rotating steering wheel, windshield & free-look!)
	{
		Boom->bUsePawnControlRotation = false;
		Boom->bEnableCameraLag = false;
		Boom->bEnableCameraRotationLag = false;
		Boom->bDoCollisionTest = false;
		Boom->TargetArmLength = 0.f;
		Boom->SocketOffset = FVector::ZeroVector;
		Boom->SetRelativeLocation(DriverEyeRelPos);
		Boom->SetRelativeRotation(FRotator::ZeroRotator);
		CabinLookYaw = 0.f;
		CabinLookPitch = -2.f;
		bCabinPreviewHold = false;
		if (DriverPawn) DriverPawn->SetActorHiddenInGame(true);
	}
}

void APWRVehicle::PWRCam(int32 First)
{
	// Force 1st-person cabin (2) or 3rd-person close chase (0) cleanly
	CamMode = (First != 0) ? 1 : 2;
	OnCamPressed();
}

void APWRVehicle::PWRLook(float Yaw, float Pitch)
{
	if (CamMode == 2)
	{
		CabinLookYaw = Yaw;
		CabinLookPitch = Pitch;
	}
	else if (Controller)
	{
		Controller->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
		CamIdleTimer = 0.f;
	}
}

void APWRVehicle::EnterCabinImmediate(APawn* Driver, float LookYawDeg, float LookPitchDeg, float PreviewRpm, float PreviewMph)
{
	if (!Driver || bWrecked) return;
	DriverPawn = Driver;
	bAIDrive = false;
	bTrafficPromoted = false;
	ActionState = EPWRCarAction::None;
	DoorAngleDeg = 0.f;
	DoorTargetDeg = 0.f;
	if (DoorL) DoorL->SetRelativeRotation(FRotator::ZeroRotator);

	if (AController* C = Driver->GetController())
	{
		C->Possess(this);
	}
	SeatDriverVisibly(Driver);
	StartEngineAudio(false);

	// Enter 1st-person cabin camera with requested look angle & optional needle sweep preview
	CamMode = 2;
	if (Boom)
	{
		Boom->bUsePawnControlRotation = false;
		Boom->bEnableCameraLag = false;
		Boom->bEnableCameraRotationLag = false;
		Boom->bDoCollisionTest = false;
		Boom->TargetArmLength = 0.f;
		Boom->SocketOffset = FVector::ZeroVector;
		Boom->SetRelativeLocation(DriverEyeRelPos);
		Boom->SetRelativeRotation(FRotator::ZeroRotator);
	}
	CabinLookYaw = FMath::Clamp(LookYawDeg, -125.f, 125.f);
	CabinLookPitch = FMath::Clamp(LookPitchDeg, -38.f, 34.f);
	bCabinPreviewHold = true;
	PreviewNeedleRpm = PreviewRpm;
	PreviewNeedleMph = PreviewMph;
	if (DriverPawn) DriverPawn->SetActorHiddenInGame(true);
	if (Cam)
	{
		Cam->SetFieldOfView(78.f);
		Cam->SetRelativeRotation(FRotator(CabinLookPitch, CabinLookYaw, 0.f));
	}
	// Automatically turn on headlights & interior night backlighting when dark!
	if (APWRWeather* W = Cast<APWRWeather>(UGameplayStatics::GetActorOfClass(GetWorld(), APWRWeather::StaticClass())))
	{
		if (W->TimeOfDay < 6.5f || W->TimeOfDay > 18.2f)
		{
			bHeadlightsOn = true;
			OnRep_Headlights();
		}
	}
	TickCockpitVisuals(0.1f);
}

void APWRVehicle::OnFlipPressed()
{
	if (!HasAuthority())
	{
		ServerFlipVehicle();
		return;
	}
	const FVector Up = GetActorUpVector();
	if (Up.Z < 0.65f || Velocity.Size2D() < 150.f)
	{
		FRotator R = GetActorRotation();
		R.Pitch = 0.f;
		R.Roll = 0.f;
		SetActorLocationAndRotation(GetActorLocation() + FVector(0, 0, 70.f), R, false);
		AngularVel = FVector::ZeroVector;
		Velocity = FVector::ZeroVector;
		UpsideDownTimer = 0.f;
	}
}

// ============================================================================
// Visible Multi-Stage GTA Break-In, Hijack (Rip Driver Out!) & Exact Exit
// ============================================================================

void APWRVehicle::StopAllEngineAudio()
{
	if (EngineAudio && EngineAudio->IsPlaying()) EngineAudio->Stop();
	if (StarterAudio && StarterAudio->IsPlaying()) StarterAudio->Stop();
	for (UAudioComponent* Layer : RealEngineLayers)
	{
		if (Layer && Layer->IsPlaying()) Layer->Stop();
	}
}

bool APWRVehicle::IsEngineAudioPlaying() const
{
	if (EngineAudio && EngineAudio->IsPlaying()) return true;
	for (const UAudioComponent* Layer : RealEngineLayers)
	{
		if (Layer && Layer->IsPlaying()) return true;
	}
	return false;
}

void APWRVehicle::StartEngineAudio(bool bWithStarterCrank)
{
	if (bWrecked) return;
	PreloadVehicleEngineAudioOnce();
	if (bWithStarterCrank)
	{
		StarterTimer = bIsElectricCart ? 0.20f : 0.55f;
	}

	// Real-world recorded 4-layer octave-locked RPM engine audio (distinct I4 / V8 / Sport / EV packs!)
	{
		if (RealEngineLayers.Num() == 0)
		{
			FString PackPrefix = TEXT("eng_i4");
			if (bIsElectricCart || Kind == TEXT("cart")) PackPrefix = TEXT("eng_ev");
			else if (Kind == TEXT("coupe")) PackPrefix = TEXT("eng_sport");
			else if (Kind == TEXT("muscle") || Kind == TEXT("pickup") || Kind == TEXT("police") || NumCylinders >= 8) PackPrefix = TEXT("eng_v8");

			bool bAllLoaded = true;
			TArray<USoundWave*> Waves;
			Waves.Reserve(4);
			for (int32 i = 0; i < 4; ++i)
			{
				const FString Key = FString::Printf(TEXT("%s_%d"), *PackPrefix, i);
				USoundWave* W = nullptr;
				if (TStrongObjectPtr<USoundWave>* Found = GPreloadedEngineWaves.Find(Key))
				{
					W = Found->Get();
				}
				if (!W)
				{
					const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Vehicles/%s.%s"), *Key, *Key);
					W = LoadObject<USoundWave>(nullptr, *Path);
				}
				if (!W) { bAllLoaded = false; break; }
				W->bLooping = true;
				W->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
				W->OverrideLoadingBehavior(ESoundWaveLoadingBehavior::RetainOnLoad);
				Waves.Add(W);
			}
			if (bAllLoaded)
			{
				for (int32 i = 0; i < 4; ++i)
				{
					UAudioComponent* Comp = NewObject<UAudioComponent>(this);
					Comp->bAutoActivate = false;
					Comp->bAllowSpatialization = false; // Full stereo clarity for driver/passengers
					Comp->bOverridePriority = true;
					Comp->Priority = 100.f;             // Never culled/delayed by ambient plant or NPC audio voices
					Comp->bAlwaysPlay = true;           // Keep voice active even at low idle/crossfade gains
					Comp->SetSound(Waves[i]);
					Comp->SetLowPassFilterEnabled(true);
					Comp->SetLowPassFilterFrequency(2400.f);
					Comp->RegisterComponent();
					Comp->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
					RealEngineLayers.Add(Comp);
				}
			}
		}

		if (RealEngineLayers.Num() == 4)
		{
			for (int32 i = 0; i < 4; ++i)
			{
				if (RealEngineLayers[i])
				{
					RealEngineLayers[i]->SetVolumeMultiplier(i == 0 ? 0.56f : 0.02f);
					RealEngineLayers[i]->SetPitchMultiplier(1.0f);
					if (RealEngineLayers[i]->GetPlayState() != EAudioComponentPlayState::Playing)
					{
						RealEngineLayers[i]->Play();
					}
				}
			}
			if (bWithStarterCrank && !bIsElectricCart)
			{
				if (!StarterAudio)
				{
					USoundWave* StarterWave = nullptr;
					if (TStrongObjectPtr<USoundWave>* Found = GPreloadedEngineWaves.Find(TEXT("car_starter")))
					{
						StarterWave = Found->Get();
					}
					if (!StarterWave)
					{
						StarterWave = LoadObject<USoundWave>(nullptr, TEXT("/Game/PWRSite/Audio/Vehicles/car_starter.car_starter"));
					}
					if (StarterWave)
					{
						StarterWave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
						StarterWave->OverrideLoadingBehavior(ESoundWaveLoadingBehavior::RetainOnLoad);
						StarterAudio = NewObject<UAudioComponent>(this);
						StarterAudio->bAutoActivate = false;
						StarterAudio->bAllowSpatialization = false;
						StarterAudio->bOverridePriority = true;
						StarterAudio->Priority = 100.f;
						StarterAudio->bAlwaysPlay = true;
						StarterAudio->SetSound(StarterWave);
						StarterAudio->RegisterComponent();
						StarterAudio->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
					}
				}
				if (StarterAudio)
				{
					StarterAudio->SetVolumeMultiplier(1.0f);
					StarterAudio->Play();
				}
			}
			return;
		}
	}

	// Electric utility cart (or fallback if real engine assets unavailable)
	if (!EngineWave)
	{
		EngineWave = NewObject<USoundWaveProcedural>(this);
		EngineWave->SetSampleRate(22050);
		EngineWave->NumChannels = 1;
		EngineWave->Duration = INDEFINITELY_LOOPING_DURATION;
		EngineWave->SoundGroup = SOUNDGROUP_Default;
		EngineWave->bLooping = false;
	}
	if (EngineAudio && !EngineAudio->IsPlaying())
	{
		EngineAudio->SetSound(EngineWave);
		EngineAudio->Play();
	}
}

void APWRVehicle::SeatDriverVisibly(APawn* Driver)
{
	if (!Driver) return;
	Driver->SetActorEnableCollision(false);
	if (ACharacter* Ch = Cast<ACharacter>(Driver))
	{
		Ch->GetCharacterMovement()->DisableMovement();
		Ch->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Driver->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Driver->SetActorRelativeLocation(GetDriverSeatLocalPos());
	Driver->SetActorRelativeRotation(FRotator(0.f, 0.f, 0.f));
	if (APWRCharacter* PChar = Cast<APWRCharacter>(Driver))
	{
		PChar->StopActionAnim();
	}
	SetCharacterSeatedVisuals(Cast<ACharacter>(Driver), true); // head stays under the roofline
	Driver->SetActorHiddenInGame(CamMode == 2); // Visible through windows in 3rd-person!
}

void APWRVehicle::Enter(APawn* Driver)
{
	if (!Driver || IsOccupied() || bWrecked) return;
	SetActorTickInterval(0.f);
	DriverPawn = Driver;
	bAIDrive = false;
	bTrafficPromoted = false;
	ActionState = EPWRCarAction::Entering;
	ActionTimer = 0.f;
	bBrokeWindowThisAction = false;
	bOpenedDoorThisAction = false;

	// Position camera at a dynamic driver-side 3/4 angle so you clearly WATCH the break-in & door open!
	if (AController* C = Driver->GetController())
	{
		C->Possess(this);
		C->SetControlRotation(FRotator(-14.f, GetActorRotation().Yaw + 36.f, 0.f));
	}
	Driver->SetActorEnableCollision(false);
	Driver->SetActorHiddenInGame(false);
	if (ACharacter* Ch = Cast<ACharacter>(Driver))
	{
		Ch->GetCharacterMovement()->DisableMovement();
		Ch->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	ActionStartRelLoc = GetActorTransform().InverseTransformPosition(Driver->GetActorLocation());
	Driver->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform);
}

void APWRVehicle::Hijack(APawn* Hijacker)
{
	if (!Hijacker || IsOccupied() || bWrecked) return;
	SetActorTickInterval(0.f);
	const bool bOccupiedByNPC = bAIDrive || bHasNPCDriver || SeatedNPCDriver != nullptr || Velocity.Size2D() > 120.f;
	if (!bOccupiedByNPC)
	{
		Enter(Hijacker);
		return;
	}

	EnsureNPCDriver();
	HijackVictim = SeatedNPCDriver;
	SeatedNPCDriver = nullptr;
	bHasNPCDriver = false;
	bAIDrive = false;
	bTrafficPromoted = false;

	DriverPawn = Hijacker;
	ActionState = EPWRCarAction::Hijacking;
	ActionTimer = 0.f;
	bBrokeWindowThisAction = false;
	bOpenedDoorThisAction = false;
	bPulledVictimThisAction = false;
	bThrewVictimThisAction = false;

	// Cinematic GTA hijack camera angle framing the driver door!
	if (AController* C = Hijacker->GetController())
	{
		C->Possess(this);
		C->SetControlRotation(FRotator(-13.f, GetActorRotation().Yaw + 48.f, 0.f));
	}
	Hijacker->SetActorEnableCollision(false);
	Hijacker->SetActorHiddenInGame(false);
	if (ACharacter* Ch = Cast<ACharacter>(Hijacker))
	{
		Ch->GetCharacterMovement()->DisableMovement();
		Ch->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	ActionStartRelLoc = GetActorTransform().InverseTransformPosition(Hijacker->GetActorLocation());
	Hijacker->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform);

	// Startled NPC slams the brakes as you grab the car!
	Velocity *= 0.72f;
	StartEngineAudio(false); // Engine is already running!
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.2f, FColor(255, 185, 55),
			FString::Printf(TEXT("HIJACKING %s!"), *Kind.ToUpper()));
	}
}

void APWRVehicle::TickCarAction(float Dt)
{
	if (ActionState == EPWRCarAction::None || !DriverPawn) return;
	ActionTimer += Dt;

	const FVector DoorStand = GetDriverDoorStandLocalPos();
	const FVector SeatPos = GetDriverSeatLocalPos();

	if (ActionState == EPWRCarAction::Entering)
	{
		// Helper to progressively duck character mesh under roofline during seat entry
		auto SetDuckProgress = [&](float Duck01)
		{
			if (ACharacter* Ch = Cast<ACharacter>(DriverPawn))
			{
				if (USkeletalMeshComponent* M = Ch->GetMesh())
				{
					M->SetRelativeScale3D(FVector(1.f, 1.f, FMath::Lerp(1.f, 0.64f, Duck01)));
					M->SetRelativeLocation(FVector(0.f, 0.f, FMath::Lerp(-90.f, -52.f, Duck01)));
				}
			}
		};

		// Stage 1 (0.00 - 0.40s): Natural walk-up to driver door handle with real walking stride animation!
		if (ActionTimer < 0.40f)
		{
			if (ActionTimer - Dt <= 0.f)
			{
				if (APWRCharacter* PC = Cast<APWRCharacter>(DriverPawn))
				{
					PC->PlayActionAnim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"), 0.42f, 1.35f, true);
				}
			}
			const float T = FMath::SmoothStep(0.f, 0.40f, ActionTimer);
			const float Bob = FMath::Abs(FMath::Sin(ActionTimer * 14.f)) * 4.5f * (1.f - T);
			FVector Rel = FMath::Lerp(ActionStartRelLoc, DoorStand, T);
			Rel.Z += Bob;
			DriverPawn->SetActorRelativeLocation(Rel);
			DriverPawn->SetActorRelativeRotation(FRotator(0.f, 90.f, 0.f));
		}
		// Stage 2 (0.40 - 0.72s): If locked, reach/break driver window cleanly with real strike animation!
		else if (bLocked && ActionTimer < 0.72f)
		{
			const float T = (ActionTimer - 0.40f) / 0.32f;
			if (ActionTimer - Dt < 0.40f)
			{
				if (APWRCharacter* PC = Cast<APWRCharacter>(DriverPawn))
				{
					PC->PlayActionAnim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"), 0.38f, 1.45f, false);
				}
			}
			const float Lunge = FMath::Sin(T * PI) * 20.f;
			DriverPawn->SetActorRelativeLocation(DoorStand + FVector(0.f, Lunge, 2.f));
			DriverPawn->SetActorRelativeRotation(FRotator(Lunge * 0.25f, 90.f, 0.f));
			if (!bBrokeWindowThisAction && T >= 0.45f)
			{
				bBrokeWindowThisAction = true;
				bLocked = false;
				PlayProceduralOneShot(2, 1.f);
				const FVector WinWorld = GetActorTransform().TransformPosition(FVector(SeatPos.X + 8.f, -HullHalfExtents.Y, 122.f));
				SpawnDebrisChunks(WinWorld, -GetActorRightVector(), 12, true);
				CamShakeMag = FMath::Max(CamShakeMag, 1.4f);
				APWRNPC::BroadcastWorldEvent(GetWorld(), GetActorLocation(), 1600.f, 2, DriverPawn);
			}
		}
		else
		{
			const float OpenStart = bBrokeWindowThisAction ? 0.72f : 0.40f;
			const float LocalT = ActionTimer - OpenStart;

			// Stage 3a (0.00 - 0.30s): Pull handle & WAIT for hinged door to swing open before stepping in!
			if (!bOpenedDoorThisAction)
			{
				bOpenedDoorThisAction = true;
				if (!bDoorDetached && !bIsElectricCart)
				{
					DoorTargetDeg = 66.f;
					PlayProceduralOneShot(5, 0.9f);
				}
			}

			if (LocalT < 0.28f)
			{
				// Step back slightly with natural torso turn as door swings clear
				const float StepBack = FMath::Sin((LocalT / 0.28f) * PI) * (bIsElectricCart ? 6.f : 16.f);
				DriverPawn->SetActorRelativeLocation(DoorStand + FVector(-8.f, -StepBack, 0.f));
				DriverPawn->SetActorRelativeRotation(FRotator(0.f, FMath::Lerp(90.f, 68.f, LocalT / 0.28f), 0.f));
			}
			// Stage 3b (0.28 - 0.80s): Smooth human step-in — duck head under doorframe, pivot hips onto seat
			else if (LocalT < 0.80f)
			{
				if (LocalT - Dt < 0.28f)
				{
					if (APWRCharacter* PC = Cast<APWRCharacter>(DriverPawn))
					{
						PC->PlayActionAnim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Land.MM_Land"), 0.54f, 0.85f, false);
					}
				}
				const float A = FMath::SmoothStep(0.28f, 0.80f, LocalT);
				const float Arc = FMath::Sin(A * PI);
				FVector MidSeat = FMath::Lerp(DoorStand, SeatPos, A);
				MidSeat.X += Arc * 6.f;
				MidSeat.Z -= Arc * (bIsElectricCart ? 5.f : 13.f);
				DriverPawn->SetActorRelativeLocation(MidSeat);
				DriverPawn->SetActorRelativeRotation(FRotator(-Arc * 10.f, FMath::Lerp(68.f, 0.f, A), Arc * 6.f));
				SetDuckProgress(A);
			}
			else
			{
				// Stage 4: Seated! Close door & crank starter motor (or power on EV contactor for utility cart!)
				SeatDriverVisibly(DriverPawn);
				if (!bDoorDetached && !bIsElectricCart)
				{
					DoorTargetDeg = 0.f;
					PlayProceduralOneShot(4, 1.f);
				}
				StartEngineAudio(!bIsElectricCart);
				if (UWorld* W = GetWorld()) LastPlayerDriveTime = W->GetTimeSeconds();
				ActionState = EPWRCarAction::None;
				CamIdleTimer = 1.6f;
			}
		}
		return;
	}

	if (ActionState == EPWRCarAction::Exiting)
	{
		// Natural smooth 3-stage exit (open door -> swing legs & step upright -> close door & walk!)
		if (!bOpenedDoorThisAction)
		{
			bOpenedDoorThisAction = true;
			if (!bDoorDetached && !bIsElectricCart)
			{
				DoorTargetDeg = 64.f;
				PlayProceduralOneShot(5, 0.85f);
			}
			DriverPawn->SetActorHiddenInGame(false);
		}
		if (ActionTimer < 0.18f)
		{
			// Unbuckle & wait for door to clear
			DriverPawn->SetActorRelativeLocation(SeatPos);
			DriverPawn->SetActorRelativeRotation(FRotator(0.f, FMath::Lerp(0.f, -35.f, ActionTimer / 0.18f), 0.f));
		}
		else if (ActionTimer < 0.62f)
		{
			const float A = FMath::SmoothStep(0.18f, 0.62f, ActionTimer);
			const float Arc = FMath::Sin(A * PI);
			FVector Rel = FMath::Lerp(SeatPos, DoorStand, A);
			Rel.Z -= Arc * (bIsElectricCart ? 4.f : 10.f);
			DriverPawn->SetActorRelativeLocation(Rel);
			DriverPawn->SetActorRelativeRotation(FRotator(-Arc * 8.f, FMath::Lerp(-35.f, -90.f, A), 0.f));
			if (ACharacter* Ch = Cast<ACharacter>(DriverPawn))
			{
				if (USkeletalMeshComponent* M = Ch->GetMesh())
				{
					M->SetRelativeScale3D(FVector(1.f, 1.f, FMath::Lerp(0.64f, 1.f, A)));
					M->SetRelativeLocation(FVector(0.f, 0.f, FMath::Lerp(-52.f, -96.f, A)));
				}
			}
		}
		else
		{
			ExitImmediate();
		}
		return;
	}

	if (ActionState == EPWRCarAction::Hijacking)
	{
		// Startled driver brakes smoothly to a halt
		Velocity *= FMath::Max(0.f, 1.f - 4.5f * Dt);

		// Stage 1 (0.00 - 0.36s): Approach door & swing it wide open
		if (ActionTimer < 0.36f)
		{
			const float T = FMath::SmoothStep(0.f, 0.36f, ActionTimer);
			const float Bob = FMath::Abs(FMath::Sin(ActionTimer * 14.f)) * 4.f * (1.f - T);
			FVector Rel = FMath::Lerp(ActionStartRelLoc, DoorStand, T);
			Rel.Z += Bob;
			DriverPawn->SetActorRelativeLocation(Rel);
			DriverPawn->SetActorRelativeRotation(FRotator(0.f, 90.f, 0.f));
			if (!bOpenedDoorThisAction && ActionTimer >= 0.16f)
			{
				bOpenedDoorThisAction = true;
				if (bLocked)
				{
					bLocked = false;
					PlayProceduralOneShot(2, 1.f);
					const FVector WinWorld = GetActorTransform().TransformPosition(FVector(SeatPos.X + 8.f, -HullHalfExtents.Y, 122.f));
					SpawnDebrisChunks(WinWorld, -GetActorRightVector(), 10, true);
				}
				if (!bDoorDetached)
				{
					DoorTargetDeg = 72.f;
					PlayProceduralOneShot(5, 1.f);
				}
			}
		}
		// Stage 2 (0.36 - 1.02s): Reach in & pull driver out cleanly at grounded pavement height (no mid-air spinning!)
		else if (ActionTimer < 1.02f)
		{
			const float T = (ActionTimer - 0.36f) / 0.66f;
			if (!bPulledVictimThisAction)
			{
				bPulledVictimThisAction = true;
				if (HijackVictim)
				{
					HijackVictim->BeginHijackPullOut();
					VictimSeatWorld = HijackVictim->GetActorLocation();
				}
				PlayProceduralOneShot(7, 1.f);
				CamShakeMag = FMath::Max(CamShakeMag, 1.5f);
			}
			const float Reach = FMath::Sin(T * PI) * 24.f;
			DriverPawn->SetActorRelativeLocation(DoorStand + FVector(-10.f * T, Reach - 18.f * T, 0.f));
			DriverPawn->SetActorRelativeRotation(FRotator(0.f, FMath::Lerp(90.f, 125.f, T), 0.f));

			if (HijackVictim)
			{
				const FVector LocalPullStart = SeatPos;
				const FVector LocalPullMid = FVector(SeatPos.X - 6.f, -HullHalfExtents.Y - 48.f, 92.f);
				const FVector LocalPullEnd = FVector(SeatPos.X - 42.f, -HullHalfExtents.Y - 120.f, 92.f);
				const FVector LocalPos = (T < 0.45f)
					? FMath::Lerp(LocalPullStart, LocalPullMid, T / 0.45f)
					: FMath::Lerp(LocalPullMid, LocalPullEnd, (T - 0.45f) / 0.55f);
				const FVector WPos = GetActorTransform().TransformPosition(LocalPos);
				const FRotator WRot(0.f, GetActorRotation().Yaw - 90.f * T, 0.f);
				HijackVictim->SetActorLocationAndRotation(WPos, WRot, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
		// Stage 3 (1.02 - 1.54s): Release driver onto pavement & duck smoothly into the seat
		else if (ActionTimer < 1.54f)
		{
			if (!bThrewVictimThisAction)
			{
				bThrewVictimThisAction = true;
				if (HijackVictim)
				{
					const FVector ThrowDir = (-GetActorRightVector() * 0.85f - GetActorForwardVector() * 0.35f).GetSafeNormal();
					HijackVictim->FinishHijackThrow(ThrowDir * 290.f + FVector(0, 0, 85.f), DriverPawn);
					HijackVictim = nullptr;
				}
				PlayProceduralOneShot(6, 0.7f);
			}
			const float A = FMath::SmoothStep(1.02f, 1.54f, ActionTimer);
			FVector MidSeat = FMath::Lerp(DoorStand, SeatPos, A);
			MidSeat.Z -= FMath::Sin(A * PI) * 12.f;
			DriverPawn->SetActorRelativeLocation(MidSeat);
			DriverPawn->SetActorRelativeRotation(FRotator(0.f, FMath::Lerp(90.f, 0.f, A), 0.f));
			if (ACharacter* Ch = Cast<ACharacter>(DriverPawn))
			{
				if (USkeletalMeshComponent* M = Ch->GetMesh())
				{
					M->SetRelativeScale3D(FVector(1.f, 1.f, FMath::Lerp(1.f, 0.64f, A)));
					M->SetRelativeLocation(FVector(0.f, 0.f, FMath::Lerp(-90.f, -52.f, A)));
				}
			}
		}
		else
		{
			// Stage 4: Behind the wheel! Slam door shut & drive!
			SeatDriverVisibly(DriverPawn);
			if (!bDoorDetached)
			{
				DoorTargetDeg = 0.f;
				PlayProceduralOneShot(4, 1.f);
			}
			ActionState = EPWRCarAction::None;
			CamIdleTimer = 1.6f;
		}
	}
}

void APWRVehicle::ComputeCleanExitTransform(FVector& OutLoc, FRotator& OutRot, bool bPreferRightSide) const
{
	const FVector CarLoc = GetActorLocation();
	const FVector LeftDir = -GetActorRightVector().GetSafeNormal2D();
	const FVector RightDir = GetActorRightVector().GetSafeNormal2D();
	const FVector PrimaryDir = bPreferRightSide ? RightDir : LeftDir;
	const FVector FallbackDir = bPreferRightSide ? LeftDir : RightDir;
	const float SideDist = HullHalfExtents.Y + 76.f;

	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRExit), false, this);
	Q.AddIgnoredActor(this);
	if (DriverPawn) Q.AddIgnoredActor(DriverPawn);
	for (const TObjectPtr<APWRCharacter>& P : PassengerPawns) { if (IsValid(P)) Q.AddIgnoredActor(P); }

	FHitResult Hit;
	FVector Candidate = CarLoc + PrimaryDir * SideDist + FVector(0, 0, 96.f);
	if (GetWorld()->SweepSingleByChannel(Hit, CarLoc + FVector(0, 0, 96.f), Candidate, FQuat::Identity,
		ECC_WorldStatic, FCollisionShape::MakeSphere(32.f), Q))
	{
		// Primary side blocked -> try opposite side
		Candidate = CarLoc + FallbackDir * SideDist + FVector(0, 0, 96.f);
		if (GetWorld()->SweepSingleByChannel(Hit, CarLoc + FVector(0, 0, 96.f), Candidate, FQuat::Identity,
			ECC_WorldStatic, FCollisionShape::MakeSphere(32.f), Q))
		{
			// Both sides walled in -> exit cleanly on top of roof!
			Candidate = CarLoc + FVector(0, 0, HullHalfExtents.Z * 2.f + 115.f);
		}
	}

	// Snap cleanly to road/ground beneath exit point so player never floats or clips underground!
	FHitResult GroundHit;
	if (GetWorld()->LineTraceSingleByChannel(GroundHit, Candidate + FVector(0, 0, 80.f), Candidate - FVector(0, 0, 350.f), ECC_WorldStatic, Q))
	{
		Candidate.Z = GroundHit.ImpactPoint.Z + 94.f;
	}
	OutLoc = Candidate;
	OutRot = FRotator(0.f, GetActorRotation().Yaw, 0.f);
}

void APWRVehicle::Exit()
{
	if (!DriverPawn) return;
	const float ExitSpeed = Velocity.Size2D();
	// Smooth human exit animation when stopped/slow; instant GTA bail-out if moving fast or burning/wrecked!
	if (ExitSpeed <= 480.f && !bWrecked && !bOnFire && ActionState == EPWRCarAction::None)
	{
		ActionState = EPWRCarAction::Exiting;
		ActionTimer = 0.f;
		bOpenedDoorThisAction = false;
		ThrottleIn = BrakeIn = SteerIn = SmoothedThrottle = SmoothedSteer = 0.f;
		HandbrakeIn = 1.f;
		ReverseHoldTimer = 0.f;
		bInReverseDrive = false;
		return;
	}
	ExitImmediate();
}

void APWRVehicle::ExitImmediate()
{
	if (!DriverPawn) return;
	APawn* D = DriverPawn;
	DriverPawn = nullptr;
	ActionState = EPWRCarAction::None;
	ThrottleIn = BrakeIn = SteerIn = HandbrakeIn = SmoothedThrottle = SmoothedSteer = 0.f;
	ReverseHoldTimer = 0.f;
	bInReverseDrive = false;

	StopAllEngineAudio();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->IsLocalController() && VehicleIMC)
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Sub->RemoveMappingContext(VehicleIMC);
			}
		}
	}

	const float ExitSpeed = Velocity.Size2D();
	if (!bDoorDetached && !bIsElectricCart)
	{
		DoorTargetDeg = (ExitSpeed > 500.f) ? 76.f : 0.f;
		DoorAutoCloseTimer = (ExitSpeed > 500.f) ? 2.2f : 0.f;
		PlayProceduralOneShot((ExitSpeed > 500.f) ? 5 : 4, 0.9f);
	}

	// Detach & teleport with ETeleportType::TeleportPhysics to EXACT current vehicle world location!
	FVector ExitLoc;
	FRotator ExitRot;
	ComputeCleanExitTransform(ExitLoc, ExitRot);

	D->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	D->SetActorHiddenInGame(false);
	D->SetActorLocationAndRotation(ExitLoc, ExitRot, false, nullptr, ETeleportType::TeleportPhysics);
	D->SetActorEnableCollision(true);
	if (ACharacter* Ch = Cast<ACharacter>(D))
	{
		Ch->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Ch->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Ch->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		SetCharacterSeatedVisuals(Ch, false);
		// Snap skeletal mesh physics bodies to the NEW exit location before any ragdoll!
		if (USkeletalMeshComponent* M = Ch->GetMesh())
		{
			M->SetRelativeLocation(FVector(0, 0, -96.f), false, nullptr, ETeleportType::TeleportPhysics);
			M->SetRelativeRotation(FRotator(0, -90.f, 0), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	if (AController* C = GetController())
	{
		C->Possess(D);
		C->SetControlRotation(FRotator(-8.f, ExitRot.Yaw, 0.f));
	}

	// GTA high-speed bail-out! Roll onto the asphalt AT THE EXACT SPOT YOU JUMPED OUT!
	if (ExitSpeed > 500.f)
	{
		if (APWRCharacter* PC = Cast<APWRCharacter>(D))
		{
			const FVector SideOut = (ExitLoc - GetActorLocation()).GetSafeNormal2D();
			PC->PWRRagdoll(Velocity * 0.50f + SideOut * 260.f + FVector(0, 0, 140.f), 3.0f);
			PlayProceduralOneShot(6, 0.85f);
		}
	}
}

void APWRVehicle::YankDriverOutByNPC(APWRNPC* Attacker)
{
	if (!DriverPawn || ActionState != EPWRCarAction::None) return;
	APawn* Victim = DriverPawn;
	ExitImmediate();
	if (APWRCharacter* PC = Cast<APWRCharacter>(Victim))
	{
		const FVector OutDir = -GetActorRightVector().GetSafeNormal2D();
		PC->PWRRagdoll(OutDir * 360.f + FVector(0, 0, 130.f), 2.8f);
		PlayProceduralOneShot(7, 1.f);
	}
}

void APWRVehicle::RepairCar()
{
	EngineHealth = 1.f;
	BodyHealth = 1.f;
	for (int32 i = 0; i < 4; ++i) ZoneDamage[i] = 0.f;
	bOnFire = false;
	bWrecked = false;
	bGlassCracked = false;
	bGlassShattered = false;
	bDoorDetached = false;
	bHeadlightBrokenL = bHeadlightBrokenR = false;
	bTaillightBrokenL = bTaillightBrokenR = false;
	FireTimer = 0.f;
	DoorAngleDeg = DoorTargetDeg = DoorAngVel = 0.f;
	if (FireLight) FireLight->SetIntensity(0.f);
	if (CrumpleMesh) CrumpleMesh->SetVisibility(false);
	if (Body) Body->SetVisibility(true);
	if (DoorL) { DoorL->SetVisibility(true); DoorL->SetRelativeRotation(FRotator::ZeroRotator); }
	bCrumpleInit = false;
	CrumpleSections.Reset();
	for (FPWRWheel& W : Wheels)
	{
		W.Damage = 0.f;
		W.BentDeg = 0.f;
		W.bDetached = false;
		if (W.Mesh) W.Mesh->SetVisibility(true);
	}
}

void APWRVehicle::LaunchCrashTest(float SpeedCms)
{
	Velocity = GetActorForwardVector() * SpeedCms;
}

// ============================================================================
// Tick & Door Physics
// ============================================================================

void APWRVehicle::TickDoor(float Dt)
{
	if (bDoorDetached || !DoorL) return;
	if (DoorAutoCloseTimer > 0.f)
	{
		DoorAutoCloseTimer -= Dt;
		if (DoorAutoCloseTimer <= 0.f && ActionState == EPWRCarAction::None)
		{
			DoorTargetDeg = 0.f;
		}
	}
	// If player floors gas while door is open, forward acceleration swings the door SLAMMING shut like GTA!
	if (ActionState == EPWRCarAction::None && DoorAngleDeg > 4.f && ThrottleIn > 0.35f)
	{
		DoorTargetDeg = 0.f;
	}
	const float Prev = DoorAngleDeg;
	DoorAngleDeg = FMath::FInterpTo(DoorAngleDeg, DoorTargetDeg, Dt, (DoorTargetDeg < 1.f) ? 11.f : 9.f);
	if (Prev > 4.f && DoorAngleDeg <= 4.f && DoorTargetDeg < 1.f)
	{
		DoorAngleDeg = 0.f;
		PlayProceduralOneShot(4, 0.85f); // Door slam!
	}
	DoorL->SetRelativeRotation(FRotator(0.f, DoorAngleDeg, 0.f));
}

void APWRVehicle::Tick(float Dt)
{
	Super::Tick(Dt);
	Dt = FMath::Min(Dt, 0.05f);
	CrashCooldown = FMath::Max(0.f, CrashCooldown - Dt);
	ShiftCooldown = FMath::Max(0.f, ShiftCooldown - Dt);
	AIHonkCooldown = FMath::Max(0.f, AIHonkCooldown - Dt);

	// On multiplayer clients, movement & telemetry replicate from the Listen Server; drive smooth visuals, audio & local camera!
	if (!HasAuthority())
	{
		TickDoor(Dt);
		const float FwdSpeed = FVector::DotProduct(Velocity, GetActorForwardVector());
		for (FPWRWheel& W : Wheels)
		{
			if (W.bDetached || !W.Mesh) continue;
			W.Spin = FMath::Fmod(W.Spin + (FwdSpeed / FMath::Max(10.f, W.Radius)) * (180.f / PI) * Dt, 360.f);
			// CurrentSteerVisual is already in degrees (Wheels[0].Steer)
			const float SteerYaw = W.bSteerable ? FMath::Clamp(CurrentSteerVisual, -MaxSteerDeg, MaxSteerDeg) : 0.f;
			const float SideFlip = (W.LocalOffset.Y > 0.f) ? 180.f : 0.f;
			W.Mesh->SetRelativeRotation(FRotator(SideFlip > 90.f ? W.Spin : -W.Spin, SteerYaw + SideFlip, 0.f));
		}
		if (SteerWheel)
		{
			const float TiltPitch = bIsElectricCart ? -53.13f : -18.f;
			const float WheelTurnDeg = CurrentSteerVisual * (bIsElectricCart ? 9.f : 13.f);
			SteerWheel->SetRelativeRotation(FQuat(FRotator(TiltPitch, 0.f, 0.f)) * FQuat(FRotator(0.f, 0.f, WheelTurnDeg)));
		}
		if (DriverPawn && !bWrecked && !IsEngineAudioPlaying())
		{
			StartEngineAudio(false);
		}
		else if (!DriverPawn && IsEngineAudioPlaying())
		{
			StopAllEngineAudio();
		}
		TickGearboxAndAudio(Dt);
		TickVFXAndFire(Dt);
		TickCockpitVisuals(Dt);
		if (DriverPawn && IsLocallyControlled())
		{
			TickCamera(Dt);
		}
		return;
	}

	// Decay per-victim pedestrian hit cooldowns
	for (auto It = VictimCooldowns.CreateIterator(); It; ++It)
	{
		It.Value() -= Dt;
		if (It.Value() <= 0.f || !It.Key().IsValid()) It.RemoveCurrent();
	}

	if (ActionState != EPWRCarAction::None)
	{
		TickCarAction(Dt);
	}
	TickDoor(Dt);

	if (DriverPawn)
	{
		BrakeIn = 0.f; // Player uses ThrottleIn (+/-) with stop-to-reverse hysteresis
	}
	else if (bAIDrive && !bWrecked)
	{
		TickAI(Dt);
	}
	else if (bTrafficPromoted && !bWrecked)
	{
		TickTrafficPromotedAI(Dt);
		// Clean up far-away promoted highway cars once all players are > 260 m away
		bool bAnyPlayerClose = false;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* PC = It->Get())
			{
				if (const APawn* P = PC->GetPawn())
				{
					if (FVector::Dist2D(P->GetActorLocation(), GetActorLocation()) <= 26000.f)
					{
						bAnyPlayerClose = true;
						break;
					}
				}
			}
		}
		if (!bAnyPlayerClose)
		{
			DestroyWithDriver();
			return;
		}
	}

	// Distance-based CPU & physics throttling for sleeping parked or far-away AI vehicles
	float NearestPlayerDistSq = TNumericLimits<float>::Max();
	if (UWorld* W = GetWorld())
	{
		const FVector MyLoc = GetActorLocation();
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* PC = It->Get())
			{
				if (const APawn* P = PC->GetPawn())
				{
					NearestPlayerDistSq = FMath::Min(NearestPlayerDistSq, FVector::DistSquared(MyLoc, P->GetActorLocation()));
				}
			}
		}
	}

	const bool bParkedAtRest = (!DriverPawn && ActionState == EPWRCarAction::None && !bOnFire
		&& !bAIDrive && !bTrafficPromoted
		&& Velocity.SizeSquared() < 25.f && AngularVel.SizeSquared() < 0.05f
		&& FMath::Abs(DoorAngleDeg - DoorTargetDeg) < 0.5f && DoorAutoCloseTimer <= 0.f);

	if (bParkedAtRest)
	{
		PhysicsAccum = 0.f;
		const float DesiredTick = (NearestPlayerDistSq > 4500.f * 4500.f) ? 0.25f : 0.05f;
		if (!FMath::IsNearlyEqual(GetActorTickInterval(), DesiredTick, 0.005f))
		{
			SetActorTickInterval(DesiredTick);
		}
		TickVFXAndFire(Dt);
		return; // Sleeping parked car: skip physics substeps until moved or entered!
	}

	const bool bFarAI = (!DriverPawn && ActionState == EPWRCarAction::None && !bOnFire
		&& (bAIDrive || bTrafficPromoted) && NearestPlayerDistSq > 12000.f * 12000.f);
	const float ActiveTickInterval = bFarAI ? 0.05f : 0.f;
	if (!FMath::IsNearlyEqual(GetActorTickInterval(), ActiveTickInterval, 0.005f))
	{
		SetActorTickInterval(ActiveTickInterval);
	}

	// Smooth analog-feeling input shaping so keyboard W/A/S/D drives smoothly instead of snapping abruptly
	const float SteerRate = (FMath::Abs(SteerIn) > FMath::Abs(SmoothedSteer)) ? 10.5f : 13.5f;
	SmoothedSteer = FMath::FInterpTo(SmoothedSteer, SteerIn, Dt, SteerRate);
	const float ThrotRate = (FMath::Abs(ThrottleIn) > 0.05f) ? 9.5f : 14.0f;
	SmoothedThrottle = FMath::FInterpTo(SmoothedThrottle, ThrottleIn, Dt, ThrotRate);

	// Exact frame-synchronized substepping (<= 1/120 s per substep for active cars, <= 1/60 s for far AI):
	// Always integrates the exact frame Dt with ZERO leftover accumulator remainder -> eliminates 1-step/2-step judder!
	const float MaxSubDt = bFarAI ? (1.f / 60.f) : (1.f / 120.f);
	const int32 NumSteps = FMath::Clamp(FMath::CeilToInt(Dt / MaxSubDt), 1, bFarAI ? 3 : 6);
	const float SubDt = Dt / float(NumSteps);
	for (int32 StepIdx = 0; StepIdx < NumSteps; ++StepIdx)
	{
		const FVector PrevLoc = GetActorLocation();
		SimulateSubstep(SubDt);
		ResolveWorldCollisions(PrevLoc, SubDt);
		ResolveVehicleCollisions(SubDt);
		ResolvePedestrianHits(SubDt);
	}

	TickGearboxAndAudio(Dt);
	TickVFXAndFire(Dt);
	TickCockpitVisuals(Dt);
	if (DriverPawn && IsLocallyControlled())
	{
		TickCamera(Dt);
	}
}

bool APWRVehicle::IsPlayerDriven() const
{
	return Cast<APWRCharacter>(DriverPawn) != nullptr;
}

bool APWRVehicle::WasRecentlyPlayerDriven() const
{
	if (IsPlayerDriven()) return true;
	const UWorld* W = GetWorld();
	return W && (W->GetTimeSeconds() - LastPlayerDriveTime) < 8.f;
}

bool APWRVehicle::ExtinguishFire(float Dt)
{
	if (!bOnFire) return true;
	// Slow explosion countdown while Fire Brigade is actively dousing the engine!
	FireTimer = FMath::Max(0.f, FireTimer - Dt * 1.4f);
	FireExtinguishProgress += Dt * 0.34f;
	if (FMath::FRand() < 0.35f)
	{
		const FVector Hood = GetActorTransform().TransformPosition(FVector(HullHalfExtents.X * 0.65f, 0.f, 105.f));
		SpawnVolumetricPuff(Hood, 0, 1.15f); // Billowing white steam as fire is knocked down!
	}
	if (FireExtinguishProgress >= 1.f)
	{
		bOnFire = false;
		FireTimer = 0.f;
		FireExtinguishProgress = 0.f;
		if (FireLight) FireLight->SetIntensity(0.f);
		EngineHealth = FMath::Max(EngineHealth, 0.22f);
		return true;
	}
	return false;
}

void APWRVehicle::BindToTrafficLane(APWRTraffic* InTraffic, int32 InPathIdx, float InS, float InDesiredSpeedCms)
{
	TrafficOwner = InTraffic;
	TrafficPathIdx = InPathIdx;
	TrafficS = InS;
	TrafficDesiredSpeed = FMath::Clamp(InDesiredSpeedCms, 900.f, 4200.f);
	bTrafficPromoted = true;
	bAIDrive = false;
	bHasNPCDriver = true;
}

bool APWRVehicle::CanRejoinTraffic() const
{
	return bTrafficPromoted && !DriverPawn && GetPassengerCount() == 0 && !bWrecked && !bOnFire
		&& ActionState == EPWRCarAction::None && BodyHealth > 0.99f && Velocity.Size2D() > 300.f;
}

void APWRVehicle::DestroyWithDriver()
{
	if (SeatedNPCDriver) SeatedNPCDriver->Destroy();
	Destroy();
}

void APWRVehicle::SetCharacterSeatedVisuals(ACharacter* Ch, bool bSeated)
{
	if (!Ch) return;
	USkeletalMeshComponent* M = Ch->GetMesh();
	if (!M) return;
	if (bSeated)
	{
		// True seated skeletal driving posture (hips flexed 88 deg forward on seat cushion, knees bent 84 deg
		// down so feet rest cleanly ON the floorboard — NEVER sticking out beneath EUCs or cars!).
		M->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		M->SetAnimInstanceClass(UPWRSeatedAnimInstance::StaticClass());
		M->InitAnim(true);

		const APWRVehicle* Veh = Cast<APWRVehicle>(Ch->GetAttachParentActor());
		const float SeatZ = Veh ? Veh->GetDriverSeatLocalPos().Z : 76.f;
		const FString K = Veh ? Veh->Kind : FString();
		const bool bCart = Veh && (K == TEXT("cart") || Veh->bIsElectricCart);

		// In UPWRSeatedAnimInstance mesh space (PelvisDrop=16cm): feet sit at +34cm, pelvis at +80cm, head top at +162cm.
		// Setting MeshOriginZ = FloorZ - 32cm puts feet flat ON FloorZ and pelvis square ON the seat cushion!
		float FloorZ = 34.f;
		float UniformScale = 0.94f;
		float FwdOffsetX = 0.f;
		if (bCart)
		{
			FloorZ = 36.f;        // Tevy EUC floorboard = 36cm -> MeshOriginZ = 4cm -> pelvis=80cm ON seat, feet=36cm ON floorboard!
			UniformScale = 0.95f;
			FwdOffsetX = -10.f;   // sit snugly back against the EUC backrest cushion
		}
		else if (K == TEXT("pickup"))
		{
			FloorZ = 58.f;
			UniformScale = 0.92f;
		}
		else if (K == TEXT("van"))
		{
			FloorZ = 62.f;
			UniformScale = 0.94f;
		}
		else if (K == TEXT("suv"))
		{
			FloorZ = 52.f;
			UniformScale = 0.90f;
		}
		else if (K == TEXT("hatch") || K == TEXT("compact"))
		{
			FloorZ = 32.f;
			UniformScale = 0.84f;
		}
		else
		{
			// Sedan / coupe / muscle / police
			FloorZ = 34.f;
			UniformScale = 0.86f;
		}
		const float MeshOriginZ = FloorZ - 32.f;
		const float MeshRelZ = MeshOriginZ - SeatZ;
		M->SetRelativeScale3D(FVector(UniformScale, UniformScale, UniformScale));
		M->SetRelativeLocation(FVector(FwdOffsetX, 0.f, MeshRelZ));
	}
	else
	{
		if (UClass* Abp = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")))
		{
			M->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			M->SetAnimInstanceClass(Abp);
		}
		M->SetRelativeScale3D(FVector::OneVector);
		M->SetRelativeLocation(FVector(0.f, 0.f, -96.f));
	}
}

// Highway traffic AI for a promoted car: IDM car-following against the real lane leader (ISM cars AND live
// vehicles), MOBIL-style lane change to an open adjacent lane when impeded, and steering that tracks the lane.
void APWRVehicle::TickTrafficPromotedAI(float Dt)
{
	APWRTraffic* T = TrafficOwner.Get();
	AIHonkCooldown = FMath::Max(0.f, AIHonkCooldown - Dt);
	AILaneChangeCooldown = FMath::Max(0.f, AILaneChangeCooldown - Dt);

	if (!T || TrafficPathIdx == INDEX_NONE)
	{
		// Owner gone: keep a gentle cruise so the car never freezes in mid-lane
		ThrottleIn = 0.3f;
		BrakeIn = 0.f;
		HandbrakeIn = 0.f;
		SteerIn = 0.f;
		return;
	}

	const FVector MyLoc = GetActorLocation();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const float Spd = Velocity.Size2D();

	// Track our true position along the lane (hinted projection = cheap)
	TrafficS = T->ProjectOntoLane(TrafficPathIdx, MyLoc, TrafficS);

	// ---- Steering: follow a look-ahead point on the lane
	const float LookAhead = FMath::Clamp(850.f + Spd * 0.85f, 850.f, 2400.f);
	FVector LanePt;
	FRotator LaneRot;
	T->EvalLane(TrafficPathIdx, TrafficS + LookAhead, LanePt, LaneRot);
	const FVector Want = (LanePt - MyLoc).GetSafeNormal2D();
	const float Cross = Fwd.X * Want.Y - Fwd.Y * Want.X;
	SteerIn = FMath::Clamp(FMath::Asin(FMath::Clamp(Cross, -1.f, 1.f)) / FMath::DegreesToRadians(MaxSteerDeg) * 1.35f, -1.f, 1.f);

	// ---- Longitudinal: IDM against the true leader in our lane (ISM traffic + live vehicles, excluding self)
	float LeaderSpd = 99999.f;
	bool bStopped = false;
	const float CenterGap = T->FindLeaderInLane(TrafficPathIdx, TrafficS, -1, this, LeaderSpd, bStopped);
	const float NetGap = FMath::Max(10.f, CenterGap - 480.f);
	const float V0 = FMath::Max(500.f, TrafficDesiredSpeed);
	const float DeltaV = Spd - FMath::Min(LeaderSpd, 99999.f);
	const float A = 260.f, B = 380.f, T_hw = 1.5f, S0 = 320.f;
	const float SStar = S0 + FMath::Max(0.f, Spd * T_hw + (Spd * DeltaV) / (2.f * FMath::Sqrt(A * B)));
	const float Free = 1.f - FMath::Pow(Spd / V0, 4.f);
	const float Inter = (CenterGap < 18000.f) ? FMath::Square(SStar / FMath::Max(NetGap, 10.f)) : 0.f;
	float Accel = FMath::Clamp(A * (Free - Inter), -1100.f, A);

	// ---- Smart lane change: when impeded by a slower/stopped car or wreck, look for an open adjacent lane
	const bool bImpeded = (CenterGap < 6500.f) && (LeaderSpd < V0 * 0.86f || bStopped);
	if (bImpeded && AILaneChangeCooldown <= 0.f)
	{
		const int32 Open = T->FindBestOpenLane(TrafficPathIdx, TrafficS, Spd, this);
		if (Open != INDEX_NONE)
		{
			TrafficPathIdx = Open;
			TrafficS = T->ProjectOntoLane(Open, MyLoc, TrafficS);
			AILaneChangeCooldown = 6.5f;
			Accel = FMath::Max(Accel, 60.f); // commit to the merge, don't brake into it
		}
	}

	// ---- Map IDM acceleration to pedal inputs (NEVER use negative ThrottleIn for AI braking -> zero reverse oscillation!)
	if (Accel >= 0.f)
	{
		ThrottleIn = FMath::Clamp(Accel / A, 0.f, 1.f) * 0.9f + 0.05f;
		BrakeIn = 0.f;
		HandbrakeIn = 0.f;
	}
	else
	{
		ThrottleIn = 0.f;
		BrakeIn = FMath::Clamp(-Accel / 900.f, 0.08f, 1.f);
		HandbrakeIn = (Spd < 45.f && -Accel > 250.f) ? 1.f : ((-Accel > 820.f) ? 0.45f : 0.f);
	}
}

void APWRVehicle::TickAI(float Dt)
{
	if (AI_Len < 100.f || AIPath.Num() < 2) return;

	const FVector MyLoc = GetActorLocation();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right(-Fwd.Y, Fwd.X, 0.f);
	const float Spd = Velocity.Size2D();

	// 1) Project our ACTUAL position onto the closed AIPath so the carrot never runs away when stopped!
	float BestDSq = FLT_MAX;
	float BestS = AI_S;
	for (int32 i = 0; i < AIPath.Num(); ++i)
	{
		const FVector A = AIPath[i];
		const FVector B = AIPath[(i + 1) % AIPath.Num()];
		const FVector2D A2(A.X, A.Y), B2(B.X, B.Y), P2(MyLoc.X, MyLoc.Y);
		const FVector2D AB = B2 - A2;
		const float L2 = AB.SizeSquared();
		const float T = (L2 > 1.f) ? FMath::Clamp(FVector2D::DotProduct(P2 - A2, AB) / L2, 0.f, 1.f) : 0.f;
		const FVector2D C2 = A2 + AB * T;
		const float DSq = FVector2D::DistSquared(P2, C2);
		if (DSq < BestDSq)
		{
			BestDSq = DSq;
			BestS = AI_Cum[i] + FMath::Sqrt(L2) * T;
		}
	}
	AI_S = BestS;

	auto At = [&](float S, FVector& Pos, FVector& Dir)
	{
		S = FMath::Fmod(S, AI_Len);
		if (S < 0.f) S += AI_Len;
		for (int32 i = 0; i < AIPath.Num(); ++i)
		{
			const FVector A = AIPath[i];
			const FVector B = AIPath[(i + 1) % AIPath.Num()];
			const float Seg0 = AI_Cum[i];
			const float Seg1 = (i + 1 < AI_Cum.Num()) ? AI_Cum[i + 1] : AI_Len;
			if (S <= Seg1 + 0.01f || i == AIPath.Num() - 1)
			{
				const float T = (Seg1 > Seg0) ? (S - Seg0) / (Seg1 - Seg0) : 0.f;
				Pos = FMath::Lerp(A, B, FMath::Clamp(T, 0.f, 1.f));
				Dir = (B - A).GetSafeNormal2D();
				return;
			}
		}
		Pos = AIPath[0];
		Dir = (AIPath[1] - AIPath[0]).GetSafeNormal2D();
	};

	// 2) Curvature-aware cornering speed: slow smoothly BEFORE turnaround bulbs!
	FVector PNow, DNow, PNear, DNear, PFar, DFar;
	At(AI_S, PNow, DNow);
	At(AI_S + 750.f, PNear, DNear);
	At(AI_S + 1600.f, PFar, DFar);
	const float TurnCos = FMath::Min(FVector::DotProduct(DNow, DNear), FVector::DotProduct(DNow, DFar));
	float TargetSpd = AISpeed;
	if (TurnCos < 0.85f)
	{
		TargetSpd = FMath::Lerp(AISpeed * 0.44f, AISpeed * 0.82f, FMath::Clamp((TurnCos + 0.2f) / 1.05f, 0.f, 1.f));
	}

	// 2.5) Purposeful Utility Cart Work-Stop Duty: pull up at plant stations, let worker step out & inspect equipment, then drive on!
	if (bWorkStopDuty && bIsElectricCart)
	{
		WorkStopCooldown = FMath::Max(0.f, WorkStopCooldown - Dt);
		if (WorkStopTimer > 0.f)
		{
			WorkStopTimer -= Dt;
			// Brake gently and hold parked while technician inspects equipment
			const float FwdV = FVector::DotProduct(Velocity, Fwd);
			ThrottleIn = 0.f;
			BrakeIn = (FwdV > 20.f) ? 0.75f : 0.f;
			HandbrakeIn = 1.f;
			SteerIn = 0.f;

			if (SeatedNPCDriver && Spd < 35.f)
			{
				const FVector DoorWorld = GetActorTransform().TransformPosition(GetDriverDoorStandLocalPos());
				if (!bWorkerOutInspecting && WorkStopTimer > 7.f)
				{
					// Worker steps out of utility cart to inspect nearby plant station!
					bWorkerOutInspecting = true;
					WorkInspectTarget = DoorWorld - GetActorRightVector().GetSafeNormal2D() * 260.f;
					SeatedNPCDriver->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
					SeatedNPCDriver->SetActorLocationAndRotation(DoorWorld, GetActorRotation(), false, nullptr, ETeleportType::TeleportPhysics);
					SeatedNPCDriver->SetActorEnableCollision(true);
					SetCharacterSeatedVisuals(SeatedNPCDriver, false);
					if (SeatedNPCDriver->GetCapsuleComponent()) SeatedNPCDriver->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					if (SeatedNPCDriver->GetCharacterMovement()) SeatedNPCDriver->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				}
				else if (bWorkerOutInspecting)
				{
					const FVector Goal = (WorkStopTimer > 4.0f) ? WorkInspectTarget : DoorWorld;
					const FVector ToGoal = Goal - SeatedNPCDriver->GetActorLocation();
					const float Dist = ToGoal.Size2D();
					if (Dist > 45.f)
					{
						SeatedNPCDriver->AddMovementInput(ToGoal.GetSafeNormal2D(), 0.75f);
					}
					else if (WorkStopTimer <= 4.0f)
					{
						// Re-board cart and resume rounds!
						bWorkerOutInspecting = false;
						SeatedNPCDriver->SetSeatedInVehicle(this);
						WorkStopTimer = 0.f;
						WorkStopCooldown = 28.f;
					}
				}
			}
			if (WorkStopTimer <= 0.f && bWorkerOutInspecting && SeatedNPCDriver)
			{
				bWorkerOutInspecting = false;
				SeatedNPCDriver->SetSeatedInVehicle(this);
				WorkStopCooldown = 28.f;
			}
			return;
		}
		else if (WorkStopCooldown <= 0.f && SeatedNPCDriver && AIPath.Num() >= 4)
		{
			for (int32 wi = 0; wi < AIPath.Num(); wi += 2)
			{
				if (wi != LastWorkStopWP && FVector::Dist2D(MyLoc, AIPath[wi]) < 320.f)
				{
					LastWorkStopWP = wi;
					WorkStopTimer = 17.f;
					return;
				}
			}
		}
	}

	// 3) Obstacle & vehicle perception (other APWRVehicles, pedestrians, static walls/poles)
	bool bHardBlocked = false;
	bool bObstacleAhead = false;
	float ClosestVehGap = 99999.f;
	float LeaderSpd = TargetSpd;
	const float BrakeLook = FMath::Clamp(750.f + Spd * 0.9f, 750.f, 2000.f);

	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		APWRVehicle* Other = *It;
		if (!Other || Other == this) continue;
		const FVector Delta = Other->GetActorLocation() - MyLoc;
		if (Delta.SizeSquared2D() > BrakeLook * BrakeLook) continue;
		const float Along = FVector::DotProduct(Delta, Fwd);
		if (Along <= 80.f || Along >= BrakeLook) continue;
		const float Lat = FMath::Abs(FVector::DotProduct(Delta, Right));
		if (Lat < HullHalfExtents.Y + Other->HullHalfExtents.Y + 45.f)
		{
			if (Along < ClosestVehGap)
			{
				ClosestVehGap = Along;
				LeaderSpd = FMath::Max(0.f, FVector::DotProduct(Other->GetVelocityVec(), Fwd));
				bObstacleAhead = true;
				if (Along < 820.f) bHardBlocked = true;
			}
		}
	}

	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRAI), false, this);
	Q.AddIgnoredActor(this);
	if (SeatedNPCDriver) Q.AddIgnoredActor(SeatedNPCDriver);
	const FVector RayStart = MyLoc + FVector(0, 0, 110.f);
	if (GetWorld()->SweepSingleByChannel(Hit, RayStart, RayStart + Fwd * FMath::Min(BrakeLook, 880.f), FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeSphere(72.f), Q))
	{
		if (Hit.GetActor() && Hit.GetActor() != this)
		{
			bHardBlocked = true;
			bObstacleAhead = true;
		}
	}
	// Static wall check: raised to z=110 with 46cm sphere (64cm ground clearance) AND ignores road slopes/curbs (ImpactNormal.Z > 0.45)!
	FHitResult StaticHit;
	const bool bRawStatic = GetWorld()->SweepSingleByChannel(StaticHit, RayStart, RayStart + Fwd * 420.f, FQuat::Identity,
		ECC_WorldStatic, FCollisionShape::MakeSphere(46.f), Q);
	const bool bStaticAhead = bRawStatic && (StaticHit.ImpactNormal.Z < 0.45f) && (StaticHit.Distance < 380.f);
	if (bStaticAhead)
	{
		bHardBlocked = true;
	}

	// Smoothly offset laterally to bypass a stopped/parked obstacle if the adjacent side is clear!
	float DesiredLat = 0.f;
	if (bObstacleAhead && LeaderSpd < 180.f && !bStaticAhead)
	{
		FHitResult SideHit;
		const bool bLeftBlocked = GetWorld()->SweepSingleByChannel(SideHit, RayStart - Right * 230.f,
			RayStart - Right * 230.f + Fwd * 850.f, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(46.f), Q)
			&& SideHit.ImpactNormal.Z < 0.45f;
		if (!bLeftBlocked) DesiredLat = -230.f;
	}
	AILateralOffset = FMath::FInterpTo(AILateralOffset, DesiredLat, Dt, 2.2f);

	// 4) Stuck recovery: ONLY reverse briefly if genuinely nose-pressed into a vertical wall (< 200cm) for > 2.2s AND rear is clear!
	if (AIReverseTimer > 0.f)
	{
		AIReverseTimer -= Dt;
		FHitResult RearHit;
		const bool bRearWall = GetWorld()->SweepSingleByChannel(RearHit, RayStart, RayStart - Fwd * 240.f, FQuat::Identity,
			ECC_WorldStatic, FCollisionShape::MakeSphere(46.f), Q) && RearHit.ImpactNormal.Z < 0.45f;
		if (bRearWall)
		{
			AIReverseTimer = 0.f;
			ThrottleIn = 0.f;
			BrakeIn = 1.f;
			HandbrakeIn = 1.f;
		}
		else
		{
			ThrottleIn = -0.35f;
			BrakeIn = 0.f;
			HandbrakeIn = 0.f;
			SteerIn = -0.55f;
		}
		return;
	}
	if (bStaticAhead && StaticHit.Distance < 210.f && Spd < 35.f)
	{
		AIStuckTimer += Dt;
		if (AIStuckTimer > 2.2f)
		{
			AIStuckTimer = 0.f;
			AIReverseTimer = 0.90f;
			return;
		}
	}
	else
	{
		AIStuckTimer = 0.f;
	}

	// 5) Steer smoothly toward look-ahead point + lateral bypass offset
	const float LookDist = FMath::Clamp(520.f + Spd * 0.45f, 520.f, 1100.f);
	FVector LookPos, LookDir;
	At(AI_S + LookDist, LookPos, LookDir);
	const FVector LookRight(-LookDir.Y, LookDir.X, 0.f);
	const FVector TargetPt = LookPos + LookRight * AILateralOffset;
	const FVector Want = (TargetPt - MyLoc).GetSafeNormal2D();
	const float Cross = Fwd.X * Want.Y - Fwd.Y * Want.X;
	SteerIn = FMath::Clamp(FMath::Asin(FMath::Clamp(Cross, -1.f, 1.f)) / FMath::DegreesToRadians(MaxSteerDeg) * 1.25f, -1.f, 1.f);

	// 6) Smooth throttle / IDM car-following braking (uses dedicated BrakeIn -> NEVER triggers reverse oscillation!)
	const float FwdSpdNow = FVector::DotProduct(Velocity, Fwd);
	if (bHardBlocked)
	{
		ThrottleIn = 0.f;
		if (FwdSpdNow > 30.f)
		{
			BrakeIn = 0.85f;
			HandbrakeIn = (Spd > 260.f) ? 0.35f : 0.85f;
		}
		else
		{
			BrakeIn = 1.f;
			HandbrakeIn = 1.f;
		}
	}
	else
	{
		if (bObstacleAhead && ClosestVehGap < BrakeLook)
		{
			TargetSpd = FMath::Min(TargetSpd, LeaderSpd * FMath::Clamp((ClosestVehGap - 750.f) / 1000.f, 0.f, 1.f));
		}
		if (FwdSpdNow > TargetSpd + 110.f)
		{
			ThrottleIn = 0.f;
			BrakeIn = FMath::Clamp((FwdSpdNow - TargetSpd) / 800.f, 0.15f, 0.75f);
			HandbrakeIn = 0.f;
		}
		else
		{
			BrakeIn = 0.f;
			ThrottleIn = (FwdSpdNow < TargetSpd * 0.94f) ? FMath::Clamp((TargetSpd - FwdSpdNow) / 700.f, 0.18f, 0.55f) : 0.08f;
			HandbrakeIn = 0.f;
		}
	}
}

// ============================================================================
// Substepped 4-Wheel High-Speed Vehicle Physics (GTA-grade handling!)
// ============================================================================

void APWRVehicle::SimulateSubstep(float SubDt)
{
	if (SubDt <= 0.f) return;

	const FTransform XF = GetActorTransform();
	const FVector Fwd = GetActorForwardVector();
	const FVector Right = GetActorRightVector();
	const FVector Up = GetActorUpVector();
	const float FwdSpeed = FVector::DotProduct(Velocity, Fwd);
	const float Speed2D = Velocity.Size2D();
	const bool bCanDrive = (!bWrecked && ActionState == EPWRCarAction::None);

	// Clean GTA/Forza stop-to-reverse hysteresis + dedicated AI BrakeIn (eliminates forward/reverse oscillation!)
	float Gas = 0.f;
	float ServiceBrake = bCanDrive ? FMath::Clamp(BrakeIn, 0.f, 1.f) : 0.f;
	const float ThrotUse = DriverPawn ? SmoothedThrottle : ThrottleIn;
	if (bCanDrive && ServiceBrake < 0.05f)
	{
		if (ThrotUse > 0.05f)
		{
			if (FwdSpeed < -35.f)
			{
				ServiceBrake = ThrotUse;
				ReverseHoldTimer = 0.f;
			}
			else if (bInReverseDrive && FwdSpeed < 10.f)
			{
				ReverseHoldTimer += SubDt;
				if (ReverseHoldTimer >= 0.14f)
				{
					bInReverseDrive = false;
					ReverseHoldTimer = 0.f;
					Gas = ThrotUse;
				}
				else
				{
					ServiceBrake = 0.85f;
				}
			}
			else
			{
				bInReverseDrive = false;
				ReverseHoldTimer = 0.f;
				Gas = ThrotUse;
			}
		}
		else if (ThrotUse < -0.05f)
		{
			if (FwdSpeed > 35.f)
			{
				ServiceBrake = -ThrotUse;
				ReverseHoldTimer = 0.f;
				bInReverseDrive = false;
			}
			else if (!bInReverseDrive)
			{
				// Brief 0.18s dead-stop hold before shifting into reverse so braking to a stop NEVER lurches backward!
				ServiceBrake = 0.90f;
				ReverseHoldTimer += SubDt;
				if (ReverseHoldTimer >= 0.18f || (!DriverPawn && AIReverseTimer > 0.f))
				{
					bInReverseDrive = true;
					ReverseHoldTimer = 0.f;
				}
			}
			else
			{
				Gas = ThrotUse * 0.56f; // Smooth controlled reverse
			}
		}
		else
		{
			ReverseHoldTimer = 0.f;
			if (FMath::Abs(FwdSpeed) < 20.f) bInReverseDrive = false;
		}
	}
	bBraking = (ServiceBrake > 0.1f) || (HandbrakeIn > 0.1f);
	bHandbraking = (HandbrakeIn > 0.1f) && bCanDrive;

	// Speed-sensitive progressive steering (uses smoothed input so keyboard driving feels silky & analog!)
	const float SpeedSteerScale = FMath::Lerp(1.0f, 0.26f, FMath::Clamp(Speed2D / 5200.f, 0.f, 1.f));
	float DamagePull = 0.f;
	if (Wheels.Num() == 4)
	{
		DamagePull = (Wheels[0].BentDeg - Wheels[1].BentDeg) * 0.028f;
	}
	const float SteerRaw = bCanDrive ? (DriverPawn ? SmoothedSteer : SteerIn) : 0.f;
	// Gentle nonlinear curve (fine precision near center, full lock at extremes)
	const float SteerCurved = FMath::Sign(SteerRaw) * FMath::Lerp(FMath::Abs(SteerRaw), SteerRaw * SteerRaw, 0.35f);
	const float SteerTarget = FMath::Clamp(SteerCurved * SpeedSteerScale + DamagePull, -1.f, 1.f) * MaxSteerDeg;

	// Engine health power scaling + sputtering when badly damaged
	float PowerScale = bWrecked ? 0.f : FMath::Lerp(0.32f, 1.0f, EngineHealth);
	if (EngineHealth < 0.35f && !bWrecked)
	{
		if (FMath::Sin(GetWorld()->GetTimeSeconds() * 21.f) > 0.45f) PowerScale *= 0.22f;
	}
	// Realistic 6-speed torque curve (punchy launch + strong mid-range pull up to 150+ mph!)
	static const float GearMult[] = {1.55f, 1.0f, 1.48f, 1.20f, 1.00f, 0.85f, 0.72f, 0.62f}; // idx = Gear + 1
	const float GMult = GearMult[FMath::Clamp(CurrentGear + 1, 0, 7)];
	// Subtle peak-torque band in mid-high RPM
	const float RpmBand = 0.88f + 0.24f * FMath::Sin(FMath::Clamp((EngineRPM - 900.f) / 6000.f, 0.f, 1.f) * PI);

	FVector Force = FVector::ZeroVector;
	FVector GroundNormalSum = FVector::ZeroVector;
	int32 Grounded = 0;

	const bool bUpsideDown = (Up.Z < 0.25f);
	UpsideDownTimer = bUpsideDown ? (UpsideDownTimer + SubDt) : FMath::Max(0.f, UpsideDownTimer - SubDt * 2.f);

	// Pre-compute grounded wheel count estimate for exact per-substep impulse anti-overshoot clamping
	int32 PrevGrounded = 0;
	for (const FPWRWheel& Wc : Wheels) { if (Wc.bGrounded) ++PrevGrounded; }
	const float WheelMassShare = MassKg / float(FMath::Max(1, PrevGrounded));

	for (int32 i = 0; i < Wheels.Num(); ++i)
	{
		FPWRWheel& W = Wheels[i];
		W.Steer = FMath::FInterpTo(W.Steer, W.bSteerable ? SteerTarget : 0.f, SubDt, 11.5f);
		W.bGrounded = false;

		const float EffectiveRadius = W.bDetached ? 8.f : W.Radius;
		const float MountZ = W.Radius + W.RestLength * 0.75f;
		const FVector WorldMount = XF.TransformPosition(FVector(W.LocalOffset.X, W.LocalOffset.Y, MountZ));
		// Small 10cm sphere sweep starting INSIDE the wheel arch (Up * 24cm) on ECC_WorldStatic:
		// glides smoothly over road triangle seams & curbs, and NEVER snags overhead canopies/roofs/cars!
		const float SweepRad = FMath::Min(10.f, EffectiveRadius * 0.4f);
		const FVector SweepStart = WorldMount + Up * 24.f;
		const FVector SweepEnd = WorldMount - Up * (W.RestLength + EffectiveRadius + 16.f - SweepRad);

		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRSusp), false, this);
		Q.AddIgnoredActor(this);
		if (DriverPawn) Q.AddIgnoredActor(DriverPawn);
		if (SeatedNPCDriver) Q.AddIgnoredActor(SeatedNPCDriver);
		for (const TObjectPtr<APWRCharacter>& P : PassengerPawns) { if (IsValid(P)) Q.AddIgnoredActor(P); }
		bool bHit = !bUpsideDown && GetWorld()->SweepSingleByChannel(
			Hit, SweepStart, SweepEnd, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(SweepRad), Q);
		// Reject steeply sloped walls / overhead starts (only accept drivable ground below the wheel arch)
		if (bHit && (Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.42f))
		{
			bHit = !bUpsideDown && GetWorld()->LineTraceSingleByChannel(
				Hit, WorldMount + Up * 22.f, WorldMount - Up * (W.RestLength + EffectiveRadius + 16.f), ECC_WorldStatic, Q);
			if (bHit && Hit.ImpactNormal.Z < 0.42f) bHit = false;
		}

		float Len = W.RestLength + 10.f;
		if (bHit)
		{
			const float DistFromMount = FVector::DotProduct(WorldMount - Hit.ImpactPoint, Up);
			Len = FMath::Clamp(DistFromMount - EffectiveRadius, 4.f, W.RestLength + 14.f);
			W.bGrounded = true;
			W.ContactPoint = Hit.ImpactPoint;
			// Clamp normal pitch so curb/seam triangle edges NEVER launch the car sideways or backward!
			FVector SafeN = Hit.ImpactNormal.GetSafeNormal();
			if (SafeN.Z < 0.78f)
			{
				SafeN = FMath::Lerp(FVector::UpVector, SafeN, 0.35f).GetSafeNormal();
			}
			GroundNormalSum += SafeN;
			++Grounded;

			const float Comp = FMath::Clamp((W.RestLength - Len) / FMath::Max(1.f, W.RestLength), 0.f, 1.45f);
			// Clamp CompVel to +/-220 cm/s so road steps/seams NEVER trigger 20G damper explosions!
			const float CompVel = FMath::Clamp((W.LastLen - Len) / SubDt, -220.f, 220.f);
			W.Compression = Comp;
			const float MaxSuspForce = MassKg * 981.f * 1.15f;
			const float SuspForce = FMath::Clamp(SpringK * Comp + DamperC * CompVel, 0.f, MaxSuspForce);
			// Apply suspension primarily along car Up with mild SafeN blend (zero backward curb/seam kicks!)
			const FVector SuspDir = (Up * 0.85f + SafeN * 0.15f).GetSafeNormal();
			Force += SuspDir * SuspForce;

			if (W.bDetached && Speed2D > 220.f && FMath::FRand() < 0.22f)
			{
				SpawnSparks(Hit.ImpactPoint + FVector(0, 0, 8.f), SafeN, 2);
			}

			// Tire frame
			const FRotator WRot = GetActorRotation() + FRotator(0.f, W.Steer, 0.f);
			const FVector WFwd = FVector::VectorPlaneProject(WRot.Vector(), SafeN).GetSafeNormal();
			const FVector WRight = FVector::CrossProduct(SafeN, WFwd).GetSafeNormal();

			const FVector RVec = Hit.ImpactPoint - GetActorLocation();
			const FVector WorldAng = XF.TransformVectorNoScale(AngularVel);
			const FVector TireVel = Velocity + FVector::CrossProduct(WorldAng, RVec);
			const float VLong = FVector::DotProduct(TireVel, WFwd);
			const float VLat = FVector::DotProduct(TireVel, WRight);

			const bool bRear = (i >= 2);
			// Dynamic weight transfer: braking loads front tires, accelerating loads rear tires!
			const float Transfer = (bRear ? (Gas * 0.18f - ServiceBrake * 0.20f) : (ServiceBrake * 0.22f - Gas * 0.14f));
			const float WheelLoad = FMath::Max(MassKg * 981.f * 0.20f, SuspForce) * (1.f + Transfer);

			float Mu = Grip;
			if (W.bDetached) Mu *= 0.22f;
			if (bRear && bHandbraking) Mu *= 0.26f; // Crisp GTA handbrake drift!

			// Pacejka-style saturating cornering force with exact anti-overshoot impulse clamp
			const float MaxLat = WheelLoad * Mu * 1.45f;
			const float MaxLatImpulseStop = (FMath::Abs(VLat) * WheelMassShare / SubDt) * 0.88f;
			const float LatStiff = ((bRear && bHandbraking) ? 460.f : 3800.f) * (MassKg / 1500.f);
			const float RawLat = FMath::Min(FMath::Abs(VLat) * LatStiff, FMath::Min(MaxLat, MaxLatImpulseStop));
			const float LatForce = -FMath::Sign(VLat) * RawLat;
			Force += WRight * LatForce;

			// Longitudinal drive + brake force (UE kg*cm/s^2 = N * 100!) with smooth rolling & anti-overshoot braking
			float LongForce = 0.f;
			if (!W.bDetached)
			{
				if (W.bDriven && FMath::Abs(Gas) > 0.02f)
				{
					const float SpeedCap = (Gas > 0.f) ? MaxSpeedCms : (MaxSpeedCms * 0.34f);
					if (FMath::Abs(FwdSpeed) < SpeedCap)
					{
						LongForce += Gas * (EngineForceN * 100.f * 0.26f) * GMult * RpmBand * PowerScale;
					}
				}
				const float BrakeAmt = ServiceBrake + (bRear ? (bHandbraking ? 1.45f : 0.f) : 0.f);
				const float MaxLongStop = (FMath::Abs(VLong) * WheelMassShare / SubDt) * 0.92f;
				if (BrakeAmt > 0.02f)
				{
					const float BrakeMag = FMath::Min(MaxLongStop, BrakeAmt * BrakeForceN * 100.f * 0.34f);
					LongForce -= FMath::Sign(VLong) * BrakeMag;
				}
				// Smooth rolling resistance ramp around 0 so stopped cars NEVER sign-flip back and forth!
				const float RollRamp = FMath::Clamp(VLong / 40.f, -1.f, 1.f);
				LongForce -= RollRamp * (Rolling * 22.f);
				if (!DriverPawn && !bAIDrive && !bTrafficPromoted)
				{
					if (Speed2D < 260.f)
					{
						const float ParkHold = FMath::Min(MaxLongStop, FMath::Abs(VLong) * MassKg * 4.5f);
						LongForce -= FMath::Sign(VLong) * ParkHold;
					}
				}
				else if (FMath::Abs(Gas) < 0.04f && BrakeAmt < 0.04f && FMath::Abs(VLong) < 35.f)
				{
					LongForce = -FMath::Sign(VLong) * FMath::Min(MaxLongStop, FMath::Abs(VLong) * MassKg * 3.0f);
				}
			}
			else
			{
				const float MaxDragStop = (FMath::Abs(VLong) * WheelMassShare / SubDt) * 0.90f;
				LongForce -= FMath::Sign(VLong) * FMath::Min(MaxDragStop, WheelLoad * 0.45f);
			}
			const float MaxLong = WheelLoad * Mu * 1.65f;
			LongForce = FMath::Clamp(LongForce, -MaxLong, MaxLong);
			Force += WFwd * LongForce;

			// Tire slip for screech audio & billowing tire smoke (burnouts + drifts!)
			const bool bBurnout = (bRear && Gas > 0.7f && Speed2D < 950.f && (bHandbraking || CurrentGear == 1));
			W.SlipRatio = FMath::Clamp(
				(FMath::Abs(VLat) / 420.f)
				+ ((bRear && bHandbraking && Speed2D > 260.f) ? 0.95f : 0.f)
				+ (bBurnout ? 0.85f : 0.f),
				0.f, 1.6f);
			if (W.SlipRatio > 0.70f && (Speed2D > 350.f || bBurnout) && FMath::FRand() < 0.16f)
			{
				SpawnVolumetricPuff(Hit.ImpactPoint + FVector(0, 0, 14.f), 3, 0.85f);
			}

			if (!W.bDetached)
			{
				const float WheelSpin = (bRear && bHandbraking && !bBurnout) ? 0.f
					: (bBurnout ? (2200.f / FMath::Max(10.f, W.Radius)) : (VLong / FMath::Max(10.f, W.Radius)));
				W.Spin = FMath::Fmod(W.Spin + FMath::RadiansToDegrees(WheelSpin) * SubDt, 360.f);
			}
		}
		else
		{
			W.Compression = 0.f;
			W.SlipRatio = 0.f;
		}
		W.LastLen = Len;
		W.VisualLen = FMath::FInterpTo(W.VisualLen, Len, SubDt, 28.f);

		if (W.Mesh && !W.bDetached)
		{
			const float VisualZ = MountZ - W.VisualLen;
			W.Mesh->SetRelativeLocation(FVector(W.LocalOffset.X, W.LocalOffset.Y, VisualZ));
			const float Flip = (W.LocalOffset.Y > 0.f) ? 180.f : 0.f;
			const float Wobble = W.BentDeg * FMath::Sin(FMath::DegreesToRadians(W.Spin));
			const float PitchSpin = (Flip > 90.f) ? W.Spin : -W.Spin;
			W.Mesh->SetRelativeRotation(FRotator(PitchSpin, W.Steer + Flip + Wobble * 0.5f, W.BentDeg));
		}
	}

	// Aerodynamic drag + gravity
	const float VMag = Velocity.Size();
	if (VMag > 1.f)
	{
		Force += -(Velocity / VMag) * (0.0038f * (Drag / 0.30f) * VMag * VMag);
	}
	Force += FVector(0, 0, -MassKg * 981.f);
	Velocity += Force * (SubDt / MassKg);

	// Clean dead-stop hold when braking to rest or parked (zero creep or micro-oscillation!)
	if (Grounded >= 2 && FMath::Abs(Gas) < 0.04f)
	{
		if (bBraking && Velocity.Size2D() < 24.f)
		{
			Velocity.X = 0.f;
			Velocity.Y = 0.f;
			AngularVel.Z = 0.f;
		}
		else if (!DriverPawn && !bAIDrive && !bTrafficPromoted && ActionState == EPWRCarAction::None && Velocity.Size2D() < 45.f)
		{
			Velocity.X = 0.f;
			Velocity.Y = 0.f;
			AngularVel.Z = 0.f;
		}
	}

	// ---- Orientation, Weight Transfer & Smooth Ackermann Yaw Stability
	FRotator Rot = GetActorRotation();
	if (Grounded >= 2 && !bUpsideDown)
	{
		const float Wheelbase = FMath::Max(160.f, FMath::Abs(WheelFrontX - WheelRearX));
		const float AvgFrontSteer = (Wheels.Num() >= 2) ? (0.5f * (Wheels[0].Steer + Wheels[1].Steer)) : SteerTarget;
		const float TurnDir = (FwdSpeed >= -10.f) ? 1.f : -1.f;
		const float DriftBoost = bHandbraking ? 1.55f : 1.0f;
		const float TargetYawRate = TurnDir * FMath::Tan(FMath::DegreesToRadians(AvgFrontSteer)) * (FMath::Abs(FwdSpeed) / Wheelbase) * DriftBoost;
		AngularVel.Z = FMath::FInterpTo(AngularVel.Z, FMath::Clamp(TargetYawRate, -2.7f, 2.7f), SubDt, bHandbraking ? 5.5f : 9.5f);
		AngularVel.X = FMath::FInterpTo(AngularVel.X, 0.f, SubDt, 8.f);
		AngularVel.Y = FMath::FInterpTo(AngularVel.Y, 0.f, SubDt, 8.f);

		const FVector AvgN = GroundNormalSum.GetSafeNormal();
		const FVector ProjFwd = FVector::VectorPlaneProject(Fwd, AvgN).GetSafeNormal();
		const FRotator GroundRot = FRotationMatrix::MakeFromXZ(ProjFwd, AvgN).Rotator();

		const float LatAccel = FMath::Clamp(AngularVel.Z * FwdSpeed * 0.0018f, -8.5f, 8.5f);
		const float DivePitch = FMath::Clamp((ServiceBrake * 3.8f - Gas * 2.5f) * FMath::Clamp(Speed2D / 500.f, 0.f, 1.f), -4.0f, 4.8f);
		float MissingRoll = 0.f, MissingPitch = 0.f;
		if (Wheels.Num() == 4)
		{
			if (Wheels[0].bDetached) { MissingRoll -= 5.5f; MissingPitch -= 4.5f; }
			if (Wheels[1].bDetached) { MissingRoll += 5.5f; MissingPitch -= 4.5f; }
			if (Wheels[2].bDetached) { MissingRoll -= 5.5f; MissingPitch += 4.5f; }
			if (Wheels[3].bDetached) { MissingRoll += 5.5f; MissingPitch += 4.5f; }
		}

		Rot.Pitch = FMath::FInterpTo(Rot.Pitch, GroundRot.Pitch - DivePitch + MissingPitch, SubDt, 9.5f);
		Rot.Roll = FMath::FInterpTo(Rot.Roll, GroundRot.Roll + LatAccel + MissingRoll, SubDt, 9.5f);
		Rot.Yaw += FMath::RadiansToDegrees(AngularVel.Z) * SubDt;
	}
	else
	{
		// Airborne / rollover! GTA V rock-back when flipped upside down + gravity settling so cars NEVER stick vertically nose-up!
		if (bUpsideDown && DriverPawn && FMath::Abs(SteerIn) > 0.1f)
		{
			AngularVel.X += SteerIn * 5.0f * SubDt;
		}
		const float Damp = (Velocity.Size() < 350.f) ? 2.8f : 0.85f;
		AngularVel *= FMath::Max(0.f, 1.f - Damp * SubDt);
		Rot.Yaw += FMath::RadiansToDegrees(AngularVel.Z) * SubDt;
		Rot.Pitch += FMath::RadiansToDegrees(AngularVel.Y) * SubDt;
		Rot.Roll += FMath::RadiansToDegrees(AngularVel.X) * SubDt;

		// Prevent nose-stand / vertical stick-up when burning, exploding, or settling on the road!
		Rot.Pitch = FMath::Clamp(Rot.Pitch, -56.f, 56.f);
		if (Velocity.Size() < 420.f || bOnFire || bWrecked)
		{
			Rot.Pitch = FMath::FInterpTo(Rot.Pitch, 0.f, SubDt, 3.6f);
			const float TargetRestRoll = (FMath::Abs(FRotator::NormalizeAxis(Rot.Roll)) > 95.f) ? 180.f : 0.f;
			Rot.Roll = FMath::FInterpTo(FRotator::NormalizeAxis(Rot.Roll), TargetRestRoll, SubDt, 2.4f);
		}
	}

	// Rotate live 3D interior steering wheel proportionally to front wheel steering!
	if (SteerWheel && Wheels.Num() >= 1)
	{
		CurrentSteerVisual = FMath::FInterpTo(CurrentSteerVisual, Wheels[0].Steer, SubDt, 16.f);
		const float TiltPitch = bIsElectricCart ? -53.13f : -18.f;
		SteerWheel->SetRelativeRotation(FQuat(FRotator(TiltPitch, 0.f, 0.f)) * FQuat(FRotator(0.f, 0.f, CurrentSteerVisual * 13.f)));
	}

	FVector NextLoc = GetActorLocation() + Velocity * SubDt;

	// Track last safe grounded road/terrain position for void-recovery failsafe
	if (Grounded >= 3 && !bUpsideDown && NextLoc.Z > -300.f)
	{
		LastSafeGroundPos = NextLoc;
		bHasSafeGroundPos = true;
	}

	// Anti-tunneling vertical floor clamp: ONLY triggers on genuine underbody penetration (never fights rest suspension!)
	{
		FCollisionQueryParams FloorQ(SCENE_QUERY_STAT(PWRCarFloorClamp), false, this);
		FloorQ.AddIgnoredActor(this);
		if (DriverPawn) FloorQ.AddIgnoredActor(DriverPawn);
		if (SeatedNPCDriver) FloorQ.AddIgnoredActor(SeatedNPCDriver);
		for (const TObjectPtr<APWRCharacter>& P : PassengerPawns) { if (IsValid(P)) FloorQ.AddIgnoredActor(P); }

		// Rest suspension equilibrium places actor origin at GroundZ + 0cm; only rescue if sinking below GroundZ - 5cm!
		const float MinClearance = bUpsideDown ? 42.f : -5.f;
		FHitResult FloorHit;
		const FVector TraceTop = NextLoc + FVector(0.f, 0.f, 65.f);
		const FVector TraceBot = NextLoc - FVector(0.f, 0.f, 120.f);
		const bool bFloor = GetWorld()->LineTraceSingleByChannel(FloorHit, TraceTop, TraceBot, ECC_WorldStatic, FloorQ);
		if (bFloor && FloorHit.ImpactNormal.Z > 0.45f && FloorHit.ImpactPoint.Z < NextLoc.Z + 50.f)
		{
			const float MinAllowedZ = FloorHit.ImpactPoint.Z + MinClearance;
			if (NextLoc.Z < MinAllowedZ)
			{
				NextLoc.Z = MinAllowedZ;
				if (Velocity.Z < 0.f) Velocity.Z = 0.f;
			}
		}
	}

	// Hard void / drop-out-of-world rescue failsafe: if a car ever somehow drops below the world, snap back onto terrain!
	if (NextLoc.Z < -900.f)
	{
		FCollisionQueryParams RescueQ(SCENE_QUERY_STAT(PWRCarVoidRescue), false, this);
		RescueQ.AddIgnoredActor(this);
		if (DriverPawn) RescueQ.AddIgnoredActor(DriverPawn);
		for (const TObjectPtr<APWRCharacter>& P : PassengerPawns) { if (IsValid(P)) RescueQ.AddIgnoredActor(P); }
		FHitResult SkyHit;
		const FVector SkyStart(NextLoc.X, NextLoc.Y, 12000.f);
		const FVector SkyEnd(NextLoc.X, NextLoc.Y, -600.f);
		if (GetWorld()->LineTraceSingleByChannel(SkyHit, SkyStart, SkyEnd, ECC_Visibility, RescueQ) && SkyHit.ImpactNormal.Z > 0.4f)
		{
			NextLoc = SkyHit.ImpactPoint + FVector(0.f, 0.f, 75.f);
		}
		else if (bHasSafeGroundPos)
		{
			NextLoc = LastSafeGroundPos + FVector(0.f, 0.f, 95.f);
		}
		else
		{
			NextLoc.Z = 350.f;
		}
		Velocity = FVector::ZeroVector;
		AngularVel = FVector::ZeroVector;
		Rot.Pitch = 0.f;
		Rot.Roll = 0.f;
	}

	SetActorLocationAndRotation(NextLoc, Rot, false);
}

// ============================================================================
// World, Car-to-Car & Realistic Pedestrian Run-Over Collisions
// ============================================================================

void APWRVehicle::ResolveWorldCollisions(const FVector& PrevLoc, float SubDt)
{
	UWorld* W = GetWorld();
	if (!W) return;
	const FVector CurrLoc = GetActorLocation();
	const FVector Step = CurrLoc - PrevLoc;
	if (Step.SizeSquared() < 0.01f) return;

	const FQuat RotQ = GetActorQuat();
	// Raised & inset hull OBB (bottom clearance >= 46cm) so road seams, crowns, ramps & rolled curbs pass cleanly beneath!
	const float BoxHalfZ = FMath::Max(18.f, HullHalfExtents.Z - 32.f);
	const float CenterZ = FMath::Max(HullHalfExtents.Z + 40.f, 46.f + BoxHalfZ);
	const FVector LocalCenterOffset = RotQ.RotateVector(FVector(0.f, 0.f, CenterZ));
	FVector CenterOffset = LocalCenterOffset;
	FVector BoxExt(FMath::Max(40.f, HullHalfExtents.X - 18.f), FMath::Max(30.f, HullHalfExtents.Y - 12.f), BoxHalfZ);

	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRCarHull), false, this);
	Q.AddIgnoredActor(this);
	if (DriverPawn) Q.AddIgnoredActor(DriverPawn);
	if (SeatedNPCDriver) Q.AddIgnoredActor(SeatedNPCDriver);
	for (const TObjectPtr<APWRCharacter>& P : PassengerPawns) { if (IsValid(P)) Q.AddIgnoredActor(P); }

	const bool bUpright = (GetActorUpVector().Z > 0.45f);
	const auto HitNormal = [](const FHitResult& H)
	{
		// Use Hit.Normal (well-defined sweep/depenetration normal; never noisy triangle-edge ImpactNormal!)
		const FVector HN = H.Normal.GetSafeNormal();
		return HN.IsNearlyZero() ? H.ImpactNormal.GetSafeNormal() : HN;
	};
	// NEVER treat drivable road slopes, ramps, low curbs, or road-terrain seams as walls at ANY speed!
	const auto IsDrivable = [&](const FHitResult& H)
	{
		const float NZ = HitNormal(H).Z;
		return bUpright && (NZ > 0.48f || (NZ > 0.20f && H.ImpactPoint.Z < CurrLoc.Z + 38.f));
	};

	// A sweep only reports the first thing it touches. Look past paint and slopes, or a wall right behind them is missed.
	FHitResult Hit;
	bool bHit = false;
	for (int32 Try = 0; Try < 4; ++Try)
	{
		Hit = FHitResult();
		if (!W->SweepSingleByChannel(Hit, PrevLoc + CenterOffset, CurrLoc + CenterOffset, RotQ,
			ECC_WorldStatic, FCollisionShape::MakeBox(BoxExt), Q) || !Hit.bBlockingHit)
		{
			break;
		}
		const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(Hit.GetComponent());
		const UStaticMesh* SM = SMC ? SMC->GetStaticMesh() : nullptr;
		const FString MName = SM ? SM->GetName() : FString();
		// Never snag on painted road markings meshes
		if (MName.Contains(TEXT("SiteMarkings")) || MName.StartsWith(TEXT("GMark_")) || MName == TEXT("pwr_markings"))
		{
			Q.AddIgnoredComponent(SMC);
			continue;
		}
		if (IsDrivable(Hit))
		{
			// One mesh can hold both the slope and the wall, so raise the bottom of the box instead of ignoring the mesh
			const float Raise = BoxExt.Z * 0.30f;
			BoxExt.Z -= Raise;
			CenterOffset += RotQ.RotateVector(FVector(0.f, 0.f, Raise));
			continue;
		}
		bHit = true;
		break;
	}

	if (!bHit || !Hit.bStartPenetrating)
	{
		LastFreeLoc = PrevLoc;
		bHasLastFreeLoc = true;
	}

	if (bHit)
	{
		// Plowing into a static parked HISM car? Promote it to a live APWRVehicle so it flies & crumples!
		if (UHierarchicalInstancedStaticMeshComponent* HISM = Cast<UHierarchicalInstancedStaticMeshComponent>(Hit.GetComponent()))
		{
			if (Hit.Item != INDEX_NONE && HISM->GetStaticMesh())
			{
				FString PColor, PKind;
				if (ParseCarMeshName(HISM->GetStaticMesh()->GetName(), PColor, PKind))
				{
					FTransform CarXF;
					if (HISM->GetInstanceTransform(Hit.Item, CarXF, true))
					{
						HISM->RemoveInstance(Hit.Item);
						SpawnDrivableCar(W, CarXF, PColor, PKind, FVector::ZeroVector);
						return;
					}
				}
			}
		}

		const FVector N = HitNormal(Hit);
		const float Closing = -FVector::DotProduct(Velocity, N);

		// Smooth horizontal-projected depenetration
		FVector PushN = N;
		if (bUpright && N.Z < 0.48f)
		{
			const FVector HorizN(N.X, N.Y, 0.f);
			if (HorizN.SizeSquared() > 0.04f) PushN = HorizN.GetSafeNormal();
		}

		const float Inward = FMath::Max(0.f, -FVector::DotProduct(Step, PushN));
		if (Hit.bStartPenetrating)
		{
			// Already touching: never go deeper, and ease out at most 6cm per substep so there is no backward jump
			const float Push = (Hit.PenetrationDepth > 0.1f) ? FMath::Min(Hit.PenetrationDepth + 0.15f, 6.f) : 0.f;
			AddActorWorldOffset(PushN * (Inward + Push), false);

			// If the middle of the car reached the far side of a wall, the push above would finish the job. Put it back instead.
			FHitResult Through;
			const FVector Now = GetActorLocation();
			if (bHasLastFreeLoc && FVector::DistSquared(Now, LastFreeLoc) < FMath::Square(600.f)
				&& W->LineTraceSingleByChannel(Through, LastFreeLoc + CenterOffset, Now + CenterOffset, ECC_WorldStatic, Q)
				&& !Through.bStartPenetrating && !IsDrivable(Through))
			{
				SetActorLocation(LastFreeLoc, false, nullptr, ETeleportType::TeleportPhysics);
				Velocity = FVector(0.f, 0.f, FMath::Min(Velocity.Z, 0.f));
			}
		}
		else if (Inward > 0.f)
		{
			// Stop at the point of contact, slide the rest of the step along the wall, and stop at a second wall in a corner
			const FVector Contact = PrevLoc + Step * Hit.Time + PushN * 0.1f;
			const FVector Slide = (Step + PushN * Inward) * (1.f - Hit.Time);
			float SlideT = 1.f;
			FHitResult Corner;
			if (Slide.SizeSquared() > 0.01f
				&& W->SweepSingleByChannel(Corner, Contact + CenterOffset, Contact + Slide + CenterOffset, RotQ,
					ECC_WorldStatic, FCollisionShape::MakeBox(BoxExt), Q)
				&& !Corner.bStartPenetrating && !IsDrivable(Corner)
				&& FVector::DotProduct(Slide.GetSafeNormal(), HitNormal(Corner)) < -0.2f)
			{
				SlideT = Corner.Time;
			}
			SetActorLocation(Contact + Slide * SlideT, false);
		}

		if (Closing > 20.f)
		{
			const bool bHardWall = (N.Z < 0.48f) || (Closing > 650.f);
			// Speed-gated restitution: 0.0 below 500 cm/s so cars slide smoothly along walls instead of glitching back & forth!
			const float Restitution = (bHardWall && Closing > 500.f)
				? FMath::Lerp(0.0f, 0.18f, FMath::Clamp((Closing - 500.f) / 1400.f, 0.f, 1.f))
				: 0.0f;
			const FVector Vn = PushN * FVector::DotProduct(Velocity, PushN);
			const FVector Vt = Velocity - Vn;
			Velocity = Vt * (bHardWall ? 0.88f : 0.96f) - Vn * Restitution;

			if (bHardWall && Closing > 280.f && WasRecentlyPlayerDriven())
			{
				const FTransform XF = GetActorTransform();
				// Dramatic 3D off-center spin-out & rollover torque (only for player-driven cars; AI cars never self-destruct off-screen!)
				const FVector LocalHit = XF.InverseTransformPosition(Hit.ImpactPoint);
				const FVector LocalN = XF.InverseTransformVectorNoScale(PushN);
				const FVector Torque = FVector::CrossProduct(LocalHit * 0.01f, LocalN * (Closing * 0.0038f));
				AngularVel.Z += FMath::Clamp(Torque.Z, -4.5f, 4.5f);
				AngularVel.X += FMath::Clamp(Torque.X * 0.60f, -3.8f, 3.8f);
				AngularVel.Y += FMath::Clamp(Torque.Y * 0.50f, -3.2f, 3.2f);
				if (Closing > 1500.f && FMath::Abs(LocalHit.Y) > HullHalfExtents.Y * 0.45f)
				{
					Velocity.Z += FMath::Clamp(Closing * 0.16f, 140.f, 450.f);
					AngularVel.X += FMath::Sign(LocalHit.Y) * FMath::Clamp(Closing * 0.0016f, 1.4f, 4.2f);
				}

				ApplyCrashDamage(Hit.ImpactPoint, N, Closing);
			}
			else if (bHardWall && !WasRecentlyPlayerDriven())
			{
				// AI/unoccupied car gently deflects off walls without crashing or catching fire
				Velocity *= 0.45f;
			}
			else if (Closing > 140.f && N.Z < 0.5f && FMath::FRand() < 0.35f)
			{
				SpawnSparks(Hit.ImpactPoint, N, 4);
			}
		}
	}
}

void APWRVehicle::ResolveVehicleCollisions(float SubDt)
{
	UWorld* W = GetWorld();
	if (!W) return;
	const FVector MyLoc = GetActorLocation();
	const FVector2D MyFwd2(GetActorForwardVector().X, GetActorForwardVector().Y);
	const FVector2D AX0 = MyFwd2.GetSafeNormal();
	const FVector2D AX1(-AX0.Y, AX0.X);
	const float MyBroad = FMath::Sqrt(HullHalfExtents.X * HullHalfExtents.X + HullHalfExtents.Y * HullHalfExtents.Y);

	for (TActorIterator<APWRVehicle> It(W); It; ++It)
	{
		APWRVehicle* Other = *It;
		if (!Other || Other == this || Other < this) continue;

		const FVector OtherLoc = Other->GetActorLocation();
		const FVector Delta = OtherLoc - MyLoc;
		if (FMath::Abs(Delta.Z) > 145.f) continue;

		const float OtherBroad = FMath::Sqrt(
			Other->HullHalfExtents.X * Other->HullHalfExtents.X +
			Other->HullHalfExtents.Y * Other->HullHalfExtents.Y);
		if (Delta.SizeSquared2D() > FMath::Square(MyBroad + OtherBroad + 15.f)) continue;

		// Exact 2D Oriented Bounding Box (OBB) Separating Axis Theorem (SAT) test!
		// Returns exact minimum translation vector (MTV) ONLY when hulls genuinely intersect — ZERO ghost pushing!
		const FVector2D OtherFwd2(Other->GetActorForwardVector().X, Other->GetActorForwardVector().Y);
		const FVector2D BX0 = OtherFwd2.GetSafeNormal();
		const FVector2D BX1(-BX0.Y, BX0.X);
		const FVector2D D2(Delta.X, Delta.Y);

		const float aX = HullHalfExtents.X - 6.f;
		const float aY = HullHalfExtents.Y - 4.f;
		const float bX = Other->HullHalfExtents.X - 6.f;
		const float bY = Other->HullHalfExtents.Y - 4.f;

		const FVector2D Axes[4] = { AX0, AX1, BX0, BX1 };
		float MinOverlap = FLT_MAX;
		FVector2D BestAxis = FVector2D::UnitX();
		bool bSeparated = false;

		for (int32 k = 0; k < 4; ++k)
		{
			const FVector2D& Axis = Axes[k];
			const float DistProj = FVector2D::DotProduct(D2, Axis);
			const float Ra = aX * FMath::Abs(FVector2D::DotProduct(AX0, Axis)) + aY * FMath::Abs(FVector2D::DotProduct(AX1, Axis));
			const float Rb = bX * FMath::Abs(FVector2D::DotProduct(BX0, Axis)) + bY * FMath::Abs(FVector2D::DotProduct(BX1, Axis));
			const float Overlap = (Ra + Rb) - FMath::Abs(DistProj);
			if (Overlap <= 0.f)
			{
				bSeparated = true;
				break;
			}
			if (Overlap < MinOverlap)
			{
				MinOverlap = Overlap;
				BestAxis = (DistProj >= 0.f) ? Axis : -Axis;
			}
		}
		if (bSeparated || MinOverlap <= 0.05f) continue;

		// MTV points from this -> Other
		const FVector N(BestAxis.X, BestAxis.Y, 0.f);
		const float Sep = FMath::Min(MinOverlap + 0.35f, 16.f);
		const float TotalMass = MassKg + Other->MassKg;
		AddActorWorldOffset(-N * (Sep * (Other->MassKg / TotalMass)), false);
		Other->AddActorWorldOffset(N * (Sep * (MassKg / TotalMass)), false);

		const FVector RelVel = Velocity - Other->Velocity;
		const float Closing = FVector::DotProduct(RelVel, N);
		if (Closing > 25.f)
		{
			// Low-speed nudge slides smoothly (e=0.05); high-speed crash bounces crisply (e=0.30)
			const float e = (Closing > 350.f)
				? FMath::Lerp(0.05f, 0.30f, FMath::Clamp((Closing - 350.f) / 1400.f, 0.f, 1.f))
				: 0.05f;
			const float J = (1.f + e) * Closing / (1.f / MassKg + 1.f / Other->MassKg);
			Velocity -= N * (J / MassKg);
			Other->Velocity += N * (J / Other->MassKg);

			const FVector HitPt = (MyLoc + OtherLoc) * 0.5f + FVector(0, 0, 75.f);
			if (Closing > 180.f)
			{
				const FVector LocalA = GetActorTransform().InverseTransformPosition(HitPt);
				const FVector LocalNA = GetActorTransform().InverseTransformVectorNoScale(-N);
				const FVector TqA = FVector::CrossProduct(LocalA * 0.01f, LocalNA * Closing * 0.0036f);
				AngularVel.Z += FMath::Clamp(TqA.Z, -4.5f, 4.5f);
				AngularVel.X += FMath::Clamp(TqA.X * 0.55f, -3.5f, 3.5f);

				const FVector LocalB = Other->GetActorTransform().InverseTransformPosition(HitPt);
				const FVector LocalNB = Other->GetActorTransform().InverseTransformVectorNoScale(N);
				const FVector TqB = FVector::CrossProduct(LocalB * 0.01f, LocalNB * Closing * 0.0036f);
				Other->AngularVel.Z += FMath::Clamp(TqB.Z, -4.5f, 4.5f);
				Other->AngularVel.X += FMath::Clamp(TqB.X * 0.65f, -4.f, 4.f);

				// T-bone flip! High-speed side impact pops the struck car up & rolls it!
				if (Closing > 1300.f)
				{
					Other->Velocity.Z += FMath::Clamp(Closing * 0.16f, 120.f, 440.f);
					Other->AngularVel.X += FMath::Sign(LocalB.Y + 0.1f) * FMath::Clamp(Closing * 0.0018f, 1.5f, 4.5f);
				}
			}

			// AI-to-AI bumps NEVER cause off-screen pileups, fire, or wrecks; only player-involved collisions do!
			const bool bPlayerInvolved = WasRecentlyPlayerDriven() || Other->WasRecentlyPlayerDriven();
			if (bPlayerInvolved)
			{
				if (Other->bAIDrive && Closing > 300.f) Other->bAIDrive = false;
				if (bAIDrive && Closing > 300.f) bAIDrive = false;
				if (Closing > 220.f)
				{
					ApplyCrashDamage(HitPt, -N, Closing);
					Other->ApplyCrashDamage(HitPt, N, Closing);
				}
			}
			else
			{
				Velocity *= 0.55f;
				Other->Velocity *= 0.55f;
			}
		}
	}
}

void APWRVehicle::ResolvePedestrianHits(float SubDt)
{
	const float Spd = Velocity.Size2D();
	if (Spd < 95.f) return; // < ~2 mph
	UWorld* W = GetWorld();
	if (!W) return;

	const FTransform XF = GetActorTransform();
	const FVector MyLoc = GetActorLocation();
	const float SearchRad = HullHalfExtents.X + 115.f;

	auto TestActor = [&](AActor* Ped, bool bAlreadyRagdoll)
	{
		if (!Ped || Ped == DriverPawn || Ped == SeatedNPCDriver || Ped == HijackVictim || IsPassenger(Ped)) return;
		if (VictimCooldowns.Contains(Ped)) return;
		if (FVector::DistSquared2D(Ped->GetActorLocation(), MyLoc) > SearchRad * SearchRad) return;

		const FVector Loc = XF.InverseTransformPosition(Ped->GetActorLocation());
		if (FMath::Abs(Loc.X) < HullHalfExtents.X + 34.f &&
			FMath::Abs(Loc.Y) < HullHalfExtents.Y + 34.f &&
			Loc.Z > -35.f && Loc.Z < HullHalfExtents.Z * 2.f + 95.f)
		{
			if (bAlreadyRagdoll)
			{
				// Driving OVER a downed ragdoll: realistic suspension thump + body nudge!
				VictimCooldowns.Add(Ped, 0.7f);
				PlayProceduralOneShot(6, 0.55f);
				Velocity.Z += 42.f;
				CamShakeMag = FMath::Max(CamShakeMag, 0.8f);
				if (APWRNPC* N = Cast<APWRNPC>(Ped)) N->PWRRagdoll(Velocity * 0.25f + FVector(0, 0, 75.f), 4.f);
				return;
			}
			VictimCooldowns.Add(Ped, 0.9f);
			ApplyPedestrianHit(Ped, Velocity, Ped->GetActorLocation());
		}
	};

	// Check ALL NPCs
	for (TActorIterator<APWRNPC> It(W); It; ++It)
	{
		if (It->IsSeatedInCar()) continue;
		TestActor(*It, It->IsRagdolling());
	}
	// Check Player on foot! (Cars genuinely run over the player too!)
	if (APWRCharacter* PC = Cast<APWRCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		TestActor(PC, PC->IsRagdolling());
	}
}

void APWRVehicle::ApplyPedestrianHit(AActor* Other, const FVector& ImpactVel, const FVector& ContactPt)
{
	const float Spd = ImpactVel.Size2D();
	const FVector Dir = ImpactVel.GetSafeNormal2D();
	const FVector Side = (ContactPt - GetActorLocation()).GetSafeNormal2D();

	// Speed-tiered hyper-realistic GTA pedestrian impact physics!
	FVector Impulse = FVector::ZeroVector;
	float RagDur = 4.f;
	bool bJustShove = false;

	if (Spd < 300.f) // 2 - 7 mph: bumper shove & stumble!
	{
		bJustShove = true;
		Impulse = Dir * 260.f + Side * 140.f + FVector(0, 0, 95.f);
	}
	else if (Spd < 850.f) // 7 - 19 mph: knockdown ragdoll!
	{
		Impulse = ImpactVel * 0.55f + Side * 180.f + FVector(0, 0, 175.f);
		RagDur = 4.5f;
	}
	else if (Spd < 2100.f) // 19 - 47 mph: launch pedestrian (ZERO damage to car!)
	{
		Impulse = ImpactVel * 0.62f + Side * 160.f + FVector(0, 0, 340.f);
		RagDur = 6.0f;
	}
	else // 47 - 150+ mph: over-the-roof launch (ZERO damage to car!)
	{
		Impulse = ImpactVel * 0.72f + Side * 240.f + FVector(0, 0, FMath::Clamp(Spd * 0.24f, 420.f, 780.f));
		RagDur = 7.5f;
	}

	PlayProceduralOneShot(6, FMath::Clamp(Spd / 1200.f, 0.35f, 1.0f));
	CamShakeMag = FMath::Max(CamShakeMag, FMath::Clamp(Spd / 1200.f, 0.3f, 1.8f));
	Velocity *= FMath::Lerp(0.98f, 0.94f, FMath::Clamp(Spd / 1800.f, 0.f, 1.f));

	if (APWRCharacter* PC = Cast<APWRCharacter>(Other))
	{
		PC->ReceiveVehicleHit(Spd, Impulse, RagDur, bJustShove);
		// Startled AI driver slams on brakes after hitting the player
		if (bAIDrive || bTrafficPromoted)
		{
			Velocity *= 0.25f;
		}
		return;
	}

	if (APWRNPC* N = Cast<APWRNPC>(Other))
	{
		N->ReceiveVehicleHit(DriverPawn ? Cast<AActor>(DriverPawn) : Cast<AActor>(this), Impulse, Spd);
	}
}

// ============================================================================
// Devastating 3D Crash Damage, Vertex Crumpling, Detached Doors/Wheels, Fire!
// ============================================================================

void APWRVehicle::ApplyCrashDamage(const FVector& WorldHitPoint, const FVector& WorldNormal, float ImpactSpeedCms)
{
	SetActorTickInterval(0.f);
	if (CrashCooldown > 0.f) return;
	CrashCooldown = 0.12f;

	const float Severity = FMath::Clamp((ImpactSpeedCms - 180.f) / 2100.f, 0.08f, 1.5f);
	const FTransform XF = GetActorTransform();
	const FVector LocalPt = XF.InverseTransformPosition(WorldHitPoint);
	const FVector LocalN = XF.InverseTransformVectorNoScale(WorldNormal).GetSafeNormal();

	int32 Zone = 0;
	if (FMath::Abs(LocalPt.X) >= FMath::Abs(LocalPt.Y) * 1.15f)
		Zone = (LocalPt.X >= 0.f) ? 0 : 1; // Front / Rear
	else
		Zone = (LocalPt.Y < 0.f) ? 2 : 3;  // Left / Right

	ZoneDamage[Zone] = FMath::Clamp(ZoneDamage[Zone] + Severity * 0.72f, 0.f, 1.f);
	BodyHealth = FMath::Clamp(BodyHealth - Severity * 0.36f, 0.f, 1.f);
	if (Zone == 0 || Severity > 0.50f)
	{
		EngineHealth = FMath::Clamp(EngineHealth - Severity * (Zone == 0 ? 0.50f : 0.25f), 0.f, 1.f);
	}
	// Severe high-speed collisions injure/kill occupants realistically (open-cab EUC has less crash protection!)
	const float OccupantDmgThresh = bIsElectricCart ? 0.38f : 0.62f;
	if (Severity > OccupantDmgThresh && DriverPawn)
	{
		if (APWRCharacter* Drv = Cast<APWRCharacter>(DriverPawn))
		{
			const float CrashDmg = (Severity - OccupantDmgThresh) * (bIsElectricCart ? 140.f : 115.f);
			if (CrashDmg >= Drv->GetPlayerHealth())
			{
				ExitImmediate();
				Drv->ApplyPlayerDamage(CrashDmg + 10.f, TEXT("FATAL VEHICLE COLLISION"), WorldNormal * 420.f + FVector(0, 0, 180.f));
			}
			else
			{
				Drv->ApplyPlayerDamage(CrashDmg, TEXT("VEHICLE COLLISION"));
			}
		}
	}

	// 1) Dramatic 3D vertex crumpling + scuffed metal darkening!
	DeformBodyAt(LocalPt, LocalN, Severity);

	// 2) Break headlights / taillights on the impacted side!
	if (Zone == 0 && Severity > 0.30f)
	{
		if (LocalPt.Y <= 25.f) { bHeadlightBrokenL = true; if (HeadlightL) HeadlightL->SetVisibility(false); }
		if (LocalPt.Y >= -25.f) { bHeadlightBrokenR = true; if (HeadlightR) HeadlightR->SetVisibility(false); }
	}
	else if (Zone == 1 && Severity > 0.35f)
	{
		if (LocalPt.Y <= 25.f) { bTaillightBrokenL = true; if (TaillightL) TaillightL->SetIntensity(0.f); }
		if (LocalPt.Y >= -25.f) { bTaillightBrokenR = true; if (TaillightR) TaillightR->SetIntensity(0.f); }
	}

	// 3) Driver door bends ajar or RIPS COMPLETELY OFF on heavy left-side crashes!
	if (Zone == 2 && !bDoorDetached)
	{
		if (Severity > 0.62f || ZoneDamage[2] > 0.78f)
		{
			DetachDriverDoor(WorldNormal);
		}
		else if (Severity > 0.25f)
		{
			DoorTargetDeg = FMath::Clamp(DoorTargetDeg + Severity * 35.f, 12.f, 52.f);
		}
	}

	// 4) Wheel bending & catastrophic wheel shear-off
	for (int32 i = 0; i < Wheels.Num(); ++i)
	{
		FPWRWheel& W = Wheels[i];
		if (W.bDetached) continue;
		const float DistToWheel = FVector::Dist2D(LocalPt, W.LocalOffset);
		if (DistToWheel < 155.f)
		{
			W.Damage += Severity * FMath::Lerp(1.15f, 0.38f, DistToWheel / 155.f);
			W.BentDeg = FMath::Clamp(W.BentDeg + FMath::FRandRange(-18.f, 18.f) * Severity, -28.f, 28.f);
			if (W.Damage >= 0.92f || (ImpactSpeedCms > 1400.f && DistToWheel < 105.f))
			{
				DetachWheel(i, WorldNormal);
			}
		}
	}

	// 5) Spiderweb crack windshield on medium hits, blow out completely on hard hits!
	if (!bGlassShattered && Severity > 0.55f)
	{
		ShatterGlass();
	}
	else if (!bGlassCracked && Severity > 0.24f)
	{
		CrackWindshield();
	}

	// 6) Shower of glowing sparks + painted metal debris chunks + layered crash audio + camera punch!
	SpawnSparks(WorldHitPoint, WorldNormal, FMath::Clamp(int32(8 + Severity * 20), 8, 28));
	SpawnDebrisChunks(WorldHitPoint, WorldNormal, FMath::Clamp(int32(3 + Severity * 9), 3, 12), false);
	PlayProceduralOneShot(0, FMath::Clamp(Severity, 0.3f, 1.2f));
	CamShakeMag = FMath::Max(CamShakeMag, FMath::Clamp(Severity * 8.5f, 1.2f, 9.5f));

	// Alert nearby NPCs to gawk or panic!
	if (Severity > 0.28f)
	{
		APWRNPC::BroadcastWorldEvent(GetWorld(), WorldHitPoint, 2600.f, 0, DriverPawn ? Cast<AActor>(DriverPawn) : Cast<AActor>(this));
	}

	// 7) Engine fire / instant explosion on catastrophic 95+ mph slam
	if (EngineHealth <= 0.10f && !bOnFire && !bWrecked)
	{
		bOnFire = true;
		FireTimer = 0.f;
		APWRNPC::BroadcastWorldEvent(GetWorld(), GetActorLocation(), 3200.f, 1, this);
		if (GEngine && DriverPawn)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.5f, FColor(255, 80, 30), TEXT("ENGINE ON FIRE — BAIL OUT! [E]"));
		}
	}
	if (ImpactSpeedCms > 3600.f && !bWrecked)
	{
		TriggerExplosion();
	}
}

bool APWRVehicle::EnsureCrumpleMesh()
{
	if (bCrumpleInit) return CrumpleSections.Num() > 0;
	bCrumpleInit = true;
	if (!Body || !Body->GetStaticMesh() || !CrumpleMesh) return false;

	UStaticMesh* SM = Body->GetStaticMesh();
	const FStaticMeshRenderData* RD = SM->GetRenderData();
	if (!RD || RD->LODResources.Num() == 0) return false;

	const FStaticMeshLODResources& LOD = RD->LODResources[0];
	const FPositionVertexBuffer& PosBuf = LOD.VertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& VertBuf = LOD.VertexBuffers.StaticMeshVertexBuffer;
	const FIndexArrayView Indices = LOD.IndexBuffer.GetArrayView();
	if (PosBuf.GetNumVertices() == 0 || Indices.Num() == 0) return false;

	CrumpleMesh->ClearAllMeshSections();
	CrumpleSections.Reset();

	for (int32 s = 0; s < LOD.Sections.Num(); ++s)
	{
		const FStaticMeshSection& Sec = LOD.Sections[s];
		if (Sec.NumTriangles == 0) continue;

		FPWRCrumpleSection CS;
		CS.MaterialIndex = Sec.MaterialIndex;
		UMaterialInterface* Mat = Body->GetMaterial(Sec.MaterialIndex);
		CS.bIsGlass = (Mat && Mat->GetName().Contains(TEXT("glass")));

		TMap<uint32, int32> Remap;
		const uint32 NumIdx = Sec.NumTriangles * 3;
		CS.Tris.Reserve(NumIdx);
		for (uint32 k = 0; k < NumIdx; ++k)
		{
			const uint32 OrigIdx = Indices[Sec.FirstIndex + k];
			if (int32* Found = Remap.Find(OrigIdx))
			{
				CS.Tris.Add(*Found);
			}
			else
			{
				const int32 NewIdx = CS.Verts.Num();
				Remap.Add(OrigIdx, NewIdx);
				const FVector P = FVector(PosBuf.VertexPosition(OrigIdx));
				const FVector N = FVector(VertBuf.VertexTangentZ(OrigIdx));
				const FVector2D UV = FVector2D(VertBuf.GetVertexUV(OrigIdx, 0));
				CS.RestVerts.Add(P);
				CS.Verts.Add(P);
				CS.Normals.Add(N);
				CS.UVs.Add(UV);
				CS.Colors.Add(FLinearColor::White);
				CS.Tris.Add(NewIdx);
			}
		}

		TArray<FProcMeshTangent> EmptyTangents;
		CrumpleMesh->CreateMeshSection_LinearColor(CrumpleSections.Num(), CS.Verts, CS.Tris, CS.Normals, CS.UVs, CS.Colors, EmptyTangents, false);
		if (Mat) CrumpleMesh->SetMaterial(CrumpleSections.Num(), Mat);
		CrumpleSections.Add(MoveTemp(CS));
	}

	if (CrumpleSections.Num() > 0)
	{
		Body->SetVisibility(false);
		CrumpleMesh->SetVisibility(true);
		return true;
	}
	return false;
}

void APWRVehicle::DeformBodyAt(const FVector& LocalPoint, const FVector& LocalNormal, float Severity)
{
	if (!EnsureCrumpleMesh()) return;
	const float Radius = FMath::Clamp(95.f + Severity * 165.f, 95.f, 275.f);
	const float Depth = FMath::Clamp(16.f + Severity * 64.f, 14.f, 88.f);
	const FVector PushDir = LocalNormal.GetSafeNormal();

	TArray<FProcMeshTangent> EmptyTangents;
	for (int32 s = 0; s < CrumpleSections.Num(); ++s)
	{
		FPWRCrumpleSection& CS = CrumpleSections[s];
		bool bChanged = false;
		for (int32 i = 0; i < CS.Verts.Num(); ++i)
		{
			FVector& V = CS.Verts[i];
			const float Dist = FVector::Dist(V, LocalPoint);
			if (Dist < Radius)
			{
				const float T = 1.f - (Dist / Radius);
				const float Falloff = T * T;
				// Crisp sheet-metal folding creases!
				const float Crinkle = 1.f + 0.42f * FMath::Sin(V.X * 0.14f + V.Y * 0.19f) * FMath::Cos(V.Z * 0.17f);
				FVector Delta = PushDir * (Falloff * Depth * Crinkle);
				// Dramatic V-buckled hood on frontal crash!
				if (LocalPoint.X > 90.f && V.X > 55.f && V.Z > 64.f)
				{
					Delta.Z += Falloff * Depth * 0.48f * (1.f - FMath::Abs(V.Y) / FMath::Max(60.f, HullHalfExtents.Y));
				}
				const FVector Candidate = V + Delta;
				const FVector TotalDisp = Candidate - CS.RestVerts[i];
				if (TotalDisp.Size() > 86.f)
					V = CS.RestVerts[i] + TotalDisp.GetSafeNormal() * 86.f;
				else
					V = Candidate;

				// Darken vertex colors where sheet metal is crushed/scuffed
				const float Scuff = FMath::Clamp(1.f - TotalDisp.Size() / 90.f, 0.25f, 1.f);
				CS.Colors[i] = FLinearColor(Scuff, Scuff, Scuff, 1.f);
				bChanged = true;
			}
		}
		if (bChanged)
		{
			for (FVector& N : CS.Normals) N = FVector::ZeroVector;
			for (int32 t = 0; t + 2 < CS.Tris.Num(); t += 3)
			{
				const int32 i0 = CS.Tris[t], i1 = CS.Tris[t + 1], i2 = CS.Tris[t + 2];
				const FVector FN = FVector::CrossProduct(CS.Verts[i2] - CS.Verts[i0], CS.Verts[i1] - CS.Verts[i0]);
				CS.Normals[i0] += FN;
				CS.Normals[i1] += FN;
				CS.Normals[i2] += FN;
			}
			for (FVector& N : CS.Normals) N = N.IsNearlyZero() ? FVector::UpVector : N.GetSafeNormal();
			CrumpleMesh->UpdateMeshSection_LinearColor(s, CS.Verts, CS.Normals, CS.UVs, CS.Colors, EmptyTangents);
		}
	}
}

void APWRVehicle::DetachDriverDoor(const FVector& ImpulseDir)
{
	if (bDoorDetached || !DoorL) return;
	bDoorDetached = true;
	DoorL->SetVisibility(false);
	UWorld* W = GetWorld();
	if (W && DoorL->GetStaticMesh())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APWRCarDebris* D = W->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), DoorL->GetComponentLocation(), DoorL->GetComponentRotation(), SP))
		{
			const FVector Vel = Velocity * 0.5f + (-GetActorRightVector() * 0.7f + ImpulseDir * 0.3f) * 420.f + FVector(0, 0, 220.f);
			D->InitChunk(DoorL->GetStaticMesh(), LoadCarMI(*FString::Printf(TEXT("MI_%s"), *ColorName)), FVector::OneVector,
				Vel, FVector(FMath::FRandRange(-320.f, 320.f), FMath::FRandRange(-320.f, 320.f), FMath::FRandRange(-420.f, 420.f)), 14.f, true);
		}
	}
	if (GEngine && DriverPawn)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor(255, 165, 65), TEXT("DRIVER DOOR RIPPED OFF!"));
	}
}

void APWRVehicle::DetachWheel(int32 WheelIdx, const FVector& ImpulseDir)
{
	if (!Wheels.IsValidIndex(WheelIdx) || Wheels[WheelIdx].bDetached) return;
	FPWRWheel& W = Wheels[WheelIdx];
	W.bDetached = true;
	W.Damage = 1.f;
	const FVector WorldLoc = W.Mesh ? W.Mesh->GetComponentLocation() : GetActorLocation();
	if (W.Mesh) W.Mesh->SetVisibility(false);

	UWorld* World = GetWorld();
	if (World && W.Mesh && W.Mesh->GetStaticMesh())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APWRCarDebris* D = World->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, GetActorRotation(), SP))
		{
			const FVector OutDir = (W.LocalOffset.Y < 0.f ? -GetActorRightVector() : GetActorRightVector()) * 0.65f + ImpulseDir * 0.35f;
			D->InitChunk(W.Mesh->GetStaticMesh(), nullptr, FVector::OneVector,
				Velocity * 0.55f + OutDir * 460.f + FVector(0, 0, 260.f),
				FVector(FMath::FRandRange(-520.f, 520.f), FMath::FRandRange(-520.f, 520.f), FMath::FRandRange(-420.f, 420.f)), 14.f, true);
		}
	}
	if (GEngine && DriverPawn)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor(255, 150, 60), TEXT("WHEEL TORN OFF!"));
	}
}

void APWRVehicle::CrackWindshield()
{
	if (bGlassCracked || bGlassShattered) return;
	bGlassCracked = true;
	UMaterialInterface* CrackedMat = LoadCarMI(TEXT("MI_car_glass_cracked"));
	if (CrackedMat && EnsureCrumpleMesh())
	{
		for (int32 s = 0; s < CrumpleSections.Num(); ++s)
		{
			if (CrumpleSections[s].bIsGlass)
			{
				CrumpleMesh->SetMaterial(s, CrackedMat);
			}
		}
	}
	PlayProceduralOneShot(2, 0.55f);
}

void APWRVehicle::ShatterGlass()
{
	bGlassCracked = true;
	bGlassShattered = true;
	PlayProceduralOneShot(2, 1.f);
	const FVector WindLoc = GetActorTransform().TransformPosition(FVector(HullHalfExtents.X * 0.36f, 0.f, 134.f));
	SpawnDebrisChunks(WindLoc, GetActorForwardVector() + FVector(0, 0, 0.35f), 14, true);

	if (EnsureCrumpleMesh())
	{
		UMaterialInterface* CrackedMat = LoadCarMI(TEXT("MI_car_glass_cracked"));
		for (int32 s = 0; s < CrumpleSections.Num(); ++s)
		{
			if (CrumpleSections[s].bIsGlass && CrackedMat)
			{
				CrumpleMesh->SetMaterial(s, CrackedMat);
			}
		}
	}
}

void APWRVehicle::TriggerExplosion()
{
	if (bWrecked) return;
	bWrecked = true;
	bOnFire = true;
	EngineHealth = 0.f;
	BodyHealth = 0.f;
	bAIDrive = false;
	bTrafficPromoted = false;
	StopAllEngineAudio();
	if (HeadlightL) HeadlightL->SetVisibility(false);
	if (HeadlightR) HeadlightR->SetVisibility(false);

	PlayProceduralOneShot(3, 1.f);
	CamShakeMag = 12.f;

	// Blast charred hull with realistic roll & yaw bounce (bounded pitch so wreck NEVER sticks nose-up vertically!)
	Velocity += FVector(FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(-260.f, 260.f), 340.f);
	AngularVel += FVector(FMath::FRandRange(-3.2f, 3.2f), FMath::FRandRange(-0.65f, 0.65f), FMath::FRandRange(-2.6f, 2.6f));
	DeformBodyAt(FVector(HullHalfExtents.X * 0.55f, 0.f, 100.f), FVector(-0.3f, 0.f, 0.9f), 1.4f);
	if (!bIsElectricCart) DetachDriverDoor(-GetActorRightVector());

	if (EnsureCrumpleMesh())
	{
		if (UMaterialInterface* CharMat = LoadCarMI(TEXT("MI_paint_black")))
		{
			for (int32 s = 0; s < CrumpleSections.Num(); ++s)
				CrumpleMesh->SetMaterial(s, CharMat);
		}
	}

	const FVector Loc = GetActorLocation() + FVector(0, 0, 95.f);
	SpawnDebrisChunks(Loc, FVector::UpVector, 16, false);
	SpawnSparks(Loc, FVector::UpVector, 24);
	for (int32 i = 0; i < 9; ++i)
	{
		SpawnVolumetricPuff(Loc + FVector(FMath::FRandRange(-110.f, 110.f), FMath::FRandRange(-85.f, 85.f), FMath::FRandRange(0.f, 75.f)),
			(i < 5) ? 2 : 1, 2.2f);
	}

	if (DriverPawn)
	{
		APawn* D = DriverPawn;
		ExitImmediate();
		if (APWRCharacter* C = Cast<APWRCharacter>(D))
		{
			const FVector BlastImp = (C->GetActorLocation() - Loc).GetSafeNormal2D() * 820.f + FVector(0, 0, 420.f);
			C->ApplyPlayerDamage(150.f, TEXT("VEHICLE EXPLOSION"), BlastImp);
		}
	}
	// Eject all passengers on explosion
	TArray<TObjectPtr<APWRCharacter>> EjectList = PassengerPawns;
	for (APWRCharacter* P : EjectList)
	{
		if (IsValid(P))
		{
			ExitPassenger(P);
			const FVector BlastImp = (P->GetActorLocation() - Loc).GetSafeNormal2D() * 820.f + FVector(0, 0, 420.f);
			P->ApplyPlayerDamage(150.f, TEXT("VEHICLE EXPLOSION"), BlastImp);
		}
	}

	// Chain-reaction blast to nearby vehicles & NPCs!
	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		if (*It == this) continue;
		const float Dist = FVector::Dist(It->GetActorLocation(), Loc);
		if (Dist < 1100.f)
		{
			const FVector Dir = (It->GetActorLocation() - Loc).GetSafeNormal2D();
			It->Velocity += Dir * (1100.f - Dist) * 0.75f + FVector(0, 0, 260.f);
			It->ApplyCrashDamage(It->GetActorLocation(), Dir, 1900.f);
		}
	}
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->IsSeatedInCar()) continue;
		const float Dist = FVector::Dist(It->GetActorLocation(), Loc);
		if (Dist < 1050.f)
		{
			const FVector Dir = (It->GetActorLocation() - Loc).GetSafeNormal2D();
			It->PWRRagdoll(Dir * (1050.f - Dist) * 0.95f + FVector(0, 0, 340.f), 6.f);
		}
	}
	APWRNPC::BroadcastWorldEvent(GetWorld(), Loc, 5000.f, 1, this);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor(255, 65, 25), TEXT("VEHICLE EXPLODED!"));
	}
}

// ============================================================================
// Volumetric Smoke / Fire Billboards, Sparks & Debris
// ============================================================================

void APWRVehicle::SpawnSparks(const FVector& WorldLoc, const FVector& Normal, int32 Count)
{
	UWorld* W = GetWorld();
	if (!W || GActiveDebrisCount > 75) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Glow = LoadCarMI(TEXT("MI_spark_glow"));
	if (!Glow) Glow = LoadCarMI(TEXT("MI_lamp"));
	if (!Cube) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 i = 0; i < Count && GActiveDebrisCount < 85; ++i)
	{
		if (APWRCarDebris* D = W->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, FRotator::ZeroRotator, SP))
		{
			const FVector Dir = (Normal + FVector(FMath::FRandRange(-0.85f, 0.85f), FMath::FRandRange(-0.85f, 0.85f), FMath::FRandRange(0.1f, 0.95f))).GetSafeNormal();
			D->InitChunk(Cube, Glow, FVector(0.12f, 0.03f, 0.03f), Dir * FMath::FRandRange(400.f, 1100.f),
				FVector(FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f)),
				FMath::FRandRange(0.24f, 0.58f), true);
		}
	}
}

void APWRVehicle::SpawnDebrisChunks(const FVector& WorldLoc, const FVector& Normal, int32 Count, bool bGlass)
{
	UWorld* W = GetWorld();
	if (!W || GActiveDebrisCount > 65) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Mat = bGlass ? LoadCarMI(TEXT("MI_car_glass_cracked")) : LoadCarMI(*FString::Printf(TEXT("MI_%s"), *ColorName));
	if (!Mat) Mat = LoadCarMI(bGlass ? TEXT("MI_glass_blue") : TEXT("MI_steel_dark"));
	if (!Cube) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 i = 0; i < Count && GActiveDebrisCount < 75; ++i)
	{
		if (APWRCarDebris* D = W->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, FRotator::ZeroRotator, SP))
		{
			const FVector Dir = (Normal + FVector(FMath::FRandRange(-0.75f, 0.75f), FMath::FRandRange(-0.75f, 0.75f), FMath::FRandRange(0.2f, 1.0f))).GetSafeNormal();
			const FVector Sc = bGlass
				? FVector(FMath::FRandRange(0.06f, 0.14f), FMath::FRandRange(0.05f, 0.12f), 0.015f)
				: FVector(FMath::FRandRange(0.16f, 0.44f), FMath::FRandRange(0.12f, 0.30f), 0.035f);
			D->InitChunk(Cube, Mat, Sc, Velocity * 0.35f + Dir * FMath::FRandRange(240.f, 760.f),
				FVector(FMath::FRandRange(-480.f, 480.f), FMath::FRandRange(-480.f, 480.f), FMath::FRandRange(-480.f, 480.f)),
				FMath::FRandRange(3.5f, 7.5f), true);
		}
	}
}

void APWRVehicle::SpawnVolumetricPuff(const FVector& WorldLoc, int32 PuffType, float SizeMult)
{
	UWorld* W = GetWorld();
	if (!W || GActiveDebrisCount > 80) return;

	const TCHAR* MatName = TEXT("MI_smoke_steam");
	float S0 = 0.55f, S1 = 2.4f, Life = 2.2f, PeakFade = 0.72f;
	bool bIsFire = false;
	FVector Vel(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-35.f, 35.f), 95.f);

	if (PuffType == 1) // Dense black engine / oil smoke
	{
		MatName = TEXT("MI_smoke_dark");
		S0 = 0.65f; S1 = 3.2f; Life = 2.8f; PeakFade = 0.86f;
		Vel = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 125.f) + Velocity * 0.18f;
	}
	else if (PuffType == 2) // Bright flickering fire flame!
	{
		MatName = TEXT("MI_fire_flame");
		S0 = 0.55f; S1 = 1.65f; Life = 0.62f; PeakFade = 0.94f; bIsFire = true;
		Vel = FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f), 185.f) + Velocity * 0.15f;
	}
	else if (PuffType == 3) // Tire burnout / drift smoke hugging asphalt
	{
		MatName = TEXT("MI_smoke_tire");
		S0 = 0.48f; S1 = 2.1f; Life = 1.5f; PeakFade = 0.60f;
		Vel = FVector(FMath::FRandRange(-55.f, 55.f), FMath::FRandRange(-55.f, 55.f), 32.f) - Velocity * 0.12f;
	}
	else // White radiator steam
	{
		Vel += Velocity * 0.22f;
	}

	UMaterialInterface* Mat = LoadCarMI(MatName);
	if (!Mat) Mat = LoadCarMI(TEXT("MI_plaster_grey"));
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APWRCarDebris* D = W->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, FRotator::ZeroRotator, SP))
	{
		D->InitSmokeBillboard(Mat, S0 * SizeMult, S1 * SizeMult, Vel, Life, PeakFade, bIsFire);
	}
}

void APWRVehicle::TickVFXAndFire(float Dt)
{
	const float BrakeCd = bIsElectricCart ? 85.f : 260.f;
	const float RunCd   = bIsElectricCart ? 22.f : 58.f;
	const float TailIntensity = bWrecked ? 0.f : (bBraking ? BrakeCd : (bHeadlightsOn ? RunCd : 0.f));
	if (TaillightL) TaillightL->SetIntensity(bTaillightBrokenL ? 0.f : TailIntensity);
	if (TaillightR) TaillightR->SetIntensity(bTaillightBrokenR ? 0.f : TailIntensity);

	if (UpsideDownTimer > 4.5f && !bOnFire && !bWrecked)
	{
		bOnFire = true;
		FireTimer = 0.f;
		APWRNPC::BroadcastWorldEvent(GetWorld(), GetActorLocation(), 2600.f, 1, this);
	}

	// Realistic billowing hood steam -> thick black oil smoke -> raging fire column!
	if (EngineHealth < 0.68f || bOnFire)
	{
		SmokeAccum += Dt;
		const float Rate = bOnFire ? 0.09f : FMath::Lerp(0.14f, 0.42f, EngineHealth / 0.68f);
		if (SmokeAccum >= Rate)
		{
			SmokeAccum = 0.f;
			const FVector Hood = GetActorTransform().TransformPosition(
				FVector(HullHalfExtents.X * 0.66f + FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-32.f, 32.f), 108.f));
			if (bOnFire)
			{
				SpawnVolumetricPuff(Hood, 2, 1.0f);                                // Flickering flame tongue
				SpawnVolumetricPuff(Hood + FVector(0, 0, 55.f), 1, 1.25f);         // Rising black smoke plume!
			}
			else if (EngineHealth < 0.34f)
			{
				SpawnVolumetricPuff(Hood, 1, 1.0f); // Dark oil smoke
			}
			else
			{
				SpawnVolumetricPuff(Hood, 0, 0.9f); // White radiator steam
			}
		}
	}

	if (bOnFire)
	{
		FireTimer += Dt;
		if (FireLight)
		{
			const float Flicker = 22000.f + 11000.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 34.f) * FMath::Cos(GetWorld()->GetTimeSeconds() * 19.f);
			FireLight->SetIntensity(bWrecked ? Flicker * 0.55f : Flicker);
		}
		if (!bWrecked && FireTimer > 5.4f)
		{
			TriggerExplosion();
		}
	}
}

// ============================================================================
// Authentic 4-Stroke Internal-Combustion Engine + Tire Screech + Wind DSP!
// ============================================================================

static FORCEINLINE float FastRandSigned(uint32& S)
{
	S ^= S << 13;
	S ^= S >> 17;
	S ^= S << 5;
	return (float(S & 0xFFFFu) / 32767.5f) - 1.f;
}

void APWRVehicle::TickGearboxAndAudio(float Dt)
{
	const float FwdSpd = FVector::DotProduct(Velocity, GetActorForwardVector());
	static const float GearTops[] = {0.f, 1380.f, 2320.f, 3380.f, 4550.f, 5750.f, 7000.f}; // cm/s -> up to 156 mph!

	StarterTimer = FMath::Max(0.f, StarterTimer - Dt);
	ExhaustPopTimer = FMath::Max(0.f, ExhaustPopTimer - Dt);

	if (bWrecked)
	{
		CurrentGear = 0;
		EngineRPM = FMath::FInterpTo(EngineRPM, 0.f, Dt, 5.f);
		return;
	}

	if (StarterTimer > 0.f)
	{
		EngineRPM = (StarterTimer > 0.18f) ? 340.f : 2150.f; // Crank -> ignition flare!
	}
	else if (FwdSpd < -40.f)
	{
		CurrentGear = -1;
		EngineRPM = FMath::Clamp(950.f + FMath::Abs(FwdSpd) * 3.4f, 880.f, 6100.f);
	}
	else if (FMath::Abs(FwdSpd) < 35.f && FMath::Abs(ThrottleIn) < 0.05f)
	{
		CurrentGear = 1;
		EngineRPM = FMath::FInterpTo(EngineRPM, 820.f, Dt, 6.f);
	}
	else
	{
		if (CurrentGear < 1) CurrentGear = 1;
		const float Lo = (CurrentGear > 1) ? GearTops[CurrentGear - 1] * 0.70f : 0.f;
		const float Hi = GearTops[FMath::Clamp(CurrentGear, 1, 6)];
		const float TargetRPM = FMath::Lerp(1400.f, 6800.f, FMath::Clamp((FwdSpd - Lo) / FMath::Max(450.f, Hi - Lo), 0.f, 1.f))
			+ FMath::Abs(ThrottleIn) * 520.f;
		EngineRPM = FMath::FInterpTo(EngineRPM, FMath::Clamp(TargetRPM, 820.f, 7200.f), Dt, 9.f);
		if (ShiftCooldown <= 0.f)
		{
			if (EngineRPM > 6450.f && CurrentGear < 6)
			{
				++CurrentGear;
				EngineRPM -= 1750.f;
				ShiftCooldown = 0.34f;
				ExhaustPopTimer = 0.11f; // Crisp upshift exhaust pop!
				CamShakeMag = FMath::Max(CamShakeMag, 0.38f);
			}
			else if (EngineRPM < 2200.f && CurrentGear > 1)
			{
				--CurrentGear;
				EngineRPM += 1200.f;
				ShiftCooldown = 0.34f;
			}
		}
	}

	// Compute max wheel tire slip for real-time tire screech!
	float MaxSlip = 0.f;
	for (const FPWRWheel& W : Wheels) MaxSlip = FMath::Max(MaxSlip, W.SlipRatio);

	// Real-world recorded 4-layer octave-locked RPM crossfade engine audio (I4 / V8 / Sport / EV)!
	// Native recorded RPMs of StuntRally/VDrift packs are exact octaves: 875, 1750, 3500, 7000 RPM.
	// Pitching each layer by (EngineRPM / NativeRPM[i]) guarantees 100% phase/pitch lock across every crossfade!
	if (DriverPawn && RealEngineLayers.Num() == 4)
	{
		static constexpr float NativeRpm[4] = { 875.f, 1750.f, 3500.f, 7000.f };
		const float Load = FMath::Clamp(FMath::Abs(ThrottleIn), 0.f, 1.f);
		const float SpeedFrac = FMath::Clamp(Velocity.Size2D() / FMath::Max(1.f, MaxSpeedCms), 0.f, 1.f);

		// Effective RPM: for EV cart, scale linearly with speed/load; for IC, use true EngineRPM
		const float EffRpm = bIsElectricCart
			? FMath::Lerp(850.f, 6200.f, FMath::Clamp(SpeedFrac * 0.85f + Load * 0.25f, 0.f, 1.f))
			: FMath::Clamp(EngineRPM, 750.f, 7800.f);

		// Log2 position along the 4 octave bands (0.0 = 875 RPM, 1.0 = 1750, 2.0 = 3500, 3.0 = 7000)
		const float LogBand = FMath::Clamp(FMath::Log2(FMath::Max(EffRpm, 450.f) / 875.f), 0.f, 3.f);

		// Per-vehicle-class tonal center
		float ClassPitch = 1.0f;
		if (Kind == TEXT("muscle") || Kind == TEXT("pickup")) ClassPitch = 0.78f;       // deep rumbling V8
		else if (Kind == TEXT("police"))                      ClassPitch = 0.84f;       // authoritative V8 cruiser
		else if (Kind == TEXT("coupe"))                       ClassPitch = 1.12f;       // crisp high-revving sports
		else if (Kind == TEXT("suv") || Kind == TEXT("van"))  ClassPitch = 0.90f;       // warm V6
		else if (bIsElectricCart)                             ClassPitch = 0.96f;       // smooth EV whine

		// Subtle gearshift torque-cut dip for crisp mechanical shifts
		const float ShiftDip = (ShiftCooldown > 0.14f) ? 0.62f : 1.0f;
		const float StarterFade = (StarterTimer > 0.f) ? FMath::Clamp(1.f - (StarterTimer / 0.55f) * 0.52f, 0.48f, 1.f) : 1.f;

		// Realistic dynamic range: audible warm idle immediately on startup, throaty roar under WOT
		const float RpmFrac = FMath::Clamp((EffRpm - 800.f) / 6000.f, 0.f, 1.f);
		const float MasterVol = bIsElectricCart
			? FMath::Lerp(0.18f, 0.72f, FMath::Clamp(SpeedFrac * 0.8f + Load * 0.4f, 0.f, 1.f))
			: FMath::Lerp(0.54f, 1.15f, Load * 0.65f + RpmFrac * 0.35f) * ShiftDip * StarterFade;

		// Dynamic Low-Pass Filter: clear warm idle & insulated 1st-person cabin, wide-open intake/exhaust roar under load!
		const float BaseLpf = bIsElectricCart
			? FMath::Lerp(1600.f, 5200.f, SpeedFrac)
			: FMath::Lerp(1550.f, 11500.f, FMath::Clamp(Load * 0.72f + RpmFrac * 0.38f, 0.f, 1.f));
		const float FinalLpf = (CamMode == 2) ? (BaseLpf * 0.58f) : BaseLpf;

		for (int32 i = 0; i < 4; ++i)
		{
			UAudioComponent* Layer = RealEngineLayers[i];
			if (!Layer) continue;
			if (Layer->GetPlayState() != EAudioComponentPlayState::Playing) Layer->Play();
			const float Dist = FMath::Abs(LogBand - float(i));
			// Equal-power cosine crossfade between adjacent octave bands
			const float Weight = (Dist < 1.f) ? FMath::Cos(Dist * HALF_PI) : 0.f;
			const float Gain = (Weight > 0.005f) ? (Weight * MasterVol) : 0.012f;
			const float ExactPitch = FMath::Clamp((EffRpm / NativeRpm[i]) * ClassPitch, 0.42f, 2.25f);
			Layer->SetVolumeMultiplier(Gain);
			Layer->SetPitchMultiplier(ExactPitch);
			Layer->SetLowPassFilterFrequency(FinalLpf);
		}
		return;
	}

	// Stream real-time 4-stroke combustion + exhaust formant + tire screech + high-speed wind audio!
	if (DriverPawn && EngineWave && EngineAudio && EngineAudio->IsPlaying())
	{
		if (EngineWave->GetAvailableAudioByteCount() < 4800)
		{
			constexpr int32 SR = 22050;
			constexpr int32 NSamp = 1024;
			TArray<int16> Buf;
			Buf.SetNumUninitialized(NSamp);

			const float Speed2DNow = Velocity.Size2D();
			const float CabinMuffle = (CamMode == 2 && !bIsElectricCart) ? 0.72f : 1.0f;

			if (bIsElectricCart)
			{
				// Authentic 48V Electric Utility Cart DSP:
				// Smooth traction motor inverter hum + planetary gear whine + subtle tire-on-asphalt roll + OSHA reverse beep!
				const float EvFrac = FMath::Clamp(Speed2DNow / FMath::Max(1.f, MaxSpeedCms), 0.f, 1.f);
				const float Load = FMath::Clamp(FMath::Abs(ThrottleIn), 0.f, 1.f);
				const float MotorHz = 165.f + EvFrac * 520.f + Load * 45.f;
				const float GearHz  = MotorHz * 3.12f; // planetary reduction gear mesh harmonic
				const bool bReversing = (FwdSpd < -25.f) || (ThrottleIn < -0.15f && FwdSpd <= 15.f);
				const float Active = (EvFrac > 0.008f || Load > 0.04f) ? 1.f : 0.f;
				for (int32 i = 0; i < NSamp; ++i)
				{
					const float White = FastRandSigned(RngState);
					NoiseLp += (White - NoiseLp) * 0.08f; // soft rubber tire roll
					WindLp  += (White - WindLp)  * 0.025f;

					EnginePhase += (2.f * PI * MotorHz) / SR;
					if (EnginePhase > 2.f * PI) EnginePhase -= 2.f * PI;
					ScreechPhase1 += (2.f * PI * GearHz) / SR;
					if (ScreechPhase1 > 2.f * PI) ScreechPhase1 -= 2.f * PI;

					// Warm electric hum (no harsh square buzz!)
					const float MotorVol = (0.025f + 0.095f * EvFrac + 0.085f * Load) * Active;
					const float GearVol  = (0.012f + 0.055f * EvFrac + 0.030f * Load) * Active;
					float Sample = FMath::Sin(EnginePhase) * MotorVol
					             + FMath::Sin(ScreechPhase1) * GearVol;
					// Subtle low-frequency tire/suspension roll on concrete & asphalt
					Sample += (NoiseLp * 0.14f + WindLp * 0.10f) * EvFrac;

					// Crisp OSHA intermittent reverse backup beep (1180 Hz, 0.40s on / 0.45s off)
					if (bReversing)
					{
						ReverseBeepTimer += 1.f / float(SR);
						if (ReverseBeepTimer > 0.85f) ReverseBeepTimer -= 0.85f;
						if (ReverseBeepTimer < 0.40f)
						{
							ScreechPhase2 += (2.f * PI * 1180.f) / SR;
							if (ScreechPhase2 > 2.f * PI) ScreechPhase2 -= 2.f * PI;
							const float Env = FMath::Min(1.f, ReverseBeepTimer * 40.f) * FMath::Min(1.f, (0.40f - ReverseBeepTimer) * 40.f);
							Sample += FMath::Sin(ScreechPhase2) * 0.13f * Env;
						}
					}
					else
					{
						ReverseBeepTimer = 0.f;
					}
					Buf[i] = (int16)FMath::Clamp(Sample * 32767.f, -32767.f, 32767.f);
				}
			}
			else
			{
				// Realistic 4-Stroke IC Engine Synthesizer:
				// Asymmetric combustion pulse train + deep exhaust resonator + intake growl + natural idle lope + off-throttle burble!
				const float FireFreq = FMath::Clamp((EngineRPM / 60.f) * (NumCylinders * 0.5f), 14.f, 310.f);
				const float RpmNorm  = FMath::Clamp((EngineRPM - 750.f) / 6000.f, 0.f, 1.f);
				const float Load     = FMath::Clamp(0.18f + 0.82f * FMath::Abs(ThrottleIn), 0.18f, 1.f);
				const float SpeedAlpha = FMath::Clamp(Speed2DNow / 5500.f, 0.f, 1.f);
				const float ScreechAmt = FMath::Clamp((MaxSlip - 0.52f) * 1.35f, 0.f, 1.f) * FMath::Clamp(Speed2DNow / 320.f, 0.15f, 1.f);

				// Two-pole resonant exhaust muffler filter (deep chesty idle, opens up smoothly under throttle)
				const float CutoffHz = (FMath::Lerp(145.f, 920.f, Load * 0.65f + RpmNorm * 0.35f) + FireFreq * 1.45f) * CabinMuffle;
				const float LpA = FMath::Clamp((2.f * PI * CutoffHz) / (SR + 2.f * PI * CutoffHz), 0.025f, 0.42f);
				const float ResHz = (NumCylinders >= 8) ? 84.f : (NumCylinders >= 6 ? 108.f : 128.f);
				const float W0 = 2.f * PI * ResHz / SR;
				const float ResR = 0.88f;
				const float C1 = 2.f * ResR * FMath::Cos(W0);
				const float C2 = ResR * ResR;

				for (int32 i = 0; i < NSamp; ++i)
				{
					const float White = FastRandSigned(RngState);
					NoiseLp += (White - NoiseLp) * 0.12f;

					float Sample = 0.f;
					if (StarterTimer > 0.18f)
					{
						// Realistic rhythmic starter motor compression chug
						EnginePhase += (2.f * PI * 5.2f) / SR;
						if (EnginePhase > 2.f * PI) EnginePhase -= 2.f * PI;
						const float Chug = 0.28f + 0.72f * FMath::Pow(FMath::Max(0.f, FMath::Sin(EnginePhase)), 1.6f);
						ScreechPhase1 += (2.f * PI * (235.f + 55.f * Chug)) / SR;
						if (ScreechPhase1 > 2.f * PI) ScreechPhase1 -= 2.f * PI;
						Sample = (FMath::Sin(ScreechPhase1) * 0.18f + NoiseLp * 0.28f) * Chug * 0.55f;
					}
					else
					{
						// Subtle cylinder-to-cylinder firing jitter for organic realism (eliminates robotic synth feel!)
						const float Jitter = 1.f + NoiseLp * (0.018f - 0.010f * RpmNorm);
						EnginePhase += (FireFreq * Jitter) / SR;
						if (EnginePhase >= 1.f) EnginePhase -= 1.f;

						const float TwoPiP = EnginePhase * 2.f * PI;
						// Asymmetric smoothed combustion pulse: sharp ignition rise, warm exponential exhaust decay
						const float Pulse = FMath::Exp(-3.4f * EnginePhase) * FMath::Sin(PI * FMath::Min(1.f, EnginePhase * 2.6f)) * 1.45f - 0.22f;
						const float H1 = FMath::Sin(TwoPiP);
						const float H2 = FMath::Sin(TwoPiP * 2.f + 0.42f) * (0.34f + 0.22f * Load);
						const float SubLope = FMath::Sin(TwoPiP * 0.5f + 0.18f) * ((NumCylinders >= 8) ? 0.52f : 0.26f);
						// Filtered intake air induction roar modulated by firing stroke
						const float Intake = NoiseLp * (0.18f + 0.52f * Load) * (0.50f + 0.50f * FMath::Max(0.f, H1));
						const float RawEng = Pulse * 0.72f + H1 * 0.58f + H2 + SubLope + Intake;

						const float FormantOut = RawEng * 0.18f + C1 * FormantY1 - C2 * FormantY2;
						FormantY2 = FormantY1;
						FormantY1 = FMath::Clamp(FormantOut, -2.0f, 2.0f);

						LpState1 += (RawEng + FormantY1 * 0.72f - LpState1) * LpA;
						LpState2 += (LpState1 - LpState2) * LpA;

						const float Driven = FMath::Tanh(LpState2 * (1.15f + 0.85f * Load));
						Sample += Driven * (0.18f + 0.16f * Load) * CabinMuffle;

						if (ExhaustPopTimer > 0.f)
						{
							// Deep low-passed exhaust crackle/burble on upshift/downshift
							Sample += NoiseLp * 0.34f * (ExhaustPopTimer / 0.11f) * CabinMuffle;
						}
					}

					if (ScreechAmt > 0.02f)
					{
						ScreechPhase1 += (2.f * PI * (740.f + 120.f * NoiseLp)) / SR;
						ScreechPhase2 += (2.f * PI * (1100.f + 150.f * NoiseLp)) / SR;
						if (ScreechPhase1 > 2.f * PI) ScreechPhase1 -= 2.f * PI;
						if (ScreechPhase2 > 2.f * PI) ScreechPhase2 -= 2.f * PI;
						const float Squeal = (FMath::Sin(ScreechPhase1) * 0.6f + FMath::Sin(ScreechPhase2) * 0.4f) * (0.65f + 0.35f * NoiseLp);
						Sample += Squeal * ScreechAmt * 0.14f * CabinMuffle;
					}

					// Road-tire roll & aerodynamic wind rush
					if (SpeedAlpha > 0.08f)
					{
						WindLp += (White - WindLp) * (0.040f + 0.10f * SpeedAlpha);
						Sample += WindLp * (SpeedAlpha - 0.08f) * 0.24f * CabinMuffle;
					}

					Buf[i] = (int16)FMath::Clamp(Sample * 32767.f, -32767.f, 32767.f);
				}
			}
			EngineWave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
		}
	}
}

void APWRVehicle::PlayProceduralOneShot(int32 SoundType, float Intensity)
{
	// Real studio-recorded Foley SFX assets under /Game/PWRSite/Audio/SFX/
	const TCHAR* AssetPath = TEXT("/Game/PWRSite/Audio/SFX/sfx_car_crash_light.sfx_car_crash_light");
	float Vol = FMath::Clamp(0.65f + 0.35f * Intensity, 0.35f, 1.15f);
	float Pitch = FMath::FRandRange(0.94f, 1.06f);

	if (SoundType == 1) // Vehicle horn (real sedan vs truck air horn)
	{
		const bool bHeavy = Kind.Equals(TEXT("pickup"), ESearchCase::IgnoreCase) || Kind.Equals(TEXT("van"), ESearchCase::IgnoreCase);
		AssetPath = bHeavy
			? TEXT("/Game/PWRSite/Audio/SFX/sfx_car_horn_truck.sfx_car_horn_truck")
			: TEXT("/Game/PWRSite/Audio/SFX/sfx_car_horn_sedan.sfx_car_horn_sedan");
		Vol = bIsElectricCart ? 0.55f : 0.85f;
		Pitch = bIsElectricCart ? FMath::FRandRange(1.22f, 1.30f) : FMath::FRandRange(0.96f, 1.04f);
	}
	else if (SoundType == 2) // Window smash / glass shatter
	{
		AssetPath = (FMath::RandBool())
			? TEXT("/Game/PWRSite/Audio/SFX/sfx_glass_shatter_0.sfx_glass_shatter_0")
			: TEXT("/Game/PWRSite/Audio/SFX/sfx_glass_shatter_1.sfx_glass_shatter_1");
		Vol = FMath::Clamp(0.65f * Intensity + 0.25f, 0.45f, 1.05f);
	}
	else if (SoundType == 3) // Vehicle explosion shockwave
	{
		AssetPath = (FMath::RandBool())
			? TEXT("/Game/PWRSite/Audio/SFX/sfx_car_explosion_0.sfx_car_explosion_0")
			: TEXT("/Game/PWRSite/Audio/SFX/sfx_car_explosion_1.sfx_car_explosion_1");
		Vol = 1.15f;
		Pitch = FMath::FRandRange(0.92f, 1.05f);
	}
	else if (SoundType == 4) // Car door slam
	{
		AssetPath = TEXT("/Game/PWRSite/Audio/SFX/sfx_car_door_close.sfx_car_door_close");
		Vol = FMath::Clamp(0.75f * Intensity + 0.20f, 0.55f, 1.0f);
	}
	else if (SoundType == 5) // Door latch click + open
	{
		AssetPath = TEXT("/Game/PWRSite/Audio/SFX/sfx_car_door_open.sfx_car_door_open");
		Vol = 0.72f;
	}
	else if (SoundType == 6 || SoundType == 7) // Body impact / hijack shove
	{
		AssetPath = (FMath::RandBool())
			? TEXT("/Game/PWRSite/Audio/SFX/sfx_punch_thud_0.sfx_punch_thud_0")
			: TEXT("/Game/PWRSite/Audio/SFX/sfx_punch_thud_1.sfx_punch_thud_1");
		Vol = FMath::Clamp(0.70f * Intensity + 0.25f, 0.50f, 1.0f);
	}
	else // Metallic car crash (heavy vs light)
	{
		AssetPath = (Intensity > 0.60f)
			? TEXT("/Game/PWRSite/Audio/SFX/sfx_car_crash_heavy.sfx_car_crash_heavy")
			: TEXT("/Game/PWRSite/Audio/SFX/sfx_car_crash_light.sfx_car_crash_light");
		Vol = FMath::Clamp(0.55f + 0.55f * Intensity, 0.45f, 1.15f);
	}

	if (USoundWave* Wave = LoadObject<USoundWave>(nullptr, AssetPath))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Wave, GetActorLocation(), Vol, Pitch);
	}
}

void APWRVehicle::TickCockpitVisuals(float Dt)
{
	const bool bInLocalCabin = (CamMode == 2 && DriverPawn != nullptr && IsLocallyControlled());

	// 1) Live physically-rotating 3D Speedometer & Tachometer Needles (-130 deg = 0 -> +130 deg = max!)
	if (RpmNeedle && SpeedNeedle && !bIsElectricCart && !TachNeedleRelPos.IsNearlyZero() && (bInLocalCabin || DriverPawn != nullptr))
	{
		const float EffRpm = (PreviewNeedleRpm >= 0.f) ? PreviewNeedleRpm : EngineRPM;
		const float EffMph = (PreviewNeedleMph >= 0.f) ? PreviewNeedleMph : SpeedMph();
		const float IdleQuiver = (DriverPawn && !bWrecked && PreviewNeedleRpm < 0.f)
			? FMath::Sin(GetWorld()->GetTimeSeconds() * 29.f) * 0.6f : 0.f;

		const float TargetRpmDeg = FMath::Lerp(-130.f, 130.f, FMath::Clamp(EffRpm / 8000.f, 0.f, 1.f)) + IdleQuiver;
		const float TargetMphDeg = FMath::Lerp(-130.f, 130.f, FMath::Clamp(EffMph / 160.f, 0.f, 1.f));
		if (PreviewNeedleRpm >= 0.f)
		{
			SmoothNeedleRpmDeg = TargetRpmDeg;
			SmoothNeedleMphDeg = TargetMphDeg;
		}
		else
		{
			SmoothNeedleRpmDeg = FMath::FInterpTo(SmoothNeedleRpmDeg, TargetRpmDeg, Dt, 14.f);
			SmoothNeedleMphDeg = FMath::FInterpTo(SmoothNeedleMphDeg, TargetMphDeg, Dt, 11.f);
		}
		RpmNeedle->SetRelativeRotation(FRotator(0.f, 0.f, SmoothNeedleRpmDeg));
		SpeedNeedle->SetRelativeRotation(FRotator(0.f, 0.f, SmoothNeedleMphDeg));
	}

	// 2) Physically plausible soft skylight-bounce (day) & luxury ambient dash-glow (twilight/night) — ONLY in 1st-person!
	float NightAlpha = 0.f;
	if (bInLocalCabin)
	{
		if (const APWRWeather* W = Cast<APWRWeather>(UGameplayStatics::GetActorOfClass(GetWorld(), APWRWeather::StaticClass())))
		{
			// 0 = full daylight (8..16.5), 1 = deep night (20..5), smooth twilight transition!
			const float H = W->TimeOfDay;
			if (H < 5.5f || H > 19.8f) NightAlpha = 1.f;
			else if (H < 8.0f)         NightAlpha = 1.f - FMath::SmoothStep(5.5f, 8.0f, H);
			else if (H > 16.8f)        NightAlpha = FMath::SmoothStep(16.8f, 19.8f, H);
		}
	}

	if (CabinFillLight)
	{
		CabinFillLight->SetVisibility(bInLocalCabin && !bIsElectricCart);
		if (bInLocalCabin && !bIsElectricCart)
		{
			// Soft natural skylight bounce inside real textured 3D cabins (~2.4 cd day, warm 1.4 cd night)!
			const float FillCd = FMath::Lerp(2.4f, 1.4f, NightAlpha);
			const FLinearColor DayCol(0.90f, 0.95f, 1.0f);
			const FLinearColor NightCol(0.86f, 0.78f, 0.68f);
			CabinFillLight->SetIntensity(FillCd);
			CabinFillLight->SetLightColor(FMath::Lerp(DayCol, NightCol, NightAlpha));
		}
	}
	if (DashGlowLight)
	{
		const bool bShowGlow = bInLocalCabin && (NightAlpha > 0.15f || bHeadlightsOn);
		DashGlowLight->SetVisibility(bShowGlow);
		if (bShowGlow)
		{
			const float GlowCd = FMath::Lerp(0.8f, 2.4f, FMath::Max(NightAlpha, bHeadlightsOn ? 0.55f : 0.f));
			DashGlowLight->SetIntensity(GlowCd);
		}
	}

	// 3) Dynamic Day/Night Display BacklightBoost on M_CarDisplay slots
	if (bInLocalCabin && Body)
	{
		if (!bDisplayDynInit)
		{
			bDisplayDynInit = true;
			const int32 NumMats = Body->GetNumMaterials();
			for (int32 i = 0; i < NumMats; ++i)
			{
				UMaterialInterface* M = Body->GetMaterial(i);
				if (!M) continue;
				const FString MN = M->GetName();
				if (MN.Contains(TEXT("gauge_cluster")) || MN.Contains(TEXT("infotainment")) ||
				    MN.Contains(TEXT("hvac_panel")) || MN.Contains(TEXT("prndl_gate")) ||
				    MN.Contains(TEXT("cart_dash")))
				{
					if (UMaterialInstanceDynamic* MID = Body->CreateAndSetMaterialInstanceDynamic(i))
					{
						DisplayDynMats.Add(MID);
					}
				}
			}
		}
		const float Boost = FMath::Lerp(1.85f, 2.55f, FMath::Max(NightAlpha, bHeadlightsOn ? 0.6f : 0.f));
		for (UMaterialInstanceDynamic* MID : DisplayDynMats)
		{
			if (MID) MID->SetScalarParameterValue(TEXT("BacklightBoost"), Boost);
		}
	}
}

void APWRVehicle::TickCamera(float Dt)
{
	const float SpeedAlpha = FMath::Clamp(Velocity.Size2D() / 5600.f, 0.f, 1.f);
	const float TargetFov = (CamMode == 2) ? (84.f + SpeedAlpha * 9.f) : (84.f + SpeedAlpha * 20.f);
	if (Cam)
	{
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFov, Dt, 5.5f));
	}

	// Unified reverse-gear / backing-up detector for BOTH 3rd-person chase & 1st-person backup camera!
	const float FwdV = FVector::DotProduct(Velocity, GetActorForwardVector());
	const bool bReversingNow = (ActionState == EPWRCarAction::None)
		&& (bInReverseDrive || CurrentGear < 0 || FwdV < -28.f);
	if (bReversingNow)
	{
		ReverseCamTimer = FMath::Min(ReverseCamTimer + Dt, 2.f);
	}
	else if (FwdV > 45.f || ThrottleIn > 0.12f)
	{
		ReverseCamTimer = FMath::Max(0.f, ReverseCamTimer - Dt * 4.5f);
	}
	else
	{
		ReverseCamTimer = FMath::Max(0.f, ReverseCamTimer - Dt * 1.4f);
	}
	const bool bWantReverseCam = (ReverseCamTimer > 0.18f);

	// True 1st-person driver cabin camera with AUTOMATIC rear backup camera when backing up!
	if (CamMode == 2 && Boom && Cam)
	{
		CamIdleTimer += Dt;
		if (!bCabinPreviewHold && CamIdleTimer > 2.4f && Velocity.Size2D() > 140.f)
		{
			CabinLookYaw   = FMath::FInterpTo(CabinLookYaw,   0.f,  Dt, 2.8f);
			CabinLookPitch = FMath::FInterpTo(CabinLookPitch, -2.f, Dt, 2.8f);
		}
		const float TargetRevAlpha = (bWantReverseCam && !bCabinPreviewHold) ? 1.f : 0.f;
		ReverseCamAlpha = FMath::FInterpTo(ReverseCamAlpha, TargetRevAlpha, Dt, 6.5f);

		const float GLeanRoll = FMath::Clamp(-AngularVel.Z * FwdV * 0.0012f, -3.5f, 3.5f);
		const float BrakeNod  = bBraking ? -2.2f : (ThrottleIn > 0.3f ? 1.2f : 0.f);
		const float CornerShiftY = FMath::Clamp(-AngularVel.Z * FwdV * 0.0018f, -4.5f, 4.5f);
		const FVector FwdEyePos = DriverEyeRelPos + FVector(BrakeNod * 0.8f, CornerShiftY, 0.f);
		const FVector RearCamPos(-HullHalfExtents.X - 38.f, 0.f, bIsElectricCart ? 132.f : 118.f);

		Boom->SetRelativeLocation(FMath::Lerp(FwdEyePos, RearCamPos, ReverseCamAlpha));
		const FRotator FwdCamRot(CabinLookPitch + BrakeNod * 0.5f, CabinLookYaw, GLeanRoll);
		const FRotator RearCamRot(-13.f, 180.f, 0.f);
		Cam->SetRelativeRotation(FQuat::Slerp(FwdCamRot.Quaternion(), RearCamRot.Quaternion(), ReverseCamAlpha).Rotator());
	}
	else if (Boom)
	{
		ReverseCamAlpha = 0.f;
		const float BaseLen = (CamMode == 0) ? (bIsElectricCart ? 390.f : 540.f) : (bIsElectricCart ? 560.f : 760.f);
		const float WantLen = BaseLen + SpeedAlpha * 95.f + (ThrottleIn > 0.5f ? 30.f : 0.f) - (bBraking ? 38.f : 0.f) + (bWantReverseCam ? 45.f : 0.f);
		Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, WantLen, Dt, 4.5f);

		if (ActionState == EPWRCarAction::None)
		{
			CamIdleTimer += Dt;
			// Immediately swing rear-view camera when entering reverse (unless user actively panned mouse in last 1.1s),
			// and smoothly swing back forward as soon as driving forward again!
			const bool bModeJustFlipped = (bWantReverseCam != bWasReverseCamActive);
			if (bModeJustFlipped)
			{
				bWasReverseCamActive = bWantReverseCam;
			}
			const bool bAutoAlign = bWantReverseCam
				? (CamIdleTimer > 0.9f || bModeJustFlipped)
				: (CamIdleTimer > 0.75f && FwdV > 55.f);
			if (bAutoAlign)
			{
				if (AController* C = GetController())
				{
					const float TargetYaw   = bWantReverseCam ? (GetActorRotation().Yaw + 180.f) : GetActorRotation().Yaw;
					const float TargetPitch = bWantReverseCam ? -14.0f : -10.5f;
					const FRotator Want(TargetPitch, TargetYaw, 0.f);
					C->SetControlRotation(FMath::RInterpTo(C->GetControlRotation(), Want, Dt, bWantReverseCam ? 5.8f : 4.5f));
				}
			}
		}
	}

	// Smooth harmonic high-speed suspension rumble + punchy crash impact shake (zero random micro-jitter!)
	if (Cam)
	{
		const float Rumble = (SpeedAlpha > 0.35f) ? ((SpeedAlpha - 0.35f) * (CamMode == 2 ? 0.16f : 0.32f)) : 0.f;
		RoadRumblePhase += Dt * (16.f + SpeedAlpha * 26.f);
		FVector Offset = FVector::ZeroVector;
		if (Rumble > 0.01f)
		{
			Offset += FVector(
				FMath::Sin(RoadRumblePhase * 0.7f) * Rumble * 0.8f,
				FMath::Cos(RoadRumblePhase * 1.1f) * Rumble * 1.1f,
				FMath::Sin(RoadRumblePhase * 1.9f) * Rumble * 1.2f);
		}
		if (CamShakeMag > 0.04f)
		{
			Offset += FVector(
				FMath::FRandRange(-CamShakeMag, CamShakeMag) * 2.2f,
				FMath::FRandRange(-CamShakeMag, CamShakeMag) * 3.0f,
				FMath::FRandRange(-CamShakeMag, CamShakeMag) * 3.0f);
		}
		Cam->SetRelativeLocation(Offset);
		CamShakeMag = FMath::FInterpTo(CamShakeMag, 0.f, Dt, 8.5f);
	}
}
