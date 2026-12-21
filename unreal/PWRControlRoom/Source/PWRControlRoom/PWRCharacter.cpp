// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRCharacter.h"
#include "PWRNPC.h"
#include "PWRVehicle.h"
#include "PWRTraffic.h"
#include "PWRWeather.h"
#include "PWRSecurityPortal.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "Sound/SoundWaveProcedural.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogPWRChar, Log, All);

void PWRApplyMannequin(ACharacter* C, bool bQuinn)
{
	if (!C || !C->GetMesh())
	{
		return;
	}
	const TCHAR* MeshPath = bQuinn ? TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple")
	                               : TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple");
	USkeletalMesh* SK = LoadObject<USkeletalMesh>(nullptr, MeshPath);
	UClass* Abp = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"));
	USkeletalMeshComponent* M = C->GetMesh();
	if (SK)
	{
		M->SetSkeletalMesh(SK);
	}
	if (Abp)
	{
		M->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		M->SetAnimInstanceClass(Abp);
	}
	if (!SK || !Abp)
	{
		UE_LOG(LogPWRChar, Warning, TEXT("Mannequin assets missing (mesh=%d anim=%d)"), SK != nullptr, Abp != nullptr);
	}
	M->SetRelativeLocation(FVector(0, 0, -96.f));
	M->SetRelativeRotation(FRotator(0, -90.f, 0));
}

APWRCharacter::APWRCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
	bUseControllerRotationPitch = bUseControllerRotationYaw = bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Mv = GetCharacterMovement();
	Mv->bOrientRotationToMovement = true;
	Mv->RotationRate = FRotator(0, 540.f, 0);
	Mv->JumpZVelocity = JumpVelocity;
	Mv->AirControl = 0.4f;
	Mv->MaxWalkSpeed = WalkSpeed;
	Mv->MaxWalkSpeedCrouched = CrouchSpeed;
	Mv->BrakingDecelerationWalking = 2200.f;
	Mv->GroundFriction = 8.f;
	Mv->MaxAcceleration = 1800.f;
	Mv->GravityScale = 1.35f;
	Mv->SetWalkableFloorAngle(50.f);
	Mv->MaxStepHeight = 48.f;
	Mv->NavAgentProps.bCanCrouch = true;
	Mv->GetNavAgentPropertiesRef().bCanCrouch = true;
	Mv->MaxFlySpeed = 4000.f;
	Mv->BrakingDecelerationFlying = 4000.f;
	Mv->bEnablePhysicsInteraction = false; // Never push cars or heavy objects by walking into them!

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(RootComponent);
	Boom->SetRelativeLocation(FVector(0, 0, 62.f));
	Boom->TargetArmLength = ThirdPersonArm;
	Boom->bUsePawnControlRotation = true;
	Boom->bDoCollisionTest = true;
	Boom->ProbeSize = 14.f;
	Boom->SocketOffset = FVector(0, 55.f, 25.f);
	Boom->bEnableCameraLag = true;
	Boom->CameraLagSpeed = 18.f;

	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(Boom, USpringArmComponent::SocketName);
	Cam->bUsePawnControlRotation = false;
	Cam->FieldOfView = 90.f;

	Hat = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hat"));
	Hat->SetupAttachment(GetMesh());
	Hat->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hair = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hair"));
	Hair->SetupAttachment(GetMesh());
	Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void APWRCharacter::ApplyPlayerLook()
{
	auto LoadMI = [](const TCHAR* Name) -> UMaterialInterface*
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
	};
	auto LoadMesh = [](const TCHAR* Name) -> UStaticMesh*
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Meshes/%s.%s"), Name, Name));
	};
	USkeletalMeshComponent* M = GetMesh();
	UMaterialInterface* Skin = LoadMI(TEXT("MI_skin_med"));
	UMaterialInterface* Cloth = LoadMI(TEXT("MI_cloth_khaki"));
	if (M && Skin)
	{
		const int32 N = M->GetNumMaterials();
		for (int32 i = 0; i < N; ++i)
		{
			M->SetMaterial(i, (i == 0) ? Skin : (Cloth ? Cloth : Skin));
		}
	}
	// mesh is rotated -90 yaw and offset -96 Z; place hat/hair at head height in mesh space
	if (Hat)
	{
		if (UStaticMesh* HM = LoadMesh(TEXT("hardhat_white")))
		{
			Hat->SetStaticMesh(HM);
			Hat->SetRelativeLocation(FVector(-8.f, 0.f, 168.f));
			Hat->SetRelativeRotation(FRotator(0, 90.f, 0));
			Hat->SetRelativeScale3D(FVector(1.2f));
		}
	}
	if (Hair)
	{
		if (UStaticMesh* Hs = LoadMesh(TEXT("hair_short_brown")))
		{
			Hair->SetStaticMesh(Hs);
			Hair->SetRelativeLocation(FVector(-4.f, 0.f, 162.f));
			Hair->SetRelativeRotation(FRotator(0, 90.f, 0));
			Hair->SetRelativeScale3D(FVector(1.1f));
		}
	}
}

void APWRCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PWRApplyMannequin(this, true);
	ApplyPlayerLook();
}

void APWRCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = JumpVelocity;
	EquippedItemMask = EPWRItem::Badge | EPWRItem::Wrench; // Start with Badge + metallic Wrench (testable at SAF!)
	PlayerHealth = 100.f;
	ApplyPlayerLook();
	UpdateHandPropVisual();
	SetFirstPerson(false);
	APWRSecurityPortal::EnsureSAFPortalsSpawned(GetWorld());
}

