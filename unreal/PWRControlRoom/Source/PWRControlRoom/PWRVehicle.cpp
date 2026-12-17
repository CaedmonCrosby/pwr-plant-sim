// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRVehicle.h"
#include "PWRCharacter.h"
#include "PWRNPC.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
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
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"

APWRVehicle::APWRVehicle()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetSimulatePhysics(false);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Body->SetGenerateOverlapEvents(true);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Body);
	HitBox->SetBoxExtent(FVector(220.f, 95.f, 70.f));
	HitBox->SetRelativeLocation(FVector(0, 0, 70.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	HitBox->SetGenerateOverlapEvents(true);

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(Body);
	Boom->TargetArmLength = 620.f;
	Boom->bUsePawnControlRotation = true;
	Boom->bEnableCameraLag = true;
	Boom->CameraLagSpeed = 8.f;
	Boom->SocketOffset = FVector(0, 0, 120.f);
	Boom->SetRelativeLocation(FVector(0, 0, 80.f));

	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(Boom);
}

void APWRVehicle::BeginPlay()
{
	Super::BeginPlay();
	if (Wheels.Num() == 0 && WheelMeshAsset)
	{
		ConfigureWheels(WheelFrontX, WheelRearX, WheelTrackY, WheelRadiusCm, WheelMeshAsset);
	}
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
		bAIDrive = true;
	}
}

void APWRVehicle::ConfigureWheels(float FrontX, float RearX, float TrackY, float RadiusCm, UStaticMesh* WheelMesh)
{
	WheelFrontX = FrontX;
	WheelRearX = RearX;
	WheelTrackY = TrackY;
	WheelRadiusCm = RadiusCm;
	WheelMeshAsset = WheelMesh;
	for (FPWRWheel& Old : Wheels)
	{
		if (Old.Mesh)
		{
			Old.Mesh->DestroyComponent();
		}
	}
	Wheels.Reset();
	if (!WheelMesh)
	{
		return;
	}
	const FVector Offs[4] = {
		FVector(FrontX, TrackY, RadiusCm), FVector(FrontX, -TrackY, RadiusCm),
		FVector(RearX, TrackY, RadiusCm), FVector(RearX, -TrackY, RadiusCm),
	};
	const bool Steer[4] = {true, true, false, false};
	for (int32 i = 0; i < 4; ++i)
	{
		FPWRWheel W;
		W.LocalOffset = Offs[i];
		W.Radius = RadiusCm;
		W.RestLength = RadiusCm + 8.f;
		W.LastLen = W.RestLength;
		W.bSteerable = Steer[i];
		W.bDriven = true;
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Wheel%d"), i));
		M->SetupAttachment(Body);
		M->SetStaticMesh(WheelMesh);
		M->SetRelativeLocation(Offs[i]);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(true);
		if (Offs[i].Y < 0.f)
		{
			M->SetRelativeRotation(FRotator(0, 180.f, 0));
		}
		M->RegisterComponent();
		W.Mesh = M;
		Wheels.Add(W);
	}
	HitBox->SetBoxExtent(FVector(FMath::Abs(FrontX) + 40.f, TrackY + 30.f, RadiusCm + 50.f));
	HitBox->SetRelativeLocation(FVector((FrontX + RearX) * 0.5f, 0, RadiusCm + 40.f));
}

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
		UInputAction* Throttle = NewObject<UInputAction>(this);
		Throttle->ValueType = EInputActionValueType::Axis1D;
		UInputAction* Steer = NewObject<UInputAction>(this);
		Steer->ValueType = EInputActionValueType::Axis1D;
		UInputAction* Brake = NewObject<UInputAction>(this);
		Brake->ValueType = EInputActionValueType::Axis1D;
		UInputAction* ExitA = NewObject<UInputAction>(this);
		ExitA->ValueType = EInputActionValueType::Boolean;

		UInputMappingContext* Ctx = NewObject<UInputMappingContext>(this);
		Ctx->MapKey(Throttle, EKeys::W);
		Ctx->MapKey(Throttle, EKeys::S).Modifiers.Add(Neg());
		Ctx->MapKey(Steer, EKeys::D);
		Ctx->MapKey(Steer, EKeys::A).Modifiers.Add(Neg());
		Ctx->MapKey(Brake, EKeys::SpaceBar);
		Ctx->MapKey(ExitA, EKeys::E);

		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Sub->AddMappingContext(Ctx, 1);
			}
		}
		E->BindAction(Throttle, ETriggerEvent::Triggered, this, &APWRVehicle::OnThrottle);
		E->BindAction(Throttle, ETriggerEvent::Completed, this, &APWRVehicle::OnThrottle);
		E->BindAction(Steer, ETriggerEvent::Triggered, this, &APWRVehicle::OnSteer);
		E->BindAction(Steer, ETriggerEvent::Completed, this, &APWRVehicle::OnSteer);
		E->BindAction(Brake, ETriggerEvent::Triggered, this, &APWRVehicle::OnBrake);
		E->BindAction(Brake, ETriggerEvent::Completed, this, &APWRVehicle::OnBrake);
		E->BindAction(ExitA, ETriggerEvent::Started, this, &APWRVehicle::OnExitPressed);
	}
}

