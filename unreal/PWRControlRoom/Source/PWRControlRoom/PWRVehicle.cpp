// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRVehicle.h"
#include "PWRCharacter.h"
#include "PWRNPC.h"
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
#include "StaticMeshResources.h"
#include "Rendering/PositionVertexBuffer.h"
#include "Rendering/StaticMeshVertexBuffer.h"
#include "Sound/SoundWaveProcedural.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"

static int32 GActiveDebrisCount = 0;

// ============================================================================
// APWRCarDebris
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
	if (Mesh)
	{
		Comp->SetStaticMesh(Mesh);
	}
	if (Mat)
	{
		Comp->SetMaterial(0, Mat);
	}
	SetActorScale3D(Scale);
	LinVel = Vel;
	RotVel = AngVel;
	Life = MaxLife = LifeSec;
	bPuff = false;
	bUseGravity = bGravity;
	Comp->SetCastShadow(Scale.GetMax() > 0.25f);
	++GActiveDebrisCount;
}

void APWRCarDebris::InitPuff(UMaterialInterface* Mat, float StartScale, float EndScale, const FVector& Vel, float LifeSec)
{
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere)
	{
		Comp->SetStaticMesh(Sphere);
	}
	if (Mat)
	{
		Comp->SetMaterial(0, Mat);
	}
	Scale0 = StartScale;
	Scale1 = EndScale;
	SetActorScale3D(FVector(StartScale));
	LinVel = Vel;
	RotVel = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f));
	Life = MaxLife = LifeSec;
	bPuff = true;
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
	if (bPuff)
	{
		const float Alpha = 1.f - (Life / FMath::Max(0.01f, MaxLife));
		const float S = FMath::Lerp(Scale0, Scale1, Alpha);
		SetActorScale3D(FVector(S));
		LinVel *= FMath::Max(0.f, 1.f - 1.2f * Dt);
		LinVel.Z += 40.f * Dt;
		AddActorWorldOffset(LinVel * Dt, false);
		AddActorLocalRotation(FRotator(RotVel.Y * Dt, RotVel.Z * Dt, RotVel.X * Dt));
		return;
	}
	if (bUseGravity)
	{
		LinVel.Z -= 981.f * Dt;
	}
	const FVector Cur = GetActorLocation();
	const FVector Next = Cur + LinVel * Dt;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRDebris), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Cur, Next, ECC_WorldStatic, Q))
	{
		SetActorLocation(Hit.ImpactPoint + Hit.ImpactNormal * 6.f);
		LinVel = FMath::GetReflectionVector(LinVel, Hit.ImpactNormal) * 0.42f;
		LinVel.X *= 0.8f;
		LinVel.Y *= 0.8f;
		RotVel *= 0.65f;
	}
	else
	{
		SetActorLocation(Next);
	}
	AddActorLocalRotation(FRotator(RotVel.Y * Dt, RotVel.Z * Dt, RotVel.X * Dt));
}

// ============================================================================
// APWRVehicle helpers
// ============================================================================

static UMaterialInterface* LoadCarMI(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
}

static UStaticMesh* LoadCarMesh(const FString& Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Meshes/%s.%s"), *Name, *Name));
}

bool APWRVehicle::ParseCarMeshName(const FString& MeshName, FString& OutColor, FString& OutKind)
{
	// Expected: "car_car_red_suv" or "carb_car_red_suv" or "van_white"
	if (MeshName.Contains(TEXT("van")))
	{
		OutColor = TEXT("car_white");
		OutKind = TEXT("van");
		return true;
	}
	FString S = MeshName;
	if (S.StartsWith(TEXT("carb_")))
	{
		S = S.Mid(5);
	}
	else if (S.StartsWith(TEXT("car_")))
	{
		S = S.Mid(4);
	}
	// Now S should be like "car_red_suv"
	int32 LastUnderscore = INDEX_NONE;
	if (S.FindLastChar(TEXT('_'), LastUnderscore) && LastUnderscore > 0)
	{
		OutColor = S.Left(LastUnderscore);
		OutKind = S.Mid(LastUnderscore + 1);
		if (!OutColor.StartsWith(TEXT("car_")))
		{
			OutColor = TEXT("car_white");
		}
		return true;
	}
	OutColor = TEXT("car_white");
	OutKind = TEXT("sedan");
	return false;
}

APWRVehicle* APWRVehicle::SpawnDrivableCar(UWorld* World, const FTransform& XF, const FString& InColor, const FString& InKind, const FVector& InitialVel)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APWRVehicle* Car = World->SpawnActor<APWRVehicle>(APWRVehicle::StaticClass(), XF, SP);
	if (!Car)
	{
		return nullptr;
	}
	Car->ColorName = InColor.IsEmpty() ? TEXT("car_white") : InColor;
	Car->Kind = InKind.IsEmpty() ? TEXT("sedan") : InKind;
	UStaticMesh* BodyMesh = LoadCarMesh(FString::Printf(TEXT("carb_%s_%s"), *Car->ColorName, *Car->Kind));
	if (!BodyMesh)
	{
		BodyMesh = LoadCarMesh(TEXT("carb_car_white_sedan"));
	}
	if (BodyMesh)
	{
		Car->Body->SetStaticMesh(BodyMesh);
	}
	Car->ApplyKindTuning();
	UStaticMesh* WMesh = LoadCarMesh(FString::Printf(TEXT("wheel_%s"), *Car->Kind));
	if (!WMesh)
	{
		WMesh = LoadCarMesh(TEXT("wheel_sedan"));
	}
	Car->ConfigureWheels(Car->WheelFrontX, Car->WheelRearX, Car->WheelTrackY, Car->WheelRadiusCm, WMesh);
	Car->Velocity = InitialVel;
	return Car;
}

// ============================================================================
// APWRVehicle constructor & setup
// ============================================================================

APWRVehicle::APWRVehicle()
{
	PrimaryActorTick.bCanEverTick = true;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetSimulatePhysics(false);
	Body->SetCollisionObjectType(ECC_Vehicle);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Body->SetGenerateOverlapEvents(true);
	Body->SetCastShadow(true);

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
	HitBox->SetBoxExtent(FVector(235.f, 96.f, 70.f));
	HitBox->SetRelativeLocation(FVector(0, 0, 70.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	HitBox->SetGenerateOverlapEvents(true);

	auto MakeHeadlight = [this](const TCHAR* Name, float Y) -> USpotLightComponent*
	{
		USpotLightComponent* L = CreateDefaultSubobject<USpotLightComponent>(Name);
		L->SetupAttachment(Body);
		L->SetRelativeLocation(FVector(235.f, Y, 72.f));
		L->SetRelativeRotation(FRotator(-6.f, 0.f, 0.f));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(12000.f);
		L->SetAttenuationRadius(6500.f);
		L->SetInnerConeAngle(18.f);
		L->SetOuterConeAngle(42.f);
		L->SetLightColor(FLinearColor(1.0f, 0.96f, 0.86f));
		L->SetCastShadows(false);
		L->SetVisibility(false);
		return L;
	};
	HeadlightL = MakeHeadlight(TEXT("HeadlightL"), -62.f);
	HeadlightR = MakeHeadlight(TEXT("HeadlightR"), 62.f);

	auto MakeTaillight = [this](const TCHAR* Name, float Y) -> UPointLightComponent*
	{
		UPointLightComponent* L = CreateDefaultSubobject<UPointLightComponent>(Name);
		L->SetupAttachment(Body);
		L->SetRelativeLocation(FVector(-245.f, Y, 76.f));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f);
		L->SetAttenuationRadius(450.f);
		L->SetLightColor(FLinearColor(1.0f, 0.08f, 0.04f));
		L->SetCastShadows(false);
		return L;
	};
	TaillightL = MakeTaillight(TEXT("TaillightL"), -64.f);
	TaillightR = MakeTaillight(TEXT("TaillightR"), 64.f);

	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(Body);
	FireLight->SetRelativeLocation(FVector(155.f, 0.f, 115.f));
	FireLight->SetIntensityUnits(ELightUnits::Candelas);
	FireLight->SetIntensity(0.f);
	FireLight->SetAttenuationRadius(1800.f);
	FireLight->SetLightColor(FLinearColor(1.0f, 0.42f, 0.08f));
	FireLight->SetCastShadows(false);

	EngineAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("EngineAudio"));
	EngineAudio->SetupAttachment(Body);
	EngineAudio->bAutoActivate = false;
	EngineAudio->bAllowSpatialization = true;

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(Body);
	Boom->TargetArmLength = 560.f;
	Boom->bUsePawnControlRotation = true;
	Boom->bEnableCameraLag = true;
	Boom->CameraLagSpeed = 10.f;
	Boom->bEnableCameraRotationLag = true;
	Boom->CameraRotationLagSpeed = 8.f;
	Boom->SocketOffset = FVector(0, 0, 130.f);
	Boom->SetRelativeLocation(FVector(0, 0, 75.f));
	Boom->bDoCollisionTest = true;
	Boom->ProbeSize = 18.f;

	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(Boom);
	Cam->FieldOfView = 85.f;
}

