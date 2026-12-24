// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRCharacter.h"
#include "PWRNPC.h"
#include "PWRVehicle.h"
#include "PWRTraffic.h"
#include "PWRWeather.h"
#include "PWRSecurityPortal.h"
#include "PWRLadder.h"
#include "PWRElevator.h"
#include "PWRHUD.h"
#include "PWRMultiplayer.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Net/UnrealNetwork.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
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
#include "Components/AudioComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "Sound/AmbientSound.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogPWRChar, Log, All);

static float GetCharSfxVol(const AActor* Ctx)
{
	if (Ctx && Ctx->GetWorld())
	{
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(Ctx->GetWorld()->GetGameInstance()))
		{
			return GI->GetEffectiveSfxVolume();
		}
	}
	return 1.f;
}

static float GetCharVoiceVol(const AActor* Ctx)
{
	if (Ctx && Ctx->GetWorld())
	{
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(Ctx->GetWorld()->GetGameInstance()))
		{
			return GI->GetEffectiveVoiceVolume();
		}
	}
	return 1.f;
}

static float GetCharAmbientVol(const AActor* Ctx)
{
	if (Ctx && Ctx->GetWorld())
	{
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(Ctx->GetWorld()->GetGameInstance()))
		{
			return GI->GetEffectiveAmbientVolume();
		}
	}
	return 0.85f;
}

void APWRCharacter::SpeakPlayerVoice(const FString& LineId, const FString& SubtitleText, float SubDur)
{
	if (!GetWorld() || LineId.IsEmpty()) return;
	FString Prof = TEXT("m0");
	if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetWorld()->GetGameInstance()))
	{
		if (!GI->PlayerVoiceProfile.IsEmpty()) Prof = GI->PlayerVoiceProfile;
	}
	const FString Key = FString::Printf(TEXT("%s_%s"), *Prof, *LineId);
	const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/%s.%s"), *Key, *Key);
	if (USoundBase* Wave = LoadObject<USoundBase>(nullptr, *Path))
	{
		UGameplayStatics::PlaySound2D(this, Wave, GetCharVoiceVol(this) * 0.95f, 1.0f);
	}
	if (!SubtitleText.IsEmpty())
	{
		SetOfficerSubtitle(PlayerCallsign.IsEmpty() ? TEXT("YOU") : PlayerCallsign.ToUpper(), SubtitleText, SubDur);
	}
}

void APWRCharacter::SpeakPlayerVariant(const TCHAR* Prefix, int32 Count, const TCHAR* const* Texts, float SubDur)
{
	if (!Prefix || Count <= 0 || !Texts) return;
	const int32 Idx = (PlayerSpeechSalt++ + FMath::RandHelper(Count)) % Count;
	SpeakPlayerVoice(FString::Printf(TEXT("%s_%d"), Prefix, Idx), Texts[Idx], SubDur);
}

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

void PWRAttachMeshToRefBone(USkeletalMeshComponent* Skel, UStaticMeshComponent* Comp, FName BoneName,
	const FVector& MeshSpaceLoc, const FRotator& MeshSpaceRot, const FVector& Scale)
{
	if (!Skel || !Comp)
	{
		return;
	}
	USkeletalMesh* SK = Skel->GetSkeletalMeshAsset();
	if (SK && BoneName != NAME_None && Skel->DoesSocketExist(BoneName))
	{
		const FReferenceSkeleton& Ref = SK->GetRefSkeleton();
		int32 Idx = Ref.FindBoneIndex(BoneName);
		if (Idx != INDEX_NONE)
		{
			FTransform BoneCS = FTransform::Identity;
			while (Idx != INDEX_NONE)
			{
				BoneCS = BoneCS * Ref.GetRefBonePose()[Idx];
				Idx = Ref.GetParentIndex(Idx);
			}
			const FTransform DesiredCS(MeshSpaceRot.Quaternion(), MeshSpaceLoc, FVector::OneVector);
			const FTransform LocalToBone = DesiredCS.GetRelativeTransform(BoneCS);
			Comp->AttachToComponent(Skel, FAttachmentTransformRules::SnapToTargetNotIncludingScale, BoneName);
			Comp->SetRelativeLocation(LocalToBone.GetLocation());
			Comp->SetRelativeRotation(LocalToBone.GetRotation().Rotator());
			Comp->SetRelativeScale3D(Scale);
			return;
		}
	}
	Comp->AttachToComponent(Skel, FAttachmentTransformRules::KeepRelativeTransform);
	Comp->SetRelativeLocation(MeshSpaceLoc);
	Comp->SetRelativeRotation(MeshSpaceRot);
	Comp->SetRelativeScale3D(Scale);
}

void PWRAttachMeshOffsetFromRefBone(USkeletalMeshComponent* Skel, UStaticMeshComponent* Comp, FName BoneName,
	const FVector& OffsetFromBoneCS, const FRotator& MeshSpaceRot, const FVector& Scale)
{
	if (!Skel || !Comp)
	{
		return;
	}
	USkeletalMesh* SK = Skel->GetSkeletalMeshAsset();
	if (SK && BoneName != NAME_None && Skel->DoesSocketExist(BoneName))
	{
		const FReferenceSkeleton& Ref = SK->GetRefSkeleton();
		int32 Idx = Ref.FindBoneIndex(BoneName);
		if (Idx != INDEX_NONE)
		{
			FTransform BoneCS = FTransform::Identity;
			while (Idx != INDEX_NONE)
			{
				BoneCS = BoneCS * Ref.GetRefBonePose()[Idx];
				Idx = Ref.GetParentIndex(Idx);
			}
			const FTransform DesiredCS(MeshSpaceRot.Quaternion(), BoneCS.GetLocation() + OffsetFromBoneCS, FVector::OneVector);
			const FTransform LocalToBone = DesiredCS.GetRelativeTransform(BoneCS);
			Comp->AttachToComponent(Skel, FAttachmentTransformRules::SnapToTargetNotIncludingScale, BoneName);
			Comp->SetRelativeLocation(LocalToBone.GetLocation());
			Comp->SetRelativeRotation(LocalToBone.GetRotation().Rotator());
			Comp->SetRelativeScale3D(Scale);
			return;
		}
	}
	Comp->AttachToComponent(Skel, FAttachmentTransformRules::KeepRelativeTransform);
	Comp->SetRelativeLocation(OffsetFromBoneCS);
	Comp->SetRelativeRotation(MeshSpaceRot);
	Comp->SetRelativeScale3D(Scale);
}

const TArray<FPWRRoleDescriptor>& PWRGetAllPlayerRoles()
{
	static const TArray<FPWRRoleDescriptor> Roles = {
		{
			EPWRPlayerRole::ReactorOperator,
			TEXT("Reactor Operator (RO)"),
			TEXT("RO"),
			TEXT("MCR / VITAL AREA"),
			TEXT("Main Control Room (Level 2)"),
			TEXT("Licensed NRC control room operator stationed at the Unit 2/3 horseshoe consoles. Full vital area & MCR key access."),
			TEXT("control"),
			TEXT("MI_cloth_navy"), TEXT("MI_cloth_khaki"), nullptr, false,
			EPWRItem::Badge, 5
		},
		{
			EPWRPlayerRole::ShiftSupervisor,
			TEXT("Shift Supervisor (SRO)"),
			TEXT("SRO"),
			TEXT("PLANT COMMAND"),
			TEXT("Control Building Lobby"),
			TEXT("Senior Reactor Operator overseeing plant operations, switchyard coordination, and shift turnover across both units."),
			TEXT("ctrlobby"),
			TEXT("MI_cloth_white"), TEXT("MI_cloth_navy"), TEXT("hardhat_white"), false,
			EPWRItem::Badge, 3
		},
		{
			EPWRPlayerRole::SecurityOfficer,
			TEXT("Nuclear Security Officer"),
			TEXT("SEC"),
			TEXT("PROTECTED AREA / SAF"),
			TEXT("SAF Security Plaza"),
			TEXT("Armed physical protection officer responsible for SAF portal screening, guard towers, vehicle sally port & perimeter patrols."),
			TEXT("saf"),
			TEXT("MI_cloth_navy"), TEXT("MI_anodized_black"), TEXT("cap_security"), false,
			EPWRItem::Badge, 3
		},
		{
			EPWRPlayerRole::HealthPhysicist,
			TEXT("Health Physicist (RP)"),
			TEXT("RP"),
			TEXT("RCA / CONTAINMENT"),
			TEXT("Unit 2 RCA Vestibule"),
			TEXT("Radiation Protection specialist monitoring RCA vestibules, containment entries, fuel pool dose rates & Ludlum survey meters."),
			TEXT("rca2"),
			TEXT("MI_cloth_white"), TEXT("MI_cloth_khaki"), TEXT("hardhat_yellow"), true,
			EPWRItem::Badge, 4
		},
		{
			EPWRPlayerRole::FieldOperator,
			TEXT("Nuclear Field Operator"),
			TEXT("NLO"),
			TEXT("PROTECTED AREA"),
			TEXT("Protected Area Utility Carts"),
			TEXT("Auxiliary & turbine deck rounds operator driving plant electric utility carts, checking pumps, valves, and heat exchangers."),
			TEXT("carts"),
			TEXT("MI_cloth_khaki"), TEXT("MI_cloth_navy"), TEXT("hardhat_white"), true,
			EPWRItem::Badge, 2
		},
		{
			EPWRPlayerRole::MaintenanceTech,
			TEXT("Maintenance Technician"),
			TEXT("MAINT"),
			TEXT("TURBINE / AUX / SHOPS"),
			TEXT("Unit 2 Turbine Hall"),
			TEXT("Mechanical & I&C technician performing heavy valve overhauls, pump alignments, and crane/ladder inspections across the plant."),
			TEXT("turb1"),
			TEXT("MI_cloth_denim"), TEXT("MI_cloth_navy"), TEXT("hardhat_orange"), true,
			EPWRItem::Badge, 2
		},
		{
			EPWRPlayerRole::PlantVisitor,
			TEXT("Escorted Plant Visitor"),
			TEXT("VIS"),
			TEXT("OWNER CONTROLLED"),
			TEXT("Main Access Gate"),
			TEXT("Tour guest arriving at the Owner Controlled Area main gate. Pass through SAF screening and explore the coastal generating station."),
			TEXT("gate"),
			TEXT("MI_cloth_white"), TEXT("MI_cloth_denim"), TEXT("hardhat_yellow"), false,
			EPWRItem::Badge, 1
		}
	};
	return Roles;
}

const FPWRRoleDescriptor& PWRGetRoleDescriptor(EPWRPlayerRole Role)
{
	const TArray<FPWRRoleDescriptor>& All = PWRGetAllPlayerRoles();
	for (const FPWRRoleDescriptor& D : All)
	{
		if (D.Role == Role) return D;
	}
	return All[4]; // FieldOperator fallback
}

static uint32 SlotToItemBit(int32 Slot1To6)
{
	switch (Slot1To6)
	{
	case 1: return EPWRItem::Badge;
	case 2: return EPWRItem::Wrench;
	case 3: return EPWRItem::Radio;
	case 4: return EPWRItem::Geiger;
	case 5: return EPWRItem::Keycard;
	case 6: return EPWRItem::Contraband;
	default: return EPWRItem::None;
	}
}

APWRCharacter::APWRCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
	bUseControllerRotationPitch = bUseControllerRotationYaw = bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Mv = GetCharacterMovement();
	Mv->bOrientRotationToMovement = true;
	Mv->RotationRate = FRotator(0, 360.f, 0);
	Mv->JumpZVelocity = JumpVelocity;
	Mv->AirControl = 0.28f;
	Mv->MaxWalkSpeed = WalkSpeed;
	Mv->MaxWalkSpeedCrouched = CrouchSpeed;
	Mv->BrakingDecelerationWalking = 1350.f;
	Mv->GroundFriction = 6.2f;
	Mv->MaxAcceleration = 1150.f;
	Mv->GravityScale = 1.35f;
	Mv->SetWalkableFloorAngle(50.f);
	Mv->MaxStepHeight = 48.f;
	Mv->NavAgentProps.bCanCrouch = true;
	Mv->GetNavAgentPropertiesRef().bCanCrouch = true;
	Mv->MaxFlySpeed = 4000.f;
	Mv->BrakingDecelerationFlying = 4000.f;
	Mv->bEnablePhysicsInteraction = false;

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(RootComponent);
	Boom->SetRelativeLocation(FVector(0, 0, 64.f));
	Boom->TargetArmLength = ThirdPersonArm;
	Boom->bUsePawnControlRotation = true;
	Boom->bDoCollisionTest = true;
	Boom->ProbeSize = 14.f;
	Boom->SocketOffset = FVector(0, 52.f, 22.f);
	Boom->bEnableCameraLag = true;
	Boom->CameraLagSpeed = 16.f;

	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(Boom, USpringArmComponent::SocketName);
	Cam->bUsePawnControlRotation = false;
	Cam->FieldOfView = 90.f;

	// High-CRI tactical LED Flashlight (toggle with T)
	Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	Flashlight->SetupAttachment(Cam);
	Flashlight->SetRelativeLocation(FVector(24.f, -14.f, -10.f));
	Flashlight->SetRelativeRotation(FRotator(-1.5f, 1.5f, 0.f));
	Flashlight->SetIntensity(36000.f);
	Flashlight->SetAttenuationRadius(4500.f);
	Flashlight->SetInnerConeAngle(15.f);
	Flashlight->SetOuterConeAngle(34.f);
	Flashlight->SetLightColor(FLinearColor(1.0f, 0.96f, 0.89f));
	Flashlight->SetCastShadows(true);
	Flashlight->SetVisibility(false);

	auto MakeAccessory = [this](const TCHAR* Name, USceneComponent* Parent, bool bShadow) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(bShadow);
		return C;
	};

	Hat           = MakeAccessory(TEXT("Hat"),           GetMesh(), true);
	Hair          = MakeAccessory(TEXT("Hair"),          GetMesh(), true);
	SafetyGlasses = MakeAccessory(TEXT("SafetyGlasses"), GetMesh(), false);
	Vest          = MakeAccessory(TEXT("Vest"),          GetMesh(), true);
	DutyBelt      = MakeAccessory(TEXT("DutyBelt"),      GetMesh(), true);
	ChestBadge    = MakeAccessory(TEXT("ChestBadge"),    GetMesh(), false);
	HandProp      = MakeAccessory(TEXT("HandProp"),      GetMesh(), true);
	HandPropL     = MakeAccessory(TEXT("HandPropL"),     GetMesh(), true);

	// Dedicated 1st-person view-model components attached to Cam so equipped tools are ALWAYS visible in 1st person!
	FPHandPropR = MakeAccessory(TEXT("FPHandPropR"), Cam, false);
	FPHandPropL = MakeAccessory(TEXT("FPHandPropL"), Cam, false);
	FPHandPropR->SetOnlyOwnerSee(true);
	FPHandPropL->SetOnlyOwnerSee(true);
	FPHandPropR->SetVisibility(false);
	FPHandPropL->SetVisibility(false);

	// 3D Metallic Handcuffs (3rd-person wrist shackles + linking chain, and 1st-person foreground wrist cuffs + orange prison sleeves!)
	CuffRingL       = MakeAccessory(TEXT("CuffRingL"),       GetMesh(), true);
	CuffRingR       = MakeAccessory(TEXT("CuffRingR"),       GetMesh(), true);
	CuffChain       = MakeAccessory(TEXT("CuffChain"),       GetMesh(), true);
	FPCuffRingL     = MakeAccessory(TEXT("FPCuffRingL"),     Cam, false);
	FPCuffRingR     = MakeAccessory(TEXT("FPCuffRingR"),     Cam, false);
	FPCuffChain     = MakeAccessory(TEXT("FPCuffChain"),     Cam, false);
	FPPrisonSleeveL = MakeAccessory(TEXT("FPPrisonSleeveL"), Cam, false);
	FPPrisonSleeveR = MakeAccessory(TEXT("FPPrisonSleeveR"), Cam, false);
	FPCuffRingL->SetOnlyOwnerSee(true);
	FPCuffRingR->SetOnlyOwnerSee(true);
	FPCuffChain->SetOnlyOwnerSee(true);
	FPPrisonSleeveL->SetOnlyOwnerSee(true);
	FPPrisonSleeveR->SetOnlyOwnerSee(true);
	for (UStaticMeshComponent* C : { CuffRingL, CuffRingR, CuffChain, FPCuffRingL, FPCuffRingR, FPCuffChain, FPPrisonSleeveL, FPPrisonSleeveR })
	{
		if (C) C->SetVisibility(false);
	}

	// Floating multiplayer nameplate visible to OTHER crew members (never blocks your own view!)
	OverheadNameTag = CreateDefaultSubobject<UTextRenderComponent>(TEXT("OverheadNameTag"));
	OverheadNameTag->SetupAttachment(RootComponent);
	OverheadNameTag->SetRelativeLocation(FVector(0.f, 0.f, 124.f));
	OverheadNameTag->SetHorizontalAlignment(EHTA_Center);
	OverheadNameTag->SetVerticalAlignment(EVRTA_TextCenter);
	OverheadNameTag->SetWorldSize(11.f);
	OverheadNameTag->SetTextRenderColor(FColor(145, 228, 255));
	OverheadNameTag->SetCastShadow(false);
	OverheadNameTag->SetOwnerNoSee(true);
	OverheadNameTag->SetVisibility(false);
}

void APWRCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRCharacter, CurrentRole);
	DOREPLIFETIME(APWRCharacter, EquippedItemMask);
	DOREPLIFETIME(APWRCharacter, ActiveItemSlot);
	DOREPLIFETIME(APWRCharacter, bFlashlightOn);
	DOREPLIFETIME(APWRCharacter, PlayerHealth);
	DOREPLIFETIME(APWRCharacter, PlayerCallsign);
	DOREPLIFETIME(APWRCharacter, bOnLadder);
	DOREPLIFETIME(APWRCharacter, PassengerVehicle);
	DOREPLIFETIME(APWRCharacter, PassengerSeatIndex);
	DOREPLIFETIME(APWRCharacter, bArrested);
	DOREPLIFETIME(APWRCharacter, ArrestStage);
	DOREPLIFETIME(APWRCharacter, bWearingPrisonClothes);
	DOREPLIFETIME(APWRCharacter, ArrestTimer);
	DOREPLIFETIME(APWRCharacter, ArrestStageTotal);
	DOREPLIFETIME(APWRCharacter, ArrestReason);
	DOREPLIFETIME(APWRCharacter, ConfiscatedSummary);
	DOREPLIFETIME(APWRCharacter, bCooperatedWithGuard);
}

void APWRCharacter::UpdateOverheadNameTag()
{
	if (!OverheadNameTag) return;
	const FPWRRoleDescriptor& Desc = PWRGetRoleDescriptor(CurrentRole);
	const FString SafeName = PlayerCallsign.IsEmpty() ? TEXT("Operator") : PlayerCallsign;
	OverheadNameTag->SetText(FText::FromString(FString::Printf(TEXT("[%s] %s"), Desc.ShortCode, *SafeName)));
}

void APWRCharacter::OnRep_PlayerRole()
{
	ApplyPlayerLook();
	UpdateHandPropVisual();
	UpdateOverheadNameTag();
}

void APWRCharacter::OnRep_EquippedState()
{
	UpdateHandPropVisual();
}

void APWRCharacter::OnRep_Flashlight()
{
	if (Flashlight)
	{
		Flashlight->SetVisibility(bFlashlightOn);
	}
	UpdateHandPropVisual();
}

void APWRCharacter::OnRep_PlayerCallsign()
{
	UpdateOverheadNameTag();
}

void APWRCharacter::SetPlayerCallsign(const FString& NewCallsign)
{
	FString Clean = NewCallsign.TrimStartAndEnd().Left(24);
	if (Clean.IsEmpty()) Clean = TEXT("Operator");
	PlayerCallsign = Clean;
	UpdateOverheadNameTag();
	if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
	{
		GI->PlayerCallsign = Clean;
	}
	if (!HasAuthority())
	{
		ServerSetPlayerCallsign(Clean);
	}
}

void APWRCharacter::ServerSetPlayerRole_Implementation(EPWRPlayerRole NewRole, bool bTeleportToSpawn)
{
	ApplyPlayerRole(NewRole, bTeleportToSpawn);
}

void APWRCharacter::ServerSetPlayerCallsign_Implementation(const FString& NewCallsign)
{
	FString Clean = NewCallsign.TrimStartAndEnd().Left(24);
	if (Clean.IsEmpty()) Clean = TEXT("Operator");
	PlayerCallsign = Clean;
	if (APlayerState* PS = GetPlayerState())
	{
		PS->SetPlayerName(Clean);
	}
	UpdateOverheadNameTag();
}