void APWRCharacter::ToggleItem(uint32 ItemBit)
{
	const bool bHad = (EquippedItemMask & ItemBit) != 0;
	if (bHad) EquippedItemMask &= ~ItemBit;
	else EquippedItemMask |= ItemBit;
	UpdateHandPropVisual();
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.5f, bHad ? FColor(190, 200, 215) : FColor(90, 235, 145),
			FString::Printf(TEXT("%s: %s"), bHad ? TEXT("Unequipped") : TEXT("Equipped"), *PWRItemLabel(ItemBit)));
	}
}

void APWRCharacter::UpdateHandPropVisual()
{
	if (!HandProp)
	{
		HandProp = NewObject<UStaticMeshComponent>(this, TEXT("HandProp"));
		HandProp->RegisterComponent();
		HandProp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HandProp->SetCastShadow(false);
	}
	USkeletalMeshComponent* M = GetMesh();
	if (!M) return;
	if (M->DoesSocketExist(TEXT("hand_r")))
	{
		HandProp->AttachToComponent(M, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto LoadMat = [](const TCHAR* Name) -> UMaterialInterface* {
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/MI_%s.MI_%s"), Name, Name));
	};

	if (EquippedItemMask & EPWRItem::Contraband)
	{
		HandProp->SetStaticMesh(Cube);
		HandProp->SetRelativeLocation(FVector(10.f, 3.f, 0.f));
		HandProp->SetRelativeScale3D(FVector(0.14f, 0.08f, 0.10f));
		if (UMaterialInterface* Mat = LoadMat(TEXT("mcr_led_red"))) HandProp->SetMaterial(0, Mat);
		HandProp->SetVisibility(true);
	}
	else if (EquippedItemMask & EPWRItem::Wrench)
	{
		HandProp->SetStaticMesh(Cyl);
		HandProp->SetRelativeLocation(FVector(14.f, 3.f, 0.f));
		HandProp->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
		HandProp->SetRelativeScale3D(FVector(0.03f, 0.03f, 0.34f));
		if (UMaterialInterface* Mat = LoadMat(TEXT("steel"))) HandProp->SetMaterial(0, Mat);
		HandProp->SetVisibility(true);
	}
	else if (EquippedItemMask & EPWRItem::Geiger)
	{
		HandProp->SetStaticMesh(Cube);
		HandProp->SetRelativeLocation(FVector(12.f, 3.f, 0.f));
		HandProp->SetRelativeScale3D(FVector(0.14f, 0.09f, 0.08f));
		if (UMaterialInterface* Mat = LoadMat(TEXT("paint_yellow"))) HandProp->SetMaterial(0, Mat);
		HandProp->SetVisibility(true);
	}
	else if (EquippedItemMask & EPWRItem::Radio)
	{
		HandProp->SetStaticMesh(Cube);
		HandProp->SetRelativeLocation(FVector(8.f, 2.f, 0.f));
		HandProp->SetRelativeScale3D(FVector(0.06f, 0.04f, 0.16f));
		if (UMaterialInterface* Mat = LoadMat(TEXT("paint_black"))) HandProp->SetMaterial(0, Mat);
		HandProp->SetVisibility(true);
	}
	else
	{
		HandProp->SetVisibility(false);
	}
}

void APWRCharacter::ReceiveVehicleHit(float ImpactSpeedCms, const FVector& Impulse, float RagdollDur, bool bShoveOnly)
{
	const float Mph = ImpactSpeedCms * 0.0223694f;
	const float Dmg = FMath::Clamp(Mph * 2.4f, 8.f, 85.f);
	PlayerHealth = FMath::Max(5.f, PlayerHealth - Dmg);
	HealthRegenDelay = 8.f;
	if (bShoveOnly)
	{
		LaunchCharacter(Impulse, true, false);
	}
	else
	{
		PWRRagdoll(Impulse, RagdollDur);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.5f, FColor(255, 70, 50),
				FString::Printf(TEXT("STRUCK BY VEHICLE (-%d HP)!"), FMath::RoundToInt(Dmg)));
		}
	}
}