void APWRVehicle::ApplyKindTuning()
{
	if (Kind == TEXT("hatch"))
	{
		MassKg = 1220.f; EngineForceN = 12200.f; BrakeForceN = 20000.f; MaxSpeedCms = 5150.f; Grip = 1.32f;
		WheelFrontX = 117.f; WheelRearX = -138.f; WheelTrackY = 77.f; WheelRadiusCm = 31.f;
		HullHalfExtents = FVector(202.f, 89.f, 56.f);
	}
	else if (Kind == TEXT("suv"))
	{
		MassKg = 2050.f; EngineForceN = 18500.f; BrakeForceN = 26000.f; MaxSpeedCms = 5350.f; Grip = 1.22f;
		WheelFrontX = 137.5f; WheelRearX = -147.5f; WheelTrackY = 82.5f; WheelRadiusCm = 37.f;
		HullHalfExtents = FVector(240.f, 96.f, 68.f);
	}
	else if (Kind == TEXT("pickup"))
	{
		MassKg = 2400.f; EngineForceN = 21500.f; BrakeForceN = 29000.f; MaxSpeedCms = 5250.f; Grip = 1.20f;
		WheelFrontX = 190.f; WheelRearX = -165.f; WheelTrackY = 85.f; WheelRadiusCm = 40.f;
		HullHalfExtents = FVector(286.f, 100.f, 70.f);
	}
	else if (Kind == TEXT("van"))
	{
		MassKg = 2200.f; EngineForceN = 16500.f; BrakeForceN = 25000.f; MaxSpeedCms = 4550.f; Grip = 1.10f;
		WheelFrontX = 170.f; WheelRearX = -160.f; WheelTrackY = 85.f; WheelRadiusCm = 34.5f;
		HullHalfExtents = FVector(262.f, 99.f, 78.f);
	}
	else // sedan
	{
		MassKg = 1500.f; EngineForceN = 15200.f; BrakeForceN = 22500.f; MaxSpeedCms = 5800.f; Grip = 1.28f;
		WheelFrontX = 144.f; WheelRearX = -142.f; WheelTrackY = 79.f; WheelRadiusCm = 33.5f;
		HullHalfExtents = FVector(238.f, 92.f, 58.f);
	}
	// Exact equilibrium spring stiffness (UE units: kg * cm / s^2): 4 springs at 25% compression hold 1g weight
	SpringK = (MassKg * 981.f) / (4.f * 0.25f);
	const float RestL = (Kind == TEXT("suv") || Kind == TEXT("pickup")) ? 28.f : 22.f;
	DamperC = 2.f * 0.45f * FMath::Sqrt((SpringK / RestL) * (MassKg * 0.25f));
	if (HeadlightL && HeadlightR)
	{
		HeadlightL->SetRelativeLocation(FVector(HullHalfExtents.X - 4.f, -HullHalfExtents.Y * 0.65f, 74.f));
		HeadlightR->SetRelativeLocation(FVector(HullHalfExtents.X - 4.f, HullHalfExtents.Y * 0.65f, 74.f));
	}
	if (TaillightL && TaillightR)
	{
		TaillightL->SetRelativeLocation(FVector(-HullHalfExtents.X - 6.f, -HullHalfExtents.Y * 0.68f, 78.f));
		TaillightR->SetRelativeLocation(FVector(-HullHalfExtents.X - 6.f, HullHalfExtents.Y * 0.68f, 78.f));
	}
}

void APWRVehicle::BeginPlay()
{
	Super::BeginPlay();
	if (Body && Body->GetStaticMesh())
	{
		FString ParsedColor, ParsedKind;
		if (ParseCarMeshName(Body->GetStaticMesh()->GetName(), ParsedColor, ParsedKind))
		{
			ColorName = ParsedColor;
			if (Kind.IsEmpty())
			{
				Kind = ParsedKind;
			}
		}
	}
	ApplyKindTuning();
	UStaticMesh* WMesh = WheelMeshAsset;
	if (!WMesh)
	{
		WMesh = LoadCarMesh(FString::Printf(TEXT("wheel_%s"), *Kind));
	}
	if (!WMesh)
	{
		WMesh = LoadCarMesh(TEXT("wheel_sedan"));
	}
	ConfigureWheels(WheelFrontX, WheelRearX, WheelTrackY, WheelRadiusCm, WMesh);

	HitBox->OnComponentBeginOverlap.AddDynamic(this, &APWRVehicle::OnHitBoxOverlap);
	if (AIPath.Num() >= 2)
	{
		AI_Cum.SetNum(AIPath.Num());
		AI_Cum[0] = 0.f;
		for (int32 i = 1; i < AIPath.Num(); ++i)
		{
			AI_Cum[i] = AI_Cum[i - 1] + FVector::Dist(AIPath[i - 1], AIPath[i]);
		}
		AI_Len = AI_Cum.Last() + FVector::Dist(AIPath.Last(), AIPath[0]);
		// Snap AI_S to closest point on path so cars don't U-turn on spawn
		float BestDist = FLT_MAX;
		for (int32 i = 0; i < AIPath.Num(); ++i)
		{
			const float D = FVector::Dist2D(GetActorLocation(), AIPath[i]);
			if (D < BestDist)
			{
				BestDist = D;
				AI_S = AI_Cum[i];
			}
		}
		bAIDrive = true;
		bHasNPCDriver = true;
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

	// UE frame: +X forward, -Y left, +Y right, +Z up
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
		W.RestLength = (Kind == TEXT("suv") || Kind == TEXT("pickup")) ? 28.f : 22.f;
		W.LastLen = W.RestLength * 0.75f;
		W.bSteerable = Steer[i];
		W.bDriven = true;
		W.Mesh = Comps[i];
		if (Comps[i])
		{
			if (WheelMesh)
			{
				Comps[i]->SetStaticMesh(WheelMesh);
			}
			Comps[i]->SetRelativeLocation(Offs[i]);
			Comps[i]->SetRelativeRotation(FRotator(0.f, (Offs[i].Y > 0.f) ? 180.f : 0.f, 0.f));
			Comps[i]->SetVisibility(true);
		}
		Wheels.Add(W);
	}
	HitBox->SetBoxExtent(FVector(HullHalfExtents.X + 12.f, HullHalfExtents.Y + 10.f, HullHalfExtents.Z + 12.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, HullHalfExtents.Z + 14.f));
}

// ============================================================================
// Input & Enter / Hijack / Exit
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

		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Sub->AddMappingContext(VehicleIMC, 2);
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
	}
}

void APWRVehicle::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (VehicleIMC)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Sub->AddMappingContext(VehicleIMC, 2);
			}
		}
	}
}

void APWRVehicle::OnThrottle(const FInputActionValue& V) { ThrottleIn = V.Get<float>(); }
void APWRVehicle::OnSteer(const FInputActionValue& V) { SteerIn = V.Get<float>(); }
void APWRVehicle::OnBrake(const FInputActionValue& V) { HandbrakeIn = V.Get<float>(); }
void APWRVehicle::OnLook(const FInputActionValue& V)
{
	const FVector2D D = V.Get<FVector2D>();
	if (D.SizeSquared() > 0.001f)
	{
		AddControllerYawInput(D.X * 0.65f);
		AddControllerPitchInput(-D.Y * 0.55f);
		CamIdleTimer = 0.f;
	}
}
void APWRVehicle::OnExitPressed() { Exit(); }

void APWRVehicle::OnHornPressed()
{
	PlayProceduralOneShot(1, 1.f);
	// Make nearby NPCs react / jump out of the way!
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (D < 1400.f)
		{
			const FVector Away = (It->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			It->AddMovementInput(Away, 1.f);
			if (D < 650.f && GEngine)
			{
				static const TCHAR* Reacts[] = {
					TEXT("Hey! Watch where you're going!"),
					TEXT("Easy on the horn, pal!"),
					TEXT("Whoa—slow down!"),
					TEXT("This is a plant road, not I-5!"),
				};
				GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor(255, 220, 140),
					FString::Printf(TEXT("%s: %s"), *It->PersonName, Reacts[FMath::RandHelper(4)]));
			}
		}
	}
}

void APWRVehicle::OnLightsPressed()
{
	bHeadlightsOn = !bHeadlightsOn;
	if (HeadlightL) HeadlightL->SetVisibility(bHeadlightsOn && !bWrecked);
	if (HeadlightR) HeadlightR->SetVisibility(bHeadlightsOn && !bWrecked);
}

void APWRVehicle::OnCamPressed()
{
	CamMode = (CamMode + 1) % 3;
	if (CamMode == 0)
	{
		Boom->TargetArmLength = 560.f;
		Boom->SocketOffset = FVector(0, 0, 130.f);
		Boom->SetRelativeLocation(FVector(0, 0, 75.f));
	}
	else if (CamMode == 1)
	{
		Boom->TargetArmLength = 780.f;
		Boom->SocketOffset = FVector(0, 0, 175.f);
		Boom->SetRelativeLocation(FVector(0, 0, 85.f));
	}
	else // hood / driver view
	{
		Boom->TargetArmLength = 0.f;
		Boom->SocketOffset = FVector::ZeroVector;
		Boom->SetRelativeLocation(FVector(45.f, -35.f, 138.f));
	}
}

void APWRVehicle::OnFlipPressed()
{
	// Roll upright if flipped or stuck
	const FVector Up = GetActorUpVector();
	if (Up.Z < 0.65f || Velocity.Size2D() < 120.f)
	{
		FRotator R = GetActorRotation();
		R.Pitch = 0.f;
		R.Roll = 0.f;
		SetActorLocationAndRotation(GetActorLocation() + FVector(0, 0, 65.f), R, false);
		AngularVel = FVector::ZeroVector;
		Velocity = FVector::ZeroVector;
		UpsideDownTimer = 0.f;
	}
}