void APWRCharacter::ServerSelectOrToggleSlot_Implementation(int32 Slot1To6)
{
	SelectOrToggleSlot(Slot1To6);
}

void APWRCharacter::ServerToggleItem_Implementation(uint32 ItemBit)
{
	ToggleItem(ItemBit);
}

void APWRCharacter::ServerSetFlashlight_Implementation(bool bEnable)
{
	SetFlashlight(bEnable, false);
}

void APWRCharacter::ServerTeleportToPlace_Implementation(const FString& Place)
{
	PWRGo(Place);
}

void APWRCharacter::ServerRequestEnterVehicle_Implementation(APWRVehicle* Vehicle, bool bHijack)
{
	if (!Vehicle || Vehicle->bWrecked) return;
	if (FVector::Dist(Vehicle->GetActorLocation(), GetActorLocation()) > 900.f) return;
	if (Vehicle->IsOccupied())
	{
		if (Vehicle->HasFreePassengerSeat())
		{
			Vehicle->EnterAsPassenger(this);
		}
		return;
	}
	if (bHijack && Vehicle->IsMoving()) Vehicle->Hijack(this);
	else Vehicle->Enter(this);
}

void APWRCharacter::ServerRequestExitPassenger_Implementation()
{
	if (PassengerVehicle)
	{
		PassengerVehicle->ExitPassenger(this);
	}
}

void APWRCharacter::EnterPassengerSeat(APWRVehicle* Vehicle, int32 SeatIdx)
{
	if (!Vehicle) return;
	PassengerVehicle = Vehicle;
	PassengerSeatIndex = SeatIdx;
	OnRep_PassengerSeat();
}

void APWRCharacter::ExitPassengerSeat(const FVector& ExitLoc, const FRotator& ExitRot, float VehicleSpeedCms)
{
	PassengerVehicle = nullptr;
	PassengerSeatIndex = -1;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorHiddenInGame(false);
	SetActorLocationAndRotation(ExitLoc, ExitRot, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorEnableCollision(true);
	if (GetCapsuleComponent()) GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		GetCharacterMovement()->Velocity = FVector::ZeroVector;
	}
	APWRVehicle::SetCharacterSeatedVisuals(this, false);
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetRelativeLocation(FVector(0, 0, -96.f), false, nullptr, ETeleportType::TeleportPhysics);
		M->SetRelativeRotation(FRotator(0, -90.f, 0), false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (VehicleSpeedCms > 950.f)
	{
		const FVector EjectDir = ExitRot.RotateVector(FVector(0.5f, 0.85f, 0.35f)).GetSafeNormal();
		PWRRagdoll(EjectDir * FMath::Clamp(VehicleSpeedCms * 0.45f, 350.f, 950.f), 3.5f);
	}
}

void APWRCharacter::OnRep_PassengerSeat()
{
	if (PassengerVehicle && PassengerVehicle->Body)
	{
		SetActorEnableCollision(false);
		if (GetCharacterMovement()) GetCharacterMovement()->DisableMovement();
		if (GetCapsuleComponent()) GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AttachToComponent(PassengerVehicle->Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		SetActorRelativeLocation(PassengerVehicle->GetPassengerSeatLocalPos(PassengerSeatIndex));
		SetActorRelativeRotation(FRotator::ZeroRotator);
		APWRVehicle::SetCharacterSeatedVisuals(this, true);
	}
	else
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SetActorHiddenInGame(false);
		SetActorEnableCollision(true);
		if (GetCapsuleComponent()) GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		if (GetCharacterMovement()) GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		APWRVehicle::SetCharacterSeatedVisuals(this, false);
		if (USkeletalMeshComponent* M = GetMesh())
		{
			M->SetRelativeLocation(FVector(0, 0, -96.f), false, nullptr, ETeleportType::TeleportPhysics);
			M->SetRelativeRotation(FRotator(0, -90.f, 0), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
}

void APWRCharacter::ServerInteractNPC_Implementation(APWRNPC* NPC, int32 ActionType, FVector Impulse)
{
	if (!NPC || FVector::Dist(NPC->GetActorLocation(), GetActorLocation()) > 600.f) return;
	if (ActionType == 0)
	{
		NPC->TalkToPlayer(this);
	}
	else if (ActionType == 1)
	{
		NPC->AntagonizeByPlayer(this);
	}
	else if (ActionType == 2)
	{
		NPC->ReceiveMeleeHit(this, Impulse, Impulse.Size() > 420.f ? 45.f : 30.f);
	}
}

void APWRCharacter::ServerSendChat_Implementation(const FString& Message)
{
	const FString Clean = Message.TrimStartAndEnd().Left(160);
	if (Clean.IsEmpty() || !GetWorld()) return;
	if (APWRGameState* GS = GetWorld()->GetGameState<APWRGameState>())
	{
		const FPWRRoleDescriptor& Desc = PWRGetRoleDescriptor(CurrentRole);
		const FString Sender = PlayerCallsign.IsEmpty() ? TEXT("Operator") : PlayerCallsign;
		GS->MulticastChatMessage(Sender, Desc.ShortCode, Clean, false);
	}
}

void APWRCharacter::ServerSetTimeOfDay_Implementation(float Hours)
{
	PWRTime(Hours);
}

void APWRCharacter::ServerSetTimeSpeed_Implementation(float MinutesPerSecond)
{
	PWRTimeSpeed(MinutesPerSecond);
}

void APWRCharacter::ServerSetWeatherPreset_Implementation(const FString& Preset, bool bSnap)
{
	if (bSnap) PWRWeatherNow(Preset);
	else PWRWeather(Preset);
}

void APWRCharacter::ServerSpawnCar_Implementation(const FString& Kind)
{
	PWRCar(Kind);
}

static UMaterialInterface* LoadCharMI(const TCHAR* Name)
{
	if (!Name || !Name[0]) return nullptr;
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
}

static UStaticMesh* LoadCharMesh(const TCHAR* Name)
{
	if (!Name || !Name[0]) return nullptr;
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Meshes/%s.%s"), Name, Name));
}

void APWRCharacter::ApplyPlayerLook()
{
	const FPWRRoleDescriptor& Desc = PWRGetRoleDescriptor(CurrentRole);
	USkeletalMeshComponent* M = GetMesh();

	// When booked into SAF Holding Cell 01: wear DOC Detention Orange Jumpsuit & strip ALL shift gear (no hard hat, vest, belt, glasses, badge)!
	if (bWearingPrisonClothes)
	{
		UMaterialInterface* OrangeJumpsuit = LoadCharMI(TEXT("MI_cloth_orange"));
		UMaterialInterface* DarkTrim       = LoadCharMI(TEXT("MI_anodized_black"));
		if (M && OrangeJumpsuit)
		{
			const int32 N = M->GetNumMaterials();
			for (int32 i = 0; i < N; ++i)
			{
				M->SetMaterial(i, (i == 0) ? OrangeJumpsuit : (DarkTrim ? DarkTrim : OrangeJumpsuit));
			}
		}
		if (Hat)           Hat->SetVisibility(false);
		if (SafetyGlasses) SafetyGlasses->SetVisibility(false);
		if (Vest)          Vest->SetVisibility(false);
		if (DutyBelt)      DutyBelt->SetVisibility(false);
		if (ChestBadge)    ChestBadge->SetVisibility(false);
		if (Hair)
		{
			if (UStaticMesh* Hs = LoadCharMesh(TEXT("hair_short_brown")))
			{
				Hair->SetStaticMesh(Hs);
				PWRAttachMeshOffsetFromRefBone(M, Hair, TEXT("head"),
					FVector(0.f, -0.8f, 8.6f), FRotator(0.f, 90.f, 0.f), FVector(1.06f));
				Hair->SetVisibility(true);
				Hair->SetOwnerNoSee(bFirstPerson);
			}
		}
		return;
	}

	UMaterialInterface* PrimaryUni = LoadCharMI(Desc.PrimaryUniformMat);
	UMaterialInterface* AccentUni  = LoadCharMI(Desc.AccentUniformMat);
	if (M && PrimaryUni)
	{
		const int32 N = M->GetNumMaterials();
		// On UE5 SKM_Manny_Simple / SKM_Quinn_Simple, slot 0 is the main body suit and slot 1 is joints/trim!
		// Putting uniform cloth on slot 0 and accent gear on slot 1 gives crisp, realistic clothed plant staff (never bare skin limbs!).
		for (int32 i = 0; i < N; ++i)
		{
			M->SetMaterial(i, (i == 0) ? PrimaryUni : (AccentUni ? AccentUni : PrimaryUni));
		}
	}

	// Socket Hat, Hair & Safety Glasses cleanly onto the 'head' bone using bone-relative offsets (exact fit on Manny & Quinn!)
	if (Hat)
	{
		if (Desc.HeadwearMesh)
		{
			if (UStaticMesh* HM = LoadCharMesh(Desc.HeadwearMesh))
			{
				Hat->SetStaticMesh(HM);
				const bool bIsCap = FString(Desc.HeadwearMesh).Contains(TEXT("cap"));
				PWRAttachMeshOffsetFromRefBone(M, Hat, TEXT("head"),
					FVector(0.f, bIsCap ? 1.2f : 0.8f, bIsCap ? 11.8f : 11.2f),
					FRotator(0.f, 90.f, 0.f), FVector(bIsCap ? 1.09f : 1.13f));
				Hat->SetVisibility(true);
				Hat->SetOwnerNoSee(bFirstPerson);
			}
		}
		else
		{
			Hat->SetVisibility(false);
		}
	}
	if (Hair)
	{
		if (UStaticMesh* Hs = LoadCharMesh(TEXT("hair_short_brown")))
		{
			Hair->SetStaticMesh(Hs);
			PWRAttachMeshOffsetFromRefBone(M, Hair, TEXT("head"),
				FVector(0.f, -0.8f, 8.6f), FRotator(0.f, 90.f, 0.f),
				FVector(Desc.HeadwearMesh ? 0.96f : 1.06f));
			Hair->SetVisibility(true);
			Hair->SetOwnerNoSee(bFirstPerson);
		}
	}
	if (SafetyGlasses)
	{
		const bool bWearGlasses = (CurrentRole == EPWRPlayerRole::FieldOperator || CurrentRole == EPWRPlayerRole::MaintenanceTech
			|| CurrentRole == EPWRPlayerRole::HealthPhysicist || CurrentRole == EPWRPlayerRole::SecurityOfficer);
		if (bWearGlasses)
		{
			if (UStaticMesh* GM = LoadCharMesh(TEXT("gear_safety_glasses")))
			{
				SafetyGlasses->SetStaticMesh(GM);
				PWRAttachMeshOffsetFromRefBone(M, SafetyGlasses, TEXT("head"),
					FVector(0.f, 1.0f, 6.2f), FRotator(0.f, 90.f, 0.f), FVector(1.04f));
				SafetyGlasses->SetVisibility(true);
				SafetyGlasses->SetOwnerNoSee(bFirstPerson);
			}
		}
		else
		{
			SafetyGlasses->SetVisibility(false);
		}
	}

	// Socket Contoured ANSI Safety Vest or Tactical Security Vest onto 'spine_03'
	if (Vest)
	{
		const TCHAR* VestName = Desc.bWearHiVisVest ? TEXT("vest_hivis")
			: (CurrentRole == EPWRPlayerRole::SecurityOfficer ? TEXT("gear_security_vest") : nullptr);
		if (VestName)
		{
			if (UStaticMesh* VM = LoadCharMesh(VestName))
			{
				Vest->SetStaticMesh(VM);
				PWRAttachMeshOffsetFromRefBone(M, Vest, TEXT("spine_03"),
					FVector(0.f, 1.8f, 2.0f), FRotator(0.f, 90.f, 0.f), FVector(0.98f, 1.02f, 0.98f));
				Vest->SetVisibility(true);
				Vest->SetOwnerNoSee(bFirstPerson);
			}
		}
		else
		{
			Vest->SetVisibility(false);
		}
	}

	// Socket Industrial/Tactical Duty Belt onto 'spine_01' for all plant staff roles (except Visitor)
	if (DutyBelt)
	{
		if (CurrentRole != EPWRPlayerRole::PlantVisitor)
		{
			if (UStaticMesh* DB = LoadCharMesh(TEXT("gear_duty_belt")))
			{
				DutyBelt->SetStaticMesh(DB);
				PWRAttachMeshOffsetFromRefBone(M, DutyBelt, TEXT("spine_01"),
					FVector(0.f, 1.0f, -2.5f), FRotator(0.f, 90.f, 0.f), FVector(1.02f, 1.04f, 1.0f));
				DutyBelt->SetVisibility(true);
				DutyBelt->SetOwnerNoSee(bFirstPerson);
			}
		}
		else
		{
			DutyBelt->SetVisibility(false);
		}
	}

	// Socket Plant ID Badge Lanyard on chest ('spine_03') whenever Badge is carried!
	if (ChestBadge)
	{
		if (UStaticMesh* BM = LoadCharMesh(TEXT("prop_badge_lanyard")))
		{
			ChestBadge->SetStaticMesh(BM);
			PWRAttachMeshOffsetFromRefBone(M, ChestBadge, TEXT("spine_03"),
				FVector(-7.5f, 14.8f, 7.5f), FRotator(0.f, 90.f, 0.f), FVector(1.0f));
			ChestBadge->SetVisibility((EquippedItemMask & EPWRItem::Badge) != 0);
			ChestBadge->SetOwnerNoSee(bFirstPerson);
		}
	}
}

void APWRCharacter::ApplyPlayerRole(EPWRPlayerRole NewRole, bool bTeleportToSpawn)
{
	CurrentRole = NewRole;
	const FPWRRoleDescriptor& Desc = PWRGetRoleDescriptor(CurrentRole);
	EquippedItemMask = Desc.DefaultItemMask;
	ActiveItemSlot = Desc.DefaultActiveSlot;
	PlayerHealth = 100.f;
	ApplyPlayerLook();
	UpdateHandPropVisual();
	UpdateOverheadNameTag();

	if (IsLocallyControlled())
	{
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
		{
			GI->PreferredRoleIdx = static_cast<int32>(NewRole);
		}
	}

	if (!HasAuthority())
	{
		ServerSetPlayerRole(NewRole, bTeleportToSpawn);
		if (bTeleportToSpawn) DismissMenusForTeleport();
	}
	else if (bTeleportToSpawn && Desc.SpawnPlace)
	{
		PWRGo(Desc.SpawnPlace);
	}
	if (IsLocallyControlled() && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.5f, FColor(115, 225, 255),
			FString::Printf(TEXT("Assigned Role: %s  |  Clearance: %s"), Desc.Title, Desc.Clearance));
	}
}

void APWRCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PWRApplyMannequin(this, false);
	ApplyPlayerLook();
}

void APWRCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = JumpVelocity;
	PrevActorYaw = GetActorRotation().Yaw;
	if (HasAuthority())
	{
		const FPWRRoleDescriptor& Desc = PWRGetRoleDescriptor(CurrentRole);
		if (EquippedItemMask == 0)
		{
			EquippedItemMask = Desc.DefaultItemMask;
			ActiveItemSlot = Desc.DefaultActiveSlot;
		}
		PlayerHealth = 100.f;
	}
	ApplyPlayerLook();
	UpdateHandPropVisual();
	UpdateOverheadNameTag();
	if (IsLocallyControlled())
	{
		SetFirstPerson(false);
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
		{
			SetPlayerCallsign(GI->PlayerCallsign);
			if (GI->PreferredRoleIdx < PWRGetAllPlayerRoles().Num())
			{
				const EPWRPlayerRole Pref = static_cast<EPWRPlayerRole>(GI->PreferredRoleIdx);
				if (Pref != CurrentRole)
				{
					ApplyPlayerRole(Pref, false);
				}
			}
		}
	}
	APWRSecurityPortal::EnsureSAFPortalsSpawned(GetWorld());
}

void APWRCharacter::SelectOrToggleSlot(int32 Slot1To6)
{
	if (IsHandcuffed() || bWearingPrisonClothes) return;
	const uint32 Bit = SlotToItemBit(Slot1To6);
	if (Bit == EPWRItem::None) return;

	const bool bHad = (EquippedItemMask & Bit) != 0;
	if (!bHad)
	{
		// Equip item and bring it straight to hand!
		EquippedItemMask |= Bit;
		ActiveItemSlot = Slot1To6;
		EquipRaiseAlpha = 0.f;
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor(90, 235, 145),
				FString::Printf(TEXT("Equipped: %s"), *PWRItemLabel(Bit)));
		}
	}
	else if (ActiveItemSlot != Slot1To6)
	{
		// Already carried in inventory -> draw it into right hand!
		ActiveItemSlot = Slot1To6;
		EquipRaiseAlpha = 0.f;
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor(130, 215, 255),
				FString::Printf(TEXT("Holding: %s"), *PWRItemLabel(Bit)));
		}
	}
	else
	{
		// Currently held -> unequip it and fall back to next carried tool
		EquippedItemMask &= ~Bit;
		ActiveItemSlot = 0;
		for (int32 s : {2, 4, 3, 5, 6, 1})
		{
			if (EquippedItemMask & SlotToItemBit(s)) { ActiveItemSlot = s; break; }
		}
		EquipRaiseAlpha = 0.f;
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor(190, 200, 215),
				FString::Printf(TEXT("Unequipped: %s"), *PWRItemLabel(Bit)));
		}
	}
	UpdateHandPropVisual();
	if (!HasAuthority())
	{
		ServerSelectOrToggleSlot(Slot1To6);
	}
}

void APWRCharacter::ToggleItem(uint32 ItemBit)
{
	for (int32 s = 1; s <= 6; ++s)
	{
		if (SlotToItemBit(s) == ItemBit)
		{
			SelectOrToggleSlot(s);
			return;
		}
	}
}