void APWRCharacter::BuildInput()
{
	if (IMC)
	{
		return;
	}
	IMC = NewObject<UInputMappingContext>(this, TEXT("PWR_IMC"));
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type) {
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		return A;
	};
	IA_Move = MakeAction(TEXT("PWR_Move"), EInputActionValueType::Axis2D);
	IA_Look = MakeAction(TEXT("PWR_Look"), EInputActionValueType::Axis2D);
	IA_Jump = MakeAction(TEXT("PWR_Jump"), EInputActionValueType::Boolean);
	IA_Sprint = MakeAction(TEXT("PWR_Sprint"), EInputActionValueType::Boolean);
	IA_Crouch = MakeAction(TEXT("PWR_Crouch"), EInputActionValueType::Boolean);
	IA_Cam = MakeAction(TEXT("PWR_Cam"), EInputActionValueType::Boolean);
	IA_Interact = MakeAction(TEXT("PWR_Interact"), EInputActionValueType::Boolean);
	IA_Antagonize = MakeAction(TEXT("PWR_Antagonize"), EInputActionValueType::Boolean);
	IA_Melee = MakeAction(TEXT("PWR_Melee"), EInputActionValueType::Boolean);

	auto Swizzle = [this]() {
		UInputModifierSwizzleAxis* S = NewObject<UInputModifierSwizzleAxis>(this);
		S->Order = EInputAxisSwizzle::YXZ;
		return S;
	};
	auto Negate = [this](bool bX, bool bY) {
		UInputModifierNegate* N = NewObject<UInputModifierNegate>(this);
		N->bX = bX;
		N->bY = bY;
		N->bZ = false;
		return N;
	};
	// WASD: X = right, Y = forward
	IMC->MapKey(IA_Move, EKeys::W).Modifiers.Add(Swizzle());
	{
		FEnhancedActionKeyMapping& S = IMC->MapKey(IA_Move, EKeys::S);
		S.Modifiers.Add(Swizzle());
		S.Modifiers.Add(Negate(true, true));
	}
	IMC->MapKey(IA_Move, EKeys::D);
	IMC->MapKey(IA_Move, EKeys::A).Modifiers.Add(Negate(true, true));
	IMC->MapKey(IA_Move, EKeys::Gamepad_Left2D);
	// look
	IMC->MapKey(IA_Look, EKeys::Mouse2D).Modifiers.Add(Negate(false, true));
	IMC->MapKey(IA_Look, EKeys::Gamepad_Right2D).Modifiers.Add(Negate(false, true));
	// buttons
	IMC->MapKey(IA_Jump, EKeys::SpaceBar);
	IMC->MapKey(IA_Jump, EKeys::Gamepad_FaceButton_Bottom);
	IMC->MapKey(IA_Sprint, EKeys::LeftShift);
	IMC->MapKey(IA_Sprint, EKeys::Gamepad_LeftThumbstick);
	IMC->MapKey(IA_Crouch, EKeys::C);
	IMC->MapKey(IA_Crouch, EKeys::LeftControl);
	IMC->MapKey(IA_Cam, EKeys::V);
	IMC->MapKey(IA_Cam, EKeys::Gamepad_FaceButton_Top);
	IMC->MapKey(IA_Interact, EKeys::E);
	IMC->MapKey(IA_Interact, EKeys::Gamepad_FaceButton_Left);
	IMC->MapKey(IA_Antagonize, EKeys::Q);
	IMC->MapKey(IA_Melee, EKeys::F);
	IMC->MapKey(IA_Melee, EKeys::LeftMouseButton);
}

void APWRCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	BuildInput();
	UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!E)
	{
		UE_LOG(LogPWRChar, Error, TEXT("Enhanced Input component missing"));
		return;
	}
	E->BindAction(IA_Move, ETriggerEvent::Triggered, this, &APWRCharacter::OnMove);
	E->BindAction(IA_Look, ETriggerEvent::Triggered, this, &APWRCharacter::OnLook);
	E->BindAction(IA_Jump, ETriggerEvent::Started, this, &APWRCharacter::OnJumpPressed);
	E->BindAction(IA_Jump, ETriggerEvent::Completed, this, &APWRCharacter::OnJumpReleased);
	E->BindAction(IA_Sprint, ETriggerEvent::Started, this, &APWRCharacter::OnSprintOn);
	E->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &APWRCharacter::OnSprintOff);
	E->BindAction(IA_Crouch, ETriggerEvent::Started, this, &APWRCharacter::OnCrouchPressed);
	E->BindAction(IA_Cam, ETriggerEvent::Started, this, &APWRCharacter::OnToggleCamera);
	E->BindAction(IA_Interact, ETriggerEvent::Started, this, &APWRCharacter::OnInteract);
	E->BindAction(IA_Antagonize, ETriggerEvent::Started, this, &APWRCharacter::OnAntagonize);
	E->BindAction(IA_Melee, ETriggerEvent::Started, this, &APWRCharacter::OnMelee);
}

void APWRCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	BuildInput();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Sub->ClearAllMappings();
			Sub->AddMappingContext(IMC, 0);
		}
	}
}

void APWRCharacter::OnMove(const FInputActionValue& V)
{
	if (bMantling || !Controller)
	{
		return;
	}
	const FVector2D M = V.Get<FVector2D>();
	const FRotator Yaw(0, Controller->GetControlRotation().Yaw, 0);
	if (bFlying)
	{
		const FRotator Full = Controller->GetControlRotation();
		AddMovementInput(FRotationMatrix(Full).GetUnitAxis(EAxis::X), M.Y);
		AddMovementInput(FRotationMatrix(Full).GetUnitAxis(EAxis::Y), M.X);
		return;
	}
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), M.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), M.X);
}

void APWRCharacter::OnLook(const FInputActionValue& V)
{
	const FVector2D L = V.Get<FVector2D>();
	AddControllerYawInput(L.X);
	AddControllerPitchInput(L.Y);
}

void APWRCharacter::OnJumpPressed()
{
	bJumpHeld = true;
	if (bMantling || bFlying)
	{
		return;
	}
	if (!TryMantle())
	{
		Jump();
	}
}

void APWRCharacter::OnJumpReleased()
{
	bJumpHeld = false;
	StopJumping();
}