void APWRVehicle::EjectNPCDriver(const FVector& EjectDir)
{
	bHasNPCDriver = false;
	UWorld* W = GetWorld();
	if (!W)
	{
		return;
	}
	const FVector SpawnLoc = GetActorLocation() + EjectDir * 165.f + FVector(0, 0, 95.f);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	APWRNPC* Victim = W->SpawnActor<APWRNPC>(APWRNPC::StaticClass(), SpawnLoc, EjectDir.Rotation(), SP);
	if (Victim)
	{
		static const TCHAR* Names[] = {TEXT("Carlos"), TEXT("Devon"), TEXT("Maya"), TEXT("Trevor"), TEXT("Sonia"), TEXT("Greg")};
		Victim->PersonName = Names[FMath::RandHelper(6)];
		Victim->JobRole = EPWRRole::Visitor;
		Victim->PWRRagdoll(EjectDir * 320.f + FVector(0, 0, 120.f) + Velocity * 0.25f, 3.8f);
		if (GEngine)
		{
			static const TCHAR* Yells[] = {
				TEXT("Hey!! That's my car!!"),
				TEXT("Whoa—what the hell, man?!"),
				TEXT("Security! He just hijacked my ride!"),
				TEXT("Are you out of your mind?!"),
				TEXT("Get out of my car!"),
			};
			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor(255, 110, 90),
				FString::Printf(TEXT("%s: %s"), *Victim->PersonName, Yells[FMath::RandHelper(5)]));
		}
	}
}

void APWRVehicle::Enter(APawn* Driver)
{
	if (!Driver || DriverPawn)
	{
		return;
	}
	DriverPawn = Driver;
	bAIDrive = false;
	if (AController* C = Driver->GetController())
	{
		C->Possess(this);
		C->SetControlRotation(FRotator(-10.f, GetActorRotation().Yaw, 0.f));
	}
	Driver->SetActorHiddenInGame(true);
	Driver->SetActorEnableCollision(false);
	if (ACharacter* Ch = Cast<ACharacter>(Driver))
	{
		Ch->GetCharacterMovement()->DisableMovement();
	}
	if (!EngineWave)
	{
		EngineWave = NewObject<USoundWaveProcedural>(this);
		EngineWave->SetSampleRate(22050);
		EngineWave->NumChannels = 1;
		EngineWave->Duration = INDEFINITELY_LOOPING_DURATION;
		EngineWave->SoundGroup = SOUNDGROUP_Default;
		EngineWave->bLooping = false;
	}
	if (EngineAudio && !bWrecked)
	{
		EngineAudio->SetSound(EngineWave);
		EngineAudio->Play();
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Cyan,
			FString::Printf(TEXT("Driving %s — WASD drive | Space drift | L lights | H horn | V cam | R flip | E exit"), *Kind.ToUpper()));
	}
}

void APWRVehicle::Hijack(APawn* Hijacker)
{
	if (!Hijacker || DriverPawn)
	{
		return;
	}
	const bool bHadDriver = bAIDrive || bHasNPCDriver || Velocity.Size2D() > 140.f;
	bAIDrive = false;
	if (bHadDriver)
	{
		// Yank the NPC driver out the driver-side (-Right) door!
		EjectNPCDriver(-GetActorRightVector());
		// Brake momentum slightly as you jump into the seat
		Velocity *= 0.65f;
		CamShakeMag = FMath::Max(CamShakeMag, 1.8f);
	}
	Enter(Hijacker);
	if (GEngine && bHadDriver)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.5f, FColor(255, 190, 60),
			FString::Printf(TEXT("HIJACKED %s!"), *Kind.ToUpper()));
	}
}

void APWRVehicle::Exit()
{
	if (!DriverPawn)
	{
		return;
	}
	APawn* D = DriverPawn;
	DriverPawn = nullptr;
	ThrottleIn = SteerIn = HandbrakeIn = 0.f;
	if (EngineAudio)
	{
		EngineAudio->Stop();
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (VehicleIMC)
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Sub->RemoveMappingContext(VehicleIMC);
			}
		}
	}
	// Exit on driver side (-Right), or right side if blocked
	FVector Side = -GetActorRightVector() * 175.f + FVector(0, 0, 55.f);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRExit), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0, 0, 60.f), GetActorLocation() + Side, ECC_WorldStatic, Q))
	{
		Side = GetActorRightVector() * 175.f + FVector(0, 0, 55.f);
	}
	D->SetActorLocation(GetActorLocation() + Side);
	D->SetActorHiddenInGame(false);
	D->SetActorEnableCollision(true);
	if (ACharacter* Ch = Cast<ACharacter>(D))
	{
		Ch->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	if (AController* C = GetController())
	{
		C->Possess(D);
	}
	// GTA high-speed bail-out! Jumping out above 18 km/h ragdolls you onto the asphalt
	if (Velocity.Size2D() > 500.f)
	{
		if (APWRCharacter* PC = Cast<APWRCharacter>(D))
		{
			PC->PWRRagdoll(Velocity * 0.55f + Side.GetSafeNormal2D() * 240.f + FVector(0, 0, 120.f), 3.2f);
		}
	}
}

void APWRVehicle::RepairCar()
{
	EngineHealth = 1.f;
	BodyHealth = 1.f;
	for (int32 i = 0; i < 4; ++i) ZoneDamage[i] = 0.f;
	bOnFire = false;
	bWrecked = false;
	bGlassShattered = false;
	FireTimer = 0.f;
	if (FireLight) FireLight->SetIntensity(0.f);
	if (CrumpleMesh) CrumpleMesh->SetVisibility(false);
	if (Body) Body->SetVisibility(true);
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
// Tick & Substepped Physics
// ============================================================================

void APWRVehicle::Tick(float Dt)
{
	Super::Tick(Dt);
	Dt = FMath::Min(Dt, 0.05f);
	HitCooldown = FMath::Max(0.f, HitCooldown - Dt);
	CrashCooldown = FMath::Max(0.f, CrashCooldown - Dt);
	ShiftCooldown = FMath::Max(0.f, ShiftCooldown - Dt);

	if (bAIDrive && !DriverPawn && !bWrecked)
	{
		TickAI(Dt);
	}

	// 4 physics substeps per frame for rock-solid suspension and zero wall tunneling
	constexpr int32 Substeps = 4;
	const float SubDt = Dt / float(Substeps);
	for (int32 s = 0; s < Substeps; ++s)
	{
		SimulateSubstep(SubDt);
		ResolveWorldCollisions(SubDt);
		ResolveVehicleCollisions(SubDt);
	}

	TickGearboxAndAudio(Dt);
	TickVFXAndFire(Dt);
	if (DriverPawn)
	{
		TickCamera(Dt);
	}
}

void APWRVehicle::TickAI(float Dt)
{
	if (AI_Len < 100.f)
	{
		return;
	}
	AI_S = FMath::Fmod(AI_S + AISpeed * Dt, AI_Len);
	auto At = [&](float S, FVector& Pos, FVector& Dir)
	{
		S = FMath::Fmod(S, AI_Len);
		if (S < 0) S += AI_Len;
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
				Dir = (B - A).GetSafeNormal();
				return;
			}
		}
		Pos = AIPath[0];
		Dir = (AIPath[1] - AIPath[0]).GetSafeNormal();
	};
	FVector Pos, Dir, Look;
	At(AI_S, Pos, Dir);
	At(AI_S + 550.f, Look, Dir);
	const FVector Want = (Look - GetActorLocation()).GetSafeNormal2D();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const float Cross = Fwd.X * Want.Y - Fwd.Y * Want.X;
	const float Dot = FVector::DotProduct(Fwd, Want);
	SteerIn = FMath::Clamp(FMath::Asin(FMath::Clamp(Cross, -1.f, 1.f)) / FMath::DegreesToRadians(MaxSteerDeg), -1.f, 1.f);
	const float Spd = Velocity.Size2D();
	// Brake if another vehicle or player is directly ahead
	bool bBlocked = false;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRAI), false, this);
	if (GetWorld()->SweepSingleByChannel(Hit, GetActorLocation() + FVector(0, 0, 80.f),
		GetActorLocation() + FVector(0, 0, 80.f) + Fwd * 650.f, FQuat::Identity, ECC_WorldDynamic,
		FCollisionShape::MakeSphere(75.f), Q))
	{
		if (Hit.GetActor() && Hit.GetActor() != this)
		{
			bBlocked = true;
		}
	}
	if (bBlocked)
	{
		ThrottleIn = -0.8f;
		HandbrakeIn = 0.5f;
	}
	else
	{
		ThrottleIn = (Spd < AISpeed * 0.95f) ? 0.55f : 0.12f;
		HandbrakeIn = (Dot < 0.2f && Spd > 250.f) ? 0.6f : 0.f;
	}
}