void APWRCharacter::UpdateHandPropVisual()
{
	USkeletalMeshComponent* M = GetMesh();
	if (!M) return;

	if (ChestBadge)
	{
		ChestBadge->SetVisibility((EquippedItemMask & EPWRItem::Badge) != 0);
		ChestBadge->SetOwnerNoSee(bFirstPerson);
	}

	// Determine which equipped item is currently held in the right hand
	uint32 ActiveBit = SlotToItemBit(ActiveItemSlot);
	if (ActiveBit == EPWRItem::None || !(EquippedItemMask & ActiveBit))
	{
		ActiveBit = EPWRItem::None;
		ActiveItemSlot = 0;
		for (int32 s : {2, 4, 3, 5, 6, 1})
		{
			if (EquippedItemMask & SlotToItemBit(s))
			{
				ActiveItemSlot = s;
				ActiveBit = SlotToItemBit(s);
				break;
			}
		}
	}

	const TCHAR* MeshName = nullptr;
	FVector HandLoc(8.f, 2.f, 0.f);
	FRotator HandRot(0.f, 0.f, 0.f);
	FVector HandScale(1.f);

	// View-model placement in Camera Space (+X forward, +Y right, +Z up) — cleanly tucked in lower-right corner!
	BaseFPRLoc   = FVector(34.f, 23.f, -21.f);
	BaseFPRRot   = FRotator(8.f, -18.f, 0.f);
	BaseFPRScale = FVector(0.82f);

	switch (ActiveBit)
	{
	case EPWRItem::Badge:
		MeshName     = TEXT("prop_badge_lanyard");
		HandLoc      = FVector(9.f, 2.f, -2.f);
		HandRot      = FRotator(0.f, 90.f, 0.f);
		BaseFPRLoc   = FVector(32.f, 19.f, -16.f);
		BaseFPRRot   = FRotator(6.f, 158.f, 0.f);
		BaseFPRScale = FVector(0.85f);
		break;
	case EPWRItem::Wrench:
		MeshName     = TEXT("prop_pipe_wrench");
		HandLoc      = FVector(10.f, 3.f, 0.f);
		HandRot      = FRotator(0.f, 12.f, 0.f);
		// Natural lower-right ready grip: angled forward-inward so cast-iron handle & forged jaws frame cleanly!
		BaseFPRLoc   = FVector(34.f, 24.f, -24.f);
		BaseFPRRot   = FRotator(28.f, -34.f, -26.f);
		BaseFPRScale = FVector(0.76f);
		break;
	case EPWRItem::Radio:
		MeshName     = TEXT("prop_radio");
		HandLoc      = FVector(8.f, 3.f, -2.f);
		HandRot      = FRotator(8.f, 80.f, 0.f);
		BaseFPRLoc   = FVector(32.f, 21.f, -19.f);
		BaseFPRRot   = FRotator(10.f, 152.f, -10.f);
		BaseFPRScale = FVector(0.84f);
		break;
	case EPWRItem::Geiger:
		MeshName     = TEXT("prop_geiger");
		HandLoc      = FVector(11.f, 3.f, -2.f);
		HandRot      = FRotator(-6.f, 8.f, 0.f);
		// Tilted slightly so the white analog Ludlum meter dial & red needle are clearly readable in 1st person!
		BaseFPRLoc   = FVector(33.f, 21.f, -19.f);
		BaseFPRRot   = FRotator(22.f, -24.f, 14.f);
		BaseFPRScale = FVector(0.82f);
		break;
	case EPWRItem::Keycard:
		MeshName     = TEXT("prop_keycard");
		HandLoc      = FVector(9.f, 2.f, 0.f);
		HandRot      = FRotator(0.f, 0.f, 0.f);
		BaseFPRLoc   = FVector(30.f, 18.f, -16.f);
		BaseFPRRot   = FRotator(14.f, -38.f, 15.f);
		BaseFPRScale = FVector(1.05f);
		break;
	case EPWRItem::Contraband:
		MeshName     = TEXT("prop_contraband_case");
		HandLoc      = FVector(10.f, 2.f, -2.f);
		HandRot      = FRotator(0.f, 0.f, 0.f);
		BaseFPRLoc   = FVector(44.f, 28.f, -22.f);
		BaseFPRRot   = FRotator(4.f, -32.f, 0.f);
		BaseFPRScale = FVector(0.66f);
		break;
	default:
		break;
	}

	UStaticMesh* RightMesh = (MeshName && !IsHandcuffed()) ? LoadCharMesh(MeshName) : nullptr;
	if (HandProp)
	{
		if (M->DoesSocketExist(TEXT("hand_r")))
		{
			HandProp->AttachToComponent(M, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
		}
		if (RightMesh)
		{
			HandProp->SetStaticMesh(RightMesh);
			HandProp->SetRelativeLocation(HandLoc);
			HandProp->SetRelativeRotation(HandRot);
			HandProp->SetRelativeScale3D(HandScale);
			HandProp->SetVisibility(true);
			HandProp->SetOwnerNoSee(bFirstPerson);
		}
		else
		{
			HandProp->SetVisibility(false);
		}
	}
	if (FPHandPropR)
	{
		if (RightMesh && ActiveBit != EPWRItem::Badge)
		{
			FPHandPropR->SetStaticMesh(RightMesh);
			FPHandPropR->SetRelativeLocation(BaseFPRLoc);
			FPHandPropR->SetRelativeRotation(BaseFPRRot);
			FPHandPropR->SetRelativeScale3D(BaseFPRScale);
			FPHandPropR->SetVisibility(bFirstPerson && !bOnLadder);
		}
		else
		{
			FPHandPropR->SetVisibility(false);
		}
	}

	// Left hand: Heavy Tactical LED Flashlight (visible in BOTH 1st & 3rd person whenever flashlight is ON!)
	UStaticMesh* FlashMesh = LoadCharMesh(TEXT("prop_flashlight"));
	if (HandPropL)
	{
		if (M->DoesSocketExist(TEXT("hand_l")))
		{
			HandPropL->AttachToComponent(M, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
		}
		if (FlashMesh && bFlashlightOn)
		{
			HandPropL->SetStaticMesh(FlashMesh);
			HandPropL->SetRelativeLocation(FVector(9.f, -2.f, 0.f));
			HandPropL->SetRelativeRotation(FRotator(0.f, 0.f, 0.f));
			HandPropL->SetRelativeScale3D(FVector(1.f));
			HandPropL->SetVisibility(true);
			HandPropL->SetOwnerNoSee(bFirstPerson);
		}
		else
		{
			HandPropL->SetVisibility(false);
		}
	}
	if (FPHandPropL)
	{
		if (FlashMesh && bFlashlightOn)
		{
			FPHandPropL->SetStaticMesh(FlashMesh);
			FPHandPropL->SetRelativeLocation(FVector(36.f, -20.f, -15.f));
			FPHandPropL->SetRelativeRotation(FRotator(3.f, 7.f, 0.f));
			FPHandPropL->SetRelativeScale3D(FVector(1.f));
			FPHandPropL->SetVisibility(bFirstPerson && !bOnLadder);
		}
		else
		{
			FPHandPropL->SetVisibility(false);
		}
	}
}

void APWRCharacter::PlayFlashlightClick()
{
	if (USoundBase* Sfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/PWRSite/Audio/SFX/sfx_flashlight_click.sfx_flashlight_click")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sfx, GetActorLocation(), GetCharSfxVol(this) * 0.85f);
		return;
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	constexpr int32 SR = 22050;
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->Duration = 0.06f;
	const int32 N = int32(SR * 0.06f);
	TArray<int16> Buf;
	Buf.SetNumUninitialized(N);
	for (int32 i = 0; i < N; ++i)
	{
		const float T = float(i) / float(SR);
		const float Env = FMath::Exp(-T * 115.f);
		const float S = (FMath::Sin(2.f * PI * 2400.f * T) * 0.55f + FMath::FRandRange(-0.45f, 0.45f)) * Env * 0.48f;
		Buf[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
	UGameplayStatics::PlaySoundAtLocation(this, Wave, GetActorLocation());
}

void APWRCharacter::SetFlashlight(bool bEnable, bool bPlaySound)
{
	bFlashlightOn = bEnable;
	if (Flashlight)
	{
		Flashlight->SetVisibility(bFlashlightOn);
	}
	UpdateHandPropVisual();
	if (!HasAuthority())
	{
		ServerSetFlashlight(bEnable);
	}
	if (bPlaySound)
	{
		PlayFlashlightClick();
	}
	if (IsLocallyControlled() && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, bFlashlightOn ? FColor(255, 245, 195) : FColor(165, 175, 190),
			bFlashlightOn ? TEXT("Flashlight: ON [T]") : TEXT("Flashlight: OFF [T]"));
	}
}

void APWRCharacter::ToggleFlashlight()
{
	if (IsHandcuffed() || bWearingPrisonClothes) return;
	SetFlashlight(!bFlashlightOn, true);
}

void APWRCharacter::OnToggleFlashlight()
{
	ToggleFlashlight();
}

void APWRCharacter::OnTogglePause()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
		{
			HUD->TogglePauseMenu();
		}
	}
}

void APWRCharacter::DismissMenusForTeleport()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
		{
			if (HUD->IsMenuOpen())
			{
				HUD->CloseMenu();
			}
		}
	}
}

void APWRCharacter::ReceiveVehicleHit(float ImpactSpeedCms, const FVector& Impulse, float RagdollDur, bool bShoveOnly)
{
	const float Mph = ImpactSpeedCms * 0.0223694f;
	const float Dmg = FMath::Clamp(Mph * 2.4f, 8.f, 85.f);
	PlayerHealth = FMath::Max(5.f, PlayerHealth - Dmg);
	HealthRegenDelay = 8.f;
	if (bOnLadder) ExitLadder(false);
	static const TCHAR* HurtLines[3] = { TEXT("Ugh — damn it!"), TEXT("Ah! Watch it!"), TEXT("Oof — that hurt.") };
	SpeakPlayerVariant(TEXT("p_hurt"), 3, HurtLines, 2.2f);
	if (bShoveOnly)
	{
		LaunchCharacter(Impulse, true, false);
	}
	else
	{
		PWRRagdoll(Impulse, FMath::Clamp(RagdollDur, 1.6f, 3.2f));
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
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type, bool bWhenPaused = false) {
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		A->bTriggerWhenPaused = bWhenPaused;
		return A;
	};
	IA_Move       = MakeAction(TEXT("PWR_Move"),       EInputActionValueType::Axis2D);
	IA_Look       = MakeAction(TEXT("PWR_Look"),       EInputActionValueType::Axis2D);
	IA_Jump       = MakeAction(TEXT("PWR_Jump"),       EInputActionValueType::Boolean);
	IA_Sprint     = MakeAction(TEXT("PWR_Sprint"),     EInputActionValueType::Boolean);
	IA_Crouch     = MakeAction(TEXT("PWR_Crouch"),     EInputActionValueType::Boolean);
	IA_Cam        = MakeAction(TEXT("PWR_Cam"),        EInputActionValueType::Boolean);
	IA_Interact   = MakeAction(TEXT("PWR_Interact"),   EInputActionValueType::Boolean);
	IA_Antagonize = MakeAction(TEXT("PWR_Antagonize"), EInputActionValueType::Boolean);
	IA_Melee      = MakeAction(TEXT("PWR_Melee"),      EInputActionValueType::Boolean);
	IA_Shove      = MakeAction(TEXT("PWR_Shove"),      EInputActionValueType::Boolean);
	IA_Flashlight = MakeAction(TEXT("PWR_Flashlight"), EInputActionValueType::Boolean);
	IA_Pause      = MakeAction(TEXT("PWR_Pause"),      EInputActionValueType::Boolean, true);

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

	IMC->MapKey(IA_Move, EKeys::W).Modifiers.Add(Swizzle());
	{
		FEnhancedActionKeyMapping& S = IMC->MapKey(IA_Move, EKeys::S);
		S.Modifiers.Add(Swizzle());
		S.Modifiers.Add(Negate(true, true));
	}
	IMC->MapKey(IA_Move, EKeys::D);
	IMC->MapKey(IA_Move, EKeys::A).Modifiers.Add(Negate(true, true));
	IMC->MapKey(IA_Move, EKeys::Gamepad_Left2D);

	IMC->MapKey(IA_Look, EKeys::Mouse2D).Modifiers.Add(Negate(false, true));
	IMC->MapKey(IA_Look, EKeys::Gamepad_Right2D).Modifiers.Add(Negate(false, true));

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
	IMC->MapKey(IA_Shove, EKeys::G);
	IMC->MapKey(IA_Flashlight, EKeys::T);
	IMC->MapKey(IA_Pause, EKeys::Escape);
	IMC->MapKey(IA_Pause, EKeys::Tab);
	IMC->MapKey(IA_Pause, EKeys::P);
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
	E->BindAction(IA_Move,       ETriggerEvent::Triggered, this, &APWRCharacter::OnMove);
	E->BindAction(IA_Look,       ETriggerEvent::Triggered, this, &APWRCharacter::OnLook);
	E->BindAction(IA_Jump,       ETriggerEvent::Started,   this, &APWRCharacter::OnJumpPressed);
	E->BindAction(IA_Jump,       ETriggerEvent::Completed, this, &APWRCharacter::OnJumpReleased);
	E->BindAction(IA_Sprint,     ETriggerEvent::Started,   this, &APWRCharacter::OnSprintOn);
	E->BindAction(IA_Sprint,     ETriggerEvent::Completed, this, &APWRCharacter::OnSprintOff);
	E->BindAction(IA_Crouch,     ETriggerEvent::Started,   this, &APWRCharacter::OnCrouchPressed);
	E->BindAction(IA_Cam,        ETriggerEvent::Started,   this, &APWRCharacter::OnToggleCamera);
	E->BindAction(IA_Interact,   ETriggerEvent::Started,   this, &APWRCharacter::OnInteract);
	E->BindAction(IA_Antagonize, ETriggerEvent::Started,   this, &APWRCharacter::OnAntagonize);
	E->BindAction(IA_Melee,      ETriggerEvent::Started,   this, &APWRCharacter::OnMelee);
	E->BindAction(IA_Shove,      ETriggerEvent::Started,   this, &APWRCharacter::OnShove);
	E->BindAction(IA_Flashlight, ETriggerEvent::Started,   this, &APWRCharacter::OnToggleFlashlight);
	E->BindAction(IA_Pause,      ETriggerEvent::Started,   this, &APWRCharacter::OnTogglePause);
}

void APWRCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->IsLocalController())
		{
			BuildInput();
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Sub->ClearAllMappings();
				Sub->AddMappingContext(IMC, 0);
			}
			if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
			{
				SetPlayerCallsign(GI->PlayerCallsign);
			}
		}
	}
}

void APWRCharacter::OnMove(const FInputActionValue& V)
{
	if (bMantling || !Controller || IsPassengerInVehicle()
		|| ArrestStage == EPWRArrestStage::Cuffing || ArrestStage == EPWRArrestStage::EscortFade)
	{
		return;
	}
	const FVector2D M = V.Get<FVector2D>();
	if (bOnLadder)
	{
		LadderInputVert = M.Y;
		return;
	}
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
	float Sens = 1.0f;
	bool bInvY = false;
	if (UWorld* W = GetWorld())
	{
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(W->GetGameInstance()))
		{
			Sens = FMath::Clamp(GI->MouseSensitivity, 0.25f, 2.5f);
			bInvY = GI->bInvertY;
		}
	}
	const float DX = L.X * Sens;
	const float DY = (bInvY ? -L.Y : L.Y) * Sens;
	AddControllerYawInput(DX);
	AddControllerPitchInput(DY);
	LookSwayX = FMath::Clamp(LookSwayX + DX * 0.45f, -4.5f, 4.5f);
	LookSwayY = FMath::Clamp(LookSwayY + DY * 0.35f, -3.5f, 3.5f);
}

void APWRCharacter::OnJumpPressed()
{
	if (IsPassengerInVehicle() || bArrested) return;
	bJumpHeld = true;
	if (bOnLadder)
	{
		ExitLadder(false);
		return;
	}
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
	if (bMantling || bFlying || bOnLadder)
	{
		return;
	}
	if (bIsCrouched) UnCrouch();
	else Crouch();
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
		Boom->SetRelativeLocation(FVector(12.f, 0.f, 66.f));
		GetMesh()->SetOwnerNoSee(true);
		GetCharacterMovement()->bOrientRotationToMovement = false;
		bUseControllerRotationYaw = !bOnLadder;
	}
	else
	{
		Boom->TargetArmLength = ThirdPersonArm;
		Boom->SocketOffset = FVector(0.f, 52.f, 22.f);
		Boom->bEnableCameraLag = true;
		Boom->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
		GetMesh()->SetOwnerNoSee(false);
		GetCharacterMovement()->bOrientRotationToMovement = !bOnLadder;
		bUseControllerRotationYaw = false;
	}
	// Sync owner visibility on all 3rd-person accessories & 1st-person view-model props
	if (Hat)           Hat->SetOwnerNoSee(bFirst);
	if (Hair)          Hair->SetOwnerNoSee(bFirst);
	if (SafetyGlasses) SafetyGlasses->SetOwnerNoSee(bFirst);
	if (Vest)          Vest->SetOwnerNoSee(bFirst);
	if (DutyBelt)      DutyBelt->SetOwnerNoSee(bFirst);
	if (ChestBadge)    ChestBadge->SetOwnerNoSee(bFirst);
	if (HandProp)      HandProp->SetOwnerNoSee(bFirst);
	if (HandPropL)     HandPropL->SetOwnerNoSee(bFirst);
	UpdateHandPropVisual();
	UpdateHandcuffsVisual();
}

// ------------------------------------------------------------------ climbable ladders (APWRLadder)

APWRLadder* APWRCharacter::FindReachableLadder() const
{
	if (!GetWorld() || bRagdoll || LadderCooldown > 0.f) return nullptr;
	const FVector MyLoc = GetActorLocation();
	APWRLadder* Best = nullptr;
	float BestD = 165.f;
	for (TActorIterator<APWRLadder> It(GetWorld()); It; ++It)
	{
		if (It->IsInClimbReach(MyLoc, 150.f))
		{
			const float D = FVector::Dist2D(MyLoc, It->GetActorLocation());
			if (D < BestD)
			{
				BestD = D;
				Best = *It;
			}
		}
	}
	return Best;
}