void APWRCharacter::OnCrouchPressed()
{
	if (bMantling || bFlying)
	{
		return;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void APWRCharacter::OnToggleCamera()
{
	SetFirstPerson(!bFirstPerson);
}

void APWRCharacter::SetFirstPerson(bool bFirst)
{
	bFirstPerson = bFirst;
	if (bFirst)
	{
		Boom->TargetArmLength = 0.f;
		Boom->SocketOffset = FVector::ZeroVector;
		Boom->bEnableCameraLag = false;
		Boom->SetRelativeLocation(FVector(10.f, 0, 62.f));
		GetMesh()->SetOwnerNoSee(true);
		GetCharacterMovement()->bOrientRotationToMovement = false;
		bUseControllerRotationYaw = true;
	}
	else
	{
		Boom->TargetArmLength = ThirdPersonArm;
		Boom->SocketOffset = FVector(0, 55.f, 25.f);
		Boom->bEnableCameraLag = true;
		Boom->SetRelativeLocation(FVector(0, 0, 62.f));
		GetMesh()->SetOwnerNoSee(false);
		GetCharacterMovement()->bOrientRotationToMovement = true;
		bUseControllerRotationYaw = false;
	}
}

static bool FindNearestHISMCar(UWorld* W, const FVector& Loc, float MaxDist, UHierarchicalInstancedStaticMeshComponent*& OutComp, int32& OutInstIdx, FTransform& OutXF, FString& OutColor, FString& OutKind)
{
	OutComp = nullptr;
	OutInstIdx = INDEX_NONE;
	float BestD = MaxDist;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		UHierarchicalInstancedStaticMeshComponent* H = It->FindComponentByClass<UHierarchicalInstancedStaticMeshComponent>();
		if (!H || !H->GetStaticMesh()) continue;
		const FString MName = H->GetStaticMesh()->GetName();
		if (!MName.StartsWith(TEXT("car_")) && !MName.StartsWith(TEXT("van_"))) continue;
		const int32 N = H->GetInstanceCount();
		for (int32 i = 0; i < N; ++i)
		{
			FTransform XF;
			if (!H->GetInstanceTransform(i, XF, true)) continue;
			if (XF.GetScale3D().IsNearlyZero()) continue;
			const float D = FVector::Dist(XF.GetLocation(), Loc);
			if (D < BestD)
			{
				BestD = D;
				OutComp = H;
				OutInstIdx = i;
				OutXF = XF;
				APWRVehicle::ParseCarMeshName(MName, OutColor, OutKind);
			}
		}
	}
	return OutComp != nullptr && OutInstIdx != INDEX_NONE;
}

FString APWRCharacter::GetInteractPrompt() const
{
	if (bRagdoll || !GetWorld()) return FString();
	const FVector MyLoc = GetActorLocation();
	float BestD = 680.f;
	FString Prompt;

	// 1) Existing APWRVehicles (parked or moving AI)
	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		if (It->IsOccupied() || It->bWrecked) continue;
		const float Limit = It->IsMoving() ? 650.f : 480.f;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < Limit && D < BestD)
		{
			BestD = D;
			Prompt = It->IsMoving()
				? FString::Printf(TEXT("[E] Hijack Moving %s"), *It->Kind.ToUpper())
				: FString::Printf(TEXT("[E] Enter %s"), *It->Kind.ToUpper());
		}
	}

	// 2) Moving highway/road traffic (APWRTraffic)
	for (TActorIterator<APWRTraffic> It(GetWorld()); It; ++It)
	{
		int32 Idx = INDEX_NONE;
		FVector Pos; FRotator Rot; float Spd = 0.f; FString Kind;
		if (It->FindNearestCar(MyLoc, FMath::Min(BestD, 650.f), Idx, Pos, Rot, Spd, Kind))
		{
			BestD = FVector::Dist(Pos, MyLoc);
			Prompt = FString::Printf(TEXT("[E] Hijack Moving %s"), *Kind.ToUpper());
		}
	}

	// 3) Any static parked HISM car across the whole map
	UHierarchicalInstancedStaticMeshComponent* HComp = nullptr;
	int32 HIdx = INDEX_NONE; FTransform HXF; FString HColor, HKind;
	if (FindNearestHISMCar(GetWorld(), MyLoc, FMath::Min(BestD, 480.f), HComp, HIdx, HXF, HColor, HKind))
	{
		BestD = FVector::Dist(HXF.GetLocation(), MyLoc);
		Prompt = FString::Printf(TEXT("[E] Enter %s"), *HKind.ToUpper());
	}

	if (!Prompt.IsEmpty()) return Prompt;

	// 4) Nearby NPC (GTA multi-action prompt!)
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->IsSeatedInCar() || It->IsRagdolling()) continue;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < 340.f)
		{
			return FString::Printf(TEXT("[E] Talk to %s   |   [Q] Antagonize   |   [F] Punch"), *It->PersonName);
		}
	}
	return FString();
}