void APWRVehicle::SimulateSubstep(float SubDt)
{
	if (SubDt <= 0.f)
	{
		return;
	}
	const FTransform XF = GetActorTransform();
	const FVector Fwd = GetActorForwardVector();
	const FVector Right = GetActorRightVector();
	const FVector Up = GetActorUpVector();
	const float FwdSpeed = FVector::DotProduct(Velocity, Fwd);
	const float Speed2D = Velocity.Size2D();

	// GTA-style S = brake while moving forward, reverse once stopped
	float Gas = 0.f;
	float ServiceBrake = 0.f;
	if (!bWrecked)
	{
		if (ThrottleIn > 0.05f)
		{
			if (FwdSpeed < -80.f)
			{
				ServiceBrake = ThrottleIn;
			}
			else
			{
				Gas = ThrottleIn;
			}
		}
		else if (ThrottleIn < -0.05f)
		{
			if (FwdSpeed > 80.f)
			{
				ServiceBrake = -ThrottleIn;
			}
			else
			{
				Gas = ThrottleIn * 0.55f; // reverse gear
			}
		}
	}
	bBraking = (ServiceBrake > 0.1f) || (HandbrakeIn > 0.1f);
	bHandbraking = (HandbrakeIn > 0.1f);

	// Speed-sensitive steering (full lock at low speed, steady at 180 km/h)
	const float SpeedSteerScale = FMath::Lerp(1.0f, 0.34f, FMath::Clamp(Speed2D / 4200.f, 0.f, 1.f));
	// Pull steering slightly if front wheels are bent
	float DamagePull = 0.f;
	if (Wheels.Num() == 4)
	{
		DamagePull = (Wheels[0].BentDeg - Wheels[1].BentDeg) * 0.03f;
	}
	const float SteerTarget = FMath::Clamp(SteerIn * SpeedSteerScale + DamagePull, -1.f, 1.f) * MaxSteerDeg;

	// Engine health power loss & sputtering
	float PowerScale = bWrecked ? 0.f : FMath::Lerp(0.28f, 1.0f, EngineHealth);
	if (EngineHealth < 0.35f && !bWrecked)
	{
		const float Cough = FMath::Sin(GetWorld()->GetTimeSeconds() * 19.f);
		if (Cough > 0.4f) PowerScale *= 0.25f;
	}
	// Gear torque multiplier (tuned for crisp GTA launch & 120+ mph top speed)
	static const float GearMult[] = {1.50f, 1.0f, 1.28f, 1.04f, 0.86f, 0.72f, 0.60f, 0.52f}; // idx = Gear + 1
	const float GMult = GearMult[FMath::Clamp(CurrentGear + 1, 0, 7)];

	FVector Force = FVector::ZeroVector;
	FVector GroundNormalSum = FVector::ZeroVector;
	int32 Grounded = 0;

	const bool bUpsideDown = (Up.Z < 0.25f);
	if (bUpsideDown)
	{
		UpsideDownTimer += SubDt;
	}
	else
	{
		UpsideDownTimer = FMath::Max(0.f, UpsideDownTimer - SubDt * 2.f);
	}

	// ---- 4-wheel raycast suspension + tire forces
	for (int32 i = 0; i < Wheels.Num(); ++i)
	{
		FPWRWheel& W = Wheels[i];
		W.Steer = FMath::FInterpTo(W.Steer, W.bSteerable ? SteerTarget : 0.f, SubDt, 11.f);
		W.bGrounded = false;

		const float EffectiveRadius = W.bDetached ? 8.f : W.Radius;
		const float MountZ = W.Radius + W.RestLength * 0.75f;
		const FVector WorldMount = XF.TransformPosition(FVector(W.LocalOffset.X, W.LocalOffset.Y, MountZ));
		const FVector RayEnd = WorldMount - Up * (W.RestLength + EffectiveRadius + 16.f);

		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRSusp), false, this);
		Q.AddIgnoredActor(this);
		const bool bHit = !bUpsideDown && GetWorld()->LineTraceSingleByChannel(Hit, WorldMount + Up * 12.f, RayEnd, ECC_Visibility, Q);

		float Len = W.RestLength + 10.f;
		if (bHit)
		{
			const float DistFromMount = FVector::DotProduct(WorldMount - Hit.ImpactPoint, Up);
			Len = FMath::Clamp(DistFromMount - EffectiveRadius, 3.f, W.RestLength + 14.f);
			W.bGrounded = true;
			W.ContactPoint = Hit.ImpactPoint;
			GroundNormalSum += Hit.ImpactNormal;
			++Grounded;

			const float Comp = FMath::Clamp((W.RestLength - Len) / FMath::Max(1.f, W.RestLength), 0.f, 1.5f);
			const float CompVel = (W.LastLen - Len) / SubDt;
			W.Compression = Comp;
			const float SuspForce = FMath::Max(0.f, SpringK * Comp + DamperC * CompVel);
			Force += Hit.ImpactNormal * SuspForce;

			// Sparks when dragging a detached wheel corner!
			if (W.bDetached && Speed2D > 250.f && FMath::FRand() < 0.18f)
			{
				SpawnSparks(Hit.ImpactPoint + FVector(0, 0, 8.f), Hit.ImpactNormal, 2);
			}

			// Tire frame
			const FRotator WRot = GetActorRotation() + FRotator(0.f, W.Steer, 0.f);
			const FVector WFwd = FVector::VectorPlaneProject(WRot.Vector(), Hit.ImpactNormal).GetSafeNormal();
			const FVector WRight = FVector::CrossProduct(Hit.ImpactNormal, WFwd).GetSafeNormal();

			const FVector RVec = Hit.ImpactPoint - GetActorLocation();
			const FVector WorldAng = XF.TransformVectorNoScale(AngularVel);
			const FVector TireVel = Velocity + FVector::CrossProduct(WorldAng, RVec);
			const float VLong = FVector::DotProduct(TireVel, WFwd);
			const float VLat = FVector::DotProduct(TireVel, WRight);

			const float WheelLoad = FMath::Max(MassKg * 981.f * 0.15f, SuspForce);
			const bool bRear = (i >= 2);
			float Mu = Grip;
			if (W.bDetached) Mu *= 0.22f; // bare hub drags with low grip
			if (bRear && bHandbraking) Mu *= 0.30f; // handbrake breaks rear traction for GTA drifts!

			// Lateral cornering force (UE units kg*cm/s^2, Pacejka-like saturation)
			const float MaxLat = WheelLoad * Mu * 1.25f;
			const float LatStiff = ((bRear && bHandbraking) ? 420.f : 3200.f) * (MassKg / 1500.f);
			const float LatForce = -FMath::Clamp(VLat * LatStiff, -MaxLat, MaxLat);
			Force += WRight * LatForce;

			// Longitudinal drive + brake force (convert N -> UE kg*cm/s^2 via * 100.f!)
			float LongForce = 0.f;
			if (!W.bDetached)
			{
				if (W.bDriven && FMath::Abs(Gas) > 0.02f)
				{
					const float SpeedCap = (Gas > 0.f) ? MaxSpeedCms : (MaxSpeedCms * 0.35f);
					if (FMath::Abs(FwdSpeed) < SpeedCap)
					{
						LongForce += Gas * (EngineForceN * 100.f * 0.22f) * GMult * PowerScale;
					}
				}
				const float BrakeAmt = ServiceBrake + (bRear ? HandbrakeIn * 1.3f : 0.f);
				if (BrakeAmt > 0.02f)
				{
					LongForce -= FMath::Sign(VLong) * FMath::Min(FMath::Abs(VLong) * MassKg * 4.5f, BrakeAmt * BrakeForceN * 100.f * 0.32f);
				}
				LongForce -= FMath::Sign(VLong) * (Rolling * 25.f);
				if (!DriverPawn && !bAIDrive)
				{
					// Parking brake when empty and slow
					if (Speed2D < 180.f)
					{
						LongForce -= VLong * MassKg * 2.2f;
					}
				}
				else if (FMath::Abs(Gas) < 0.04f && BrakeAmt < 0.04f && FMath::Abs(VLong) < 45.f)
				{
					LongForce = -VLong * MassKg * 3.0f;
				}
			}
			else
			{
				// Scraping hub drag
				LongForce -= FMath::Sign(VLong) * WheelLoad * 0.45f;
			}
			const float MaxLong = WheelLoad * Mu * 1.35f;
			LongForce = FMath::Clamp(LongForce, -MaxLong, MaxLong);
			Force += WFwd * LongForce;

			// Slip ratio for skid/smoke
			W.SlipRatio = FMath::Clamp((FMath::Abs(VLat) / 450.f) + ((bRear && bHandbraking && Speed2D > 300.f) ? 0.9f : 0.f), 0.f, 1.5f);
			if (W.SlipRatio > 0.72f && Speed2D > 450.f && FMath::FRand() < 0.14f)
			{
				SpawnSmokePuff(Hit.ImpactPoint + FVector(0, 0, 12.f), false, false);
			}

			if (!W.bDetached)
			{
				const float WheelSpin = (bRear && bHandbraking) ? 0.f : (VLong / FMath::Max(10.f, W.Radius));
				W.Spin = FMath::Fmod(W.Spin + FMath::RadiansToDegrees(WheelSpin) * SubDt, 360.f);
			}
		}
		else
		{
			W.Compression = 0.f;
			W.SlipRatio = 0.f;
		}
		W.LastLen = Len;

		// Update wheel visual mesh transform
		if (W.Mesh && !W.bDetached)
		{
			const float VisualZ = MountZ - Len;
			W.Mesh->SetRelativeLocation(FVector(W.LocalOffset.X, W.LocalOffset.Y, VisualZ));
			const float Flip = (W.LocalOffset.Y > 0.f) ? 180.f : 0.f;
			const float Wobble = W.BentDeg * FMath::Sin(FMath::DegreesToRadians(W.Spin));
			const float PitchSpin = (Flip > 90.f) ? W.Spin : -W.Spin;
			W.Mesh->SetRelativeRotation(FRotator(PitchSpin, W.Steer + Flip + Wobble * 0.5f, W.BentDeg));
		}
	}

	// Aerodynamic drag (0.5 * rho * Cd * A * v^2 in kg*cm/s^2) + gravity
	const float VMag = Velocity.Size();
	if (VMag > 1.f)
	{
		Force += -(Velocity / VMag) * (0.0046f * Drag / 0.34f * VMag * VMag);
	}
	Force += FVector(0, 0, -MassKg * 981.f);
	Velocity += Force * (SubDt / MassKg);

	// ---- Orientation & Steering Yaw
	FRotator Rot = GetActorRotation();
	if (Grounded >= 2 && !bUpsideDown)
	{
		// Realistic bicycle-model yaw rate + drift oversteer
		const float Wheelbase = FMath::Max(150.f, FMath::Abs(WheelFrontX - WheelRearX));
		const float TurnDir = (FwdSpeed >= -10.f) ? 1.f : -1.f;
		const float DriftBoost = bHandbraking ? 1.55f : 1.0f;
		const float TargetYawRate = TurnDir * FMath::Tan(FMath::DegreesToRadians(SteerTarget)) * (FMath::Abs(FwdSpeed) / Wheelbase) * DriftBoost;
		AngularVel.Z = FMath::FInterpTo(AngularVel.Z, FMath::Clamp(TargetYawRate, -2.6f, 2.6f), SubDt, bHandbraking ? 5.f : 9.f);
		AngularVel.X = FMath::FInterpTo(AngularVel.X, 0.f, SubDt, 8.f);
		AngularVel.Y = FMath::FInterpTo(AngularVel.Y, 0.f, SubDt, 8.f);

		// Align pitch & roll smoothly to ground normal + body roll / dive
		const FVector AvgN = GroundNormalSum.GetSafeNormal();
		const FVector ProjFwd = FVector::VectorPlaneProject(Fwd, AvgN).GetSafeNormal();
		const FRotator GroundRot = FRotationMatrix::MakeFromXZ(ProjFwd, AvgN).Rotator();

		const float LatAccel = FMath::Clamp(AngularVel.Z * FwdSpeed * 0.0022f, -9.f, 9.f);
		const float DivePitch = FMath::Clamp((ServiceBrake * 3.8f - Gas * 2.2f) * FMath::Clamp(Speed2D / 600.f, 0.f, 1.f), -4.f, 5.f);
		float MissingCornerRoll = 0.f, MissingCornerPitch = 0.f;
		if (Wheels.Num() == 4)
		{
			if (Wheels[0].bDetached) { MissingCornerRoll -= 5.f; MissingCornerPitch -= 4.f; }
			if (Wheels[1].bDetached) { MissingCornerRoll += 5.f; MissingCornerPitch -= 4.f; }
			if (Wheels[2].bDetached) { MissingCornerRoll -= 5.f; MissingCornerPitch += 4.f; }
			if (Wheels[3].bDetached) { MissingCornerRoll += 5.f; MissingCornerPitch += 4.f; }
		}

		Rot.Pitch = FMath::FInterpTo(Rot.Pitch, GroundRot.Pitch - DivePitch + MissingCornerPitch, SubDt, 10.f);
		Rot.Roll = FMath::FInterpTo(Rot.Roll, GroundRot.Roll + LatAccel + MissingCornerRoll, SubDt, 10.f);
		Rot.Yaw += FMath::RadiansToDegrees(AngularVel.Z) * SubDt;
	}
	else
	{
		// Airborne or flipped: integrate full 3D angular velocity!
		// GTA V rock-back control when upside down
		if (bUpsideDown && DriverPawn && FMath::Abs(SteerIn) > 0.1f)
		{
			AngularVel.X += SteerIn * 4.5f * SubDt;
		}
		AngularVel *= FMath::Max(0.f, 1.f - 0.65f * SubDt);
		Rot.Yaw += FMath::RadiansToDegrees(AngularVel.Z) * SubDt;
		Rot.Pitch += FMath::RadiansToDegrees(AngularVel.Y) * SubDt;
		Rot.Roll += FMath::RadiansToDegrees(AngularVel.X) * SubDt;
	}

	SetActorLocationAndRotation(GetActorLocation() + Velocity * SubDt, Rot, false);
}