void APWRCharacter::StartLadderClimb(APWRLadder* Ladder)
{
	if (!Ladder || bOnLadder) return;
	bOnLadder = true;
	ActiveLadder = Ladder;
	LadderRungAccum = 0.f;
	LadderInputVert = 0.f;
	UnCrouch();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	GetCharacterMovement()->bOrientRotationToMovement = false;
	bUseControllerRotationYaw = false;

	// If boarding from upper platform, start just below the top lip so S climbs smoothly down
	const float TopZ = Ladder->GetTopZ();
	const float BotZ = Ladder->GetBottomZ();
	LadderClimbZ = FMath::Clamp(GetActorLocation().Z, BotZ + 94.f, TopZ + 12.f);
	if (GetActorLocation().Z - 92.f >= TopZ - 70.f)
	{
		LadderClimbZ = TopZ - 20.f;
	}
	SetActorLocation(Ladder->GetClimbLocationAtZ(LadderClimbZ), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(Ladder->GetClimbRotation());
	UpdateHandPropVisual();
	PlayFootstepSound(true);
}

void APWRCharacter::TickLadderClimb(float Dt)
{
	APWRLadder* Ladder = ActiveLadder.Get();
	if (!Ladder)
	{
		ExitLadder(false);
		return;
	}
	const float ClimbSpeed = bSprintHeld ? 245.f : 175.f;
	const float DeltaZ = LadderInputVert * ClimbSpeed * Dt;
	LadderClimbZ += DeltaZ;
	LadderRungAccum += FMath::Abs(DeltaZ);
	if (LadderRungAccum >= 30.f)
	{
		LadderRungAccum -= 30.f;
		PlayFootstepSound(true);
	}

	// Step cleanly off top onto platform/catwalk
	if (LadderInputVert > 0.1f && LadderClimbZ >= Ladder->GetTopZ() - 6.f)
	{
		ExitLadder(true);
		return;
	}
	// Step cleanly off bottom onto ground
	if (LadderInputVert < -0.1f && LadderClimbZ <= Ladder->GetBottomZ() + 96.f)
	{
		ExitLadder(false);
		return;
	}

	const FVector Target = Ladder->GetClimbLocationAtZ(LadderClimbZ);
	SetActorLocation(FMath::VInterpTo(GetActorLocation(), Target, Dt, 18.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Ladder->GetClimbRotation(), Dt, 14.f));

	// Subtle procedural rung-climbing shoulder sway on mannequin mesh
	if (USkeletalMeshComponent* M = GetMesh())
	{
		const float RungWave = FMath::Sin(LadderClimbZ * 0.105f);
		M->SetRelativeRotation(FRotator(RungWave * 3.5f, -90.f, RungWave * 2.2f));
	}
	LadderInputVert = 0.f;
}

void APWRCharacter::ExitLadder(bool bTopExit)
{
	APWRLadder* Ladder = ActiveLadder.Get();
	bOnLadder = false;
	ActiveLadder.Reset();
	LadderCooldown = 0.45f;
	LadderInputVert = 0.f;

	if (Ladder)
	{
		const FVector ExitLoc = bTopExit ? Ladder->GetTopExitLocation() : Ladder->GetBottomExitLocation();
		SetActorLocation(ExitLoc, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	}
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	GetCharacterMovement()->bOrientRotationToMovement = !bFirstPerson;
	bUseControllerRotationYaw = bFirstPerson;
	UpdateHandPropVisual();
}

// ------------------------------------------------------------------ realistic procedural movement & audio

void APWRCharacter::PlayFootstepSound(bool bMetalRung)
{
	const FVector FootLoc = GetActorLocation() - FVector(0.f, 0.f, 88.f);
	const float Vol = GetCharSfxVol(this) * (bSprintHeld ? 0.85f : (bIsCrouched ? 0.38f : 0.62f));
	FString SfxName;
	if (bMetalRung)
	{
		SfxName = FString::Printf(TEXT("step_ladder_%d"), FMath::RandHelper(3));
	}
	else
	{
		// Detect floor surface material / actor name to pick concrete, metal grating, or coastal dirt/gravel!
		const TCHAR* Surf = TEXT("concrete");
		if (UCharacterMovementComponent* Mv = GetCharacterMovement())
		{
			const FHitResult& Fl = Mv->CurrentFloor.HitResult;
			FString HitName;
			if (Fl.GetComponent()) HitName += Fl.GetComponent()->GetName();
			if (Fl.GetActor()) HitName += Fl.GetActor()->GetName();
			if (UMaterialInterface* Mat = Fl.GetComponent() ? Fl.GetComponent()->GetMaterial(0) : nullptr)
			{
				HitName += Mat->GetName();
			}
			if (HitName.Contains(TEXT("steel"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("metal"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("grate"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("catwalk"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("stair"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("elev"), ESearchCase::IgnoreCase))
			{
				Surf = TEXT("metal");
			}
			else if (HitName.Contains(TEXT("terrain"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("sand"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("dirt"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("grass"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("gravel"), ESearchCase::IgnoreCase)
				|| HitName.Contains(TEXT("beach"), ESearchCase::IgnoreCase))
			{
				Surf = TEXT("dirt");
			}
		}
		SfxName = FString::Printf(TEXT("step_%s_%d"), Surf, FMath::RandHelper(4));
	}
	const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/SFX/%s.%s"), *SfxName, *SfxName);
	if (USoundBase* StudioStep = LoadObject<USoundBase>(nullptr, *Path))
	{
		UGameplayStatics::PlaySoundAtLocation(this, StudioStep, FootLoc, Vol, FMath::FRandRange(0.95f, 1.05f));
		return;
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	constexpr int32 SR = 22050;
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->Duration = bMetalRung ? 0.11f : 0.085f;
	const int32 N = int32(SR * Wave->Duration);
	TArray<int16> Buf;
	Buf.SetNumUninitialized(N);
	const float PitchJitter = FMath::FRandRange(0.88f, 1.14f);
	float Lp = 0.f;
	for (int32 i = 0; i < N; ++i)
	{
		const float T = float(i) / float(SR);
		float S = 0.f;
		if (bMetalRung)
		{
			const float Env = FMath::Exp(-T * 36.f);
			S = (FMath::Sin(2.f * PI * 420.f * PitchJitter * T) * 0.45f
			   + FMath::Sin(2.f * PI * 1180.f * PitchJitter * T) * 0.25f
			   + FMath::FRandRange(-0.25f, 0.25f)) * Env * 0.42f;
		}
		else
		{
			const float Env = FMath::Exp(-T * 52.f);
			const float Raw = FMath::FRandRange(-1.f, 1.f);
			Lp += 0.18f * (Raw - Lp);
			S = (FMath::Sin(2.f * PI * 88.f * PitchJitter * T) * 0.55f + Lp * 0.65f) * Env * 0.30f;
		}
		Buf[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
	UGameplayStatics::PlaySoundAtLocation(this, Wave, GetActorLocation() - FVector(0.f, 0.f, 88.f));
}

void APWRCharacter::TickProceduralBodyMotion(float Dt)
{
	USkeletalMeshComponent* M = GetMesh();
	UCharacterMovementComponent* Mv = GetCharacterMovement();
	if (!M || !Mv || bOnLadder || bMantling || bRagdoll || IsPassengerInVehicle()) return;

	const FVector Vel = Mv->Velocity;
	const float Speed2D = Vel.Size2D();
	const float CurYaw = GetActorRotation().Yaw;
	const float YawRate = FMath::FindDeltaAngleDegrees(PrevActorYaw, CurYaw) / FMath::Max(Dt, 0.001f);
	PrevActorYaw = CurYaw;

	// Natural human locomotion weight: corner banking, forward sprint drive, braking lean-back, stride hip sway & idle breathing!
	const float SpeedAlpha = FMath::Clamp(Speed2D / SprintSpeed, 0.f, 1.f);
	const float TargetLean = FMath::Clamp(-YawRate * 0.030f * SpeedAlpha, -10.5f, 10.5f);
	const float Accel = (Speed2D - PrevForwardSpeed) / FMath::Max(Dt, 0.001f);
	PrevForwardSpeed = Speed2D;
	const float ArrestSlump = bArrested ? 8.5f : 0.f;
	const float TargetPitch = FMath::Clamp(SpeedAlpha * 5.6f + Accel * 0.0045f + ArrestSlump, -5.5f, 11.f);

	SmoothedLeanRoll   = FMath::FInterpTo(SmoothedLeanRoll,   TargetLean,  Dt, 7.5f);
	SmoothedAccelPitch = FMath::FInterpTo(SmoothedAccelPitch, TargetPitch, Dt, 6.5f);

	const float T = GetWorld()->GetTimeSeconds();
	const float IdleWeight = 1.f - SpeedAlpha * 0.85f;
	const float Breath = FMath::Sin(T * 1.9f) * IdleWeight;
	const float IdleSway = FMath::Sin(T * 0.85f) * 0.85f * IdleWeight;
	// Lateral shoulder/hip weight-shift synced to footstep stride phase!
	const float StrideSway = FMath::Sin(WalkBobPhase) * 2.2f * FMath::Clamp(Speed2D / WalkSpeed, 0.f, 1.25f);
	const float StrideBounceZ = FMath::Abs(FMath::Cos(WalkBobPhase)) * 2.2f * FMath::Clamp(Speed2D / SprintSpeed, 0.f, 1.f);

	// Mesh has -90 deg yaw: Mesh local Pitch rolls actor sideways, Mesh local Roll pitches actor forward/back!
	M->SetRelativeRotation(FRotator(SmoothedLeanRoll + StrideSway + IdleSway, -90.f, -SmoothedAccelPitch + Breath * 0.65f));
	M->SetRelativeLocation(FVector(0.f, 0.f, -96.f + StrideBounceZ));

	// Smooth crouch eye offset
	const float TargetBoomZ = bIsCrouched ? 38.f : (bFirstPerson ? 66.f : 64.f);
	const FVector CurBoom = Boom->GetRelativeLocation();
	Boom->SetRelativeLocation(FVector(CurBoom.X, CurBoom.Y, FMath::FInterpTo(CurBoom.Z, TargetBoomZ, Dt, 10.f)));

	// Ground stride footsteps + subtle 1st-person head-bob
	if (Mv->IsMovingOnGround() && Speed2D > 45.f)
	{
		const float StrideDist = bIsCrouched ? 105.f : (Speed2D > 480.f ? 155.f : 125.f);
		FootstepAccum += Speed2D * Dt;
		WalkBobPhase += (Speed2D / StrideDist) * PI * Dt;
		if (FootstepAccum >= StrideDist)
		{
			FootstepAccum -= StrideDist;
			PlayFootstepSound(false);
		}
	}
	else
	{
		FootstepAccum = FMath::Min(FootstepAccum, 45.f);
	}
}

void APWRCharacter::TickFirstPersonViewModel(float Dt)
{
	EquipRaiseAlpha = FMath::FInterpTo(EquipRaiseAlpha, 1.f, Dt, 9.f);
	LookSwayX = FMath::FInterpTo(LookSwayX, 0.f, Dt, 10.f);
	LookSwayY = FMath::FInterpTo(LookSwayY, 0.f, Dt, 10.f);
	if (!bFirstPerson) return;

	const float SpeedAlpha = FMath::Clamp(GetCharacterMovement()->Velocity.Size2D() / SprintSpeed, 0.f, 1.f);
	const float BobX = FMath::Cos(WalkBobPhase) * 1.15f * SpeedAlpha;
	const float BobZ = FMath::Abs(FMath::Sin(WalkBobPhase)) * 1.35f * SpeedAlpha;
	const float IdleBreath = FMath::Sin(GetWorld()->GetTimeSeconds() * 2.1f) * 0.28f;
	const float RaiseDrop = (1.f - EquipRaiseAlpha) * 14.f;

	if (FPHandPropR && FPHandPropR->IsVisible())
	{
		FPHandPropR->SetRelativeLocation(BaseFPRLoc + FVector(0.f, BobX - LookSwayX * 0.35f, -BobZ + IdleBreath - RaiseDrop + LookSwayY * 0.25f));
		FPHandPropR->SetRelativeRotation(BaseFPRRot + FRotator(LookSwayY * 1.2f - RaiseDrop * 1.8f, -LookSwayX * 1.4f, BobX * 1.5f));
	}
	if (FPHandPropL && FPHandPropL->IsVisible())
	{
		FPHandPropL->SetRelativeLocation(FVector(36.f, -20.f - BobX * 0.7f - LookSwayX * 0.3f, -15.f - BobZ * 0.8f + IdleBreath + LookSwayY * 0.25f));
		FPHandPropL->SetRelativeRotation(FRotator(3.f + LookSwayY * 1.0f, 7.f - LookSwayX * 1.2f, 0.f));
	}
}

// ------------------------------------------------------------------ vehicle / NPC / ladder interaction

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
	if (bOnLadder)
	{
		return TEXT("[W / S] Climb Ladder   |   [Space / E] Dismount");
	}
	if (APWRLadder* L = FindReachableLadder())
	{
		return FString::Printf(TEXT("[E] Climb %s"), *L->LadderLabel);
	}

	if (IsPassengerInVehicle())
	{
		return TEXT("[E] Exit Vehicle  |  [V] Camera");
	}
	const FVector MyLoc = GetActorLocation();

	// Check working Control Room Elevator hall call buttons & interior floor panel first
	for (TActorIterator<APWRElevator> It(GetWorld()); It; ++It)
	{
		const FString ElevPrompt = It->GetInteractPromptForPlayer(MyLoc);
		if (!ElevPrompt.IsEmpty())
		{
			return ElevPrompt;
		}
	}

	float BestD = 680.f;
	FString Prompt;

	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		if (It->bWrecked) continue;
		const bool bDriverOccupied = It->IsOccupied();
		if (bDriverOccupied && !It->HasFreePassengerSeat()) continue;
		const float Limit = It->IsMoving() ? 650.f : 480.f;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < Limit && D < BestD)
		{
			BestD = D;
			const FString Label = It->Kind.Equals(TEXT("cart"), ESearchCase::IgnoreCase) ? TEXT("UTILITY CART") : It->Kind.ToUpper();
			if (bDriverOccupied)
			{
				const int32 TotalSeats = 1 + It->GetMaxPassengers();
				const int32 UsedSeats = 1 + It->GetPassengerCount();
				Prompt = FString::Printf(TEXT("[E] Ride in %s (%d/%d)"), *Label, UsedSeats, TotalSeats);
			}
			else
			{
				Prompt = It->IsMoving()
					? FString::Printf(TEXT("[E] Hijack Moving %s"), *Label)
					: FString::Printf(TEXT("[E] Drive %s"), *Label);
			}
		}
	}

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

	UHierarchicalInstancedStaticMeshComponent* HComp = nullptr;
	int32 HIdx = INDEX_NONE; FTransform HXF; FString HColor, HKind;
	if (FindNearestHISMCar(GetWorld(), MyLoc, FMath::Min(BestD, 480.f), HComp, HIdx, HXF, HColor, HKind))
	{
		BestD = FVector::Dist(HXF.GetLocation(), MyLoc);
		Prompt = FString::Printf(TEXT("[E] Drive %s"), *HKind.ToUpper());
	}

	if (!Prompt.IsEmpty()) return Prompt;

	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->IsSeatedInCar() || It->IsRagdolling()) continue;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < 340.f)
		{
			return FString::Printf(TEXT("[E] Talk to %s (%s)   |   [Q] Antagonize   |   [F] Punch   |   [G] Shove"), *It->PersonName, *It->GetRoleTitle());
		}
	}
	return FString();
}

void APWRCharacter::OnInteract()
{
	if (bRagdoll) return;

	// While detained inside Holding Cell 01, [E] speaks / cooperates with the Detention Guard outside the bars!
	if (ArrestStage == EPWRArrestStage::InHoldingCell)
	{
		static const TCHAR* PlayerCoopLines[2] = {
			TEXT("Alright, alright, I'm cooperating — take it easy."),
			TEXT("Hey, I'm not fighting it. How long till you clear me?"),
		};
		SpeakPlayerVariant(TEXT("p_arrest_coop"), 2, PlayerCoopLines, 2.4f);

		const bool bFirstCoop = !bCooperatedWithGuard;
		if (bFirstCoop)
		{
			bCooperatedWithGuard = true;
			ArrestTimer = FMath::Max(3.6f, ArrestTimer - 6.0f);
		}
		TWeakObjectPtr<APWRCharacter> WeakSelf(this);
		TWeakObjectPtr<APWRNPC> WeakGuard(DetainingOfficer);
		FTimerHandle ReplyH;
		GetWorldTimerManager().SetTimer(ReplyH, [WeakSelf, WeakGuard, bFirstCoop]() {
			APWRCharacter* Self = WeakSelf.Get();
			if (!Self || Self->ArrestStage != EPWRArrestStage::InHoldingCell) return;
			static const TCHAR* CoopReplies[2] = {
				TEXT("Appreciate you cooperating. I'll expedite your clearance check with the lieutenant."),
				TEXT("Good call staying calm. Let me push your release form through early."),
			};
			static const TCHAR* WaitReplies[2] = {
				TEXT("Hang tight. As soon as this terminal clears your hold, I'll come unlock the door."),
				TEXT("Almost done verifying your badge — just a few more seconds."),
			};
			if (APWRNPC* G = WeakGuard.Get())
			{
				if (bFirstCoop) G->SpeakDetentionVoicedVariant(TEXT("arrest_coop"), 2, CoopReplies, Self, 5.8f, false);
				else            G->SpeakDetentionVoicedVariant(TEXT("arrest_wait"), 2, WaitReplies, Self, 5.0f, false);
			}
			else
			{
				const int32 Idx = FMath::RandHelper(2);
				const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m1_%s_%d.m1_%s_%d"),
					bFirstCoop ? TEXT("arrest_coop") : TEXT("arrest_wait"), Idx,
					bFirstCoop ? TEXT("arrest_coop") : TEXT("arrest_wait"), Idx);
				if (USoundWave* W = LoadObject<USoundWave>(nullptr, *Path))
					UGameplayStatics::PlaySound2D(Self, W, GetCharVoiceVol(Self));
				Self->SetOfficerSubtitle(TEXT("PLANT SECURITY OFFICER"), bFirstCoop ? CoopReplies[Idx] : WaitReplies[Idx], 5.5f);
			}
		}, 1.35f, false);
		return;
	}
	if (IsHandcuffed()) return;

	if (IsPassengerInVehicle())
	{
		if (!HasAuthority()) ServerRequestExitPassenger();
		else if (PassengerVehicle) PassengerVehicle->ExitPassenger(this);
		return;
	}

	if (bOnLadder)
	{
		ExitLadder(false);
		return;
	}
	if (APWRLadder* Ladder = FindReachableLadder())
	{
		StartLadderClimb(Ladder);
		return;
	}

	const FVector MyLoc = GetActorLocation();

	// Interact with working Control Room Elevator (call button or interior floor selector)
	for (TActorIterator<APWRElevator> It(GetWorld()); It; ++It)
	{
		if (It->HandlePlayerInteract(this))
		{
			return;
		}
	}

	APWRVehicle* BestCar = nullptr;
	float BestD = 680.f;
	for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
	{
		if (It->bWrecked) continue;
		if (It->IsOccupied() && !It->HasFreePassengerSeat()) continue;
		const float Limit = It->IsMoving() ? 650.f : 480.f;
		const float D = FVector::Dist(It->GetActorLocation(), MyLoc);
		if (D < Limit && D < BestD)
		{
			BestD = D;
			BestCar = *It;
		}
	}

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
			static const TCHAR* HijackCallouts[3] = {
				TEXT("Out of the car! Now!"),
				TEXT("Sorry, I need this — get out!"),
				TEXT("Move! Step out of the vehicle!"),
			};
			SpeakPlayerVariant(TEXT("p_hijack"), 3, HijackCallouts, 2.2f);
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
		if (!HasAuthority())
		{
			ServerRequestEnterVehicle(BestCar, BestCar->IsMoving());
		}
		else if (BestCar->IsOccupied()) BestCar->EnterAsPassenger(this);
		else if (BestCar->IsMoving())
		{
			static const TCHAR* HijackCallouts[3] = {
				TEXT("Out of the car! Now!"),
				TEXT("Sorry, I need this — get out!"),
				TEXT("Move! Step out of the vehicle!"),
			};
			SpeakPlayerVariant(TEXT("p_hijack"), 3, HijackCallouts, 2.2f);
			BestCar->Hijack(this);
		}
		else BestCar->Enter(this);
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
		// Natural 2-way human conversation: player speaks first in their chosen voice, then NPC responds cleanly!
		static const TCHAR* PlayerGreets[5] = {
			TEXT("Hey, how's the shift going?"),
			TEXT("Morning! Everything looking steady over here?"),
			TEXT("Hey there — staying busy today?"),
			TEXT("Quick question — how are things running on your end?"),
			TEXT("Hey, good seeing you. Quiet shift so far?"),
		};
		SpeakPlayerVariant(TEXT("p_greet"), 5, PlayerGreets, 2.0f);

		TWeakObjectPtr<APWRCharacter> WeakSelf(this);
		TWeakObjectPtr<APWRNPC> WeakNPC(Best);
		FTimerHandle TalkH;
		GetWorldTimerManager().SetTimer(TalkH, [WeakSelf, WeakNPC]() {
			APWRCharacter* Self = WeakSelf.Get();
			APWRNPC* Target = WeakNPC.Get();
			if (!Self || !Target || Target->IsRagdolling()) return;
			if (!Self->HasAuthority())
			{
				Self->ServerInteractNPC(Target, 0, FVector::ZeroVector);
			}
			const FString Line = Target->TalkToPlayer(Self);
			if (!Line.IsEmpty())
			{
				FString Spk, Msg;
				if (Line.Split(TEXT(": "), &Spk, &Msg))
				{
					Msg.TrimQuotesInline();
					Self->SetOfficerSubtitle(Spk, Msg, 5.2f);
				}
				else
				{
					Self->SetOfficerSubtitle(TEXT(""), Line, 5.2f);
				}
			}
		}, 1.05f, false);
	}
}

static void PlayPunchThud(AActor* Owner, const FVector& Loc)
{
	const FString Name = FString::Printf(TEXT("sfx_punch_thud_%d"), FMath::RandHelper(2));
	const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/SFX/%s.%s"), *Name, *Name);
	if (USoundBase* StudioPunch = LoadObject<USoundBase>(nullptr, *Path))
	{
		UGameplayStatics::PlaySoundAtLocation(Owner, StudioPunch, Loc, GetCharSfxVol(Owner));
		return;
	}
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
	if (bRagdoll || bOnLadder || !GetWorld()) return;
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
		static const TCHAR* Taunts[5] = {
			TEXT("Hey — get out of my way, pal."),
			TEXT("What are you looking at?"),
			TEXT("Seriously? Move it before I move you."),
			TEXT("You got a problem or something?"),
			TEXT("Nice hard hat, genius — now step aside."),
		};
		SpeakPlayerVariant(TEXT("p_taunt"), 5, Taunts, 2.2f);

		TWeakObjectPtr<APWRCharacter> WeakSelf(this);
		TWeakObjectPtr<APWRNPC> WeakNPC(Best);
		FTimerHandle AntagH;
		GetWorldTimerManager().SetTimer(AntagH, [WeakSelf, WeakNPC]() {
			APWRCharacter* Self = WeakSelf.Get();
			APWRNPC* Target = WeakNPC.Get();
			if (!Self || !Target || Target->IsRagdolling()) return;
			if (!Self->HasAuthority())
			{
				Self->ServerInteractNPC(Target, 1, FVector::ZeroVector);
			}
			const FString Reply = Target->AntagonizeByPlayer(Self);
			if (!Reply.IsEmpty())
			{
				FString Spk, Msg;
				if (Reply.Split(TEXT(": "), &Spk, &Msg))
				{
					Msg.TrimQuotesInline();
					Self->SetOfficerSubtitle(Spk, Msg, 5.0f);
				}
				else
				{
					Self->SetOfficerSubtitle(TEXT(""), Reply, 5.0f);
				}
			}
		}, 1.0f, false);
	}
}

void APWRCharacter::PlayActionAnim(const TCHAR* AssetPath, float Duration, float PlayRate, bool bLoop)
{
	USkeletalMeshComponent* M = GetMesh();
	if (!M || bRagdoll) return;
	if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, AssetPath))
	{
		M->PlayAnimation(Seq, bLoop);
		M->SetPlayRate(PlayRate);
		bPlayingActionAnim = true;
		ActionAnimTimer = Duration;
	}
	// Replicate punch/shove/hit-react animations to all multiplayer clients!
	if (IsLocallyControlled() && GetWorld() && GetWorld()->GetNetMode() != NM_Standalone)
	{
		if (HasAuthority()) MulticastPlayActionAnim(FString(AssetPath), Duration, PlayRate, bLoop);
		else ServerPlayActionAnim(FString(AssetPath), Duration, PlayRate, bLoop);
	}
}

void APWRCharacter::ServerPlayActionAnim_Implementation(const FString& AssetPath, float Duration, float PlayRate, bool bLoop)
{
	MulticastPlayActionAnim(AssetPath, Duration, PlayRate, bLoop);
}

void APWRCharacter::MulticastPlayActionAnim_Implementation(const FString& AssetPath, float Duration, float PlayRate, bool bLoop)
{
	if (IsLocallyControlled()) return; // Already played locally
	USkeletalMeshComponent* M = GetMesh();
	if (!M || bRagdoll) return;
	if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *AssetPath))
	{
		M->PlayAnimation(Seq, bLoop);
		M->SetPlayRate(PlayRate);
		bPlayingActionAnim = true;
		ActionAnimTimer = Duration;
	}
}

void APWRCharacter::ServerHitPlayer_Implementation(APWRCharacter* TargetPlayer, FVector Impulse, float Damage, bool bHeavyKnockdown)
{
	if (!TargetPlayer || TargetPlayer == this || TargetPlayer->IsPassengerInVehicle() || TargetPlayer->IsArrested()) return;
	if (FVector::Dist(TargetPlayer->GetActorLocation(), GetActorLocation()) > 360.f) return;
	TargetPlayer->ReceivePlayerMeleeHit(this, Impulse, Damage, bHeavyKnockdown);
}

void APWRCharacter::MulticastPlayHitEffect_Implementation(FVector HitLoc, bool bHeavy)
{
	PlayPunchThud(this, HitLoc);
}

void APWRCharacter::ReceivePlayerMeleeHit(APWRCharacter* Attacker, const FVector& Impulse, float Damage, bool bHeavyKnockdown)
{
	if (bRagdoll || IsPassengerInVehicle()) return;
	if (bOnLadder) ExitLadder(false);
	PlayerHealth = FMath::Max(10.f, PlayerHealth - Damage);
	HealthRegenDelay = 5.5f;
	MulticastPlayHitEffect(GetActorLocation(), bHeavyKnockdown);

	if (bHeavyKnockdown)
	{
		PWRRagdoll(Impulse * 1.15f, 2.4f);
	}
	else
	{
		LaunchCharacter(Impulse, true, true);
		const FString HitAnim = (FMath::FRand() < 0.5f)
			? TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_01.MM_HitReact_Front_Med_01")
			: TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_02.MM_HitReact_Front_Med_02");
		PlayActionAnim(*HitAnim, 0.48f, 1.15f, false);
		CameraPunchRecoil = 1.1f;
	}
}

void APWRCharacter::StopActionAnim()
{
	if (!bPlayingActionAnim) return;
	bPlayingActionAnim = false;
	ActionAnimTimer = 0.f;
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetPlayRate(1.f);
		if (UClass* Abp = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")))
		{
			M->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			M->SetAnimInstanceClass(Abp);
		}
	}
}

void APWRCharacter::OnMelee()
{
	// Inside Holding Cell 01, [F] / LMB rattles the steel cell bars & gets a spoken warning from the Detention Officer!
	if (ArrestStage == EPWRArrestStage::InHoldingCell && BarRattleCooldown <= 0.f)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
			{
				if (HUD->IsMenuOpen()) return;
			}
		}
		BarRattleCooldown = 3.5f;
		if (APWRHoldingCell* Cell = ActiveHoldingCell.Get())
		{
			Cell->PlayBarRattleSound();
		}
		static const TCHAR* Protests[2] = {
			TEXT("Come on, man — let me out of here already!"),
			TEXT("Hey! How much longer am I supposed to sit in this cell?!"),
		};
		SpeakPlayerVariant(TEXT("p_arrest_protest"), 2, Protests, 2.2f);

		TWeakObjectPtr<APWRCharacter> WeakSelf(this);
		TWeakObjectPtr<APWRNPC> WeakGuard(DetainingOfficer);
		FTimerHandle BarH;
		GetWorldTimerManager().SetTimer(BarH, [WeakSelf, WeakGuard]() {
			APWRCharacter* Self = WeakSelf.Get();
			if (!Self || Self->ArrestStage != EPWRArrestStage::InHoldingCell) return;
			static const TCHAR* BarReplies[2] = {
				TEXT("Hey! Back off the bars — knock it off while I finish your paperwork."),
				TEXT("Keep your hands off the gate unless you want extra time on that hold."),
			};
			if (APWRNPC* Guard = WeakGuard.Get())
			{
				Guard->SpeakDetentionVoicedVariant(TEXT("arrest_bars"), 2, BarReplies, Self, 5.0f, false);
			}
			else
			{
				const int32 Idx = FMath::RandHelper(2);
				const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m1_arrest_bars_%d.m1_arrest_bars_%d"), Idx, Idx);
				if (USoundWave* W = LoadObject<USoundWave>(nullptr, *Path))
					UGameplayStatics::PlaySound2D(Self, W, GetCharVoiceVol(Self));
				Self->SetOfficerSubtitle(TEXT("PLANT SECURITY OFFICER"), BarReplies[Idx], 5.0f);
			}
		}, 1.25f, false);
		return;
	}
	if (bRagdoll || bMantling || bOnLadder || bArrested || IsPassengerInVehicle() || MeleeCooldown > 0.f || !GetWorld()) return;
	// Ignore mouse clicks while Pause/Main Menu is open!
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
		{
			if (HUD->IsMenuOpen()) return;
		}
	}

	const bool bSprintHit = bSprintHeld && GetVelocity().Size2D() > 380.f;
	if (bSprintHit)
	{
		OnShove();
		return;
	}

	MeleeCooldown = 0.44f;
	static const TCHAR* ComboAnims[3] = {
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"),
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"),
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03.MM_Attack_03")
	};
	const int32 Step = PunchComboIdx % 3;
	PunchComboIdx = (PunchComboIdx + 1) % 3;
	PunchComboResetTimer = 1.35f;
	PlayActionAnim(ComboAnims[Step], 0.46f, 1.28f, false);
	CameraPunchRecoil = (Step == 2) ? 1.15f : 0.78f;

	const FVector Fwd = Controller ? FRotator(0, Controller->GetControlRotation().Yaw, 0).Vector() : GetActorForwardVector();
	SetActorRotation(FRotator(0, Fwd.Rotation().Yaw, 0));
	LaunchCharacter(Fwd * ((Step == 2) ? 260.f : 185.f) + FVector(0, 0, 35.f), false, false);

	const FVector MyLoc = GetActorLocation();
	APWRNPC* HitNPC = nullptr;
	float BestD = 215.f;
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
		const bool bHeavyHook = (Step == 2);
		const FVector Imp = Fwd * (bHeavyHook ? 430.f : 290.f) + FVector(0, 0, bHeavyHook ? 165.f : 105.f);
		if (!HasAuthority())
		{
			ServerInteractNPC(HitNPC, 2, Imp);
		}
		else
		{
			HitNPC->ReceiveMeleeHit(this, Imp, bHeavyHook ? 42.f : 28.f);
		}
		PlayPunchThud(this, HitNPC->GetActorLocation());
	}
	else
	{
		// Real Player-vs-Player melee contact!
		APWRCharacter* HitPlayer = nullptr;
		float BestPD = 225.f;
		for (TActorIterator<APWRCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == this || It->IsPassengerInVehicle() || It->IsRagdolling()) continue;
			const FVector To = It->GetActorLocation() - MyLoc;
			const float D = To.Size2D();
			if (D < BestPD && FMath::Abs(To.Z) < 130.f && FVector::DotProduct(To.GetSafeNormal2D(), Fwd) > 0.15f)
			{
				BestPD = D;
				HitPlayer = *It;
			}
		}
		if (HitPlayer)
		{
			const bool bHeavyHook = (Step == 2);
			const FVector Imp = Fwd * (bHeavyHook ? 460.f : 310.f) + FVector(0, 0, bHeavyHook ? 175.f : 115.f);
			if (!HasAuthority()) ServerHitPlayer(HitPlayer, Imp, bHeavyHook ? 22.f : 12.f, bHeavyHook);
			else HitPlayer->ReceivePlayerMeleeHit(this, Imp, bHeavyHook ? 22.f : 12.f, bHeavyHook);
		}
	}
}