void APWRCharacter::OnInteract()
{
	if (bRagdoll)
	{
		return;
	}
	const FVector MyLoc = GetActorLocation();

	// Find closest car across ALL 3 sources: APWRVehicle, moving APWRTraffic, and static HISM parked cars!
	APWRVehicle* BestCar = nullptr;
	float BestD = 680.f;
	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		if (It->IsOccupied() || It->bWrecked)
		{
			continue;
		}
		const float Limit = It->IsMoving() ? 650.f : 480.f;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < Limit && D < BestD)
		{
			BestD = D;
			BestCar = *It;
		}
	}

	// Check moving highway/road traffic (GTA hijack!)
	APWRTraffic* BestTraffic = nullptr;
	int32 TrafficCarIdx = INDEX_NONE;
	for (TActorIterator<APWRTraffic> It(GetWorld()); It; ++It)
	{
		int32 Idx = INDEX_NONE;
		FVector Pos; FRotator Rot; float Spd = 0.f; FString Kind;
		if (It->FindNearestCar(MyLoc, FMath::Min(BestD, 650.f), Idx, Pos, Rot, Spd, Kind))
		{
			BestD = FVector::Dist(Pos, MyLoc);
			BestTraffic = *It;
			TrafficCarIdx = Idx;
			BestCar = nullptr;
		}
	}

	// Check static instanced parked cars (400+ cars across town & site!)
	UHierarchicalInstancedStaticMeshComponent* BestHISM = nullptr;
	int32 BestHISMIdx = INDEX_NONE;
	FTransform BestHISMXF;
	FString HColor, HKind;
	if (FindNearestHISMCar(GetWorld(), MyLoc, FMath::Min(BestD, 480.f), BestHISM, BestHISMIdx, BestHISMXF, HColor, HKind))
	{
		BestCar = nullptr;
		BestTraffic = nullptr;
	}

	if (BestTraffic && TrafficCarIdx != INDEX_NONE)
	{
		if (APWRVehicle* Promoted = BestTraffic->PromoteCarToVehicle(TrafficCarIdx))
		{
			Promoted->Hijack(this);
			return;
		}
	}
	if (BestHISM && BestHISMIdx != INDEX_NONE)
	{
		BestHISM->RemoveInstance(BestHISMIdx);
		if (APWRVehicle* Spawned = APWRVehicle::SpawnDrivableCar(GetWorld(), BestHISMXF, HColor, HKind))
		{
			Spawned->Enter(this);
			return;
		}
	}
	if (BestCar)
	{
		if (BestCar->IsMoving())
		{
			BestCar->Hijack(this);
		}
		else
		{
			BestCar->Enter(this);
		}
		return;
	}

	APWRNPC* Best = nullptr;
	BestD = 340.f;
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->IsSeatedInCar() || It->IsRagdolling()) continue;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < BestD)
		{
			BestD = D;
			Best = *It;
		}
	}
	if (Best)
	{
		const FString Line = Best->TalkToPlayer(this);
		if (GEngine && !Line.IsEmpty())
		{
			GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::White, Line);
		}
	}
}

static void PlayPunchThud(AActor* Owner, const FVector& Loc)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(Owner);
	constexpr int32 SR = 22050;
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->Duration = 0.18f;
	const int32 N = int32(SR * 0.18f);
	TArray<int16> Buf;
	Buf.SetNumUninitialized(N);
	for (int32 i = 0; i < N; ++i)
	{
		const float T = float(i) / float(SR);
		const float Env = FMath::Exp(-T * 26.f);
		const float S = (FMath::Sin(2.f * PI * (125.f - 60.f * T) * T) * 0.85f + FMath::FRandRange(-0.45f, 0.45f)) * Env * 0.65f;
		Buf[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
	UGameplayStatics::PlaySoundAtLocation(Owner, Wave, Loc);
}

void APWRCharacter::OnAntagonize()
{
	if (bRagdoll || !GetWorld()) return;
	const FVector MyLoc = GetActorLocation();
	APWRNPC* Best = nullptr;
	float BestD = 380.f;
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->IsSeatedInCar() || It->IsRagdolling()) continue;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < BestD) { BestD = D; Best = *It; }
	}
	if (Best)
	{
		static const TCHAR* Taunts[] = {
			TEXT("You: \"Hey — get out of my way, pal!\""),
			TEXT("You: \"What are you looking at?!\""),
			TEXT("You: \"Nice hard hat, genius.\""),
			TEXT("You: \"Move it before I move you.\""),
		};
		if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor(160, 220, 255), Taunts[FMath::RandHelper(4)]);
		const FString Reply = Best->AntagonizeByPlayer(this);
		if (GEngine && !Reply.IsEmpty())
		{
			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor(255, 195, 95), Reply);
		}
	}
}

void APWRCharacter::OnMelee()
{
	if (bRagdoll || bMantling || MeleeCooldown > 0.f || !GetWorld()) return;
	MeleeCooldown = 0.52f;

	const FVector Fwd = Controller ? FRotator(0, Controller->GetControlRotation().Yaw, 0).Vector() : GetActorForwardVector();
	SetActorRotation(FRotator(0, Fwd.Rotation().Yaw, 0));
	// Quick GTA forward lunge!
	LaunchCharacter(Fwd * 240.f + FVector(0, 0, 55.f), false, false);

	const FVector MyLoc = GetActorLocation();
	APWRNPC* HitNPC = nullptr;
	float BestD = 210.f;
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->IsSeatedInCar()) continue;
		const FVector To = It->GetActorLocation() - MyLoc;
		const float D = To.Size2D();
		if (D < BestD && FVector::DotProduct(To.GetSafeNormal2D(), Fwd) > 0.2f)
		{
			BestD = D;
			HitNPC = *It;
		}
	}
	if (HitNPC)
	{
		const bool bSprintHit = bSprintHeld && GetVelocity().Size2D() > 380.f;
		const FVector Imp = Fwd * (bSprintHit ? 480.f : 310.f) + FVector(0, 0, bSprintHit ? 190.f : 115.f);
		HitNPC->ReceiveMeleeHit(this, Imp, bSprintHit ? 45.f : 30.f);
		PlayPunchThud(this, HitNPC->GetActorLocation());
	}
}