// ============================================================================
// World & Car-to-Car Collisions + Real Crash Damage
// ============================================================================

void APWRVehicle::ResolveWorldCollisions(float SubDt)
{
	UWorld* W = GetWorld();
	if (!W)
	{
		return;
	}
	const FTransform XF = GetActorTransform();
	const FVector Center = XF.TransformPosition(FVector(0.f, 0.f, HullHalfExtents.Z + 20.f));
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRCarHull), false, this);
	Q.AddIgnoredActor(this);
	if (DriverPawn) Q.AddIgnoredActor(DriverPawn);

	// Sweep a slightly inset OBB forward along motion so curbs/slopes pass smoothly under the wheels
	const FVector BoxExt(HullHalfExtents.X - 10.f, HullHalfExtents.Y - 10.f, HullHalfExtents.Z - 18.f);
	const FVector Step = Velocity * SubDt;
	if (Step.SizeSquared() < 0.04f)
	{
		return;
	}
	FHitResult Hit;
	const bool bHit = W->SweepSingleByChannel(Hit, Center, Center + Step * 1.25f, GetActorQuat(), ECC_WorldStatic,
		FCollisionShape::MakeBox(BoxExt), Q);

	if (bHit && Hit.bBlockingHit)
	{
		// If we slammed into a static parked HISM car, promote it to a real APWRVehicle so it flies & crumples!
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
						return; // ResolveVehicleCollisions runs next and exchanges full momentum + damage!
					}
				}
			}
		}

		const FVector N = Hit.ImpactNormal.GetSafeNormal();
		// Push out of penetration
		if (Hit.PenetrationDepth > 0.1f)
		{
			AddActorWorldOffset(N * (Hit.PenetrationDepth + 2.f), false);
		}
		else if (Hit.Time < 1.f)
		{
			AddActorWorldOffset(N * 3.f, false);
		}

		const float Closing = -FVector::DotProduct(Velocity, N);
		if (Closing > 20.f)
		{
			// Low-angle ground contact? Just slide smoothly; steep wall or hard slam = CRASH!
			const bool bSteepOrHard = (N.Z < 0.65f) || (Closing > 550.f);
			const float Restitution = bSteepOrHard ? 0.22f : 0.05f;
			const FVector Vn = N * FVector::DotProduct(Velocity, N);
			const FVector Vt = Velocity - Vn;
			Velocity = Vt * (bSteepOrHard ? 0.78f : 0.96f) - Vn * Restitution;

			if (bSteepOrHard && Closing > 220.f)
			{
				// Spin-out & rollover torque from off-center impact!
				const FVector LocalHit = XF.InverseTransformPosition(Hit.ImpactPoint);
				const FVector LocalN = XF.InverseTransformVectorNoScale(N);
				const FVector TorqueAxis = FVector::CrossProduct(LocalHit * 0.01f, LocalN * (Closing * 0.0028f));
				AngularVel.Z += FMath::Clamp(TorqueAxis.Z, -3.5f, 3.5f);
				AngularVel.X += FMath::Clamp(TorqueAxis.X * 0.45f, -2.5f, 2.5f);
				AngularVel.Y += FMath::Clamp(TorqueAxis.Y * 0.45f, -2.5f, 2.5f);

				ApplyCrashDamage(Hit.ImpactPoint, N, Closing);
			}
			else if (Closing > 100.f && N.Z < 0.5f && FMath::FRand() < 0.35f)
			{
				// Wall scrape sparks
				SpawnSparks(Hit.ImpactPoint, N, 3);
			}
		}
	}
}

void APWRVehicle::ResolveVehicleCollisions(float SubDt)
{
	UWorld* W = GetWorld();
	if (!W)
	{
		return;
	}
	const FVector MyLoc = GetActorLocation();
	const float MyRad = HullHalfExtents.X * 0.85f;
	for (TActorIterator<APWRVehicle> It(W); It; ++It)
	{
		APWRVehicle* Other = *It;
		if (!Other || Other == this)
		{
			continue;
		}
		// Only resolve each pair once (pointer order)
		if (Other < this)
		{
			continue;
		}
		const FVector Delta = Other->GetActorLocation() - MyLoc;
		const float Dist = Delta.Size2D();
		const float MinDist = (HullHalfExtents.Y + Other->HullHalfExtents.Y) * 1.15f;
		if (Dist > MyRad + Other->HullHalfExtents.X * 0.85f)
		{
			continue;
		}
		// Quick oriented overlap check via local-space extents
		const FVector OtherInMe = GetActorTransform().InverseTransformPosition(Other->GetActorLocation());
		if (FMath::Abs(OtherInMe.X) < HullHalfExtents.X + Other->HullHalfExtents.Y * 0.85f &&
			FMath::Abs(OtherInMe.Y) < HullHalfExtents.Y + Other->HullHalfExtents.Y * 0.95f &&
			FMath::Abs(OtherInMe.Z) < 130.f)
		{
			const FVector N = (Dist > 1.f) ? (Delta / Dist) : GetActorForwardVector();
			const float Overlap = FMath::Max(8.f, MinDist - Dist);
			const float TotalMass = MassKg + Other->MassKg;
			AddActorWorldOffset(-N * (Overlap * (Other->MassKg / TotalMass) * 0.5f), false);
			Other->AddActorWorldOffset(N * (Overlap * (MassKg / TotalMass) * 0.5f), false);

			const FVector RelVel = Velocity - Other->Velocity;
			const float Closing = FVector::DotProduct(RelVel, N);
			if (Closing > 30.f)
			{
				const float e = 0.30f;
				const float J = (1.f + e) * Closing / (1.f / MassKg + 1.f / Other->MassKg);
				Velocity -= N * (J / MassKg);
				Other->Velocity += N * (J / Other->MassKg);

				const FVector HitPt = (MyLoc + Other->GetActorLocation()) * 0.5f + FVector(0, 0, 75.f);
				// Spin both cars!
				const FVector LocalA = GetActorTransform().InverseTransformPosition(HitPt);
				const FVector LocalNA = GetActorTransform().InverseTransformVectorNoScale(-N);
				AngularVel.Z += FMath::Clamp(FVector::CrossProduct(LocalA * 0.01f, LocalNA * Closing * 0.0025f).Z, -4.f, 4.f);

				const FVector LocalB = Other->GetActorTransform().InverseTransformPosition(HitPt);
				const FVector LocalNB = Other->GetActorTransform().InverseTransformVectorNoScale(N);
				Other->AngularVel.Z += FMath::Clamp(FVector::CrossProduct(LocalB * 0.01f, LocalNB * Closing * 0.0025f).Z, -4.f, 4.f);

				// Disable AI on a crashed AI car so it skids/stops realistically
				if (Other->bAIDrive && Closing > 350.f)
				{
					Other->bAIDrive = false;
				}
				if (bAIDrive && Closing > 350.f)
				{
					bAIDrive = false;
				}

				if (Closing > 200.f)
				{
					ApplyCrashDamage(HitPt, -N, Closing);
					Other->ApplyCrashDamage(HitPt, N, Closing);
				}
			}
		}
	}
}