void APWRCharacter::OnShove()
{
	if (bRagdoll || bMantling || bOnLadder || bArrested || IsPassengerInVehicle() || MeleeCooldown > 0.f || !GetWorld()) return;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
		{
			if (HUD->IsMenuOpen()) return;
		}
	}
	MeleeCooldown = 0.62f;
	PlayActionAnim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack.MM_ChargedAttack"), 0.58f, 1.35f, false);
	CameraPunchRecoil = 1.35f;

	const FVector Fwd = Controller ? FRotator(0, Controller->GetControlRotation().Yaw, 0).Vector() : GetActorForwardVector();
	SetActorRotation(FRotator(0, Fwd.Rotation().Yaw, 0));
	LaunchCharacter(Fwd * 310.f + FVector(0, 0, 50.f), false, false);

	const FVector MyLoc = GetActorLocation();
	bool bShovedSomething = false;
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->IsSeatedInCar()) continue;
		const FVector To = It->GetActorLocation() - MyLoc;
		const float D = To.Size2D();
		if (D < 235.f && FVector::DotProduct(To.GetSafeNormal2D(), Fwd) > 0.15f)
		{
			const FVector Imp = Fwd * 520.f + FVector(0, 0, 175.f);
			if (!HasAuthority()) ServerInteractNPC(*It, 2, Imp);
			else It->ReceiveMeleeHit(this, Imp, 36.f);
			PlayPunchThud(this, It->GetActorLocation());
			bShovedSomething = true;
		}
	}
	// Real Player-vs-Player shove / sprint-tackle contact!
	for (TActorIterator<APWRCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsPassengerInVehicle() || It->IsRagdolling()) continue;
		const FVector To = It->GetActorLocation() - MyLoc;
		const float D = To.Size2D();
		if (D < 245.f && FMath::Abs(To.Z) < 130.f && FVector::DotProduct(To.GetSafeNormal2D(), Fwd) > 0.10f)
		{
			const FVector Imp = Fwd * 540.f + FVector(0, 0, 185.f);
			if (!HasAuthority()) ServerHitPlayer(*It, Imp, 18.f, true);
			else It->ReceivePlayerMeleeHit(this, Imp, 18.f, true);
			bShovedSomething = true;
		}
	}
	if (!bShovedSomething)
	{
		// Allow physically shoving a nearby parked car/cart slightly!
		for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
		{
			if (FVector::Dist(It->GetActorLocation(), MyLoc) < 340.f)
			{
				PlayPunchThud(this, MyLoc + Fwd * 90.f);
				break;
			}
		}
	}
}

void APWRCharacter::ReceiveNPCMeleeHit(AActor* Attacker, const FVector& Impulse)
{
	if (bRagdoll) return;
	if (bOnLadder) ExitLadder(false);
	PlayPunchThud(this, GetActorLocation());
	static const TCHAR* HurtLines[3] = { TEXT("Ugh — damn it!"), TEXT("Ah! Watch it!"), TEXT("Oof — that hurt.") };
	SpeakPlayerVariant(TEXT("p_hurt"), 3, HurtLines, 2.0f);
	if (FMath::FRand() < 0.35f) PWRRagdoll(Impulse * 1.1f, 2.0f);
	else
	{
		LaunchCharacter(Impulse, true, false);
		PlayActionAnim(
			(FMath::FRand() < 0.5f)
				? TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_01.MM_HitReact_Front_Med_01")
				: TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_02.MM_HitReact_Front_Med_02"),
			0.48f, 1.15f, false);
		CameraPunchRecoil = 1.0f;
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor(255, 95, 75), TEXT("You got punched!"));
	}
}

void APWRCharacter::PWRRagdoll(FVector Impulse, float DurationSec)
{
	if (bRagdoll) return;
	if (bOnLadder) ExitLadder(false);
	bRagdoll = true;
	RagdollLeft = FMath::Clamp(DurationSec, 1.4f, 3.2f);

	// Clamp impulse & apply anatomical joint damping so falls look grounded and NEVER like rubber spaghetti!
	FVector SafeImp = Impulse;
	if (SafeImp.Size() > 520.f) SafeImp = SafeImp.GetSafeNormal() * 520.f;
	SafeImp.Z = FMath::Clamp(SafeImp.Z, -100.f, 200.f);

	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetAllBodiesSimulatePhysics(true);
		M->SetAllBodiesPhysicsBlendWeight(1.f);
		for (FBodyInstance* BI : M->Bodies)
		{
			if (!BI) continue;
			BI->LinearDamping = 2.5f;
			BI->AngularDamping = 8.5f;
			BI->UpdateDampingProperties();
		}
		for (FConstraintInstance* CI : M->Constraints)
		{
			if (!CI) continue;
			CI->SetAngularDriveMode(EAngularDriveMode::SLERP);
			CI->SetOrientationDriveSLERP(true);
			CI->SetAngularDriveParams(24.f, 5.0f, 340.f);
		}
		M->AddImpulse(SafeImp, NAME_None, true);
	}
}

static void PWRRecoverRagdoll(ACharacter* C)
{
	if (!C) return;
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
	if (!bWall) return false;

	const FVector Into = -Wall.ImpactNormal.GetSafeNormal2D();
	const FVector Probe = Wall.ImpactPoint + Into * (R + 10.f);
	const FVector Top0 = FVector(Probe.X, Probe.Y, Feet.Z + MaxClimbHeight + 40.f);
	const FVector Top1 = FVector(Probe.X, Probe.Y, Feet.Z + 10.f);
	FHitResult Up;
	if (!GetWorld()->LineTraceSingleByChannel(Up, Top0, Top1, ECC_Visibility, P) || Up.bStartPenetrating) return false;
	if (Up.ImpactNormal.Z < 0.6f) return false;
	const float H = Up.ImpactPoint.Z - Feet.Z;
	if (H < 45.f || H > MaxClimbHeight) return false;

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
	if (bMantling || bOnLadder || MantleCooldown > 0.f || GetCharacterMovement()->IsFlying()) return false;
	FVector Target, Face;
	float H;
	if (!FindLedge(Target, H, Face)) return false;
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
	if (A >= 1.f) EndMantle();
}

void APWRCharacter::EndMantle()
{
	bMantling = false;
	MantleCooldown = 0.25f;
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->bOrientRotationToMovement = !bFirstPerson;
}