void APWRVehicle::OnThrottle(const FInputActionValue& V) { ThrottleIn = V.Get<float>(); }
void APWRVehicle::OnSteer(const FInputActionValue& V) { SteerIn = V.Get<float>(); }
void APWRVehicle::OnBrake(const FInputActionValue& V) { BrakeIn = V.Get<float>(); }
void APWRVehicle::OnExitPressed() { Exit(); }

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
	}
	Driver->SetActorHiddenInGame(true);
	Driver->SetActorEnableCollision(false);
	if (ACharacter* Ch = Cast<ACharacter>(Driver))
	{
		Ch->GetCharacterMovement()->DisableMovement();
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Cyan, TEXT("Entered vehicle — WASD drive, Space brake, E exit"));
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
	ThrottleIn = SteerIn = BrakeIn = 0.f;
	const FVector Side = GetActorRightVector() * 180.f + FVector(0, 0, 40.f);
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
	if (AIPath.Num() >= 2)
	{
		bAIDrive = true;
	}
}

void APWRVehicle::Tick(float Dt)
{
	Super::Tick(Dt);
	HitCooldown = FMath::Max(0.f, HitCooldown - Dt);
	if (bAIDrive && !DriverPawn)
	{
		TickAI(Dt);
	}
	Simulate(Dt);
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
		if (S < 0)
		{
			S += AI_Len;
		}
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
	At(AI_S + 400.f, Look, Dir);
	const FVector Want = (Look - GetActorLocation()).GetSafeNormal2D();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const float Cross = Fwd.X * Want.Y - Fwd.Y * Want.X;
	const float Dot = FVector::DotProduct(Fwd, Want);
	SteerIn = FMath::Clamp(FMath::Asin(FMath::Clamp(Cross, -1.f, 1.f)) / FMath::DegreesToRadians(MaxSteerDeg), -1.f, 1.f);
	const float Spd = Velocity.Size2D();
	ThrottleIn = (Spd < AISpeed * 0.95f) ? 0.7f : 0.15f;
	BrakeIn = (Dot < 0.2f && Spd > 200.f) ? 0.6f : 0.f;
}