// ============================================================================
// Crash Damage, 3D Vertex Crumpling, Wheel Rip, Glass, Fire & Explosion
// ============================================================================

void APWRVehicle::ApplyCrashDamage(const FVector& WorldHitPoint, const FVector& WorldNormal, float ImpactSpeedCms)
{
	if (CrashCooldown > 0.f)
	{
		return;
	}
	CrashCooldown = 0.14f;

	// Severity 0..1 (250 cm/s ~ 9 km/h fender bender; 2400 cm/s ~ 86 km/h devastating wreck)
	const float Severity = FMath::Clamp((ImpactSpeedCms - 200.f) / 2100.f, 0.05f, 1.35f);
	const FTransform XF = GetActorTransform();
	const FVector LocalPt = XF.InverseTransformPosition(WorldHitPoint);
	const FVector LocalN = XF.InverseTransformVectorNoScale(WorldNormal).GetSafeNormal();

	// 1) Zone damage & engine damage
	int32 Zone = 0;
	if (FMath::Abs(LocalPt.X) >= FMath::Abs(LocalPt.Y) * 1.15f)
	{
		Zone = (LocalPt.X >= 0.f) ? 0 : 1; // Front / Rear
	}
	else
	{
		Zone = (LocalPt.Y < 0.f) ? 2 : 3; // Left / Right
	}
	ZoneDamage[Zone] = FMath::Clamp(ZoneDamage[Zone] + Severity * 0.65f, 0.f, 1.f);
	BodyHealth = FMath::Clamp(BodyHealth - Severity * 0.38f, 0.f, 1.f);
	if (Zone == 0 || Severity > 0.55f)
	{
		EngineHealth = FMath::Clamp(EngineHealth - Severity * (Zone == 0 ? 0.52f : 0.28f), 0.f, 1.f);
	}

	// 2) Real 3D vertex crumpling of the car body!
	DeformBodyAt(LocalPt, LocalN, Severity);

	// 3) Wheel bending & catastrophic wheel detachment
	for (int32 i = 0; i < Wheels.Num(); ++i)
	{
		FPWRWheel& W = Wheels[i];
		if (W.bDetached) continue;
		const float DistToWheel = FVector::Dist2D(LocalPt, W.LocalOffset);
		if (DistToWheel < 145.f)
		{
			W.Damage += Severity * FMath::Lerp(1.1f, 0.35f, DistToWheel / 145.f);
			W.BentDeg = FMath::Clamp(W.BentDeg + FMath::FRandRange(-14.f, 14.f) * Severity, -26.f, 26.f);
			if (W.Damage >= 0.95f || (ImpactSpeedCms > 1450.f && DistToWheel < 95.f))
			{
				DetachWheel(i, WorldNormal);
			}
		}
	}

	// 4) Shatter windshield/windows on hard impacts
	if (!bGlassShattered && Severity > 0.42f)
	{
		ShatterGlass();
	}

	// 5) Sparks + flying body/bumper debris + crash audio + camera shake
	SpawnSparks(WorldHitPoint, WorldNormal, FMath::Clamp(int32(6 + Severity * 18), 6, 24));
	SpawnDebrisChunks(WorldHitPoint, WorldNormal, FMath::Clamp(int32(2 + Severity * 7), 2, 10), false);
	PlayProceduralOneShot(0, FMath::Clamp(Severity, 0.25f, 1.f));
	CamShakeMag = FMath::Max(CamShakeMag, FMath::Clamp(Severity * 6.5f, 0.8f, 7.f));

	// 6) Engine fire / instant explosion on catastrophic crash
	if (EngineHealth <= 0.08f && !bOnFire && !bWrecked)
	{
		bOnFire = true;
		FireTimer = 0.f;
		if (GEngine && DriverPawn)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor(255, 80, 30), TEXT("ENGINE ON FIRE — BAIL OUT! [E]"));
		}
	}
	if (ImpactSpeedCms > 3200.f && !bWrecked)
	{
		TriggerExplosion();
	}
}

bool APWRVehicle::EnsureCrumpleMesh()
{
	if (bCrumpleInit)
	{
		return CrumpleSections.Num() > 0;
	}
	bCrumpleInit = true;
	if (!Body || !Body->GetStaticMesh() || !CrumpleMesh)
	{
		return false;
	}
	UStaticMesh* SM = Body->GetStaticMesh();
	const FStaticMeshRenderData* RD = SM->GetRenderData();
	if (!RD || RD->LODResources.Num() == 0)
	{
		return false;
	}
	const FStaticMeshLODResources& LOD = RD->LODResources[0];
	const FPositionVertexBuffer& PosBuf = LOD.VertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& VertBuf = LOD.VertexBuffers.StaticMeshVertexBuffer;
	const FIndexArrayView Indices = LOD.IndexBuffer.GetArrayView();
	if (PosBuf.GetNumVertices() == 0 || Indices.Num() == 0)
	{
		return false;
	}

	CrumpleMesh->ClearAllMeshSections();
	CrumpleSections.Reset();
	const int32 NumSec = LOD.Sections.Num();
	for (int32 s = 0; s < NumSec; ++s)
	{
		const FStaticMeshSection& Sec = LOD.Sections[s];
		if (Sec.NumTriangles == 0) continue;

		FPWRCrumpleSection CS;
		CS.MaterialIndex = Sec.MaterialIndex;
		TMap<uint32, int32> Remap;
		const uint32 NumIdx = Sec.NumTriangles * 3;
		CS.Tris.Reserve(NumIdx);

		for (uint32 k = 0; k < NumIdx; ++k)
		{
			const uint32 OrigIdx = Indices[Sec.FirstIndex + k];
			int32* Found = Remap.Find(OrigIdx);
			if (Found)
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
		if (UMaterialInterface* Mat = Body->GetMaterial(Sec.MaterialIndex))
		{
			CrumpleMesh->SetMaterial(CrumpleSections.Num(), Mat);
		}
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
	if (!EnsureCrumpleMesh())
	{
		return;
	}
	const float Radius = FMath::Clamp(85.f + Severity * 135.f, 85.f, 230.f);
	const float Depth = FMath::Clamp(12.f + Severity * 48.f, 10.f, 65.f);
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
				// Deterministic crumpled sheet-metal wrinkle
				const float Crinkle = 1.f + 0.35f * FMath::Sin(V.X * 0.16f + V.Y * 0.21f) * FMath::Cos(V.Z * 0.18f);
				FVector Delta = PushDir * (Falloff * Depth * Crinkle);
				// Hood buckling upward on frontal crash
				if (LocalPoint.X > 100.f && V.X > 65.f && V.Z > 62.f)
				{
					Delta.Z += Falloff * Depth * 0.38f;
				}
				const FVector Candidate = V + Delta;
				const FVector TotalDisp = Candidate - CS.RestVerts[i];
				if (TotalDisp.Size() > 72.f)
				{
					V = CS.RestVerts[i] + TotalDisp.GetSafeNormal() * 72.f;
				}
				else
				{
					V = Candidate;
				}
				bChanged = true;
			}
		}
		if (bChanged)
		{
			// Recompute vertex normals so lighting shows crisp metal creases & dents!
			for (FVector& N : CS.Normals) N = FVector::ZeroVector;
			for (int32 t = 0; t + 2 < CS.Tris.Num(); t += 3)
			{
				const int32 i0 = CS.Tris[t], i1 = CS.Tris[t + 1], i2 = CS.Tris[t + 2];
				const FVector FN = FVector::CrossProduct(CS.Verts[i2] - CS.Verts[i0], CS.Verts[i1] - CS.Verts[i0]);
				CS.Normals[i0] += FN;
				CS.Normals[i1] += FN;
				CS.Normals[i2] += FN;
			}
			for (FVector& N : CS.Normals)
			{
				N = N.IsNearlyZero() ? FVector::UpVector : N.GetSafeNormal();
			}
			CrumpleMesh->UpdateMeshSection_LinearColor(s, CS.Verts, CS.Normals, CS.UVs, CS.Colors, EmptyTangents);
		}
	}
}