void APWRCharacter::PlayHandcuffSound(bool bUnlocking)
{
	const TCHAR* Asset = bUnlocking
		? TEXT("/Game/PWRSite/Audio/SFX/sfx_cuff_unlock.sfx_cuff_unlock")
		: TEXT("/Game/PWRSite/Audio/SFX/sfx_cuff_lock.sfx_cuff_lock");
	if (USoundBase* Sfx = LoadObject<USoundBase>(nullptr, Asset))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sfx, GetActorLocation(), GetCharSfxVol(this));
		return;
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	constexpr int32 SR = 22050;
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->Duration = 0.36f;
	const int32 N = int32(SR * 0.36f);
	TArray<int16> Buf;
	Buf.SetNumUninitialized(N);
	for (int32 i = 0; i < N; ++i)
	{
		const float T = float(i) / float(SR);
		if (bUnlocking)
		{
			// Key turn click at 0.03s + shackle spring release snap at 0.14s
			const float E1 = (T >= 0.03f) ? FMath::Exp(-(T - 0.03f) * 58.f) : 0.f;
			const float E2 = (T >= 0.14f) ? FMath::Exp(-(T - 0.14f) * 42.f) : 0.f;
			const float S = (FMath::Sin(2.f * PI * 2600.f * T) * 0.40f + FMath::Sin(2.f * PI * 4800.f * T) * 0.35f + FMath::FRandRange(-0.18f, 0.18f)) * (E1 + E2 * 0.9f) * 0.65f;
			Buf[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
		}
		else
		{
			// Crisp double steel ratchet click at 0.02s, 0.12s, and 0.22s
			const float E1 = (T >= 0.02f) ? FMath::Exp(-(T - 0.02f) * 70.f) : 0.f;
			const float E2 = (T >= 0.12f) ? FMath::Exp(-(T - 0.12f) * 70.f) : 0.f;
			const float E3 = (T >= 0.22f) ? FMath::Exp(-(T - 0.22f) * 60.f) : 0.f;
			const float S = (FMath::Sin(2.f * PI * 3300.f * T) * 0.45f + FMath::Sin(2.f * PI * 5600.f * T) * 0.35f + FMath::FRandRange(-0.22f, 0.22f)) * (E1 + E2 + E3 * 0.85f) * 0.72f;
			Buf[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
		}
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
	UGameplayStatics::PlaySoundAtLocation(this, Wave, GetActorLocation());
}

void APWRCharacter::UpdateHandcuffsVisual()
{
	const bool bCuffed = IsHandcuffed();
	UStaticMesh* Cyl  = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* ChromeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_car_chrome.MI_car_chrome"));
	if (!ChromeMat) ChromeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel_galv.MI_steel_galv"));

	USkeletalMeshComponent* M = GetMesh();
	if (bCuffed && Cyl && Cube && M)
	{
		// 3rd-person wrist shackles on hand_l and hand_r sockets + steel chain bridge
		if (CuffRingL)
		{
			if (M->DoesSocketExist(TEXT("hand_l")))
				CuffRingL->AttachToComponent(M, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
			CuffRingL->SetStaticMesh(Cyl);
			if (ChromeMat) CuffRingL->SetMaterial(0, ChromeMat);
			CuffRingL->SetRelativeLocation(FVector(-6.f, 0.f, 0.f));
			CuffRingL->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
			CuffRingL->SetRelativeScale3D(FVector(0.115f, 0.115f, 0.055f));
			CuffRingL->SetVisibility(true);
			CuffRingL->SetOwnerNoSee(bFirstPerson);
		}
		if (CuffRingR)
		{
			if (M->DoesSocketExist(TEXT("hand_r")))
				CuffRingR->AttachToComponent(M, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
			CuffRingR->SetStaticMesh(Cyl);
			if (ChromeMat) CuffRingR->SetMaterial(0, ChromeMat);
			CuffRingR->SetRelativeLocation(FVector(-6.f, 0.f, 0.f));
			CuffRingR->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
			CuffRingR->SetRelativeScale3D(FVector(0.115f, 0.115f, 0.055f));
			CuffRingR->SetVisibility(true);
			CuffRingR->SetOwnerNoSee(bFirstPerson);
		}
		if (CuffChain)
		{
			CuffChain->SetStaticMesh(Cube);
			if (ChromeMat) CuffChain->SetMaterial(0, ChromeMat);
			CuffChain->SetVisibility(true);
			CuffChain->SetOwnerNoSee(bFirstPerson);
		}

		// 1st-person foreground cuffed wrists + linking steel chain (clearly visible when looking ahead/down!)
		if (FPCuffRingL && FPCuffRingR && FPCuffChain)
		{
			FPCuffRingL->SetStaticMesh(Cyl);
			FPCuffRingR->SetStaticMesh(Cyl);
			FPCuffChain->SetStaticMesh(Cube);
			if (ChromeMat)
			{
				FPCuffRingL->SetMaterial(0, ChromeMat);
				FPCuffRingR->SetMaterial(0, ChromeMat);
				FPCuffChain->SetMaterial(0, ChromeMat);
			}
			FPCuffRingL->SetRelativeScale3D(FVector(0.095f, 0.095f, 0.048f));
			FPCuffRingR->SetRelativeScale3D(FVector(0.095f, 0.095f, 0.048f));
			FPCuffChain->SetRelativeScale3D(FVector(0.022f, 0.16f, 0.022f));
			FPCuffRingL->SetRelativeRotation(FRotator(68.f, 18.f, 0.f));
			FPCuffRingR->SetRelativeRotation(FRotator(68.f, -18.f, 0.f));
			FPCuffChain->SetRelativeRotation(FRotator::ZeroRotator);
			FPCuffRingL->SetVisibility(bFirstPerson);
			FPCuffRingR->SetVisibility(bFirstPerson);
			FPCuffChain->SetVisibility(bFirstPerson);
		}

		// 1st-person Orange Prison Jumpsuit Sleeves right behind the chrome cuffs once booked into Cell 01!
		if (FPPrisonSleeveL && FPPrisonSleeveR)
		{
			UMaterialInterface* OrangeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_cloth_orange.MI_cloth_orange"));
			FPPrisonSleeveL->SetStaticMesh(Cyl);
			FPPrisonSleeveR->SetStaticMesh(Cyl);
			if (OrangeMat)
			{
				FPPrisonSleeveL->SetMaterial(0, OrangeMat);
				FPPrisonSleeveR->SetMaterial(0, OrangeMat);
			}
			FPPrisonSleeveL->SetRelativeScale3D(FVector(0.11f, 0.11f, 0.24f));
			FPPrisonSleeveR->SetRelativeScale3D(FVector(0.11f, 0.11f, 0.24f));
			FPPrisonSleeveL->SetRelativeRotation(FRotator(68.f, 18.f, 0.f));
			FPPrisonSleeveR->SetRelativeRotation(FRotator(68.f, -18.f, 0.f));
			const bool bShowSleeves = bFirstPerson && bWearingPrisonClothes;
			FPPrisonSleeveL->SetVisibility(bShowSleeves);
			FPPrisonSleeveR->SetVisibility(bShowSleeves);
		}
	}
	else
	{
		for (UStaticMeshComponent* C : { CuffRingL, CuffRingR, CuffChain, FPCuffRingL, FPCuffRingR, FPCuffChain, FPPrisonSleeveL, FPPrisonSleeveR })
		{
			if (C) C->SetVisibility(false);
		}
	}
}

void APWRCharacter::TickHandcuffs(float Dt)
{
	if (!IsHandcuffed()) return;

	// Dynamically bridge the 3rd-person steel chain between left & right cuffed wrists
	if (CuffRingL && CuffRingR && CuffChain && CuffChain->IsVisible())
	{
		const FVector PL = CuffRingL->GetComponentLocation();
		const FVector PR = CuffRingR->GetComponentLocation();
		const FVector Mid = (PL + PR) * 0.5f;
		const FVector Delta = PR - PL;
		const float Dist = FMath::Clamp(Delta.Size(), 8.f, 85.f);
		CuffChain->SetWorldLocation(Mid);
		CuffChain->SetWorldRotation(Delta.GetSafeNormal().Rotation());
		CuffChain->SetWorldScale3D(FVector(Dist / 100.f, 0.022f, 0.022f));
	}

	// Natural breathing & walking sway on the 1st-person foreground handcuffs & orange prison jumpsuit sleeves
	if (bFirstPerson && FPCuffRingL && FPCuffRingR && FPCuffChain)
	{
		const float T = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		const float Speed2D = GetVelocity().Size2D();
		const float MoveAlpha = FMath::Clamp(Speed2D / 180.f, 0.f, 1.f);
		const float BobZ = FMath::Sin(WalkBobPhase * 2.f) * 0.9f * MoveAlpha + FMath::Sin(T * 2.1f) * 0.35f;
		const float BobY = FMath::Cos(WalkBobPhase) * 1.1f * MoveAlpha - LookSwayX * 0.35f;
		const FVector Center(38.f, BobY, -19.5f + BobZ + LookSwayY * 0.25f);
		FPCuffRingL->SetRelativeLocation(Center + FVector(0.f, -8.5f, 0.f));
		FPCuffRingR->SetRelativeLocation(Center + FVector(0.f,  8.5f, 0.f));
		FPCuffChain->SetRelativeLocation(Center + FVector(0.f,  0.0f, -0.5f));
		if (FPPrisonSleeveL && FPPrisonSleeveR)
		{
			FPPrisonSleeveL->SetRelativeLocation(Center + FVector(-11.5f, -12.5f, -4.5f));
			FPPrisonSleeveR->SetRelativeLocation(Center + FVector(-11.5f,  12.5f, -4.5f));
		}
	}
}

float APWRCharacter::GetEscortFadeAlpha() const
{
	if (ArrestStage != EPWRArrestStage::EscortFade || ArrestStageTotal <= 0.f) return 0.f;
	const float Elapsed = FMath::Clamp(ArrestStageTotal - ArrestTimer, 0.f, ArrestStageTotal);
	const float Half = ArrestStageTotal * 0.5f;
	if (Elapsed <= Half)
	{
		return FMath::Clamp(Elapsed / FMath::Max(Half, 0.01f), 0.f, 1.f);
	}
	return FMath::Clamp(1.f - (Elapsed - Half) / FMath::Max(Half, 0.01f), 0.f, 1.f);
}

void APWRCharacter::SetOfficerSubtitle(const FString& Speaker, const FString& Text, float DurationSec)
{
	if (UWorld* W = GetWorld())
	{
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(W->GetGameInstance()))
		{
			if (!GI->bSubtitlesEnabled)
			{
				OfficerSubtitleTimer = 0.f;
				return;
			}
		}
	}
	OfficerSubtitleSpeaker = Speaker;
	OfficerSubtitleText = Text;
	OfficerSubtitleTimer = FMath::Max(1.5f, DurationSec);
}

void APWRCharacter::OnRep_ArrestState()
{
	ApplyPlayerLook();
	UpdateHandPropVisual();
	UpdateHandcuffsVisual();
}

void APWRCharacter::PWRArrestTest()
{
	if (!GetWorld()) return;
	APWRNPC* NearestSec = nullptr;
	float BestD = 1e9f;
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->JobRole == EPWRRole::SecurityOfficer)
		{
			const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (D < BestD) { BestD = D; NearestSec = *It; }
		}
	}
	TriggerArrest(NearestSec, TEXT("Security Detention Drill / Test"));
}

void APWRCharacter::TriggerArrest(APWRNPC* ArrestingOfficer, const FString& Reason)
{
	if (bArrested || !GetWorld()) return;
	bArrested = true;
	bWearingPrisonClothes = false;
	ArrestStage = EPWRArrestStage::Cuffing;
	ArrestStageTotal = 5.2f;
	ArrestTimer = ArrestStageTotal;
	ArrestReason = Reason.IsEmpty() ? TEXT("Plant Security Violation") : Reason;
	bCooperatedWithGuard = false;
	bEscortTransferred = false;
	bSeizedContraband = false;
	bGuardOrderedToUnlock = false;
	DetainingOfficer = ArrestingOfficer;
	if (ArrestingOfficer) APWRNPC::ClaimArrestLead(ArrestingOfficer);

	// Confiscate contraband & record exactly what was seized
	TArray<FString> Seized;
	if (EquippedItemMask & EPWRItem::Contraband)
	{
		Seized.Add(TEXT("Prohibited Device"));
		EquippedItemMask &= ~EPWRItem::Contraband;
		if (ActiveItemSlot == 6) ActiveItemSlot = 0;
		bSeizedContraband = true;
	}
	ConfiscatedSummary = Seized.Num() > 0
		? FString::Printf(TEXT("%s + Shift Gear (held at desk)"), *FString::Join(Seized, TEXT(", ")))
		: TEXT("Hard Hat, Vest & Shift Tools (held at desk)");
	APWRNPC::ClearSecurityAlert();

	// Turn off flashlight & stop player movement briefly while officer snaps handcuffs onto wrists right where caught
	if (bFlashlightOn) SetFlashlight(false, false);
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
	}
	if (bRagdoll)
	{
		bRagdoll = false;
		RagdollLeft = 0.f;
		if (USkeletalMeshComponent* M = GetMesh())
		{
			M->SetSimulatePhysics(false);
			M->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			M->SetRelativeLocation(FVector(0, 0, -96.f));
			M->SetRelativeRotation(FRotator(0, -90.f, 0));
		}
	}

	// Snap visible 3D handcuffs onto both wrists + holster tools + play metallic ratchet sound!
	UpdateHandPropVisual();
	UpdateHandcuffsVisual();
	PlayHandcuffSound(false);

	// Officer speaks REAL VOICED varied neural audio + HUD subtitle right next to the player during cuffing!
	static const TCHAR* CuffLines[3] = {
		TEXT("Plant Security! Hands behind your back. You're under arrest — cuffs are going on."),
		TEXT("Stop resisting! Put your hands behind your back — you're being detained by Plant Security."),
		TEXT("Alright, turn around slowly. Hands behind your back — handcuffs are going on right now."),
	};
	if (ArrestingOfficer)
	{
		const FVector ToPlayer = (GetActorLocation() - ArrestingOfficer->GetActorLocation()).GetSafeNormal2D();
		if (!ToPlayer.IsNearlyZero())
		{
			ArrestingOfficer->SetActorRotation(FRotator(0.f, ToPlayer.Rotation().Yaw, 0.f));
		}
		ArrestingOfficer->SpeakDetentionVoicedVariant(TEXT("arrest_cuff"), 3, CuffLines, this, 5.4f, true);
	}
	else
	{
		const int32 Idx = FMath::RandHelper(3);
		const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m1_arrest_cuff_%d.m1_arrest_cuff_%d"), Idx, Idx);
		if (USoundWave* W = LoadObject<USoundWave>(nullptr, *Path))
			UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
		SetOfficerSubtitle(TEXT("PLANT SECURITY OFFICER"), CuffLines[Idx], 5.4f);
	}

	// Broadcast to multiplayer chat if online
	if (APWRGameState* GS = GetWorld()->GetGameState<APWRGameState>())
	{
		if (GetWorld()->GetNetMode() != NM_Standalone)
		{
			const FString Name = PlayerCallsign.IsEmpty() ? TEXT("Operator") : PlayerCallsign;
			GS->MulticastChatMessage(TEXT("SECURITY"), TEXT("SEC"), FString::Printf(TEXT("%s was handcuffed and escorted to SAF Holding Cell 01 (%s)"), *Name, *ArrestReason), true);
		}
	}
}

void APWRCharacter::TickArrestSequence(float Dt)
{
	if (BarRattleCooldown > 0.f) BarRattleCooldown = FMath::Max(0.f, BarRattleCooldown - Dt);
	if (OfficerSubtitleTimer > 0.f) OfficerSubtitleTimer = FMath::Max(0.f, OfficerSubtitleTimer - Dt);

	if (ArrestStage == EPWRArrestStage::None) return;

	TickHandcuffs(Dt);
	ArrestTimer -= Dt;

	if (!HasAuthority()) return;

	if (ArrestStage == EPWRArrestStage::Cuffing)
	{
		if (ArrestTimer <= 0.f)
		{
			// Transition into smooth Escort & Booking Intake Fade to SAF Holding Cell 01
			ArrestStage = EPWRArrestStage::EscortFade;
			ArrestStageTotal = 4.2f;
			ArrestTimer = ArrestStageTotal;
			bEscortTransferred = false;

			static const TCHAR* EscortLines[3] = {
				TEXT("Move it. We're booking you into SAF Holding Cell One and logging your gear into property."),
				TEXT("Walk with me. We're taking you to SAF Detention to process your badge and personal gear."),
				TEXT("Keep moving straight ahead — we're logging your equipment at the Booking Desk and holding you in Cell One."),
			};
			if (APWRNPC* Guard = DetainingOfficer.Get())
			{
				Guard->SpeakDetentionVoicedVariant(TEXT("arrest_escort"), 3, EscortLines, this, 5.0f, true);
			}
			else
			{
				const int32 Idx = FMath::RandHelper(3);
				const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m1_arrest_escort_%d.m1_arrest_escort_%d"), Idx, Idx);
				if (USoundWave* W = LoadObject<USoundWave>(nullptr, *Path))
					UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
				SetOfficerSubtitle(TEXT("PLANT SECURITY OFFICER"), EscortLines[Idx], 5.0f);
			}
		}
	}
	else if (ArrestStage == EPWRArrestStage::EscortFade)
	{
		// At peak black fade (midpoint): change detainee into ORANGE PRISON CLOTHES, strip hard hat/vest/glasses/belt/badge/tools,
		// place player cleanly INSIDE Holding Cell 01, lock the steel barred door, and post the Security Officer outside the bars!
		if (!bEscortTransferred && ArrestTimer <= ArrestStageTotal * 0.5f)
		{
			bEscortTransferred = true;
			bWearingPrisonClothes = true;
			if (bFlashlightOn) SetFlashlight(false, false);
			ApplyPlayerLook();
			UpdateHandPropVisual();
			UpdateHandcuffsVisual();

			if (APWRHoldingCell* Cell = APWRHoldingCell::GetOrSpawn(GetWorld()))
			{
				ActiveHoldingCell = Cell;
				const FVector CellPos = Cell->GetCellInteriorSpawn();
				const FVector GuardPos = Cell->GetGuardPostLocation();
				SetActorLocation(CellPos, false, nullptr, ETeleportType::TeleportPhysics);
				// Face West (-X, Yaw 180) right toward the steel prison bars, Booking Desk property bin, and Security Officer!
				const FRotator FaceBars(0.f, 180.f, 0.f);
				SetActorRotation(FaceBars);
				if (Controller) Controller->SetControlRotation(FaceBars);
				Cell->SetCellLocked(true, true);

				// Ensure a Security Officer is posted right outside the cell bars watching the detainee!
				APWRNPC* Guard = DetainingOfficer.Get();
				if (!Guard)
				{
					float BestD = 1e9f;
					for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
					{
						if (It->JobRole == EPWRRole::SecurityOfficer)
						{
							const float D = FVector::Dist(It->GetActorLocation(), GuardPos);
							if (D < BestD) { BestD = D; Guard = *It; }
						}
					}
					DetainingOfficer = Guard;
				}
				if (Guard)
				{
					Guard->AssignDetentionGuard(this, GuardPos, 30.f, Cell->GetDeskWorkLocation(), Cell->GetDoorLockLocation());
				}
			}
		}
		if (ArrestTimer <= 0.f)
		{
			// Enter walkable InHoldingCell stage — RE-ENABLE MOVEMENT so player can walk freely around Cell 01 in their orange jumpsuit!
			ArrestStage = EPWRArrestStage::InHoldingCell;
			ArrestStageTotal = 22.0f;
			ArrestTimer = ArrestStageTotal;
			bGuardOrderedToUnlock = false;
			if (GetCharacterMovement())
			{
				GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				GetCharacterMovement()->MaxWalkSpeed = 175.f;
			}
			if (bSeizedContraband)
			{
				const FString CellLine = TEXT("Prohibited contraband has been confiscated and sealed into evidence. Stay behind those bars.");
				if (APWRNPC* Guard = DetainingOfficer.Get())
				{
					Guard->SpeakDetentionVoiced(TEXT("arrest_contraband"), CellLine, this, 7.2f, false);
				}
				else
				{
					if (USoundWave* W = LoadObject<USoundWave>(nullptr, TEXT("/Game/PWRSite/Audio/Voices/m1_arrest_contraband.m1_arrest_contraband")))
						UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
					SetOfficerSubtitle(TEXT("PLANT SECURITY OFFICER"), CellLine, 7.2f);
				}
			}
			else
			{
				static const TCHAR* CellInLines[2] = {
					TEXT("Inside the cell. Hard hat, vest, and tools are logged at the desk. Wait there while I run your badge at the terminal."),
					TEXT("Step inside Cell One. I'll be at the booking computer processing your hold — hang tight until clearance comes back."),
				};
				if (APWRNPC* Guard = DetainingOfficer.Get())
				{
					Guard->SpeakDetentionVoicedVariant(TEXT("arrest_cell_in"), 2, CellInLines, this, 7.2f, false);
				}
				else
				{
					const int32 Idx = FMath::RandHelper(2);
					const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m1_arrest_cell_in_%d.m1_arrest_cell_in_%d"), Idx, Idx);
					if (USoundWave* W = LoadObject<USoundWave>(nullptr, *Path))
						UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
					SetOfficerSubtitle(TEXT("PLANT SECURITY OFFICER"), CellInLines[Idx], 7.2f);
				}
			}
		}
	}
	else if (ArrestStage == EPWRArrestStage::InHoldingCell)
	{
		// Safety tether in case physics ever clips a player past the locked bars
		if (APWRHoldingCell* Cell = ActiveHoldingCell.Get())
		{
			if (Cell->IsCellLocked() && !Cell->IsPointInsideCell(GetActorLocation()))
			{
				SetActorLocation(Cell->GetCellInteriorSpawn(), false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
		// 3.2 seconds before release: officer finishes typing at Booking Computer, walks over to the cell door, and prepares to unlock it!
		if (!bGuardOrderedToUnlock && ArrestTimer <= 3.2f)
		{
			bGuardOrderedToUnlock = true;
			if (APWRNPC* Guard = DetainingOfficer.Get())
			{
				Guard->CommandGuardUnlockCell();
			}
		}
		if (ArrestTimer <= 0.f)
		{
			// Detention complete! Unlock handcuffs, return shift uniform & hard hat/gear, slide heavy steel cell door OPEN!
			bArrested = false;
			bWearingPrisonClothes = false;
			ArrestStage = EPWRArrestStage::Released;
			ArrestStageTotal = 6.5f;
			ArrestTimer = ArrestStageTotal;
			PlayerHealth = 100.f;
			ApplyPlayerLook();
			UpdateHandcuffsVisual();
			UpdateHandPropVisual();
			PlayHandcuffSound(true);

			if (GetCharacterMovement())
			{
				GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
			}
			if (APWRHoldingCell* Cell = ActiveHoldingCell.Get())
			{
				Cell->SetCellLocked(false, true);
			}
			static const TCHAR* ReleaseLines[3] = {
				TEXT("Hold timer is up. Cuffs are coming off, your uniform and shift gear are back, and Cell One is unlocked. Keep your nose clean on plant grounds."),
				TEXT("Clearance just came through. Unlocking Cell One now — your badge and tools are back on you. Don't make me bring you back here."),
				TEXT("You're cleared for release. Door's open, cuffs are off, and your shift equipment is returned. Follow site rules from here on out."),
			};
			if (APWRNPC* Guard = DetainingOfficer.Get())
			{
				Guard->SpeakDetentionVoicedVariant(TEXT("arrest_release"), 3, ReleaseLines, this, 8.2f, false);
				Guard->ReleaseDetentionGuard();
			}
			else
			{
				const int32 Idx = FMath::RandHelper(3);
				const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m1_arrest_release_%d.m1_arrest_release_%d"), Idx, Idx);
				if (USoundWave* W = LoadObject<USoundWave>(nullptr, *Path))
					UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
				SetOfficerSubtitle(TEXT("PLANT SECURITY OFFICER"), ReleaseLines[Idx], 8.2f);
			}
			DetainingOfficer.Reset();
		}
	}
	else if (ArrestStage == EPWRArrestStage::Released)
	{
		if (ArrestTimer <= 0.f)
		{
			ArrestStage = EPWRArrestStage::None;
			ArrestTimer = 0.f;
			ArrestStageTotal = 0.f;
			ActiveHoldingCell.Reset();
		}
	}
}

void APWRCharacter::Tick(float Dt)
{
	Super::Tick(Dt);

	if (ArrestStage != EPWRArrestStage::None || OfficerSubtitleTimer > 0.f || BarRattleCooldown > 0.f)
	{
		TickArrestSequence(Dt);
	}
	MantleCooldown = FMath::Max(0.f, MantleCooldown - Dt);
	MeleeCooldown  = FMath::Max(0.f, MeleeCooldown - Dt);
	LadderCooldown = FMath::Max(0.f, LadderCooldown - Dt);
	if (PunchComboResetTimer > 0.f)
	{
		PunchComboResetTimer -= Dt;
		if (PunchComboResetTimer <= 0.f) PunchComboIdx = 0;
	}
	if (bPlayingActionAnim)
	{
		ActionAnimTimer -= Dt;
		if (ActionAnimTimer <= 0.f) StopActionAnim();
	}
	if (CameraPunchRecoil > 0.f)
	{
		CameraPunchRecoil = FMath::Max(0.f, CameraPunchRecoil - Dt * 4.5f);
	}
	if (HealthRegenDelay > 0.f) HealthRegenDelay -= Dt;
	else if (HasAuthority() && PlayerHealth < 100.f) PlayerHealth = FMath::Min(100.f, PlayerHealth + 6.f * Dt);

	// Real physical body-to-body contact & shoulder-bump pushing between players on foot!
	if (HasAuthority() && !bRagdoll && !IsPassengerInVehicle() && !bOnLadder && !bArrested)
	{
		const FVector MyLoc = GetActorLocation();
		const FVector MyVel = GetVelocity();
		const float MySpd = MyVel.Size2D();
		for (TActorIterator<APWRCharacter> It(GetWorld()); It; ++It)
		{
			APWRCharacter* Other = *It;
			if (!Other || Other == this || Other->bRagdoll || Other->IsPassengerInVehicle() || Other->bOnLadder) continue;
			const FVector Delta = Other->GetActorLocation() - MyLoc;
			if (FMath::Abs(Delta.Z) > 120.f) continue;
			const float Dist2D = Delta.Size2D();
			if (Dist2D > 1.f && Dist2D < 82.f)
			{
				const FVector PushDir = FVector(Delta.X, Delta.Y, 0.f) / Dist2D;
				const float Overlap = (82.f - Dist2D) / 82.f;
				const float SprintBump = (MySpd > 480.f && FVector::DotProduct(MyVel.GetSafeNormal2D(), PushDir) > 0.5f) ? 340.f : 0.f;
				Other->LaunchCharacter(PushDir * (Overlap * 180.f + SprintBump) + FVector(0.f, 0.f, SprintBump > 0.f ? 60.f : 0.f), false, false);
				LaunchCharacter(-PushDir * (Overlap * 95.f), false, false);
			}
		}
	}

	const bool bLocal = IsLocallyControlled();

	// Billboard floating multiplayer nameplate toward local player's camera for remote crew members!
	if (OverheadNameTag)
	{
		if (bLocal)
		{
			OverheadNameTag->SetVisibility(false);
		}
		else if (APlayerCameraManager* CM = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FVector CamLoc = CM->GetCameraLocation();
			const FVector TagLoc = OverheadNameTag->GetComponentLocation();
			const float CamDist = FVector::Dist(CamLoc, GetActorLocation());
			const bool bShow = (CamDist < 3800.f) && !IsHidden();
			OverheadNameTag->SetVisibility(bShow);
			if (bShow)
			{
				FVector ToCam = CamLoc - TagLoc;
				ToCam.Z = 0.f;
				if (!ToCam.IsNearlyZero()) OverheadNameTag->SetWorldRotation(ToCam.Rotation());
			}
		}
	}

	// Keys 1-6 (equip tools) + Enter (open Station Radio chat) — strictly for local player!
	if (bLocal)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD());
			const bool bTypingOrMenu = HUD && (HUD->IsMenuOpen() || HUD->IsChatInputOpen());
			if (!bTypingOrMenu)
			{
				if (PC->WasInputKeyJustPressed(EKeys::One))   SelectOrToggleSlot(1);
				if (PC->WasInputKeyJustPressed(EKeys::Two))   SelectOrToggleSlot(2);
				if (PC->WasInputKeyJustPressed(EKeys::Three)) SelectOrToggleSlot(3);
				if (PC->WasInputKeyJustPressed(EKeys::Four))  SelectOrToggleSlot(4);
				if (PC->WasInputKeyJustPressed(EKeys::Five))  SelectOrToggleSlot(5);
				if (PC->WasInputKeyJustPressed(EKeys::Six))   SelectOrToggleSlot(6);
				if (HUD && PC->WasInputKeyJustPressed(EKeys::Enter))
				{
					HUD->OpenChatInput();
				}
			}
		}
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
	if (bOnLadder)
	{
		if (bLocal || HasAuthority()) TickLadderClimb(Dt);
		return;
	}
	if (bMantling)
	{
		if (bLocal || HasAuthority()) TickMantle(Dt);
		return;
	}

	if (bLocal)
	{
		UCharacterMovementComponent* Mv = GetCharacterMovement();
		const bool bMovingIn = !GetLastMovementInputVector().IsNearlyZero();
		const bool bWantSprint = bSprintHeld && bMovingIn && !bIsCrouched && !bFlying && !IsHandcuffed();
		float Goal = IsHandcuffed() ? 175.f : (bIsCrouched ? CrouchSpeed : (bWantSprint ? SprintSpeed : WalkSpeed));
		if (bFlying)
		{
			Goal = bSprintHeld ? 9000.f : 3500.f;
			Mv->MaxFlySpeed = Goal;
		}
		Mv->MaxWalkSpeed = FMath::FInterpTo(Mv->MaxWalkSpeed, Goal, Dt, 6.f);

		TargetFov = bWantSprint && Mv->Velocity.Size2D() > WalkSpeed + 50.f ? 98.f : 90.f;
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFov, Dt, 5.f));

		if (!bFlying && Mv->IsFalling() && bJumpHeld && MantleCooldown <= 0.f)
		{
			TryMantle();
		}
	}

	// Anti-fall-through safety net while World Partition streams distant ground collision after a teleport!
	if (TeleportFloorSafetyTimer > 0.f && !bFlying && !bRagdoll && !IsPassengerInVehicle())
	{
		TeleportFloorSafetyTimer = FMath::Max(0.f, TeleportFloorSafetyTimer - Dt);
		const FVector CurLoc = GetActorLocation();
		FHitResult GroundHit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRTeleSafe), false, this);
		if (GetWorld() && GetWorld()->LineTraceSingleByChannel(GroundHit, CurLoc + FVector(0.f, 0.f, 260.f), CurLoc - FVector(0.f, 0.f, 600.f), ECC_WorldStatic, Q))
		{
			TeleportSafeZ = FMath::Max(TeleportSafeZ, GroundHit.ImpactPoint.Z + 96.f);
			if (CurLoc.Z < GroundHit.ImpactPoint.Z + 86.f)
			{
				SetActorLocation(FVector(CurLoc.X, CurLoc.Y, GroundHit.ImpactPoint.Z + 98.f), false, nullptr, ETeleportType::TeleportPhysics);
				if (GetCharacterMovement()) GetCharacterMovement()->Velocity.Z = FMath::Max(0.f, GetCharacterMovement()->Velocity.Z);
			}
			// Solid ground exists directly underfoot — finish safety hold early once standing
			if (GetCharacterMovement() && !GetCharacterMovement()->IsFalling())
			{
				TeleportFloorSafetyTimer = 0.f;
			}
		}
		else if (CurLoc.Z < TeleportSafeZ - 12.f)
		{
			// Collision tile not yet streamed in — hold player gently at safe ground plane instead of falling into void!
			SetActorLocation(FVector(CurLoc.X, CurLoc.Y, TeleportSafeZ), false, nullptr, ETeleportType::TeleportPhysics);
			if (GetCharacterMovement())
			{
				GetCharacterMovement()->Velocity.Z = 0.f;
			}
		}
	}

	TickProceduralBodyMotion(Dt);
	if (bLocal)
	{
		TickFirstPersonViewModel(Dt);
		TickIndustrialAmbience(Dt);
		TickRestrictedZones(Dt);
		TickGeigerCounter(Dt);
	}
}