void APWRCharacter::ReceiveNPCMeleeHit(AActor* Attacker, const FVector& Impulse)
{
	if (bRagdoll) return;
	PlayPunchThud(this, GetActorLocation());
	if (FMath::FRand() < 0.35f)
	{
		PWRRagdoll(Impulse * 1.15f, 2.2f);
	}
	else
	{
		LaunchCharacter(Impulse, true, false);
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor(255, 95, 75), TEXT("You got punched!"));
	}
}

void APWRCharacter::PWRRagdoll(FVector Impulse, float DurationSec)
{
	if (bRagdoll)
	{
		return;
	}
	bRagdoll = true;
	RagdollLeft = DurationSec;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetAllBodiesSimulatePhysics(true);
		M->SetAllBodiesPhysicsBlendWeight(1.f);
		M->AddImpulse(Impulse, NAME_None, true);
	}
}

static void PWRRecoverRagdoll(ACharacter* C)
{
	if (!C)
	{
		return;
	}
	USkeletalMeshComponent* M = C->GetMesh();
	FVector Loc = C->GetActorLocation();
	if (M)
	{
		Loc = M->GetComponentLocation() + FVector(0, 0, 96.f);
		M->SetAllBodiesSimulatePhysics(false);
		M->SetAllBodiesPhysicsBlendWeight(0.f);
		M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		M->AttachToComponent(C->GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		M->SetRelativeLocation(FVector(0, 0, -96.f), false, nullptr, ETeleportType::TeleportPhysics);
		M->SetRelativeRotation(FRotator(0, -90.f, 0), false, nullptr, ETeleportType::TeleportPhysics);
	}
	FHitResult GH;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRCharRecover), false, C);
	if (C->GetWorld()->LineTraceSingleByChannel(GH, Loc + FVector(0, 0, 80.f), Loc - FVector(0, 0, 320.f), ECC_WorldStatic, Q))
	{
		Loc.Z = GH.ImpactPoint.Z + 94.f;
	}
	C->SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
	C->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

// ------------------------------------------------------------------ mantle / climb

bool APWRCharacter::FindLedge(FVector& OutTarget, float& OutHeight, FVector& OutFacing) const
{
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	const float R = Cap->GetScaledCapsuleRadius();
	const float HH = Cap->GetScaledCapsuleHalfHeight();
	FVector Dir = GetLastMovementInputVector();
	Dir.Z = 0;
	if (Dir.SizeSquared() < 0.01f)
	{
		Dir = GetActorForwardVector();
		Dir.Z = 0;
	}
	Dir = Dir.GetSafeNormal();
	const FVector Feet = GetActorLocation() - FVector(0, 0, HH);

	FCollisionQueryParams P(SCENE_QUERY_STAT(PWRMantle), true, this);
	P.bReturnPhysicalMaterial = false;
	const float Reach = R + 70.f;

	// 1) find a near-vertical wall in front at one of several heights
	FHitResult Wall;
	bool bWall = false;
	for (float H : {55.f, 110.f, 170.f, 230.f, MaxClimbHeight - 25.f})
	{
		const FVector S = Feet + FVector(0, 0, H);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, S, S + Dir * Reach, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(14.f), P)
			&& !Hit.bStartPenetrating && FMath::Abs(Hit.ImpactNormal.Z) < 0.4f)
		{
			Wall = Hit;
			bWall = true;
			break;
		}
	}
	if (!bWall)
	{
		return false;
	}

	// 2) find the top surface just past the wall face
	const FVector Into = -Wall.ImpactNormal.GetSafeNormal2D();
	const FVector Probe = Wall.ImpactPoint + Into * (R + 10.f);
	const FVector Top0 = FVector(Probe.X, Probe.Y, Feet.Z + MaxClimbHeight + 40.f);
	const FVector Top1 = FVector(Probe.X, Probe.Y, Feet.Z + 10.f);
	FHitResult Up;
	if (!GetWorld()->LineTraceSingleByChannel(Up, Top0, Top1, ECC_Visibility, P) || Up.bStartPenetrating)
	{
		return false;
	}
	if (Up.ImpactNormal.Z < 0.6f)
	{
		return false;
	}
	const float H = Up.ImpactPoint.Z - Feet.Z;
	if (H < 45.f || H > MaxClimbHeight)
	{
		return false;
	}

	// 3) room to stand on top
	const FVector Stand(Up.ImpactPoint.X, Up.ImpactPoint.Y, Up.ImpactPoint.Z + HH + 3.f);
	FCollisionQueryParams P2(SCENE_QUERY_STAT(PWRMantleStand), false, this);
	if (GetWorld()->OverlapBlockingTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R - 2.f, HH - 2.f), P2))
	{
		return false;
	}
	OutTarget = Stand;
	OutHeight = H;
	OutFacing = Into;
	return true;
}

bool APWRCharacter::TryMantle()
{
	if (bMantling || MantleCooldown > 0.f || GetCharacterMovement()->IsFlying())
	{
		return false;
	}
	FVector Target, Face;
	float H;
	if (!FindLedge(Target, H, Face))
	{
		return false;
	}
	bMantling = true;
	MantleT = 0.f;
	MantleDur = FMath::Clamp(0.42f + H / 520.f, 0.45f, 1.0f);
	MantleStart = GetActorLocation();
	MantleEnd = Target;
	MantleFace = Face.Rotation();
	UnCrouch();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	GetCharacterMovement()->bOrientRotationToMovement = false;
	return true;
}