void APWRVehicle::DetachWheel(int32 WheelIdx, const FVector& ImpulseDir)
{
	if (!Wheels.IsValidIndex(WheelIdx) || Wheels[WheelIdx].bDetached)
	{
		return;
	}
	FPWRWheel& W = Wheels[WheelIdx];
	W.bDetached = true;
	FVector WorldLoc = GetActorLocation() + FVector(0, 0, 40.f);
	if (W.Mesh)
	{
		WorldLoc = W.Mesh->GetComponentLocation();
		W.Mesh->SetVisibility(false);
	}
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APWRCarDebris* D = World->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, GetActorRotation(), SP))
		{
			const FVector Kick = Velocity * 0.75f + ImpulseDir * 350.f + FVector(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-200.f, 200.f), 280.f);
			D->InitChunk(WheelMeshAsset, nullptr, FVector::OneVector, Kick, FVector(320.f, 520.f, 180.f), 14.f, true);
		}
	}
	if (GEngine && DriverPawn)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor(255, 160, 40), TEXT("WHEEL RIPPED OFF!"));
	}
}

void APWRVehicle::ShatterGlass()
{
	bGlassShattered = true;
	PlayProceduralOneShot(2, 1.f);
	const FVector WindshieldLoc = GetActorTransform().TransformPosition(FVector(70.f, 0.f, 128.f));
	SpawnDebrisChunks(WindshieldLoc, GetActorForwardVector() + FVector(0, 0, 0.4f), 8, true);
	UMaterialInterface* Dark = LoadCarMI(TEXT("MI_paint_black"));
	if (Dark && CrumpleMesh && bCrumpleInit)
	{
		for (int32 s = 0; s < CrumpleSections.Num(); ++s)
		{
			if (UMaterialInterface* M = CrumpleMesh->GetMaterial(s))
			{
				if (M->GetName().Contains(TEXT("glass")))
				{
					CrumpleMesh->SetMaterial(s, Dark);
				}
			}
		}
	}
}

void APWRVehicle::TriggerExplosion()
{
	if (bWrecked)
	{
		return;
	}
	bWrecked = true;
	bOnFire = true;
	bAIDrive = false;
	EngineHealth = 0.f;
	BodyHealth = 0.f;
	if (HeadlightL) HeadlightL->SetVisibility(false);
	if (HeadlightR) HeadlightR->SetVisibility(false);
	if (EngineAudio) EngineAudio->Stop();

	PlayProceduralOneShot(3, 1.f);
	CamShakeMag = 12.f;

	// Launch wreck into the air & spin
	Velocity += FVector(FMath::FRandRange(-250.f, 250.f), FMath::FRandRange(-250.f, 250.f), 620.f);
	AngularVel += FVector(FMath::FRandRange(-3.f, 3.f), FMath::FRandRange(-2.5f, 2.5f), FMath::FRandRange(-3.5f, 3.5f));

	// Char all materials to scorched black
	UMaterialInterface* Charred = LoadCarMI(TEXT("MI_paint_black"));
	if (Charred)
	{
		if (Body)
		{
			for (int32 i = 0; i < Body->GetNumMaterials(); ++i) Body->SetMaterial(i, Charred);
		}
		if (CrumpleMesh && bCrumpleInit)
		{
			for (int32 s = 0; s < CrumpleSections.Num(); ++s) CrumpleMesh->SetMaterial(s, Charred);
		}
	}

	// Burst of fireballs & debris
	const FVector Loc = GetActorLocation() + FVector(0, 0, 90.f);
	SpawnDebrisChunks(Loc, FVector::UpVector, 14, false);
	SpawnSparks(Loc, FVector::UpVector, 20);
	for (int32 i = 0; i < 6; ++i)
	{
		SpawnSmokePuff(Loc + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(0.f, 60.f)), true, false);
	}

	// Eject driver & blast nearby NPCs/cars!
	if (DriverPawn)
	{
		APawn* D = DriverPawn;
		Exit();
		if (APWRCharacter* C = Cast<APWRCharacter>(D))
		{
			C->PWRRagdoll((C->GetActorLocation() - Loc).GetSafeNormal2D() * 750.f + FVector(0, 0, 380.f), 5.f);
		}
	}
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		const float Dist = FVector::Dist(It->GetActorLocation(), Loc);
		if (Dist < 900.f)
		{
			const FVector Dir = (It->GetActorLocation() - Loc).GetSafeNormal2D();
			It->PWRRagdoll(Dir * (900.f - Dist) * 0.9f + FVector(0, 0, 320.f), 6.f);
		}
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor(255, 60, 20), TEXT("VEHICLE EXPLODED!"));
	}
}

// ============================================================================
// VFX (Sparks, Debris, Smoke, Fire) & Procedural Audio
// ============================================================================

void APWRVehicle::SpawnSparks(const FVector& WorldLoc, const FVector& Normal, int32 Count)
{
	UWorld* W = GetWorld();
	if (!W || GActiveDebrisCount > 65) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Glow = LoadCarMI(TEXT("MI_lamp"));
	if (!Cube) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 i = 0; i < Count && GActiveDebrisCount < 75; ++i)
	{
		if (APWRCarDebris* D = W->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, FRotator::ZeroRotator, SP))
		{
			const FVector Dir = (Normal + FVector(FMath::FRandRange(-0.8f, 0.8f), FMath::FRandRange(-0.8f, 0.8f), FMath::FRandRange(0.1f, 0.9f))).GetSafeNormal();
			D->InitChunk(Cube, Glow, FVector(0.08f, 0.04f, 0.04f), Dir * FMath::FRandRange(350.f, 950.f),
				FVector(FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f)),
				FMath::FRandRange(0.28f, 0.65f), true);
		}
	}
}

void APWRVehicle::SpawnDebrisChunks(const FVector& WorldLoc, const FVector& Normal, int32 Count, bool bGlass)
{
	UWorld* W = GetWorld();
	if (!W || GActiveDebrisCount > 55) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Mat = bGlass ? LoadCarMI(TEXT("MI_glass_blue")) : LoadCarMI(*FString::Printf(TEXT("MI_%s"), *ColorName));
	if (!Mat) Mat = LoadCarMI(TEXT("MI_steel_dark"));
	if (!Cube) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 i = 0; i < Count && GActiveDebrisCount < 65; ++i)
	{
		if (APWRCarDebris* D = W->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, FRotator::ZeroRotator, SP))
		{
			const FVector Dir = (Normal + FVector(FMath::FRandRange(-0.7f, 0.7f), FMath::FRandRange(-0.7f, 0.7f), FMath::FRandRange(0.2f, 1.0f))).GetSafeNormal();
			const FVector Sc = bGlass ? FVector(0.10f, 0.10f, 0.02f) : FVector(FMath::FRandRange(0.14f, 0.36f), FMath::FRandRange(0.10f, 0.24f), 0.04f);
			D->InitChunk(Cube, Mat, Sc, Velocity * 0.35f + Dir * FMath::FRandRange(220.f, 680.f),
				FVector(FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(-420.f, 420.f)),
				FMath::FRandRange(3.5f, 7.0f), true);
		}
	}
}

void APWRVehicle::SpawnSmokePuff(const FVector& WorldLoc, bool bFirePuff, bool bDark)
{
	UWorld* W = GetWorld();
	if (!W || GActiveDebrisCount > 65) return;
	UMaterialInterface* Mat = bFirePuff ? LoadCarMI(TEXT("MI_led_red")) : (bDark ? LoadCarMI(TEXT("MI_paint_black")) : LoadCarMI(TEXT("MI_plaster_grey")));
	if (!Mat) Mat = LoadCarMI(TEXT("MI_paint_white"));
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APWRCarDebris* D = W->SpawnActor<APWRCarDebris>(APWRCarDebris::StaticClass(), WorldLoc, FRotator::ZeroRotator, SP))
	{
		const FVector Drift(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-35.f, 35.f), bFirePuff ? 160.f : 95.f);
		D->InitPuff(Mat, bFirePuff ? 0.32f : 0.22f, bFirePuff ? 0.85f : 1.05f, Drift, bFirePuff ? 0.55f : 1.35f);
	}
}

void APWRVehicle::TickVFXAndFire(float Dt)
{
	// Brake lights
	const float TailIntensity = bWrecked ? 0.f : (bBraking ? 900.f : (bHeadlightsOn ? 180.f : 0.f));
	if (TaillightL) TaillightL->SetIntensity(TailIntensity);
	if (TaillightR) TaillightR->SetIntensity(TailIntensity);

	// Catch fire if stuck upside down for 4.5s with damage
	if (UpsideDownTimer > 4.5f && !bOnFire && !bWrecked)
	{
		bOnFire = true;
		FireTimer = 0.f;
	}

	// Hood smoke & fire
	if (EngineHealth < 0.62f || bOnFire)
	{
		SmokeAccum += Dt;
		const float Rate = bOnFire ? 0.14f : FMath::Lerp(0.18f, 0.55f, EngineHealth / 0.62f);
		if (SmokeAccum >= Rate)
		{
			SmokeAccum = 0.f;
			const FVector Hood = GetActorTransform().TransformPosition(FVector(HullHalfExtents.X * 0.65f, FMath::FRandRange(-25.f, 25.f), 108.f));
			SpawnSmokePuff(Hood, bOnFire && FMath::FRand() < 0.55f, EngineHealth < 0.32f || bOnFire);
		}
	}

	if (bOnFire)
	{
		FireTimer += Dt;
		if (FireLight)
		{
			const float Flicker = 18000.f + 9000.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 31.f) * FMath::Cos(GetWorld()->GetTimeSeconds() * 17.f);
			FireLight->SetIntensity(bWrecked ? Flicker * 0.5f : Flicker);
		}
		if (!bWrecked && FireTimer > 5.2f)
		{
			TriggerExplosion();
		}
	}
}