bool APWRCharacter::IsGeigerActive() const
{
	return (ActiveItemSlot == 4) && ((EquippedItemMask & EPWRItem::Geiger) != 0);
}

void APWRCharacter::PlayGeigerClick(float Intensity01)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	if (!Wave) return;
	constexpr int32 SR = 22050;
	constexpr int32 N = 64; // ~2.9 ms crisp GM-tube impulse snap
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->Duration = float(N) / float(SR);
	Wave->bLooping = false;
	Wave->SoundGroup = SOUNDGROUP_Effects;

	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(N);
	const float Freq = FMath::FRandRange(2800.f, 3900.f);
	const float Amp = FMath::Lerp(0.45f, 0.78f, FMath::Clamp(Intensity01, 0.f, 1.f));
	for (int32 i = 0; i < N; ++i)
	{
		const float t = float(i) / float(SR);
		const float Env = FMath::Exp(-t * 1400.f);
		const float Imp = (i < 4) ? 1.0f : 0.f;
		const float S = (Imp * 0.65f + FMath::Sin(2.f * PI * Freq * t) * 0.55f + FMath::FRandRange(-0.25f, 0.25f)) * Env * Amp;
		Pcm[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	UGameplayStatics::PlaySound2D(this, Wave, 0.65f, FMath::FRandRange(0.95f, 1.06f));
}

void APWRCharacter::TickGeigerCounter(float Dt)
{
	if (IsHidden()) return;
	// Compute authentic SONGS site dose rate (mrem/hr) in Blender-frame metres:
	// Xm = +east toward Pacific, Ym = -Loc.Y/100 (+south toward Unit 3), Zm = Loc.Z/100 (grade = 10 m)
	const FVector Loc = GetActorLocation();
	const float Xm = Loc.X * 0.01f;
	const float Ym = -Loc.Y * 0.01f;
	const float Zm = Loc.Z * 0.01f;

	float Dose = 0.015f; // Natural California coastal background (~15 urem/hr)
	FString Zone = TEXT("NATURAL BACKGROUND");

	// 1) Unit 2 (-20, -65.88) & Unit 3 (-20, +65.88) Containment Buildings
	for (int32 u = 0; u < 2; ++u)
	{
		const float Cy = (u == 0) ? -65.88f : 65.88f;
		const float R = FVector2D(Xm - (-20.f), Ym - Cy).Size();
		if (R < 22.8f && Zm > 8.5f && Zm < 56.f)
		{
			const float DzCav = FMath::Abs(Zm - 24.f);
			if (R < 6.5f)
			{
				const float D = FMath::Lerp(85.f, 22.f, FMath::Clamp(DzCav / 14.f, 0.f, 1.f));
				if (D > Dose) { Dose = D; Zone = (u == 0) ? TEXT("U2 PRIMARY SHIELD — HIGH RAD") : TEXT("U3 PRIMARY SHIELD — HIGH RAD"); }
			}
			else if (R < 16.5f)
			{
				const float D = FMath::Lerp(14.f, 2.8f, FMath::Clamp((R - 6.5f) / 10.f, 0.f, 1.f));
				if (D > Dose) { Dose = D; Zone = (u == 0) ? TEXT("U2 CONTAINMENT — RAD AREA") : TEXT("U3 CONTAINMENT — RAD AREA"); }
			}
			else
			{
				const float D = 1.6f;
				if (D > Dose) { Dose = D; Zone = (u == 0) ? TEXT("U2 CONTAINMENT ANNULUS") : TEXT("U3 CONTAINMENT ANNULUS"); }
			}
		}
	}

	// 2) Unit 2 & Unit 3 Spent Fuel Pools (27, +-109.88)
	for (int32 u = 0; u < 2; ++u)
	{
		const float Fy = (u == 0) ? -109.88f : 109.88f;
		const float Dx = FMath::Abs(Xm - 27.f);
		const float Dy = FMath::Abs(Ym - Fy);
		if (Dx < 22.f && Dy < 15.f && Zm > 9.f && Zm < 38.f)
		{
			if (Dx < 8.f && Dy < 6.f && Zm > 21.f)
			{
				const float D = 18.5f;
				if (D > Dose) { Dose = D; Zone = TEXT("SPENT FUEL POOL — HIGH RAD"); }
			}
			else
			{
				const float D = 3.2f;
				if (D > Dose) { Dose = D; Zone = TEXT("FUEL BLDG — RCA DECK"); }
			}
		}
	}

	// 3) Radwaste & Hot Machine Shop (24, 0, Z=10..27)
	if (FMath::Abs(Xm - 24.f) < 21.f && FMath::Abs(Ym) < 14.5f && Zm > 9.f && Zm < 27.f)
	{
		const float D = 4.2f;
		if (D > Dose) { Dose = D; Zone = TEXT("RADWASTE BLDG — RCA"); }
	}

	// 4) ISFSI Dry Cask Storage Pad (-3, -314)
	if (FMath::Abs(Xm - (-3.f)) < 50.f && FMath::Abs(Ym - (-314.f)) < 22.f)
	{
		const float D = 1.35f;
		if (D > Dose) { Dose = D; Zone = TEXT("ISFSI DRY CASK PAD — RCA"); }
	}

	// Natural stochastic fluctuation (+/- 6%)
	const float Jitter = 1.f + FMath::Sin(GetWorld()->GetTimeSeconds() * 3.7f) * 0.04f;
	CurrentDoseRateMremHr = FMath::FInterpTo(CurrentDoseRateMremHr, Dose * Jitter, Dt, 5.f);
	CurrentRadZoneName = Zone;

	// Synthesize realistic Poisson-random GM-tube clicks when holding [5] Geiger
	if (!IsGeigerActive())
	{
		GeigerNextClickSec = 0.25f;
		return;
	}
	GeigerNextClickSec -= Dt;
	if (GeigerNextClickSec <= 0.f)
	{
		// Map 0.015 mrem/hr -> ~0.7 CPS, 1 mrem/hr -> ~7 CPS, 20+ mrem/hr -> ~34 CPS
		const float Cps = FMath::Clamp(0.65f + 5.8f * FMath::Pow(FMath::Max(CurrentDoseRateMremHr, 0.01f), 0.52f), 0.5f, 38.f);
		const float U = FMath::Clamp(FMath::FRand(), 0.02f, 0.99f);
		GeigerNextClickSec = FMath::Clamp(-FMath::Loge(U) / Cps, 0.022f, 2.6f);
		const float Intensity = FMath::Clamp(FMath::LogX(10.f, FMath::Max(CurrentDoseRateMremHr, 0.01f) * 100.f) / 4.f, 0.f, 1.f);
		PlayGeigerClick(Intensity);
	}
}

void APWRCharacter::TickIndustrialAmbience(float Dt)
{
	// Skip procedural ambience in headless/commandlet or paused worlds
	if (!GetWorld() || GetWorld()->IsPaused()) return;
	if (!AmbienceWave)
	{
		AmbienceWave = NewObject<USoundWaveProcedural>(this);
		if (!AmbienceWave) return;
		AmbienceWave->SetSampleRate(22050);
		AmbienceWave->NumChannels = 1;
		AmbienceWave->Duration = INDEFINITELY_LOOPING_DURATION;
		AmbienceWave->SoundGroup = SOUNDGROUP_Default;
		AmbienceWave->bLooping = false;
	}
	if (!AmbienceAudio)
	{
		AmbienceAudio = UGameplayStatics::SpawnSound2D(this, AmbienceWave, 0.34f * GetCharAmbientVol(this), 1.f, 0.f, nullptr, false, false);
		if (AmbienceAudio) AmbienceAudio->Play();
	}
	if (!AmbienceAudio || !AmbienceWave) return;
	if (!AmbienceAudio->IsPlaying()) AmbienceAudio->Play();
	AmbienceAudio->SetVolumeMultiplier(0.34f * GetCharAmbientVol(this));

	// Silence discrete World Partition Snd_I5_* ambient actors once so I-5 highway sound NEVER cuts off across tile borders!
	if (!bSilencedWorldPartitionHighwaySounds)
	{
		bSilencedWorldPartitionHighwaySounds = true;
		for (TActorIterator<AAmbientSound> It(GetWorld()); It; ++It)
		{
			FString AN = It->GetName();
#if WITH_EDITOR
			if (!It->GetActorLabel().IsEmpty()) AN += TEXT(" ") + It->GetActorLabel();
#endif
			UAudioComponent* AC = It->GetAudioComponent();
			if (AC && AC->Sound) AN += TEXT(" ") + AC->Sound->GetName();
			if (AN.Contains(TEXT("Snd_I5"), ESearchCase::IgnoreCase) ||
			    AN.Contains(TEXT("traffic"), ESearchCase::IgnoreCase) ||
			    AN.Contains(TEXT("highway"), ESearchCase::IgnoreCase))
			{
				if (AC)
				{
					AC->Stop();
					AC->SetVolumeMultiplier(0.f);
				}
			}
		}
	}

	// Listener location in Blender-frame metres
	const FVector Loc = GetActorLocation();
	const float Xm = Loc.X * 0.01f;
	const float Ym = -Loc.Y * 0.01f;
	const float Zm = Loc.Z * 0.01f;

	// Smooth continuous I-5 San Diego Freeway traffic roar (Xm ≈ -290m, smooth distance rolloff + indoor damping!)
	{
		const float DistFromI5 = FMath::Abs(Xm - (-290.f));
		const float RawI5 = FMath::Clamp(1.f - FMath::Max(0.f, DistFromI5 - 35.f) / 365.f, 0.f, 1.f);
		const bool bInsideHeavyBldg = (ZoneMCR > 0.4f || ZoneContainment > 0.4f || ZoneTurbine > 0.55f);
		const float TargetI5 = RawI5 * RawI5 * (bInsideHeavyBldg ? 0.14f : 0.72f) * GetCharAmbientVol(this);
		HighwaySmoothVol = FMath::FInterpTo(HighwaySmoothVol, TargetI5, Dt, 2.2f);

		if (HighwaySmoothVol > 0.008f)
		{
			if (!HighwayAudio)
			{
				if (USoundBase* TrafficLoop = LoadObject<USoundBase>(nullptr, TEXT("/Game/PWRSite/Audio/pwr_traffic.pwr_traffic")))
				{
					HighwayAudio = UGameplayStatics::SpawnSound2D(this, TrafficLoop, HighwaySmoothVol, 1.f, 0.f, nullptr, false, false);
					if (HighwayAudio) HighwayAudio->Play();
				}
			}
			if (HighwayAudio)
			{
				if (!HighwayAudio->IsPlaying()) HighwayAudio->Play();
				HighwayAudio->SetVolumeMultiplier(HighwaySmoothVol);
			}
		}
		else if (HighwayAudio && HighwayAudio->IsPlaying())
		{
			HighwayAudio->SetVolumeMultiplier(0.f);
		}
	}

	// Compute target spatial zone weights
	float WTurb = 0.f, WSw = 0.f, WMcr = 0.f, WCont = 0.f, WOcean = 0.f, WBreeze = 0.32f;

	// Turbine Halls (HX=73, DY=+-65.88, len 122 along Y -> |Ym| in [6..126], Xm in [50..96])
	if (Xm > 49.f && Xm < 97.f && FMath::Abs(Ym) > 6.f && FMath::Abs(Ym) < 128.f && Zm > 8.5f && Zm < 46.f)
	{
		WTurb = 1.0f; WBreeze = 0.05f;
	}
	else if (Xm > 35.f && Xm < 110.f && FMath::Abs(Ym) < 138.f)
	{
		WTurb = 0.22f; // exterior turbine building wall rumble
	}

	// 230 kV Switchyard (-166..-96, |Ym| < 154) & Central GSU Bay (52..94, |Ym| < 14)
	if ((Xm > -168.f && Xm < -94.f && FMath::Abs(Ym) < 156.f) || (Xm > 50.f && Xm < 96.f && FMath::Abs(Ym) < 15.f))
	{
		WSw = 1.0f;
	}

	// Main Control Room (Level 2 Control Bldg: Xm in [-48..-7], |Ym| < 18, Zm in [20..26])
	if (Xm > -48.f && Xm < -7.f && FMath::Abs(Ym) < 18.f && Zm > 19.5f && Zm < 26.5f)
	{
		WMcr = 1.0f; WBreeze = 0.f; WTurb = 0.f; WOcean = 0.f;
	}

	// Unit 2 & Unit 3 Containments
	const float Rc2 = FVector2D(Xm + 20.f, Ym + 65.88f).Size();
	const float Rc3 = FVector2D(Xm + 20.f, Ym - 65.88f).Size();
	if (FMath::Min(Rc2, Rc3) < 23.0f && Zm > 8.5f && Zm < 56.f)
	{
		WCont = 1.0f; WBreeze = 0.f; WOcean = 0.f;
	}

	// Pacific Ocean surf near seawall & beach (Xm > 70, exterior)
	if (WMcr < 0.5f && WCont < 0.5f && WTurb < 0.7f)
	{
		WOcean = FMath::Clamp((Xm - 55.f) / 60.f, 0.f, 1.f);
	}

	ZoneTurbine     = FMath::FInterpTo(ZoneTurbine,     WTurb,   Dt, 2.2f);
	ZoneSwitchyard  = FMath::FInterpTo(ZoneSwitchyard,  WSw,     Dt, 2.5f);
	ZoneMCR         = FMath::FInterpTo(ZoneMCR,         WMcr,    Dt, 3.0f);
	ZoneContainment = FMath::FInterpTo(ZoneContainment, WCont,   Dt, 2.5f);
	ZoneOcean       = FMath::FInterpTo(ZoneOcean,       WOcean,  Dt, 1.8f);
	ZoneBreeze      = FMath::FInterpTo(ZoneBreeze,      WBreeze, Dt, 2.0f);

	// Top up procedural PCM stream whenever buffer falls below ~220 ms (9700 bytes at 22050 Hz mono 16-bit)
	constexpr int32 SR = 22050;
	if (AmbienceWave->GetAvailableAudioByteCount() > 9700) return;

	constexpr int32 N = 1764; // 80 ms chunk
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(N);
	const double dP60   = (2.0 * PI * 60.0) / double(SR);
	const double dP48   = (2.0 * PI * 48.0) / double(SR);
	const double dPSurf = (2.0 * PI * 0.14) / double(SR);

	for (int32 i = 0; i < N; ++i)
	{
		AmbPhase60   += dP60;
		AmbPhase48   += dP48;
		AmbPhaseSurf += dPSurf;
		if (AmbPhase60 > 2.0 * PI) AmbPhase60 -= 2.0 * PI;
		if (AmbPhase48 > 2.0 * PI) AmbPhase48 -= 2.0 * PI;
		if (AmbPhaseSurf > 2.0 * PI) AmbPhaseSurf -= 2.0 * PI;

		// Fast xorshift32 white noise -> dual-pole lowpass for warm wind/surf/steam
		AmbRng ^= AmbRng << 13; AmbRng ^= AmbRng >> 17; AmbRng ^= AmbRng << 5;
		const float White = (float(int32(AmbRng)) / 2147483648.f);
		AmbNoiseLP  += 0.035f * (White - AmbNoiseLP);
		AmbNoiseLP2 += 0.008f * (AmbNoiseLP - AmbNoiseLP2);

		float S = 0.f;
		// 1) Turbine Hall: 60/120/180 Hz synchronous roar + broadband steam rush
		if (ZoneTurbine > 0.01f)
		{
			const float Hum = 0.55f * FMath::Sin((float)AmbPhase60)
				+ 0.30f * FMath::Sin((float)(AmbPhase60 * 2.0))
				+ 0.14f * FMath::Sin((float)(AmbPhase60 * 3.0));
			const float Steam = AmbNoiseLP * 1.45f;
			S += ZoneTurbine * (Hum * 0.24f + Steam * 0.22f);
		}
		// 2) 230 kV Switchyard & GSU: 120 Hz + 240 Hz magnetostrictive transformer buzz + corona crackle
		if (ZoneSwitchyard > 0.01f)
		{
			const float Buzz = 0.55f * FMath::Sin((float)(AmbPhase60 * 2.0))
				+ 0.32f * FMath::Sin((float)(AmbPhase60 * 4.0))
				+ 0.13f * FMath::Sin((float)(AmbPhase60 * 6.0));
			const float Corona = (FMath::Abs(White) > 0.985f) ? White * 0.18f : 0.f;
			S += ZoneSwitchyard * (Buzz * 0.19f + Corona);
		}
		// 3) Main Control Room: refined pressurized HVAC tone + subtle electronics whisper
		if (ZoneMCR > 0.01f)
		{
			const float Hvac = AmbNoiseLP2 * 0.55f + 0.035f * FMath::Sin((float)(AmbPhase60 * 3.0));
			S += ZoneMCR * Hvac * 0.30f;
		}
		// 4) Containment: resonant 48/96 Hz recirculation fan-cooler drone
		if (ZoneContainment > 0.01f)
		{
			const float Fan = 0.62f * FMath::Sin((float)AmbPhase48) + 0.28f * FMath::Sin((float)(AmbPhase48 * 2.0));
			S += ZoneContainment * (Fan * 0.18f + AmbNoiseLP2 * 0.30f);
		}
		// 5) Pacific Ocean Surf: rhythmic 7-second breaking swells
		if (ZoneOcean > 0.01f)
		{
			const float Swell = 0.35f + 0.65f * FMath::Pow(0.5f + 0.5f * FMath::Sin((float)AmbPhaseSurf), 2.2f);
			S += ZoneOcean * (AmbNoiseLP * 0.65f + AmbNoiseLP2 * 1.15f) * Swell * 0.42f;
		}
		// 6) Coastal outdoor breeze
		if (ZoneBreeze > 0.01f)
		{
			S += ZoneBreeze * AmbNoiseLP2 * 0.22f;
		}

		Pcm[i] = (int16)FMath::Clamp(S * 32767.f, -32767.f, 32767.f);
	}
	AmbienceWave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
}

// ------------------------------------------------------------------ Role-Based Restricted Zones

void APWRCharacter::TickRestrictedZones(float Dt)
{
	if (RestrictedZoneWarnCooldown > 0.f) RestrictedZoneWarnCooldown = FMath::Max(0.f, RestrictedZoneWarnCooldown - Dt);
	if (bArrested || bFlying || IsHidden() || !GetWorld())
	{
		RestrictedZoneSeverity = 0;
		RestrictedZoneWarning.Empty();
		RestrictedZoneTimer = 0.f;
		return;
	}

	const FVector Loc = GetActorLocation();
	const float Xm = Loc.X * 0.01f;
	const float Ym = -Loc.Y * 0.01f;
	const float Zm = Loc.Z * 0.01f;

	const bool bHasMcrKey = ((EquippedItemMask & EPWRItem::Keycard) != 0);
	const bool bIsMcrAuth = (CurrentRole == EPWRPlayerRole::ReactorOperator || CurrentRole == EPWRPlayerRole::ShiftSupervisor || CurrentRole == EPWRPlayerRole::SecurityOfficer || bHasMcrKey);
	const bool bIsRadAuth = (CurrentRole != EPWRPlayerRole::PlantVisitor);
	const bool bIsSwitchyardAuth = (CurrentRole == EPWRPlayerRole::FieldOperator || CurrentRole == EPWRPlayerRole::MaintenanceTech || CurrentRole == EPWRPlayerRole::SecurityOfficer || CurrentRole == EPWRPlayerRole::ShiftSupervisor);

	FString BreachZone;

	// 1) Main Control Room (Vital Area — requires Reactor Operator, Shift Supervisor, Security, or MCR Keycard)
	if (Xm > -47.5f && Xm < -7.5f && FMath::Abs(Ym) < 17.5f && Zm > 19.5f && Zm < 26.5f)
	{
		if (!bIsMcrAuth) BreachZone = TEXT("MAIN CONTROL ROOM — VITAL AREA (MCR KEYCARD REQUIRED)");
	}
	// 2) Unit 2 & Unit 3 Containment Buildings (RCA / Vital Area — no unescorted Visitors)
	else if ((FVector2D(Xm + 20.f, Ym + 65.88f).Size() < 22.0f || FVector2D(Xm + 20.f, Ym - 65.88f).Size() < 22.0f) && Zm > 8.5f && Zm < 55.f)
	{
		if (!bIsRadAuth) BreachZone = TEXT("REACTOR CONTAINMENT — RESTRICTED RADIOLOGICAL AREA");
	}
	// 3) Unit 2 & Unit 3 Spent Fuel Pools (Vital Area — no Visitors)
	else if (FMath::Abs(Xm - 27.f) < 20.f && (FMath::Abs(Ym + 109.88f) < 14.f || FMath::Abs(Ym - 109.88f) < 14.f) && Zm > 9.f && Zm < 36.f)
	{
		if (!bIsRadAuth) BreachZone = TEXT("SPENT FUEL POOL — VITAL AREA");
	}
	// 4) 230 kV Switchyard High-Voltage Yard
	else if (Xm > -164.f && Xm < -98.f && FMath::Abs(Ym) < 148.f && Zm > 28.f && Zm < 45.f)
	{
		if (!bIsSwitchyardAuth) BreachZone = TEXT("230 kV SWITCHYARD — HIGH VOLTAGE RESTRICTED AREA");
	}
	// 5) Protected Area interior for Plant Visitors without Security escort
	else if (CurrentRole == EPWRPlayerRole::PlantVisitor && Xm > -62.f && Xm < 98.f && FMath::Abs(Ym) < 138.f && Zm > 8.f && Zm < 45.f)
	{
		BreachZone = TEXT("PROTECTED AREA — UNESCORTED VISITOR RESTRICTED");
	}

	if (BreachZone.IsEmpty())
	{
		RestrictedZoneSeverity = 0;
		RestrictedZoneWarning.Empty();
		RestrictedZoneTimer = FMath::Max(0.f, RestrictedZoneTimer - Dt * 1.5f);
		return;
	}

	RestrictedZoneTimer += Dt;
	RestrictedZoneWarning = BreachZone;

	// Escalating warning -> final warning -> site security breach alarm + dispatch!
	if (RestrictedZoneTimer < 5.5f)
	{
		if (RestrictedZoneSeverity < 1)
		{
			RestrictedZoneSeverity = 1;
			if (RestrictedZoneWarnCooldown <= 0.f)
			{
				RestrictedZoneWarnCooldown = 4.5f;
				if (USoundBase* DenySfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_deny.sfx_badge_deny")))
				{
					UGameplayStatics::PlaySound2D(this, DenySfx, GetCharSfxVol(this) * 0.85f);
				}
				const int32 Idx = FMath::RandHelper(2);
				static const TCHAR* WarnTexts[2] = {
					TEXT("Hold it! You are entering a restricted vital area without clearance — turn back immediately."),
					TEXT("Restricted access zone! Step back out of this area right now or Security will respond."),
				};
				const FString VPath = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m3_zone_warn_%d.m3_zone_warn_%d"), Idx, Idx);
				if (USoundWave* W = LoadObject<USoundWave>(nullptr, *VPath))
					UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
				SetOfficerSubtitle(TEXT("PLANT SECURITY PA"), WarnTexts[Idx], 4.6f);
			}
		}
	}
	else if (RestrictedZoneTimer < 11.0f)
	{
		if (RestrictedZoneSeverity < 2)
		{
			RestrictedZoneSeverity = 2;
			if (USoundBase* DenySfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_deny.sfx_badge_deny")))
			{
				UGameplayStatics::PlaySound2D(this, DenySfx, GetCharSfxVol(this));
			}
			const int32 Idx = FMath::RandHelper(2);
			static const TCHAR* FinalTexts[2] = {
				TEXT("Final warning! Leave this restricted zone now — armed response is being dispatched to your badge."),
				TEXT("Unauthorized entry detected! Exit immediately or you will be detained by Plant Security."),
			};
			const FString VPath = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/m3_zone_final_%d.m3_zone_final_%d"), Idx, Idx);
			if (USoundWave* W = LoadObject<USoundWave>(nullptr, *VPath))
				UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
			SetOfficerSubtitle(TEXT("PLANT SECURITY PA"), FinalTexts[Idx], 5.0f);
		}
	}
	else
	{
		if (RestrictedZoneSeverity < 3)
		{
			RestrictedZoneSeverity = 3;
			if (USoundBase* AlarmSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/PWRSite/Audio/SFX/sfx_zone_alarm.sfx_zone_alarm")))
			{
				UGameplayStatics::PlaySound2D(this, AlarmSfx, GetCharSfxVol(this));
			}
			if (USoundWave* W = LoadObject<USoundWave>(nullptr, TEXT("/Game/PWRSite/Audio/Voices/m3_zone_dispatch_0.m3_zone_dispatch_0")))
			{
				UGameplayStatics::PlaySound2D(this, W, GetCharVoiceVol(this));
			}
			SetOfficerSubtitle(TEXT("CENTRAL ALARM STATION"), TEXT("Security breach in restricted vital area! All nearby officers respond and detain suspect!"), 5.5f);
			APWRNPC::AddSecurityAlert(1);
			APWRNPC::BroadcastWorldEvent(GetWorld(), Loc, 9500.f, 2, this);
		}
	}
}

void APWRCharacter::SafeTeleportToWorld(const FVector& TargetWorldLoc, float TargetYaw, bool bSetYaw)
{
	if (bOnLadder) ExitLadder(false);
	FVector Dest = TargetWorldLoc;

	// If teleporting into a distant World Partition area while walking, probe downward from just above
	// target pelvis height (45 cm — NEVER 350 cm, which hits roofs/upper stories on indoor teleports!).
	if (GetWorld() && !bFlying)
	{
		FHitResult GroundHit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRTeleProbe), false, this);
		if (GetWorld()->LineTraceSingleByChannel(GroundHit, Dest + FVector(0.f, 0.f, 45.f), Dest - FVector(0.f, 0.f, 400.f), ECC_WorldStatic, Q))
		{
			Dest.Z = GroundHit.ImpactPoint.Z + 98.f;
		}
	}
	TeleportSafeZ = Dest.Z;
	TeleportFloorSafetyTimer = 3.5f;

	SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->Velocity = FVector::ZeroVector;
		if (!bFlying) GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	if (bSetYaw)
	{
		PWRLook(TargetYaw, 0.f);
	}
}

// ------------------------------------------------------------------ console helpers

void APWRCharacter::PWRTp(float X, float Y, float Z)
{
	DismissMenusForTeleport();
	SafeTeleportToWorld(FVector(X * 100.f, -Y * 100.f, Z * 100.f + 100.f), GetActorRotation().Yaw, false);
}

void APWRCharacter::PWRTpv(float X, float Y, float Z, float Yaw, float Pitch)
{
	DismissMenusForTeleport();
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
	DismissMenusForTeleport();
	if (!HasAuthority())
	{
		ServerTeleportToPlace(Place);
		return;
	}
	struct FP { const TCHAR* N; float X, Y, Z, Yaw; };
	static const FP Places[] = {
		// Blender-frame metres (+x toward the Pacific, +y toward Unit 3); Yaw is UE yaw (= -Blender yaw)
		{TEXT("gate"),       -53.f, -178.f, 10.1f, -90.f},
		{TEXT("saf"),        -10.f, -166.f, 10.1f, -90.f},
		{TEXT("safin"),      -10.f, -148.f, 10.1f, -90.f},
		{TEXT("yard"),        -3.5f, -131.f, 10.1f, -90.f},
		// Fixed: clear open courtyard outside the Control Building cart bay (never inside wall!)
		{TEXT("carts"),      -62.f,  -24.f, 10.1f, -35.f},
		{TEXT("rca2"),       -58.f, -67.35f, 10.1f,   0.f},
		{TEXT("rca3"),       -58.f,  64.41f, 10.1f,   0.f},
		{TEXT("gsu"),         73.f,   -9.8f, 10.1f, -90.f},
		{TEXT("control"),    -40.0f,   0.f, 21.1f,   0.f},
		{TEXT("ctrlobby"),   -43.0f, -22.5f, 10.1f, -90.f},
		{TEXT("cont1"),      -37.f,   65.88f, 12.5f,  0.f},
		{TEXT("cont2"),      -37.f,  -65.88f, 12.5f,  0.f},
		{TEXT("turb1"),       55.f,   45.f, 14.f,  -90.f},
		{TEXT("turb2"),       55.f,  -45.f, 14.f,   90.f},
		{TEXT("fuel1"),       10.f,  100.f, 12.f,  -90.f},
		{TEXT("fuel2"),       10.f, -100.f, 12.f,   90.f},
		{TEXT("aux1"),        40.f,   65.88f, 12.f, 180.f},
		{TEXT("aux2"),        40.f,  -65.88f, 12.f, 180.f},
		{TEXT("switchyard"),-104.f,    5.f, 31.5f, 180.f},
		{TEXT("isfsi"),       -3.f, -278.f,  9.f,   90.f},
		{TEXT("beach"),      104.f, -172.f, 10.f, -130.f},
		{TEXT("aerial"),    -300.f, -260.f,150.f,  -41.f},
	};
	for (const FP& P : Places)
	{
		if (Place.Equals(P.N, ESearchCase::IgnoreCase))
		{
			SafeTeleportToWorld(FVector(P.X * 100.f, -P.Y * 100.f, P.Z * 100.f + 100.f), P.Yaw, true);
			return;
		}
	}
}

void APWRCharacter::PWRCam(int32 First) { SetFirstPerson(First != 0); }

static APWRWeather* FindWeather(UWorld* W)
{
	for (TActorIterator<APWRWeather> It(W); It; ++It) return *It;
	return nullptr;
}

void APWRCharacter::PWRTime(float Hours)
{
	if (!HasAuthority())
	{
		ServerSetTimeOfDay(Hours);
		return;
	}
	if (APWRWeather* W = FindWeather(GetWorld()))
	{
		W->TimeOfDay = FMath::Fmod(FMath::Max(0.f, Hours), 24.f);
		W->SnapWeather();
	}
}

void APWRCharacter::PWRTimeSpeed(float MinutesPerSecond)
{
	if (!HasAuthority())
	{
		ServerSetTimeSpeed(MinutesPerSecond);
		return;
	}
	if (APWRWeather* W = FindWeather(GetWorld())) W->TimeSpeed = MinutesPerSecond;
}

void APWRCharacter::PWRWeather(const FString& Preset)
{
	if (!HasAuthority())
	{
		ServerSetWeatherPreset(Preset, false);
		return;
	}
	if (APWRWeather* W = FindWeather(GetWorld())) W->SetPreset(Preset);
}

void APWRCharacter::PWRWeatherNow(const FString& Preset)
{
	if (!HasAuthority())
	{
		ServerSetWeatherPreset(Preset, true);
		return;
	}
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
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow, bFlying ? TEXT("Fly ON (Shift = fast)") : TEXT("Fly OFF"));
}

void APWRCharacter::PWRCar(const FString& Kind)
{
	if (!HasAuthority())
	{
		ServerSpawnCar(Kind);
		return;
	}
	const FString K = Kind.IsEmpty() ? TEXT("sedan") : Kind.ToLower();
	FString Col;
	if (K == TEXT("police")) Col = TEXT("car_black");
	else if (K == TEXT("van") || K == TEXT("cart")) Col = TEXT("car_white");
	else if (K == TEXT("coupe"))
	{
		static const TCHAR* CCols[] = {TEXT("car_red"), TEXT("car_blue"), TEXT("car_orange"), TEXT("car_black"), TEXT("car_white"), TEXT("car_yellow")};
		Col = CCols[FMath::RandHelper(6)];
	}
	else if (K == TEXT("muscle"))
	{
		static const TCHAR* MCols[] = {TEXT("car_black"), TEXT("car_red"), TEXT("car_blue"), TEXT("car_orange"), TEXT("car_green"), TEXT("car_silver")};
		Col = MCols[FMath::RandHelper(6)];
	}
	else if (K == TEXT("compact"))
	{
		static const TCHAR* KCols[] = {TEXT("car_teal"), TEXT("car_white"), TEXT("car_red"), TEXT("car_blue"), TEXT("car_yellow"), TEXT("car_silver")};
		Col = KCols[FMath::RandHelper(6)];
	}
	else
	{
		static const TCHAR* Colors[] = {TEXT("car_red"), TEXT("car_blue"), TEXT("car_silver"), TEXT("car_black"), TEXT("car_white"), TEXT("car_green")};
		Col = Colors[FMath::RandHelper(6)];
	}
	const FVector Loc = GetActorLocation() + GetActorForwardVector() * 480.f + FVector(0, 0, 20.f);
	const FTransform XF(FRotator(0, GetActorRotation().Yaw, 0), Loc, FVector::OneVector);
	if (APWRVehicle::SpawnDrivableCar(GetWorld(), XF, Col, K))
	{
		if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Green, FString::Printf(TEXT("Spawned %s — press E to drive"), *K));
	}
}