void APWRVehicle::Simulate(float Dt)
{
	if (Dt <= 0.f)
	{
		return;
	}
	const FTransform XF = GetActorTransform();
	FVector Force = FVector::ZeroVector;
	FVector Torque = FVector::ZeroVector; // around actor origin, world
	int32 Grounded = 0;
	const float SteerTarget = SteerIn * MaxSteerDeg;
	for (FPWRWheel& W : Wheels)
	{
		W.Steer = FMath::FInterpTo(W.Steer, W.bSteerable ? SteerTarget : 0.f, Dt, 6.f);
		const FVector WorldAttach = XF.TransformPosition(W.LocalOffset + FVector(0, 0, W.RestLength - W.Radius));
		FHitResult Hit;
		const FVector Start = WorldAttach + FVector(0, 0, 20.f);
		const FVector End = WorldAttach - FVector(0, 0, W.RestLength + W.Radius + 10.f);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRSusp), false, this);
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Q);
		float Len = W.RestLength;
		FVector N = FVector::UpVector;
		if (bHit)
		{
			Len = FMath::Clamp(FVector::Dist(WorldAttach, Hit.ImpactPoint) - W.Radius, 2.f, W.RestLength + 20.f);
			N = Hit.ImpactNormal;
			++Grounded;
		}
		const float Comp = (W.RestLength - Len) / W.RestLength;
		const float CompVel = (W.LastLen - Len) / Dt;
		W.LastLen = Len;
		W.Compression = FMath::Clamp(Comp, 0.f, 1.5f);
		if (bHit)
		{
			const float Spring = SpringK * Comp + DamperC * CompVel;
			Force += N * FMath::Max(0.f, Spring);
		}
		// tire forces in the wheel heading
		const FRotator WheelYaw = GetActorRotation() + FRotator(0, W.Steer, 0);
		const FVector WFwd = WheelYaw.Vector();
		const FVector WRight = FRotationMatrix(WheelYaw).GetScaledAxis(EAxis::Y);
		const FVector TireVel = Velocity + FVector::CrossProduct(Angular, XF.TransformPosition(W.LocalOffset) - GetActorLocation());
		const float VLong = FVector::DotProduct(TireVel, WFwd);
		const float VLat = FVector::DotProduct(TireVel, WRight);
		if (bHit)
		{
			const float Load = FMath::Max(200.f, MassKg * 9.81f * 100.f / 4.f); // N approx shared
			const float Lat = -FMath::Clamp(VLat * 40.f, -Load * Grip, Load * Grip);
			Force += WRight * Lat;
			Torque += FVector::CrossProduct(Hit.ImpactPoint - GetActorLocation(), WRight * Lat);
			float Drive = 0.f;
			if (W.bDriven)
			{
				Drive += ThrottleIn * EngineForceN;
			}
			Drive -= FMath::Sign(VLong) * (Rolling + BrakeIn * BrakeForceN);
			if (FMath::Abs(ThrottleIn) < 0.05f && BrakeIn < 0.05f && FMath::Abs(VLong) < 40.f)
			{
				Drive = -VLong * 80.f; // hold brake when nearly stopped
			}
			Force += WFwd * Drive;
			Torque += FVector::CrossProduct(Hit.ImpactPoint - GetActorLocation(), WFwd * Drive);
		}
		W.Spin = FMath::Fmod(W.Spin + FMath::RadiansToDegrees(VLong / FMath::Max(1.f, W.Radius)) * Dt, 360.f);
		if (W.Mesh)
		{
			const float Sink = W.RestLength - Len;
			W.Mesh->SetRelativeLocation(W.LocalOffset - FVector(0, 0, Sink));
			const float Flip = (W.LocalOffset.Y < 0.f) ? 180.f : 0.f;
			W.Mesh->SetRelativeRotation(FRotator(W.Spin, W.Steer + Flip, 0));
		}
	}
	Force += -Velocity * Drag * Velocity.Size() * 0.0001f;
	Force += FVector(0, 0, -MassKg * 981.f);
	Velocity += Force * (Dt / MassKg);
	if (Grounded == 0)
	{
		// airborne: keep orientation
	}
	else
	{
		// yaw from steering + lateral slip at low speed
		const float YawRate = SteerIn * FMath::DegreesToRadians(MaxSteerDeg) * (Velocity.Size2D() / 1200.f);
		Angular.Z = FMath::FInterpTo(Angular.Z, YawRate, Dt, 4.f);
	}
	FVector NewPos = GetActorLocation() + Velocity * Dt;
	FRotator NewRot = GetActorRotation();
	NewRot.Yaw += FMath::RadiansToDegrees(Angular.Z) * Dt;
	// keep upright: pitch/roll from wheel compression
	if (Wheels.Num() == 4)
	{
		const float FL = Wheels[0].LastLen, FR = Wheels[1].LastLen, RL = Wheels[2].LastLen, RR = Wheels[3].LastLen;
		const float Wheelbase = FMath::Abs(Wheels[0].LocalOffset.X - Wheels[2].LocalOffset.X);
		const float Track = FMath::Abs(Wheels[0].LocalOffset.Y - Wheels[1].LocalOffset.Y);
		NewRot.Pitch = FMath::RadiansToDegrees(FMath::Atan2((RL + RR) * 0.5f - (FL + FR) * 0.5f, Wheelbase));
		NewRot.Roll = FMath::RadiansToDegrees(FMath::Atan2((FR + RR) * 0.5f - (FL + RL) * 0.5f, Track));
	}
	SetActorLocationAndRotation(NewPos, NewRot, true);
}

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
	HitCooldown = 0.6f;
}

void APWRVehicle::ApplyHit(AActor* Other, const FVector& ImpactVel)
{
	if (APWRCharacter* C = Cast<APWRCharacter>(Other))
	{
		C->PWRRagdoll(ImpactVel * 0.35f, 6.f);
		Velocity *= 0.7f;
		return;
	}
	if (APWRNPC* N = Cast<APWRNPC>(Other))
	{
		N->PWRRagdoll(ImpactVel * 0.35f, 6.f);
		Velocity *= 0.7f;
	}
}