void APWRVehicle::TickGearboxAndAudio(float Dt)
{
	const float FwdSpd = FVector::DotProduct(Velocity, GetActorForwardVector());
	static const float GearTops[] = {0.f, 1150.f, 1950.f, 2850.f, 3850.f, 4800.f, 5900.f}; // cm/s
	if (bWrecked)
	{
		CurrentGear = 0;
		EngineRPM = FMath::FInterpTo(EngineRPM, 0.f, Dt, 5.f);
		return;
	}
	if (FwdSpd < -40.f)
	{
		CurrentGear = -1;
		EngineRPM = FMath::Clamp(950.f + FMath::Abs(FwdSpd) * 3.8f, 900.f, 5800.f);
	}
	else if (FMath::Abs(FwdSpd) < 35.f && FMath::Abs(ThrottleIn) < 0.05f)
	{
		CurrentGear = 1;
		EngineRPM = FMath::FInterpTo(EngineRPM, 850.f, Dt, 6.f);
	}
	else
	{
		if (CurrentGear < 1) CurrentGear = 1;
		const float Lo = (CurrentGear > 1) ? GearTops[CurrentGear - 1] * 0.72f : 0.f;
		const float Hi = GearTops[FMath::Clamp(CurrentGear, 1, 6)];
		const float TargetRPM = FMath::Lerp(1450.f, 6500.f, FMath::Clamp((FwdSpd - Lo) / FMath::Max(400.f, Hi - Lo), 0.f, 1.f)) + FMath::Abs(ThrottleIn) * 450.f;
		EngineRPM = FMath::FInterpTo(EngineRPM, FMath::Clamp(TargetRPM, 850.f, 6900.f), Dt, 8.f);
		if (ShiftCooldown <= 0.f)
		{
			if (EngineRPM > 6150.f && CurrentGear < 6)
			{
				++CurrentGear;
				EngineRPM -= 1650.f;
				ShiftCooldown = 0.35f;
			}
			else if (EngineRPM < 2250.f && CurrentGear > 1)
			{
				--CurrentGear;
				EngineRPM += 1100.f;
				ShiftCooldown = 0.35f;
			}
		}
	}

	// Stream synthesized engine sound while player is driving
	if (DriverPawn && EngineWave && EngineAudio && EngineAudio->IsPlaying())
	{
		if (EngineWave->GetAvailableAudioByteCount() < 4410)
		{
			constexpr int32 SR = 22050;
			constexpr int32 NSamp = 1024;
			TArray<int16> Buf;
			Buf.SetNumUninitialized(NSamp);
			const float BaseFreq = FMath::Clamp(EngineRPM / 60.f * 2.0f, 26.f, 260.f); // 4-cyl firing freq
			const float Load = 0.35f + 0.65f * FMath::Abs(ThrottleIn);
			for (int32 i = 0; i < NSamp; ++i)
			{
				EnginePhase += (2.f * PI * BaseFreq) / SR;
				EnginePhase2 += (2.f * PI * BaseFreq * 1.5f) / SR;
				if (EnginePhase > 2.f * PI) EnginePhase -= 2.f * PI;
				if (EnginePhase2 > 2.f * PI) EnginePhase2 -= 2.f * PI;
				// Rich engine growl: fundamental + 2nd/3rd harmonics + subtle mechanical rasp
				const float S1 = FMath::Sin(EnginePhase);
				const float S2 = 0.55f * FMath::Sin(EnginePhase * 2.f);
				const float S3 = 0.25f * FMath::Sin(EnginePhase2 * 2.f);
				const float Sample = (S1 + S2 + S3) * 0.16f * Load;
				Buf[i] = (int16)FMath::Clamp(Sample * 32767.f, -32767.f, 32767.f);
			}
			EngineWave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
		}
	}
}

void APWRVehicle::PlayProceduralOneShot(int32 SoundType, float Intensity)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	constexpr int32 SR = 22050;
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;

	const float Dur = (SoundType == 3) ? 1.1f : (SoundType == 1) ? 0.42f : (SoundType == 2) ? 0.35f : 0.45f;
	const int32 N = int32(SR * Dur);
	Wave->Duration = Dur;
	TArray<int16> Buf;
	Buf.SetNumUninitialized(N);

	for (int32 i = 0; i < N; ++i)
	{
		const float T = float(i) / float(SR);
		const float Env = FMath::Exp(-T * ((SoundType == 3) ? 3.2f : (SoundType == 1) ? 1.2f : 7.5f));
		float S = 0.f;
		if (SoundType == 1) // Dual-tone car horn (400 Hz + 500 Hz)
		{
			const float Gate = (T < 0.02f) ? (T / 0.02f) : (T > Dur - 0.04f ? (Dur - T) / 0.04f : 1.f);
			S = (FMath::Sin(2.f * PI * 400.f * T) + FMath::Sin(2.f * PI * 500.f * T) + 0.3f * FMath::Sin(2.f * PI * 800.f * T)) * 0.25f * Gate;
		}
		else if (SoundType == 2) // Glass shatter (high-freq crackle)
		{
			S = FMath::FRandRange(-1.f, 1.f) * (0.5f + 0.5f * FMath::Sin(2.f * PI * 3400.f * T)) * Env * 0.45f;
		}
		else if (SoundType == 3) // Explosion boom
		{
			S = (FMath::Sin(2.f * PI * (65.f - 30.f * T) * T) * 0.7f + FMath::FRandRange(-1.f, 1.f) * 0.65f) * Env * 0.85f;
		}
		else // Metallic crash crunch
		{
			S = (FMath::Sin(2.f * PI * 110.f * T) * 0.5f + FMath::FRandRange(-1.f, 1.f) * 0.7f) * Env * 0.65f * Intensity;
		}
		Buf[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
	UGameplayStatics::PlaySoundAtLocation(this, Wave, GetActorLocation());
}

void APWRVehicle::TickCamera(float Dt)
{
	// Dynamic FOV with speed
	const float SpeedAlpha = FMath::Clamp(Velocity.Size2D() / 4800.f, 0.f, 1.f);
	const float TargetFov = (CamMode == 2) ? (88.f + SpeedAlpha * 14.f) : (82.f + SpeedAlpha * 18.f);
	if (Cam)
	{
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFov, Dt, 5.f));
	}

	// Auto-center chase cam behind car when driving forward
	CamIdleTimer += Dt;
	if (CamIdleTimer > 1.4f && Velocity.Size2D() > 160.f)
	{
		if (AController* C = GetController())
		{
			const float TargetYaw = (FVector::DotProduct(Velocity, GetActorForwardVector()) >= -20.f)
				? GetActorRotation().Yaw
				: (GetActorRotation().Yaw + 180.f);
			const FRotator Want((CamMode == 2) ? -3.f : -11.f, TargetYaw, 0.f);
			C->SetControlRotation(FMath::RInterpTo(C->GetControlRotation(), Want, Dt, 3.2f));
		}
	}

	// Impact camera shake
	if (CamShakeMag > 0.05f && Cam)
	{
		Cam->SetRelativeLocation(FVector(
			FMath::FRandRange(-CamShakeMag, CamShakeMag) * 2.5f,
			FMath::FRandRange(-CamShakeMag, CamShakeMag) * 3.5f,
			FMath::FRandRange(-CamShakeMag, CamShakeMag) * 3.5f));
		CamShakeMag = FMath::FInterpTo(CamShakeMag, 0.f, Dt, 9.f);
	}
	else if (Cam)
	{
		Cam->SetRelativeLocation(FVector::ZeroVector);
	}
}

// ============================================================================
// Pedestrian / NPC hits
// ============================================================================

void APWRVehicle::OnHitBoxOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	if (!Other || Other == DriverPawn || HitCooldown > 0.f)
	{
		return;
	}
	const float Spd = Velocity.Size();
	if (Spd < HitSpeedForRagdoll)
	{
		return;
	}
	ApplyHit(Other, Velocity);
	HitCooldown = 0.5f;
}

void APWRVehicle::ApplyHit(AActor* Other, const FVector& ImpactVel)
{
	if (APWRCharacter* C = Cast<APWRCharacter>(Other))
	{
		C->PWRRagdoll(ImpactVel * 0.48f + FVector(0, 0, 180.f), 5.f);
		Velocity *= 0.85f;
		PlayProceduralOneShot(0, 0.35f);
		return;
	}
	if (APWRNPC* N = Cast<APWRNPC>(Other))
	{
		N->PWRRagdoll(ImpactVel * 0.52f + FVector(0, 0, 210.f), 6.f);
		Velocity *= 0.88f;
		PlayProceduralOneShot(0, 0.35f);
		// Slight hood dent on fast pedestrian hit
		if (ImpactVel.Size() > 800.f)
		{
			DeformBodyAt(FVector(HullHalfExtents.X * 0.85f, 0.f, 95.f), FVector(-1.f, 0.f, -0.3f), 0.22f);
		}
	}
}