void APWRCharacter::TickMantle(float Dt)
{
	MantleT += Dt;
	const float A = FMath::Clamp(MantleT / MantleDur, 0.f, 1.f);
	const float ZA = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(A / 0.65f, 0.f, 1.f), 2.f);
	const float XA = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((A - 0.35f) / 0.65f, 0.f, 1.f), 2.f);
	FVector L;
	L.X = FMath::Lerp(MantleStart.X, MantleEnd.X, XA);
	L.Y = FMath::Lerp(MantleStart.Y, MantleEnd.Y, XA);
	L.Z = FMath::Lerp(MantleStart.Z, MantleEnd.Z, ZA);
	SetActorLocation(L, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, MantleFace.Yaw, 0), Dt, 14.f));
	if (A >= 1.f)
	{
		EndMantle();
	}
}

void APWRCharacter::EndMantle()
{
	bMantling = false;
	MantleCooldown = 0.25f;
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->bOrientRotationToMovement = !bFirstPerson;
}

void APWRCharacter::Tick(float Dt)
{
	Super::Tick(Dt);
	MantleCooldown = FMath::Max(0.f, MantleCooldown - Dt);
	MeleeCooldown = FMath::Max(0.f, MeleeCooldown - Dt);
	if (HealthRegenDelay > 0.f) HealthRegenDelay -= Dt;
	else if (PlayerHealth < 100.f) PlayerHealth = FMath::Min(100.f, PlayerHealth + 6.f * Dt);

	// Keys 1-6: toggle carried/equipped items (Badge, Wrench, Radio, Geiger, MCR Keycard, Contraband)
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->WasInputKeyJustPressed(EKeys::One))   ToggleItem(EPWRItem::Badge);
		if (PC->WasInputKeyJustPressed(EKeys::Two))   ToggleItem(EPWRItem::Wrench);
		if (PC->WasInputKeyJustPressed(EKeys::Three)) ToggleItem(EPWRItem::Radio);
		if (PC->WasInputKeyJustPressed(EKeys::Four))  ToggleItem(EPWRItem::Geiger);
		if (PC->WasInputKeyJustPressed(EKeys::Five))  ToggleItem(EPWRItem::Keycard);
		if (PC->WasInputKeyJustPressed(EKeys::Six))   ToggleItem(EPWRItem::Contraband);
	}
	if (bRagdoll)
	{
		RagdollLeft -= Dt;
		if (RagdollLeft <= 0.f)
		{
			bRagdoll = false;
			PWRRecoverRagdoll(this);
		}
		return;
	}
	if (bMantling)
	{
		TickMantle(Dt);
		return;
	}
	UCharacterMovementComponent* Mv = GetCharacterMovement();
	// speed selection
	const bool bMovingIn = !GetLastMovementInputVector().IsNearlyZero();
	const bool bWantSprint = bSprintHeld && bMovingIn && !bIsCrouched && !bFlying;
	float Goal = bIsCrouched ? CrouchSpeed : (bWantSprint ? SprintSpeed : WalkSpeed);
	if (bFlying)
	{
		Goal = bSprintHeld ? 9000.f : 3500.f;
		Mv->MaxFlySpeed = Goal;
	}
	Mv->MaxWalkSpeed = FMath::FInterpTo(Mv->MaxWalkSpeed, Goal, Dt, 6.f);
	// FOV kick when sprinting
	TargetFov = bWantSprint && Mv->Velocity.Size2D() > WalkSpeed + 50.f ? 100.f : 90.f;
	Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFov, Dt, 5.f));
	// airborne + jump held near a ledge -> grab it (lets you "jump walls")
	if (!bFlying && Mv->IsFalling() && bJumpHeld && MantleCooldown <= 0.f)
	{
		TryMantle();
	}
}

// ------------------------------------------------------------------ console helpers