void APWRCharacter::PWRCabinTest(const FString& Kind, float LookYaw, float LookPitch, float PreviewRpm, float PreviewMph)
{
	const FString K = Kind.IsEmpty() ? TEXT("sedan") : Kind.ToLower();
	const FString Col = (K == TEXT("van") || K == TEXT("cart")) ? TEXT("car_white") : TEXT("car_blue");
	const FVector Loc = GetActorLocation() + GetActorForwardVector() * 480.f + FVector(0, 0, 20.f);
	const FTransform XF(FRotator(0.f, GetActorRotation().Yaw, 0.f), Loc, FVector::OneVector);
	if (APWRVehicle* V = APWRVehicle::SpawnDrivableCar(GetWorld(), XF, Col, K))
	{
		V->EnterCabinImmediate(this, LookYaw, LookPitch, PreviewRpm, PreviewMph);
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
	if (Best) Best->LaunchCrashTest(SpeedCms);
}

void APWRCharacter::PWRFlashlight() { ToggleFlashlight(); }

void APWRCharacter::PWRRole(const FString& RoleName)
{
	for (const FPWRRoleDescriptor& D : PWRGetAllPlayerRoles())
	{
		if (RoleName.Equals(D.ShortCode, ESearchCase::IgnoreCase) || FString(D.Title).Contains(RoleName))
		{
			ApplyPlayerRole(D.Role, true);
			return;
		}
	}
}

void APWRCharacter::SetCameraFOV(float NewFovDeg)
{
	const float Clamped = FMath::Clamp(NewFovDeg, 65.f, 115.f);
	if (Cam)
	{
		Cam->SetFieldOfView(Clamped);
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->FOV(Clamped);
	}
}

float APWRCharacter::GetCameraFOV() const
{
	return Cam ? Cam->FieldOfView : 90.f;
}

void APWRCharacter::PWRMenu()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD())) HUD->OpenMenu(false);
	}
}

void APWRCharacter::PWRMainMenu()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD())) HUD->OpenMenu(true);
	}
}

void APWRCharacter::PWRMenuPage(int32 Page)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
		{
			if (!HUD->IsMenuOpen()) HUD->OpenMenu(true);
			HUD->OpenMenuDrawer(Page);
		}
	}
}

void APWRCharacter::PWRMenuCam(int32 CamIdx)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD())) HUD->SetMenuCameraIndex(CamIdx);
	}
}

void APWRCharacter::PWRShotUI(const FString& OutPath, float DelaySec)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD())) HUD->RequestDelayedUIScreenshot(OutPath, DelaySec);
	}
}

void APWRCharacter::PWRCloseMenu() { DismissMenusForTeleport(); }

void APWRCharacter::PWRHideHUD(int32 Hide)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD())) HUD->SetHUDHidden(Hide != 0);
	}
}

void APWRCharacter::PWRHideHands(int32 Hide)
{
	const bool bHide = (Hide != 0);
	if (bHide)
	{
		ActiveItemSlot = 0;
		EquippedItemMask = EPWRItem::None;
	}
	if (FPHandPropR) FPHandPropR->SetVisibility(!bHide);
	if (FPHandPropL) FPHandPropL->SetVisibility(!bHide);
	if (HandProp)    HandProp->SetVisibility(!bHide);
	if (HandPropL)   HandPropL->SetVisibility(!bHide);
}

void APWRCharacter::PWRPos()
{
	const FVector L = GetActorLocation();
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Cyan, FString::Printf(TEXT("Blender m: x=%.1f y=%.1f z=%.1f"), L.X / 100.f, -L.Y / 100.f, L.Z / 100.f));
	}
}

void APWRCharacter::PWRHost(const FString& SessionName)
{
	if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
	{
		GI->HostShift(SessionName);
	}
}

void APWRCharacter::PWRJoin(const FString& Address)
{
	if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
	{
		GI->JoinShift(Address);
	}
}

void APWRCharacter::PWRLeave()
{
	if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
	{
		GI->LeaveMultiplayerToSolo();
	}
}

void APWRCharacter::PWRChat(const FString& Message)
{
	const FString Clean = Message.TrimStartAndEnd();
	if (Clean.IsEmpty()) return;
	ServerSendChat(Clean);
}