void APWRCharacter::PWRTp(float X, float Y, float Z)
{
	// Blender metres -> UE cm (x, -y, z)
	SetActorLocation(FVector(X * 100.f, -Y * 100.f, Z * 100.f + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
}

void APWRCharacter::PWRTpv(float X, float Y, float Z, float Yaw, float Pitch)
{
	UE_LOG(LogPWRChar, Display, TEXT("PWRTpv %.1f %.1f %.1f yaw %.0f pitch %.0f (from %s)"), X, Y, Z, Yaw, Pitch, *GetActorLocation().ToString());
	PWRTp(X, Y, Z);
	PWRLook(Yaw, Pitch);
}

void APWRCharacter::PWRLook(float Yaw, float Pitch)
{
	if (Controller)
	{
		Controller->SetControlRotation(FRotator(Pitch, Yaw, 0));
	}
	SetActorRotation(FRotator(0, Yaw, 0));
}

void APWRCharacter::PWRGo(const FString& Place)
{
	struct FP { const TCHAR* N; float X, Y, Z, Yaw; };
	static const FP Places[] = {
		// Blender-frame metres (+x toward the Pacific, +y toward Unit 3); Yaw is UE yaw (= -Blender yaw)
		{TEXT("gate"), -53.f, -178.f, 10.1f, -90.f},
		{TEXT("saf"), -10.f, -166.f, 10.1f, -90.f},
		{TEXT("safin"), -10.f, -148.f, 10.1f, -90.f},
		{TEXT("yard"), -3.5f, -131.f, 10.1f, -90.f},
		{TEXT("gsu"), 73.f, -9.8f, 10.1f, -90.f},
		{TEXT("control"), -44.8f, 0.f, 22.1f, 0.f},          // MCR L2, inside security doors facing both Unit 2 & Unit 3 horseshoes
		{TEXT("ctrlobby"), -60.5f, -2.2f, 10.1f, 20.f},
		{TEXT("cont1"), -37.f, 65.88f, 12.5f, 0.f},
		{TEXT("cont2"), -37.f, -65.88f, 12.5f, 0.f},
		{TEXT("turb1"), 55.f, 45.f, 14.f, -90.f},
		{TEXT("turb2"), 55.f, -45.f, 14.f, 90.f},
		{TEXT("fuel1"), 10.f, 100.f, 12.f, -90.f},
		{TEXT("fuel2"), 10.f, -100.f, 12.f, 90.f},
		{TEXT("aux1"), 40.f, 65.88f, 12.f, 180.f},
		{TEXT("aux2"), 40.f, -65.88f, 12.f, 180.f},
		{TEXT("switchyard"), -104.f, 5.f, 31.5f, 180.f},
		{TEXT("isfsi"), -3.f, -278.f, 9.f, 90.f},
		{TEXT("beach"), 104.f, -172.f, 10.f, -130.f},
		{TEXT("aerial"), -300.f, -260.f, 150.f, -41.f},
	};
	for (const FP& P : Places)
	{
		if (Place.Equals(P.N, ESearchCase::IgnoreCase))
		{
			SetActorLocation(FVector(P.X * 100.f, -P.Y * 100.f, P.Z * 100.f + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			PWRLook(P.Yaw, 0.f);
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Green, FString::Printf(TEXT("Teleported to %s"), *Place));
			}
			return;
		}
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("Unknown place. Try: gate control cont1 cont2 turb1 turb2 fuel1 fuel2 switchyard isfsi beach aerial"));
	}
}

void APWRCharacter::PWRCam(int32 First)
{
	SetFirstPerson(First != 0);
}

static APWRWeather* FindWeather(UWorld* W)
{
	for (TActorIterator<APWRWeather> It(W); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void APWRCharacter::PWRTime(float Hours)
{
	if (APWRWeather* W = FindWeather(GetWorld()))
	{
		W->TimeOfDay = FMath::Fmod(FMath::Max(0.f, Hours), 24.f);
	}
}

void APWRCharacter::PWRTimeSpeed(float MinutesPerSecond)
{
	if (APWRWeather* W = FindWeather(GetWorld()))
	{
		W->TimeSpeed = MinutesPerSecond;
	}
}

void APWRCharacter::PWRWeather(const FString& Preset)
{
	if (APWRWeather* W = FindWeather(GetWorld()))
	{
		W->SetPreset(Preset);
	}
}

void APWRCharacter::PWRWeatherNow(const FString& Preset)
{
	if (APWRWeather* W = FindWeather(GetWorld()))
	{
		W->SetPreset(Preset);
		W->SnapWeather();
	}
}

void APWRCharacter::PWRExp(float MinDay, float MinNight, float Max)
{
	if (APWRWeather* W = FindWeather(GetWorld()))
	{
		W->ExpMinDay = MinDay;
		W->ExpMinNight = MinNight;
		W->ExpMax = Max;
	}
}

void APWRCharacter::PWRFly()
{
	bFlying = !bFlying;
	GetCharacterMovement()->SetMovementMode(bFlying ? MOVE_Flying : MOVE_Falling);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow, bFlying ? TEXT("Fly ON (Shift = fast)") : TEXT("Fly OFF"));
	}
}

void APWRCharacter::PWRCar(const FString& Kind)
{
	const FString K = Kind.IsEmpty() ? TEXT("sedan") : Kind.ToLower();
	static const TCHAR* Colors[] = {TEXT("car_red"), TEXT("car_blue"), TEXT("car_silver"), TEXT("car_black"), TEXT("car_white"), TEXT("car_green")};
	const FVector Loc = GetActorLocation() + GetActorForwardVector() * 480.f + FVector(0, 0, 20.f);
	const FTransform XF(FRotator(0, GetActorRotation().Yaw, 0), Loc, FVector::OneVector);
	if (APWRVehicle* V = APWRVehicle::SpawnDrivableCar(GetWorld(), XF, Colors[FMath::RandHelper(6)], K))
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Green, FString::Printf(TEXT("Spawned %s — press E to drive"), *K));
		}
	}
}

void APWRCharacter::PWRRepair()
{
	APWRVehicle* Best = nullptr;
	float BestD = 1500.f;
	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (D < BestD) { BestD = D; Best = *It; }
	}
	if (Best)
	{
		Best->RepairCar();
		if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Green, TEXT("Vehicle repaired!"));
	}
}

void APWRCharacter::PWRCrashTest(float SpeedCms)
{
	APWRVehicle* Best = nullptr;
	float BestD = 2000.f;
	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (D < BestD) { BestD = D; Best = *It; }
	}
	if (Best)
	{
		Best->LaunchCrashTest(SpeedCms);
	}
}

void APWRCharacter::PWRPos()
{
	const FVector L = GetActorLocation();
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Cyan, FString::Printf(TEXT("Blender m: x=%.1f y=%.1f z=%.1f"), L.X / 100.f, -L.Y / 100.f, L.Z / 100.f));
	}
}
