// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRNPC.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRTraffic.h"
#include "PWRSecurityPortal.h"
#include "PWRWeather.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWave.h"
#include "Engine/Engine.h"
#include "Net/UnrealNetwork.h"

static int32 GSecurityAlert = 0;
static float GSecurityDecayTimer = 0.f;
static TWeakObjectPtr<UWorld> GAlertWorld;
static TMap<FString, TWeakObjectPtr<USoundWave>> GVoiceClipCache;
static TMap<FString, double> GRecentVoiceLineTimes;
static double GLastAmbientVoiceTime = -100.0;

static USoundWave* LoadVoiceClipExact(const FString& Profile, const FString& LineId)
{
	if (Profile.IsEmpty() || LineId.IsEmpty()) return nullptr;
	const FString Key = FString::Printf(TEXT("%s_%s"), *Profile, *LineId);
	if (const TWeakObjectPtr<USoundWave>* Found = GVoiceClipCache.Find(Key))
	{
		if (Found->IsValid()) return Found->Get();
	}
	const FString AssetPath = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/%s.%s"), *Key, *Key);
	USoundWave* Wave = LoadObject<USoundWave>(nullptr, *AssetPath);
	if (Wave)
	{
		GVoiceClipCache.Add(Key, Wave);
	}
	return Wave;
}

// Pick a variant index in [0, Count) that no NPC has spoken in the last 60 seconds (anti-repetition!)
static int32 PickFreshVariant(UWorld* World, const TCHAR* Prefix, int32 Count, int32 Salt, const FString* AvoidLineId = nullptr)
{
	if (Count <= 1) return 0;
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const int32 Start = FMath::Abs(Salt + FMath::RandHelper(Count)) % Count;
	int32 BestIdx = Start;
	double OldestTime = 1e18;
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 Idx = (Start + i) % Count;
		const FString Id = FString::Printf(TEXT("%s_%d"), Prefix, Idx);
		if (AvoidLineId && !AvoidLineId->IsEmpty() && Id.Equals(*AvoidLineId))
		{
			continue;
		}
		const double* Last = GRecentVoiceLineTimes.Find(Id);
		if (!Last || (Now - *Last) > 60.0)
		{
			return Idx;
		}
		if (*Last < OldestTime)
		{
			OldestTime = *Last;
			BestIdx = Idx;
		}
	}
	return BestIdx;
}

static USoundWave* LoadVoiceClip(const FString& Profile, const FString& LineId, UWorld* World = nullptr, int32 Salt = 0, FString* OutResolvedId = nullptr)
{
	if (Profile.IsEmpty() || LineId.IsEmpty()) return nullptr;
	if (USoundWave* Exact = LoadVoiceClipExact(Profile, LineId))
	{
		if (OutResolvedId) *OutResolvedId = LineId;
		return Exact;
	}
	// Automatically resolve base IDs like "arrest_cuff" or "sec_engage" to a fresh _0.._2 variant
	const int32 Idx = PickFreshVariant(World, *LineId, 3, Salt);
	const FString VariantId = FString::Printf(TEXT("%s_%d"), *LineId, Idx);
	if (USoundWave* Var = LoadVoiceClipExact(Profile, VariantId))
	{
		if (OutResolvedId) *OutResolvedId = VariantId;
		return Var;
	}
	return nullptr;
}

static bool WasSpokenRecently(UWorld* World, const FString& LineId, double WindowSec = 10.0)
{
	if (!World) return false;
	const double* Last = GRecentVoiceLineTimes.Find(LineId);
	return Last && (World->GetTimeSeconds() - *Last) < WindowSec;
}

// Only the HUMAN player's actions are crimes. AI/traffic cars and NPCs hitting each other must never
// raise the Plant Security alert or send guards after the player.
static bool IsPlayerCrimeSource(const AActor* Source)
{
	if (!Source) return false;
	if (Cast<APWRCharacter>(Source)) return true;
	if (const APWRVehicle* V = Cast<APWRVehicle>(Source)) return V->IsPlayerDriven();
	return false;
}

int32 APWRNPC::GetSecurityAlertLevel() { return GSecurityAlert; }

void APWRNPC::AddSecurityAlert(int32 Delta)
{
	GSecurityAlert = FMath::Clamp(GSecurityAlert + Delta, 0, 3);
	if (Delta > 0)
	{
		GSecurityDecayTimer = 24.f;
	}
}

void APWRNPC::ClearSecurityAlert()
{
	GSecurityAlert = 0;
	GSecurityDecayTimer = 0.f;
}

void APWRNPC::TickGlobalAlert(float Dt, bool bSecuritySeesPlayer)
{
	if (GSecurityAlert <= 0) return;
	if (bSecuritySeesPlayer)
	{
		GSecurityDecayTimer = 20.f;
	}
	else
	{
		GSecurityDecayTimer -= Dt;
		if (GSecurityDecayTimer <= 0.f)
		{
			GSecurityAlert = FMath::Max(0, GSecurityAlert - 1);
			GSecurityDecayTimer = 16.f;
		}
	}
}

APWRNPC::APWRNPC()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(20.f);
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	GetCapsuleComponent()->InitCapsuleSize(36.f, 92.f);
	UCharacterMovementComponent* Mv = GetCharacterMovement();
	Mv->bOrientRotationToMovement = true;
	Mv->RotationRate = FRotator(0, 380.f, 0);
	Mv->MaxWalkSpeed = PaceSpeed;
	Mv->BrakingDecelerationWalking = 2000.f;
	Mv->MaxAcceleration = 1600.f;
	Mv->bCanWalkOffLedges = false;
	bUseControllerRotationYaw = false;

	Tag = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Tag"));
	Tag->SetupAttachment(RootComponent);
	Tag->SetRelativeLocation(FVector(0, 0, 118.f));
	Tag->SetHorizontalAlignment(EHTA_Center);
	Tag->SetWorldSize(7.5f);
	Tag->SetTextRenderColor(FColor(235, 240, 255));
	Tag->SetCastShadow(false);
	Tag->SetVisibility(false);

	Hat = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hat"));
	Hat->SetupAttachment(GetMesh());
	Hat->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hat->SetCastShadow(true);

	Hair = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hair"));
	Hair->SetupAttachment(GetMesh());
	Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hair->SetCastShadow(true);

	SafetyGlasses = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SafetyGlasses"));
	SafetyGlasses->SetupAttachment(GetMesh());
	SafetyGlasses->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SafetyGlasses->SetCastShadow(false);
	SafetyGlasses->SetVisibility(false);

	Vest = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Vest"));
	Vest->SetupAttachment(GetMesh());
	Vest->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Vest->SetCastShadow(true);
	Vest->SetVisibility(false);

	DutyBelt = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DutyBelt"));
	DutyBelt->SetupAttachment(GetMesh());
	DutyBelt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DutyBelt->SetCastShadow(true);
	DutyBelt->SetVisibility(false);

	ChestBadge = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ChestBadge"));
	ChestBadge->SetupAttachment(GetMesh());
	ChestBadge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChestBadge->SetCastShadow(false);
	ChestBadge->SetVisibility(false);

	ToolProp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ToolProp"));
	ToolProp->SetupAttachment(GetMesh());
	ToolProp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ToolProp->SetCastShadow(false);
	ToolProp->SetVisibility(false);

	CameraFlash = CreateDefaultSubobject<UPointLightComponent>(TEXT("CameraFlash"));
	CameraFlash->SetupAttachment(RootComponent);
	CameraFlash->SetRelativeLocation(FVector(55.f, 0.f, 45.f));
	CameraFlash->SetIntensity(0.f);
	CameraFlash->SetAttenuationRadius(650.f);
	CameraFlash->MaxDrawDistance = 4500.f;
	CameraFlash->MaxDistanceFadeRange = 1000.f;
	CameraFlash->SetLightColor(FLinearColor(0.95f, 0.97f, 1.f));
	CameraFlash->SetCastShadows(false);

	VoiceAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("VoiceAudio"));
	VoiceAudio->SetupAttachment(RootComponent);
	VoiceAudio->SetRelativeLocation(FVector(0.f, 0.f, 68.f));
	VoiceAudio->bAutoActivate = false;
	VoiceAudio->bAllowSpatialization = true;
	VoiceAudio->bOverrideAttenuation = true;
	VoiceAudio->AttenuationOverrides.bAttenuate = true;
	VoiceAudio->AttenuationOverrides.bSpatialize = true;
	VoiceAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(220.f);
	VoiceAudio->AttenuationOverrides.FalloffDistance = 1850.f;
}

void APWRNPC::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRNPC, State);
	DOREPLIFETIME(APWRNPC, Health);
	DOREPLIFETIME(APWRNPC, bRagdoll);
}

void APWRNPC::OnRep_NPCState()
{
	UpdateTag();
}

void APWRNPC::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PWRApplyMannequin(this, bFemale);
	ApplyLook();
}

static UMaterialInterface* LoadMI(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
}

static UStaticMesh* LoadMesh(const TCHAR* Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Meshes/%s.%s"), Name, Name));
}

void APWRNPC::ApplyLook()
{
	const uint32 Seed = GetTypeHash(PersonName) ^ (uint32)JobRole * 97u;
	if (SkinTone < 0) SkinTone = (int32)(Seed % 4);
	if (HairStyle < 0) HairStyle = (int32)((Seed / 7) % 4);
	const float Scale = 0.94f + float((Seed / 13) % 15) * 0.01f;
	SetActorScale3D(FVector(Scale));

	// Personality: Security, Firefighters, Maintenance & ~35% of workers stand their ground!
	bBrave = (JobRole == EPWRRole::SecurityOfficer || JobRole == EPWRRole::Firefighter
		|| JobRole == EPWRRole::Maintenance || (Seed % 3 == 0));

	static const TCHAR* Skins[] = {TEXT("MI_skin_light"), TEXT("MI_skin_med"), TEXT("MI_skin_tan"), TEXT("MI_skin_deep")};
	static const TCHAR* HairByTone[] = {TEXT("hair_short_blonde"), TEXT("hair_short_brown"), TEXT("hair_short_black"), TEXT("hair_short_black")};

	const TCHAR* Cloth = TEXT("MI_cloth_khaki");
	const TCHAR* Accent = TEXT("MI_cloth_navy");
	const TCHAR* HatMesh = TEXT("hardhat_white");
	bool bWearHat = true;
	bool bWearVest = false;
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: Cloth = TEXT("MI_cloth_navy");   Accent = TEXT("MI_cloth_khaki");    bWearHat = false; break;
	case EPWRRole::ShiftSupervisor:     Cloth = TEXT("MI_cloth_white");  Accent = TEXT("MI_cloth_navy");     HatMesh = TEXT("hardhat_white"); break;
	case EPWRRole::FieldOperator:       Cloth = TEXT("MI_cloth_khaki");  Accent = TEXT("MI_cloth_navy");     HatMesh = TEXT("hardhat_white"); bWearVest = true; break;
	case EPWRRole::SecurityOfficer:     Cloth = TEXT("MI_cloth_navy");   Accent = TEXT("MI_anodized_black"); HatMesh = TEXT("cap_security");  break;
	case EPWRRole::Maintenance:         Cloth = TEXT("MI_cloth_denim");  Accent = TEXT("MI_cloth_navy");     HatMesh = TEXT("hardhat_orange"); bWearVest = true; break;
	case EPWRRole::Engineer:            Cloth = TEXT("MI_cloth_khaki");  Accent = TEXT("MI_cloth_white");    HatMesh = TEXT("hardhat_white"); bWearVest = true; break;
	case EPWRRole::HealthPhysicist:     Cloth = TEXT("MI_cloth_white");  Accent = TEXT("MI_cloth_khaki");    HatMesh = TEXT("hardhat_yellow"); bWearVest = true; break;
	case EPWRRole::Firefighter:         Cloth = TEXT("MI_cloth_orange"); Accent = TEXT("MI_anodized_black"); HatMesh = TEXT("hardhat_orange"); bWearVest = true; break;
	case EPWRRole::Chemist:             Cloth = TEXT("MI_cloth_white");  Accent = TEXT("MI_cloth_navy");     bWearHat = false; break;
	case EPWRRole::Visitor:             Cloth = TEXT("MI_cloth_denim");  Accent = TEXT("MI_cloth_white");    HatMesh = TEXT("hardhat_yellow"); break;
	}

	USkeletalMeshComponent* M = GetMesh();
	UMaterialInterface* Uni = LoadMI(Cloth);
	UMaterialInterface* Acc = LoadMI(Accent);
	if (M && Uni)
	{
		// Slot 0 on SKM_Manny/Quinn_Simple is the full body suit; slot 1 is trim/joints -> clothed uniforms!
		const int32 N = M->GetNumMaterials();
		for (int32 i = 0; i < N; ++i)
		{
			M->SetMaterial(i, (i == 0) ? Uni : (Acc ? Acc : Uni));
		}
	}

	if (bWearHat)
	{
		if (UStaticMesh* HM = LoadMesh(HatMesh))
		{
			Hat->SetStaticMesh(HM);
			const bool bIsCap = FString(HatMesh).Contains(TEXT("cap"));
			PWRAttachMeshOffsetFromRefBone(M, Hat, TEXT("head"),
				FVector(0.f, bIsCap ? 1.2f : 0.8f, bIsCap ? 11.8f : 11.2f),
				FRotator(0.f, 90.f, 0.f), FVector(bIsCap ? 1.09f : 1.13f));
			Hat->SetVisibility(true);
		}
	}
	else
	{
		Hat->SetVisibility(false);
	}

	const TCHAR* HairName = (HairStyle == 1) ? TEXT("hair_buzz_black")
		: (HairStyle == 2) ? TEXT("hair_long_brown")
		: (HairStyle == 3) ? TEXT("hair_pony_black")
		: HairByTone[FMath::Clamp(SkinTone, 0, 3)];
	if (UStaticMesh* Hs = LoadMesh(HairName))
	{
		Hair->SetStaticMesh(Hs);
		PWRAttachMeshOffsetFromRefBone(M, Hair, TEXT("head"),
			FVector(0.f, -0.8f, 8.6f), FRotator(0.f, 90.f, 0.f), FVector(bWearHat ? 0.96f : 1.06f));
		Hair->SetVisibility(true);
	}

	if (SafetyGlasses)
	{
		const bool bWearGlasses = (JobRole == EPWRRole::FieldOperator || JobRole == EPWRRole::Maintenance
			|| JobRole == EPWRRole::Engineer || JobRole == EPWRRole::HealthPhysicist
			|| JobRole == EPWRRole::SecurityOfficer || JobRole == EPWRRole::Chemist);
		if (bWearGlasses)
		{
			if (UStaticMesh* GM = LoadMesh(TEXT("gear_safety_glasses")))
			{
				SafetyGlasses->SetStaticMesh(GM);
				PWRAttachMeshOffsetFromRefBone(M, SafetyGlasses, TEXT("head"),
					FVector(0.f, 1.0f, 6.2f), FRotator(0.f, 90.f, 0.f), FVector(1.04f));
				SafetyGlasses->SetVisibility(true);
			}
		}
		else
		{
			SafetyGlasses->SetVisibility(false);
		}
	}

	if (Vest)
	{
		const TCHAR* VestName = bWearVest ? TEXT("vest_hivis")
			: (JobRole == EPWRRole::SecurityOfficer ? TEXT("gear_security_vest") : nullptr);
		if (VestName)
		{
			if (UStaticMesh* VM = LoadMesh(VestName))
			{
				Vest->SetStaticMesh(VM);
				PWRAttachMeshOffsetFromRefBone(M, Vest, TEXT("spine_03"),
					FVector(0.f, 1.8f, 2.0f), FRotator(0.f, 90.f, 0.f), FVector(0.98f, 1.02f, 0.98f));
				Vest->SetVisibility(true);
			}
		}
		else
		{
			Vest->SetVisibility(false);
		}
	}
	if (DutyBelt)
	{
		if (JobRole != EPWRRole::Visitor)
		{
			if (UStaticMesh* DB = LoadMesh(TEXT("gear_duty_belt")))
			{
				DutyBelt->SetStaticMesh(DB);
				PWRAttachMeshOffsetFromRefBone(M, DutyBelt, TEXT("spine_01"),
					FVector(0.f, 1.0f, -2.5f), FRotator(0.f, 90.f, 0.f), FVector(1.02f, 1.04f, 1.0f));
				DutyBelt->SetVisibility(true);
			}
		}
		else
		{
			DutyBelt->SetVisibility(false);
		}
	}
	if (ChestBadge)
	{
		if (UStaticMesh* BM = LoadMesh(TEXT("prop_badge_lanyard")))
		{
			ChestBadge->SetStaticMesh(BM);
			PWRAttachMeshOffsetFromRefBone(M, ChestBadge, TEXT("spine_03"),
				FVector(-7.5f, 14.8f, 7.5f), FRotator(0.f, 90.f, 0.f), FVector(1.0f));
			ChestBadge->SetVisibility(JobRole != EPWRRole::Visitor);
		}
	}
	SetupRoleProp();
}

void APWRNPC::SetupRoleProp()
{
	if (!ToolProp || !GetMesh()) return;
	const FName SocketName = GetMesh()->DoesSocketExist(TEXT("hand_r")) ? FName(TEXT("hand_r")) : NAME_None;
	if (SocketName != NAME_None)
	{
		ToolProp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName);
	}

	const TCHAR* MeshName = nullptr;
	FVector Loc(9.f, 3.f, 0.f);
	FRotator Rot(0.f, 0.f, 0.f);
	FVector Sc(1.f);

	switch (JobRole)
	{
	case EPWRRole::Firefighter:     MeshName = TEXT("prop_flashlight");  Loc = FVector(9.f, 2.f, 0.f);  break;
	case EPWRRole::HealthPhysicist: MeshName = TEXT("prop_geiger");      Loc = FVector(11.f, 3.f, -2.f); Rot = FRotator(-6.f, 8.f, 0.f); break;
	case EPWRRole::Maintenance:     MeshName = TEXT("prop_pipe_wrench"); Loc = FVector(10.f, 3.f, 0.f);  Rot = FRotator(0.f, 12.f, 0.f); break;
	case EPWRRole::SecurityOfficer: MeshName = TEXT("prop_radio");       Loc = FVector(8.f, 3.f, -2.f);  Rot = FRotator(8.f, 80.f, 0.f); break;
	case EPWRRole::FieldOperator:   MeshName = TEXT("prop_radio");       Loc = FVector(8.f, 3.f, -2.f);  Rot = FRotator(8.f, 80.f, 0.f); break;
	case EPWRRole::ShiftSupervisor: MeshName = TEXT("prop_keycard");     Loc = FVector(9.f, 2.f, 0.f);   break;
	case EPWRRole::Engineer:        MeshName = TEXT("prop_radio");       Loc = FVector(8.f, 3.f, -2.f);  Rot = FRotator(8.f, 80.f, 0.f); break;
	case EPWRRole::Visitor:         MeshName = TEXT("prop_badge_lanyard"); Loc = FVector(9.f, 2.f, -2.f); Rot = FRotator(0.f, 90.f, 0.f); break;
	default:                        MeshName = nullptr; break;
	}

	if (UStaticMesh* PM = MeshName ? LoadMesh(MeshName) : nullptr)
	{
		ToolProp->SetStaticMesh(PM);
		ToolProp->SetRelativeLocation(Loc);
		ToolProp->SetRelativeRotation(Rot);
		ToolProp->SetRelativeScale3D(Sc);
		ToolProp->SetVisibility(true);
	}
	else
	{
		ToolProp->SetVisibility(false);
	}
}

void APWRNPC::PlayRoleAnim(const TCHAR* AssetPath, bool bLoop)
{
	USkeletalMeshComponent* M = GetMesh();
	if (!M || bRagdoll) return;
	if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, AssetPath))
	{
		M->PlayAnimation(Seq, bLoop);
		bPlayingRoleAnim = true;
	}
}

void APWRNPC::StopRoleAnim()
{
	if (!bPlayingRoleAnim) return;
	bPlayingRoleAnim = false;
	if (USkeletalMeshComponent* M = GetMesh())
	{
		if (UClass* Abp = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")))
		{
			M->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			M->SetAnimInstanceClass(Abp);
		}
	}
}

void APWRNPC::BeginPlay()
{
	Super::BeginPlay();
	// Reset global Security Alert & recent speech history cleanly whenever a new world / play session starts!
	if (GAlertWorld.Get() != GetWorld())
	{
		GAlertWorld = GetWorld();
		GSecurityAlert = 0;
		GSecurityDecayTimer = 0.f;
		GRecentVoiceLineTimes.Reset();
	}
	GetCharacterMovement()->MaxWalkSpeed = PaceSpeed;
	LastPos = GetActorLocation();
	LineSalt = GetTypeHash(PersonName);

	// Assign a unique natural neural voice profile (m0..m7 or f0..f7) at pure 1.0x pitch (no robotic resampling!)
	const uint32 VoiceSeed = GetTypeHash(PersonName) ^ (uint32(JobRole) * 31u);
	VoiceProfile = FString::Printf(TEXT("%c%d"), bFemale ? TEXT('f') : TEXT('m'), int32(VoiceSeed % 8u));
	VoicePitch = 1.0f;

	for (TActorIterator<APWRWeather> It(GetWorld()); It; ++It)
	{
		CachedWeather = *It;
		break;
	}
	if (Stops.Num() > 0)
	{
		StopIdx = 0;
		bDwelling = false;
	}
	// Assign realistic carried/equipped items per role (actually scanned when passing through SAF portals!)
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator:
	case EPWRRole::ShiftSupervisor:     CarriedItems = EPWRItem::Badge | EPWRItem::Keycard; break;
	case EPWRRole::SecurityOfficer:     CarriedItems = EPWRItem::Badge | EPWRItem::Radio; break;
	case EPWRRole::Maintenance:         CarriedItems = EPWRItem::Badge | EPWRItem::Wrench; break;
	case EPWRRole::HealthPhysicist:     CarriedItems = EPWRItem::Badge | EPWRItem::Geiger; break;
	case EPWRRole::Firefighter:         CarriedItems = EPWRItem::Badge | EPWRItem::Radio; break;
	case EPWRRole::FieldOperator:
	case EPWRRole::Engineer:
	case EPWRRole::Chemist:             CarriedItems = EPWRItem::Badge; break;
	case EPWRRole::Visitor:             CarriedItems = (LineSalt % 3 == 0) ? EPWRItem::Radio : EPWRItem::None; break;
	}
	SetupRoleProp();
	UpdateTag();

	// Enable UE5 Skeletal Mesh Update Rate Optimizations (URO) & visibility-based anim ticking
	// to cut distant NPC skinning/animation CPU cost without affecting close-up realism.
	if (USkeletalMeshComponent* Skel = GetMesh())
	{
		Skel->bEnableUpdateRateOptimizations = true;
		Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	}
}

FString APWRNPC::GetRoleTitle() const
{
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: return TEXT("Reactor Operator");
	case EPWRRole::ShiftSupervisor:     return TEXT("Shift Supervisor");
	case EPWRRole::FieldOperator:       return TEXT("Auxiliary Operator");
	case EPWRRole::SecurityOfficer:     return TEXT("Security Officer");
	case EPWRRole::Maintenance:         return TEXT("Maintenance Tech");
	case EPWRRole::Engineer:            return TEXT("System Engineer");
	case EPWRRole::HealthPhysicist:     return TEXT("Radiation Protection");
	case EPWRRole::Firefighter:         return TEXT("Fire Brigade");
	case EPWRRole::Chemist:             return TEXT("Chemistry Tech");
	case EPWRRole::Visitor:             return TEXT("Driver / Visitor");
	}
	return TEXT("Staff");
}

FString APWRNPC::GetActivity() const
{
	switch (State)
	{
	case EPWRNPCState::Talking:      return TEXT("Talking");
	case EPWRNPCState::Annoyed:      return TEXT("Agitated");
	case EPWRNPCState::Hostile:      return (JobRole == EPWRRole::SecurityOfficer) ? TEXT("PURSUING SUSPECT") : TEXT("FIGHTING");
	case EPWRNPCState::Fleeing:      return TEXT("PANICKING!");
	case EPWRNPCState::Dodging:      return TEXT("Dodging traffic!");
	case EPWRNPCState::Gawking:       return TEXT("Watching wreck");
	case EPWRNPCState::SeatedDriver:  return TEXT("Driving");
	case EPWRNPCState::Extinguishing: return TEXT("FIGHTING FIRE!");
	case EPWRNPCState::RoleActing:
		switch (JobRole)
		{
		case EPWRRole::SecurityOfficer: return TEXT("Checking badge / security");
		case EPWRRole::HealthPhysicist: return TEXT("Frisking / Rad survey");
		case EPWRRole::ShiftSupervisor: return TEXT("Briefing operator");
		case EPWRRole::Visitor:         return TEXT("Taking photos");
		default:                        return TEXT("Coordinating shift");
		}
	default: break;
	}
	if (Stops.IsValidIndex(StopIdx))
	{
		return bDwelling ? Stops[StopIdx].Activity : FString::Printf(TEXT("Heading to: %s"), *Stops[StopIdx].Activity);
	}
	return TEXT("On shift");
}

static const TArray<FString>& LinesFor(EPWRRole R)
{
	static TArray<FString> RO = {
		TEXT("Boards are quiet. Unit 2 is holding 100% power."),
		TEXT("Don't lean on that panel — it's live."),
		TEXT("Shift's been smooth so far. Knock on wood."),
		TEXT("Need something from the SRO, or just touring?"),
		TEXT("Keep your hands off the rod switches. Seriously."),
	};
	static TArray<FString> SRO = {
		TEXT("Make it quick — shift turnover is in twenty."),
		TEXT("If you're not on the access list, stay with your escort."),
		TEXT("Everything's in the green. Don't make me regret saying that."),
		TEXT("Keep your head on a swivel out here."),
	};
	static TArray<FString> Aux = {
		TEXT("Just logging pump readings — watch the hose."),
		TEXT("Careful, oil slick over by the strainer."),
		TEXT("Aux building's a maze the first dozen times."),
		TEXT("Heard that main feed pump bearing's running warm again."),
		TEXT("Radio's quiet today. Always makes me nervous."),
		TEXT("You see how crazy people drive on the access road?"),
	};
	static TArray<FString> Sec = {
		TEXT("Badge. Keep it visible at all times."),
		TEXT("Stay on the marked paths and out of restricted zones."),
		TEXT("No trouble on my shift. Understand?"),
		TEXT("Gate traffic's been wild today. Keep your speed down."),
	};
	static TArray<FString> Maint = {
		TEXT("Work order's open. Tagout's hung — don't touch it."),
		TEXT("Seen a 3/4 wrench? Mine grew legs again."),
		TEXT("Break's in ten. Cafeteria coffee tastes like motor oil though."),
		TEXT("Careful — 480-volt bus behind that cabinet."),
	};
	static TArray<FString> Eng = {
		TEXT("You see the feed-pump vibration trend? Weird since Tuesday."),
		TEXT("Just walking down a calc package. Exciting stuff."),
		TEXT("Nice weather out by the Pacific today, huh?"),
	};
	static TArray<FString> HP = {
		TEXT("Frisk out when you leave the RCA. No exceptions."),
		TEXT("Stay behind the yellow rope. Dose rate's elevated."),
		TEXT("Got your dosimeter clipped on? Good."),
	};
	static TArray<FString> Fire = {
		TEXT("Fire watch. Hope nobody totals a car out on the road."),
		TEXT("Hydrant's tagged — use the next one down."),
		TEXT("You smell smoke, pull the box and get clear."),
	};
	static TArray<FString> Chem = {
		TEXT("Pulling a secondary sample. Don't bump the cart."),
		TEXT("Lab's right around the corner if you need results."),
	};
	static TArray<FString> Vis = {
		TEXT("Man… pictures really don't do these domes justice."),
		TEXT("Just passing through — traffic out here is nuts."),
		TEXT("Hey there! Crazy big facility you guys got."),
	};
	switch (R)
	{
	case EPWRRole::ControlRoomOperator: return RO;
	case EPWRRole::ShiftSupervisor:     return SRO;
	case EPWRRole::FieldOperator:       return Aux;
	case EPWRRole::SecurityOfficer:     return Sec;
	case EPWRRole::Maintenance:         return Maint;
	case EPWRRole::Engineer:            return Eng;
	case EPWRRole::HealthPhysicist:     return HP;
	case EPWRRole::Firefighter:         return Fire;
	case EPWRRole::Chemist:             return Chem;
	default:                            return Vis;
	}
}

FString APWRNPC::GetSpeech() const
{
	const TArray<FString>& L = LinesFor(JobRole);
	const FString& Line = L[(LineSalt++) % L.Num()];
	return FString::Printf(TEXT("%s: \"%s\""), *PersonName, *Line);
}

static double GWorldVoiceBusyUntil = 0.0;
static TWeakObjectPtr<APWRNPC> GWorldCurrentSpeaker;

void APWRNPC::SayLine(const FString& Text, const FColor& Col, float Dur)
{
	APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Dist = PP ? FVector::Dist(PP->GetActorLocation(), GetActorLocation()) : 99999.f;
	if (Dist > 1400.f) return; // Never spam speech from NPCs out of earshot!
	if (APWRCharacter* PC = Cast<APWRCharacter>(PP))
	{
		// During an arrest, ONLY the detaining officer may speak — bystanders stay quiet!
		if ((PC->IsArrested() || PC->GetArrestStage() != EPWRArrestStage::None)
			&& PC->GetDetainingOfficer() && PC->GetDetainingOfficer() != this)
		{
			return;
		}
		UWorld* W = GetWorld();
		const double Now = W ? W->GetTimeSeconds() : 0.0;
		if (Now < GWorldVoiceBusyUntil && GWorldCurrentSpeaker.IsValid() && GWorldCurrentSpeaker.Get() != this)
		{
			return;
		}
		GWorldCurrentSpeaker = this;
		GWorldVoiceBusyUntil = Now + FMath::Clamp(Dur, 1.8f, 4.0f);
		PC->SetOfficerSubtitle(PersonName, Text, Dur);
	}
}

void APWRNPC::SpeakVoiced(const FString& LineId, const FString& DisplayText, const FColor& Col, float Dur, bool bShowOnScreen)
{
	APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Dist = PP ? FVector::Dist(PP->GetActorLocation(), GetActorLocation()) : 99999.f;
	if (Dist > 1750.f) return;

	UWorld* W = GetWorld();
	const double Now = W ? W->GetTimeSeconds() : 0.0;

	const bool bIsArrestLine = LineId.StartsWith(TEXT("arrest_")) || LineId.StartsWith(TEXT("saf_"));
	if (APWRCharacter* PC = Cast<APWRCharacter>(PP))
	{
		// During an arrest, silence ALL non-arresting NPCs so only the arresting officer speaks clearly!
		if (PC->IsArrested() || PC->GetArrestStage() != EPWRArrestStage::None)
		{
			if (PC->GetDetainingOfficer() && PC->GetDetainingOfficer() != this)
			{
				return;
			}
		}
	}

	// Global single-speaker gate: only ONE NPC speaks at a time across the world (no overlapping crowd chorus!)
	if (!bIsArrestLine && Now < GWorldVoiceBusyUntil && GWorldCurrentSpeaker.IsValid() && GWorldCurrentSpeaker.Get() != this)
	{
		return;
	}

	// Prevent ambient coworker chatter from overlapping in a robotic chorus
	const bool bIsAmbient = LineId.StartsWith(TEXT("chat_")) || LineId.StartsWith(TEXT("rain_")) || LineId.StartsWith(TEXT("gawk_"));
	if (bIsAmbient && (Now - GLastAmbientVoiceTime) < 3.5)
	{
		return;
	}

	FString ResolvedId = LineId;
	float ClipDur = 2.2f;
	if (VoiceAudio && !LineId.IsEmpty())
	{
		if (USoundWave* Wave = LoadVoiceClip(VoiceProfile, LineId, W, LineSalt++, &ResolvedId))
		{
			if (VoiceAudio->IsPlaying()) VoiceAudio->Stop();
			VoiceAudio->SetSound(Wave);
			VoiceAudio->SetPitchMultiplier(1.0f);
			VoiceAudio->SetVolumeMultiplier(1.0f);
			VoiceAudio->Play();
			ClipDur = FMath::Clamp(Wave->Duration, 1.2f, 5.5f);
			LastSpokenLineId = ResolvedId;
			if (bIsAmbient) GLastAmbientVoiceTime = Now;
		}
	}

	GWorldCurrentSpeaker = this;
	GWorldVoiceBusyUntil = Now + ClipDur + 1.0;

	if (W && !ResolvedId.IsEmpty())
	{
		GRecentVoiceLineTimes.Add(ResolvedId, Now);
	}

	if (bShowOnScreen && !DisplayText.IsEmpty() && Dist <= 1450.f)
	{
		if (APWRCharacter* PC = Cast<APWRCharacter>(PP))
		{
			PC->SetOfficerSubtitle(PersonName, DisplayText, Dur);
		}
	}
}

struct FRoleVoiceEntry { const TCHAR* LineId; const TCHAR* Text; };

static void PickRoleGreeting(UWorld* World, EPWRRole R, int32& Salt, FString& OutLineId, FString& OutText, const FString* AvoidLineId = nullptr)
{
	static const FRoleVoiceEntry RO[] = {
		{TEXT("ro_0"), TEXT("Boards are quiet. Unit 2's holding steady at 100%.")},
		{TEXT("ro_1"), TEXT("Shift's been smooth so far. Knock on wood.")},
		{TEXT("ro_2"), TEXT("Need something from the Shift Supervisor, or just passing through?")},
		{TEXT("ro_3"), TEXT("Pressurizer level's right on the money today.")},
		{TEXT("ro_4"), TEXT("Just keeping an eye on the steam generator trends — everything's green.")},
		{TEXT("ro_5"), TEXT("Quiet control room is a happy control room, that's what I always say.")},
	};
	static const FRoleVoiceEntry SRO[] = {
		{TEXT("sro_0"), TEXT("Make it quick — shift turnover's in twenty minutes.")},
		{TEXT("sro_1"), TEXT("If you're not on the access list, stay with your escort.")},
		{TEXT("sro_2"), TEXT("Everything's in the green. Keep your head on a swivel.")},
		{TEXT("sro_3"), TEXT("We've got a surveillance test coming up, so keep the noise down.")},
		{TEXT("sro_4"), TEXT("Good to see you. Let me know if anything looks off out in the yard.")},
		{TEXT("sro_5"), TEXT("Stay sharp out there — zero-event shift is the goal.")},
	};
	static const FRoleVoiceEntry Aux[] = {
		{TEXT("aux_0"), TEXT("Just logging pump readings — watch the hose.")},
		{TEXT("aux_1"), TEXT("Aux building's a maze the first dozen times you walk it.")},
		{TEXT("aux_2"), TEXT("Heard that main feed pump bearing's running warm again.")},
		{TEXT("aux_3"), TEXT("Got about forty gauges left on this round.")},
		{TEXT("aux_4"), TEXT("Valve lineup's done — finally time for a breather.")},
		{TEXT("aux_5"), TEXT("Watch your step by the sump, floor's a little slick.")},
	};
	static const FRoleVoiceEntry Sec[] = {
		{TEXT("sec_0"), TEXT("Badge check. Keep it visible above the waist at all times.")},
		{TEXT("sec_1"), TEXT("Stay on the marked paths and out of restricted zones, alright?")},
		{TEXT("sec_2"), TEXT("Keep it smooth on my shift. We good?")},
		{TEXT("sec_3"), TEXT("Afternoon. Everything quiet on your side of the yard?")},
		{TEXT("sec_4"), TEXT("Just making my rounds. Let me know if you see anything unusual.")},
		{TEXT("sec_5"), TEXT("Remember to badge out when you leave the Protected Area.")},
	};
	static const FRoleVoiceEntry Maint[] = {
		{TEXT("maint_0"), TEXT("Work order's open and tagout's hung — don't touch it.")},
		{TEXT("maint_1"), TEXT("Seen a 3/4 wrench? Mine grew legs again.")},
		{TEXT("maint_2"), TEXT("Careful — 480-volt bus right behind that cabinet.")},
		{TEXT("maint_3"), TEXT("Replacing a packing gland on pump Bravo. Fun afternoon.")},
		{TEXT("maint_4"), TEXT("Always double-check your clearances before you turn a bolt.")},
		{TEXT("maint_5"), TEXT("Shop's backed up this week, but we're getting through it.")},
	};
	static const FRoleVoiceEntry Eng[] = {
		{TEXT("eng_0"), TEXT("Did you see the feed-pump vibration trend? Been weird since Tuesday.")},
		{TEXT("eng_1"), TEXT("Just walking down a calculation package.")},
		{TEXT("eng_2"), TEXT("Nice weather out by the Pacific today, huh?")},
		{TEXT("eng_3"), TEXT("Trying to track down a tiny pressure drop on the secondary side.")},
		{TEXT("eng_4"), TEXT("Nothing beats actually seeing the hardware instead of staring at spreadsheets.")},
		{TEXT("eng_5"), TEXT("Got a design review at three — wish me luck.")},
	};
	static const FRoleVoiceEntry HP[] = {
		{TEXT("hp_0"), TEXT("Frisk out when you leave the radiation control area. No exceptions.")},
		{TEXT("hp_1"), TEXT("Stay behind the yellow rope — dose rate's elevated over there.")},
		{TEXT("hp_2"), TEXT("Got your dosimeter clipped on? Good.")},
		{TEXT("hp_3"), TEXT("Just running a routine smear survey. Everything's clean so far.")},
		{TEXT("hp_4"), TEXT("Remember ALARA — time, distance, shielding.")},
		{TEXT("hp_5"), TEXT("Holler if your electronic dosimeter chirps at you.")},
	};
	static const FRoleVoiceEntry Fire[] = {
		{TEXT("fire_0"), TEXT("Fire watch. Hope nobody totals a car out on the road today.")},
		{TEXT("fire_1"), TEXT("That hydrant's tagged out — use the next one down.")},
		{TEXT("fire_2"), TEXT("Checking extinguishers on this level. All pressure gauges look good.")},
		{TEXT("fire_3"), TEXT("Boring day for the fire brigade is the best kind of day.")},
		{TEXT("fire_4"), TEXT("Keep those fire doors latched, alright?")},
		{TEXT("fire_5"), TEXT("Stay safe out there — call us the second you smell smoke.")},
	};
	static const FRoleVoiceEntry Chem[] = {
		{TEXT("chem_0"), TEXT("Pulling a secondary water sample. Don't bump the cart.")},
		{TEXT("chem_1"), TEXT("Lab's right around the corner if you need results.")},
		{TEXT("chem_2"), TEXT("Boron concentration's right where we want it.")},
		{TEXT("chem_3"), TEXT("Conductivity looks super clean on Unit 2 today.")},
		{TEXT("chem_4"), TEXT("Careful with those sample bottles — just drew 'em.")},
		{TEXT("chem_5"), TEXT("Water chemistry's looking textbook this shift.")},
	};
	static const FRoleVoiceEntry Vis[] = {
		{TEXT("vis_0"), TEXT("Man, pictures really don't do these domes justice.")},
		{TEXT("vis_1"), TEXT("Hey there! Crazy big facility you guys have got.")},
		{TEXT("vis_2"), TEXT("First time on a nuclear plant tour — this place is awesome.")},
		{TEXT("vis_3"), TEXT("You can hear the ocean right from the parking lot!")},
		{TEXT("vis_4"), TEXT("How many people work out here? Feels like a whole city.")},
		{TEXT("vis_5"), TEXT("Excuse me — am I allowed to take photos out by the seawall?")},
	};

	const FRoleVoiceEntry* Arr = Vis;
	int32 Count = 6;
	const TCHAR* Prefix = TEXT("vis");
	switch (R)
	{
	case EPWRRole::ControlRoomOperator: Arr = RO;    Count = 6; Prefix = TEXT("ro");    break;
	case EPWRRole::ShiftSupervisor:     Arr = SRO;   Count = 6; Prefix = TEXT("sro");   break;
	case EPWRRole::FieldOperator:       Arr = Aux;   Count = 6; Prefix = TEXT("aux");   break;
	case EPWRRole::SecurityOfficer:     Arr = Sec;   Count = 6; Prefix = TEXT("sec");   break;
	case EPWRRole::Maintenance:         Arr = Maint; Count = 6; Prefix = TEXT("maint"); break;
	case EPWRRole::Engineer:            Arr = Eng;   Count = 6; Prefix = TEXT("eng");   break;
	case EPWRRole::HealthPhysicist:     Arr = HP;    Count = 6; Prefix = TEXT("hp");    break;
	case EPWRRole::Firefighter:         Arr = Fire;  Count = 6; Prefix = TEXT("fire");  break;
	case EPWRRole::Chemist:             Arr = Chem;  Count = 6; Prefix = TEXT("chem");  break;
	default:                            Arr = Vis;   Count = 6; Prefix = TEXT("vis");   break;
	}
	const int32 Idx = PickFreshVariant(World, Prefix, Count, Salt++, AvoidLineId);
	OutLineId = Arr[Idx].LineId;
	OutText = Arr[Idx].Text;
}

FString APWRNPC::TalkToPlayer(AActor* Player)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return FString();
	SetActorTickInterval(0.f);
	if (UCharacterMovementComponent* CMC = GetCharacterMovement()) CMC->SetComponentTickInterval(0.f);
	auto SpeakReturn = [&](const FString& LineId, const FString& RawLine) -> FString
	{
		SpeakVoiced(LineId, RawLine, FColor::White, 4.5f, false);
		return FString::Printf(TEXT("%s: \"%s\""), *PersonName, *RawLine);
	};
	if (State == EPWRNPCState::Hostile)
	{
		static const TCHAR* FightLines[] = {
			TEXT("Alright, that's enough! Step up!"),
			TEXT("You asked for it!"),
			TEXT("Okay, now you've crossed the line!"),
			TEXT("That's it — let's go!"),
			TEXT("You're not talking to me like that!"),
		};
		const int32 Idx = PickFreshVariant(GetWorld(), TEXT("fight"), 5, LineSalt++, &LastSpokenLineId);
		return SpeakReturn(FString::Printf(TEXT("fight_%d"), Idx), FightLines[Idx]);
	}
	if (State == EPWRNPCState::Fleeing)
	{
		static const TCHAR* Scared[] = {
			TEXT("Whoa, leave me alone!"),
			TEXT("Security! Somebody help!"),
			TEXT("Hey, get away from me!"),
			TEXT("I don't want any trouble — stay back!"),
			TEXT("Somebody call Security right now!"),
		};
		const int32 Idx = PickFreshVariant(GetWorld(), TEXT("flee"), 5, LineSalt++, &LastSpokenLineId);
		return SpeakReturn(FString::Printf(TEXT("flee_%d"), Idx), Scared[Idx]);
	}
	State = EPWRNPCState::Talking;
	StateTimer = 5.5f;
	FocusTarget = Player;
	GetCharacterMovement()->StopMovementImmediately();
	++GreetCount;
	UpdateTag();

	if (GSecurityAlert > 0 && JobRole == EPWRRole::SecurityOfficer)
	{
		State = EPWRNPCState::Hostile;
		StateTimer = 25.f;
		UpdateTag();
		return SpeakReturn(TEXT("sec_engage"), TEXT("Security! Stop right there! Hands where I can see 'em!"));
	}
	if (Annoyance > 0)
	{
		Annoyance = FMath::Max(0, Annoyance - 1);
		static const TCHAR* CalmLines[] = {
			TEXT("Alright, alright... just keep it professional next time."),
			TEXT("Okay, we're good. Just take a breath, alright?"),
			TEXT("Fair enough. Let's just forget it and get back to work."),
			TEXT("Yeah, okay — no harm done. Have a good shift."),
		};
		const int32 Idx = PickFreshVariant(GetWorld(), TEXT("calm"), 4, LineSalt++, &LastSpokenLineId);
		return SpeakReturn(FString::Printf(TEXT("calm_%d"), Idx), CalmLines[Idx]);
	}
	if (GreetCount >= 3)
	{
		static const TCHAR* FollowUps[] = {
			TEXT("You still hanging around? I've got work to do."),
			TEXT("Nice chatting, but my supervisor's watching."),
			TEXT("Do you have somewhere you need to be?"),
			TEXT("Hey, I've gotta get back to my rounds."),
			TEXT("Anything else, or are we all set?"),
			TEXT("I'd love to chat, but the checklist isn't gonna sign itself."),
		};
		const int32 Idx = PickFreshVariant(GetWorld(), TEXT("follow"), 6, GreetCount + LineSalt++, &LastSpokenLineId);
		return SpeakReturn(FString::Printf(TEXT("follow_%d"), Idx), FollowUps[Idx]);
	}
	FString Lid, Txt;
	PickRoleGreeting(GetWorld(), JobRole, LineSalt, Lid, Txt, &LastSpokenLineId);
	return SpeakReturn(Lid, Txt);
}

FString APWRNPC::AntagonizeByPlayer(AActor* Player)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return FString();
	SetActorTickInterval(0.f);
	if (UCharacterMovementComponent* CMC = GetCharacterMovement()) CMC->SetComponentTickInterval(0.f);
	auto SpeakReturn = [&](const FString& LineId, const FString& RawLine) -> FString
	{
		SpeakVoiced(LineId, RawLine, FColor(255, 195, 95), 4.5f, false);
		return FString::Printf(TEXT("%s: \"%s\""), *PersonName, *RawLine);
	};
	FocusTarget = Player;
	++Annoyance;
	GetCharacterMovement()->StopMovementImmediately();

	if (Annoyance == 1)
	{
		State = EPWRNPCState::Annoyed;
		StateTimer = 6.5f;
		UpdateTag();
		static const TCHAR* Warn[] = {
			TEXT("Excuse me? What's your problem?"),
			TEXT("Hey, back off before I call Security."),
			TEXT("Whoa, easy! Just keep walking, alright?"),
			TEXT("Don't start with me today, I'm not in the mood."),
			TEXT("You really want to do this on plant grounds? Walk away."),
			TEXT("Watch your mouth, pal. Keep it moving."),
		};
		const int32 Idx = PickFreshVariant(GetWorld(), TEXT("warn"), 6, LineSalt++, &LastSpokenLineId);
		return SpeakReturn(FString::Printf(TEXT("warn_%d"), Idx), Warn[Idx]);
	}

	// Escalation! Brave/Security fight back; timid civilians panic and run!
	if (bBrave || JobRole == EPWRRole::SecurityOfficer)
	{
		State = EPWRNPCState::Hostile;
		StateTimer = 22.f;
		UpdateTag();
		if (JobRole == EPWRRole::SecurityOfficer)
		{
			AddSecurityAlert(1);
			return SpeakReturn(TEXT("sec_engage"), TEXT("Security! Stop right there! Hands where I can see 'em!"));
		}
		static const TCHAR* FightLines[] = {
			TEXT("Alright, that's enough! Step up!"),
			TEXT("You asked for it!"),
			TEXT("Okay, now you've crossed the line!"),
			TEXT("That's it — let's go!"),
			TEXT("You're not talking to me like that!"),
		};
		const int32 Idx = PickFreshVariant(GetWorld(), TEXT("fight"), 5, LineSalt++, &LastSpokenLineId);
		return SpeakReturn(FString::Printf(TEXT("fight_%d"), Idx), FightLines[Idx]);
	}
	else
	{
		State = EPWRNPCState::Fleeing;
		StateTimer = 14.f;
		DangerOrigin = Player ? Player->GetActorLocation() : GetActorLocation();
		UpdateTag();
		static const TCHAR* Scared[] = {
			TEXT("Whoa, leave me alone!"),
			TEXT("Security! Somebody help!"),
			TEXT("Hey, get away from me!"),
			TEXT("I don't want any trouble — stay back!"),
			TEXT("Somebody call Security right now!"),
		};
		const int32 Idx = PickFreshVariant(GetWorld(), TEXT("flee"), 5, LineSalt++, &LastSpokenLineId);
		return SpeakReturn(FString::Printf(TEXT("flee_%d"), Idx), Scared[Idx]);
	}
}

void APWRNPC::ReceiveMeleeHit(AActor* Attacker, const FVector& Impulse, float Damage)
{
	if (State == EPWRNPCState::SeatedDriver) return;
	SetActorTickInterval(0.f);
	if (UCharacterMovementComponent* CMC = GetCharacterMovement()) CMC->SetComponentTickInterval(0.f);
	Health = FMath::Max(0.f, Health - Damage);
	const bool bPlayerAttacker = IsPlayerCrimeSource(Attacker);
	if (bPlayerAttacker) PendingGrudge = Attacker; // only the player earns a grudge; an AI car bump is an accident

	if (Health <= 35.f || Impulse.Size() > 380.f)
	{
		PWRRagdoll(Impulse, (Health <= 0.f) ? 8.f : 4.2f);
		SpeakVoiced(Health <= 0.f ? TEXT("hit_car_1") : TEXT("hit_car_0"),
			Health <= 0.f ? TEXT("Ugh, I need medical assistance!") : TEXT("Oof! Watch it!"),
			FColor(255, 110, 90), 3.f);
	}
	else
	{
		// Stagger back with real motion-captured hit-reaction animation + escalate immediately!
		LaunchCharacter(Impulse * 0.65f + FVector(0, 0, 110.f), true, false);
		PlayRoleAnim(
			(Impulse.Size() > 300.f)
				? TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Hvy_01.MM_HitReact_Front_Hvy_01")
				: TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_01.MM_HitReact_Front_Med_01"),
			false);
		if (!bPlayerAttacker)
		{
			// Hit by an ordinary AI/traffic car: a startled stagger, no fight and no grudge against the player.
		}
		else if (bBrave || JobRole == EPWRRole::SecurityOfficer)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 24.f;
			FocusTarget = Attacker;
			const int32 Idx = PickFreshVariant(GetWorld(), TEXT("fight"), 2, LineSalt++);
			SpeakVoiced(FString::Printf(TEXT("fight_%d"), Idx),
				Idx == 0 ? TEXT("Alright, that's enough! Step up!") : TEXT("You asked for it!"),
				FColor(255, 95, 70), 3.5f);
		}
		else
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 16.f;
			DangerOrigin = Attacker ? Attacker->GetActorLocation() : GetActorLocation();
			const int32 Idx = PickFreshVariant(GetWorld(), TEXT("flee"), 2, LineSalt++);
			SpeakVoiced(FString::Printf(TEXT("flee_%d"), Idx),
				Idx == 0 ? TEXT("Whoa — leave me alone!") : TEXT("Security! Somebody help!"),
				FColor(255, 180, 90), 3.5f);
		}
		UpdateTag();
	}

	BroadcastWorldEvent(GetWorld(), GetActorLocation(), 2400.f, 2, Attacker);
}

void APWRNPC::SetSeatedInVehicle(APWRVehicle* Car)
{
	if (!Car) return;
	SeatedVehicle = Car;
	State = EPWRNPCState::SeatedDriver;
	bRagdoll = false;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetAllBodiesSimulatePhysics(false);
	}
	if (Tag) Tag->SetVisibility(false);
	if (ToolProp) ToolProp->SetVisibility(false);
	StopRoleAnim();
	// Attach cleanly inside the left-hand driver seat behind the steering wheel!
	AttachToComponent(Car->Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeLocation(Car->GetDriverSeatLocalPos());
	SetActorRelativeRotation(FRotator(0.f, 0.f, 0.f));
	APWRVehicle::SetCharacterSeatedVisuals(this, true); // squash to seated height: no heads through the roof
}

void APWRNPC::BeginHijackPullOut()
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	APWRVehicle::SetCharacterSeatedVisuals(this, false);
	SeatedVehicle.Reset();
	if (Tag) Tag->SetVisibility(true);
	State = EPWRNPCState::Annoyed;
	const int32 Idx = PickFreshVariant(GetWorld(), TEXT("hijack"), 2, LineSalt++);
	SpeakVoiced(FString::Printf(TEXT("hijack_%d"), Idx),
		Idx == 0 ? TEXT("Hey! What are you doing?! Get off me!") : TEXT("Stop! Help — someone is taking my car!"),
		FColor(255, 95, 70), 4.5f);
}

void APWRNPC::ReceiveVehicleHit(AActor* Vehicle, const FVector& Impulse, float ImpactSpeedCms)
{
	if (State == EPWRNPCState::SeatedDriver) return;
	// Speed-proportional real pedestrian injury! (Car takes zero damage; person takes real impact injury)
	const float Mph = ImpactSpeedCms * 0.0223694f;
	const float Dmg = FMath::Clamp(Mph * 2.8f, 12.f, 100.f);
	Health = FMath::Max(0.f, Health - Dmg);
	const bool bPlayerAttacker = IsPlayerCrimeSource(Vehicle);
	if (bPlayerAttacker) PendingGrudge = Vehicle;

	const float RagDur = (Health <= 1.f) ? 14.f : FMath::Clamp(3.5f + Mph * 0.14f, 3.5f, 10.f);
	PWRRagdoll(Impulse, RagDur);

	if (Health <= 1.f)
	{
		SpeakVoiced(TEXT("hit_car_1"), TEXT("Ugh... need medical assistance!"), FColor(255, 70, 60), 4.f);
	}
	else
	{
		SpeakVoiced(TEXT("hit_car_0"), TEXT("Oof! Watch where you're driving!"), FColor(255, 160, 75), 3.5f);
	}
	if (bPlayerAttacker)
	{
		BroadcastWorldEvent(GetWorld(), GetActorLocation(), 2400.f, 2, Vehicle);
	}
}

void APWRNPC::OnSecurityPortalAlarm(AActor* Subject, const FVector& PortalLoc, bool bProhibited, const FString& DetectedItems)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return;
	FocusTarget = Subject;
	DangerOrigin = PortalLoc;
	if (bProhibited)
	{
		State = EPWRNPCState::Hostile;
		StateTimer = 18.f;
		if (IsPlayerCrimeSource(Subject)) AddSecurityAlert(1);
		SpeakVoiced(TEXT("saf_contraband"),
			FString::Printf(TEXT("Stop right there! Prohibited item detected (%s)! Step back now!"), *DetectedItems),
			FColor(255, 70, 55), 5.f);
	}
	else if (DetectedItems.Equals(TEXT("NO_BADGE")))
	{
		State = EPWRNPCState::Talking;
		StateTimer = 5.5f;
		SpeakVoiced(TEXT("saf_badge"),
			TEXT("No badge detected. Equip your plant badge before entering the Protected Area."),
			FColor(255, 185, 75), 4.8f);
	}
	else
	{
		State = EPWRNPCState::Talking;
		StateTimer = 6.5f;
		SpeakVoiced(TEXT("saf_metal"),
			FString::Printf(TEXT("Hold on — you tripped the metal detector with %s. Unequip metal items before passing through."), *DetectedItems),
			FColor(255, 200, 75), 5.f);
	}
	UpdateTag();
}

void APWRNPC::FinishHijackThrow(const FVector& Impulse, AActor* Hijacker)
{
	PendingGrudge = Hijacker;
	PWRRagdoll(Impulse, 3.6f);
	BroadcastWorldEvent(GetWorld(), GetActorLocation(), 3200.f, 2, Hijacker);
}

void APWRNPC::OnWorldEvent(const FVector& Origin, int32 EventType, AActor* SourceActor)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return;
	const float Dist = FVector::Dist(GetActorLocation(), Origin);

	if (EventType == 1) // Fire / Explosion
	{
		// Firefighters DO NOT FLEE — they sprint straight to the burning car to extinguish it!
		if (JobRole == EPWRRole::Firefighter)
		{
			if (APWRVehicle* BurnCar = Cast<APWRVehicle>(SourceActor))
			{
				TargetFireCar = BurnCar;
				State = EPWRNPCState::Extinguishing;
				StateTimer = 30.f;
				StopRoleAnim();
				if (BarkCooldown <= 0.f)
				{
					BarkCooldown = 5.f;
					SpeakVoiced(TEXT("fire_resp"), TEXT("Fire brigade responding! Clear the area!"), FColor(255, 145, 55), 4.f);
				}
				UpdateTag();
				return;
			}
		}
		StopRoleAnim();
		State = EPWRNPCState::Fleeing;
		StateTimer = 16.f;
		DangerOrigin = Origin;
		if (BarkCooldown <= 0.f && Dist < 2400.f && !WasSpokenRecently(GetWorld(), TEXT("witness_1"), 4.0))
		{
			BarkCooldown = 6.f;
			SpeakVoiced(TEXT("witness_1"), TEXT("Watch out! Run!"), FColor(255, 130, 50), 3.8f);
		}
		UpdateTag();
		return;
	}

	if (EventType == 0) // Car Crash
	{
		if (JobRole == EPWRRole::SecurityOfficer && Dist < 3600.f && State == EPWRNPCState::Routine)
		{
			StopRoleAnim();
			State = EPWRNPCState::Gawking;
			StateTimer = 11.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f)
			{
				BarkCooldown = 6.f;
				SpeakVoiced(TEXT("sec_1"), TEXT("Security responding to vehicle collision — stand clear!"), FColor(255, 210, 100), 3.8f);
			}
			UpdateTag();
			return;
		}
		if (Dist < 750.f)
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 8.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f && !WasSpokenRecently(GetWorld(), TEXT("witness_1"), 3.0))
			{
				BarkCooldown = 5.f;
				SpeakVoiced(TEXT("witness_1"), TEXT("Watch out! Run!"), FColor(255, 200, 90), 3.f);
			}
		}
		else if (State == EPWRNPCState::Routine || State == EPWRNPCState::Talking)
		{
			State = EPWRNPCState::Gawking;
			StateTimer = 9.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f && Dist < 1800.f)
			{
				BarkCooldown = 7.f;
				const int32 Idx = PickFreshVariant(GetWorld(), TEXT("gawk"), 2, LineSalt++);
				if (!WasSpokenRecently(GetWorld(), FString::Printf(TEXT("gawk_%d"), Idx), 5.0))
				{
					SpeakVoiced(FString::Printf(TEXT("gawk_%d"), Idx),
						Idx == 0 ? TEXT("Whoa! Did you see that crash?!") : TEXT("Somebody call medical — that looked rough!"),
						FColor(240, 230, 180), 3.6f);
				}
			}
		}
		UpdateTag();
		return;
	}

	if (EventType == 2) // Crime: hijack, assault, hit-and-run (player-caused only; AI collisions are just accidents)
	{
		const bool bPlayerCrime = IsPlayerCrimeSource(SourceActor);
		if (!bPlayerCrime)
		{
			if (Dist < 1200.f && (State == EPWRNPCState::Routine || State == EPWRNPCState::Talking))
			{
				State = EPWRNPCState::Gawking;
				StateTimer = 6.f;
				DangerOrigin = Origin;
			}
			UpdateTag();
			return;
		}
		if (JobRole == EPWRRole::SecurityOfficer)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 28.f;
			FocusTarget = SourceActor;
			if (BarkCooldown <= 0.f && !WasSpokenRecently(GetWorld(), TEXT("sec_engage"), 4.0))
			{
				BarkCooldown = 6.f;
				SpeakVoiced(TEXT("sec_engage"), TEXT("Security! Stop right there! Hands up!"), FColor(255, 80, 60), 4.f);
			}
		}
		else if (Dist < 1800.f && State != EPWRNPCState::Hostile)
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 14.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f && Dist < 1200.f)
			{
				BarkCooldown = 6.f;
				const int32 Idx = PickFreshVariant(GetWorld(), TEXT("witness"), 2, LineSalt++);
				if (!WasSpokenRecently(GetWorld(), FString::Printf(TEXT("witness_%d"), Idx), 5.0))
				{
					SpeakVoiced(FString::Printf(TEXT("witness_%d"), Idx),
						Idx == 0 ? TEXT("Oh my god, call Security!") : TEXT("Watch out! Run!"),
						FColor(255, 190, 100), 3.5f);
				}
			}
		}
		UpdateTag();
		return;
	}

	if (EventType == 3 && Dist < 1200.f) // Loud car horn
	{
		State = EPWRNPCState::Dodging;
		StateTimer = 1.6f;
		DodgeDir = (GetActorLocation() - Origin).GetSafeNormal2D();
		if (BarkCooldown <= 0.f && Dist < 750.f)
		{
			BarkCooldown = 4.5f;
			const int32 Idx = PickFreshVariant(GetWorld(), TEXT("horn"), 2, LineSalt++);
			SpeakVoiced(FString::Printf(TEXT("horn_%d"), Idx),
				Idx == 0 ? TEXT("Alright, alright, I'm moving!") : TEXT("Easy on the horn!"),
				FColor(255, 225, 130), 3.f);
		}
		UpdateTag();
	}
}

void APWRNPC::BroadcastWorldEvent(UWorld* World, const FVector& Origin, float Radius, int32 EventType, AActor* SourceActor)
{
	if (!World) return;
	if (EventType == 2 && IsPlayerCrimeSource(SourceActor))
	{
		AddSecurityAlert(1);
	}
	for (TActorIterator<APWRNPC> It(World); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), Origin) <= Radius)
		{
			It->OnWorldEvent(Origin, EventType, SourceActor);
		}
	}
}

void APWRNPC::UpdateTag()
{
	if (!Tag) return;
	FColor Col(235, 240, 255);
	if (State == EPWRNPCState::Hostile) Col = FColor(255, 85, 75);
	else if (State == EPWRNPCState::Fleeing) Col = FColor(255, 200, 80);
	else if (State == EPWRNPCState::Annoyed) Col = FColor(255, 160, 75);
	Tag->SetTextRenderColor(Col);
	// Compact Name + Role ONLY (no giant "Heading to: ..." clutter!)
	Tag->SetText(FText::FromString(FString::Printf(TEXT("%s\n%s"), *PersonName, *GetRoleTitle())));
}

void APWRNPC::PWRRagdoll(FVector Impulse, float DurationSec)
{
	SetActorTickInterval(0.f);
	if (bRagdoll)
	{
		if (USkeletalMeshComponent* M = GetMesh())
		{
			M->AddImpulse(Impulse * 0.6f, NAME_None, true);
		}
		RagdollLeft = FMath::Max(RagdollLeft, DurationSec * 0.6f);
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

static void RecoverNPCRagdoll(ACharacter* C)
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
		M->SetRelativeLocation(FVector(0, 0, -96.f));
		M->SetRelativeRotation(FRotator(0, -90.f, 0));
	}
	// Trace down to clean ground so recovered NPC never spawns floating or sunk
	FHitResult GH;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRNPCRecover), false, C);
	if (C->GetWorld()->LineTraceSingleByChannel(GH, Loc + FVector(0, 0, 80.f), Loc - FVector(0, 0, 300.f), ECC_WorldStatic, Q))
	{
		Loc.Z = GH.ImpactPoint.Z + 94.f;
	}
	C->SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
	C->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

void APWRNPC::FaceActor(AActor* Target, float Dt, float Rate)
{
	if (!Target) return;
	FVector To = Target->GetActorLocation() - GetActorLocation();
	To.Z = 0.f;
	if (To.SizeSquared() > 4.f)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, Rate));
	}
}

bool APWRNPC::CheckOncomingTraffic(FVector& OutDodgeDir) const
{
	UWorld* W = GetWorld();
	if (!W) return false;
	const FVector MyLoc = GetActorLocation();
	for (TActorIterator<APWRVehicle> It(W); It; ++It)
	{
		const float Spd = It->SpeedCms();
		if (Spd < 350.f) continue;
		const FVector ToMe = MyLoc - It->GetActorLocation();
		const float Dist = ToMe.Size2D();
		if (Dist > 1500.f || Dist < 80.f) continue;
		const FVector VDir = It->GetVelocityVec().GetSafeNormal2D();
		const float Along = FVector::DotProduct(ToMe, VDir);
		if (Along < 0.f || Along > 1400.f) continue;
		const FVector Lat = ToMe - VDir * Along;
		if (Lat.Size2D() < 230.f)
		{
			// Dive perpendicular away from the vehicle's centerline!
			FVector Side = FVector(-VDir.Y, VDir.X, 0.f);
			if (FVector::DotProduct(Side, Lat) < 0.f) Side = -Side;
			OutDodgeDir = Side.GetSafeNormal();
			return true;
		}
	}
	return false;
}

FVector APWRNPC::AvoidSteer(const FVector& DesiredDir) const
{
	UWorld* W = GetWorld();
	if (!W || DesiredDir.IsNearlyZero()) return DesiredDir;
	const FVector MyLoc = GetActorLocation();
	const FVector Start = MyLoc + FVector(0, 0, 15.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRNPCAvoid), false, this);
	FHitResult Hit;
	const float Probe = 135.f;

	// Gentle crowd separation so NPCs don't pile up & twitch inside corners together
	FVector Sep = FVector::ZeroVector;
	for (TActorIterator<APWRNPC> It(W); It; ++It)
	{
		const APWRNPC* Other = *It;
		if (!Other || Other == this) continue;
		FVector Diff = MyLoc - Other->GetActorLocation();
		Diff.Z = 0.f;
		const float D2 = Diff.SizeSquared();
		if (D2 > 1.f && D2 < 95.f * 95.f)
		{
			const float D = FMath::Sqrt(D2);
			Sep += (Diff / D) * ((95.f - D) / 95.f) * 0.65f;
		}
	}

	FVector GoalDir = (DesiredDir + Sep).GetSafeNormal2D();
	if (GoalDir.IsNearlyZero()) GoalDir = DesiredDir.GetSafeNormal2D();

	FVector Chosen = GoalDir;
	if (W->SweepSingleByChannel(Hit, Start, Start + GoalDir * Probe, FQuat::Identity,
		ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), Q))
	{
		// Commit to LastAvoidSign side first so NPCs smoothly wrap around corners instead of oscillating +35/-35!
		const float S = (LastAvoidSign >= 0.f) ? 1.f : -1.f;
		const float Angles[] = { 35.f * S, 70.f * S, 110.f * S, -35.f * S, -70.f * S, -110.f * S };
		bool bFound = false;
		for (float Deg : Angles)
		{
			const FVector Cand = GoalDir.RotateAngleAxis(Deg, FVector::UpVector);
			if (!W->SweepSingleByChannel(Hit, Start, Start + Cand * Probe, FQuat::Identity,
				ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), Q))
			{
				Chosen = Cand;
				LastAvoidSign = (Deg >= 0.f) ? 1.f : -1.f;
				bFound = true;
				break;
			}
		}
		if (!bFound)
		{
			Chosen = GoalDir.RotateAngleAxis(150.f * S, FVector::UpVector);
		}
	}

	// Smooth steering direction across frames to eliminate rapid left/right twitching
	if (SmoothedSteerDir.IsNearlyZero())
	{
		SmoothedSteerDir = Chosen;
	}
	else
	{
		const float Dt = FMath::Clamp(W->GetDeltaSeconds(), 0.005f, 0.1f);
		SmoothedSteerDir = FMath::VInterpTo(SmoothedSteerDir, Chosen, Dt, 6.5f).GetSafeNormal2D();
		if (SmoothedSteerDir.IsNearlyZero()) SmoothedSteerDir = Chosen;
	}
	return SmoothedSteerDir;
}

void APWRNPC::Tick(float Dt)
{
	Super::Tick(Dt);

	if (State == EPWRNPCState::SeatedDriver)
	{
		SetActorTickInterval(0.25f);
		return; // Driven by vehicle attachment
	}

	// Distance-based CPU/AI/Animation throttling across all active players (preserves 60Hz+ close-up fidelity)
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

	const bool bHighPriorityState = bRagdoll
		|| State == EPWRNPCState::Hostile
		|| State == EPWRNPCState::Fleeing
		|| State == EPWRNPCState::Talking
		|| State == EPWRNPCState::Dodging
		|| State == EPWRNPCState::Extinguishing;

	float DesiredTickInterval = 0.f;
	if (bHighPriorityState && NearestPlayerDistSq < 9500.f * 9500.f)
	{
		DesiredTickInterval = 0.f;
	}
	else if (NearestPlayerDistSq > 16000.f * 16000.f)
	{
		DesiredTickInterval = 0.35f; // > 160 m: ~3 Hz background patrol
	}
	else if (NearestPlayerDistSq > 7500.f * 7500.f)
	{
		DesiredTickInterval = 0.12f; // 75-160 m: ~8 Hz
	}
	else if (NearestPlayerDistSq > 3000.f * 3000.f)
	{
		DesiredTickInterval = 0.045f; // 30-75 m: ~22 Hz
	}

	if (!FMath::IsNearlyEqual(GetActorTickInterval(), DesiredTickInterval, 0.005f))
	{
		SetActorTickInterval(DesiredTickInterval);
		if (UCharacterMovementComponent* CMC = GetCharacterMovement())
		{
			CMC->SetComponentTickInterval(DesiredTickInterval);
		}
	}

	// Natural procedural turn-lean & subtle breathing sway on standing/walking NPCs (only needed within 45 m!)
	if (!bRagdoll && GetMesh() && NearestPlayerDistSq < 4500.f * 4500.f)
	{
		const float CurY = GetActorRotation().Yaw;
		const float YawRate = FMath::FindDeltaAngleDegrees(PrevNPCYaw, CurY) / FMath::Max(Dt, 0.001f);
		PrevNPCYaw = CurY;
		const float SpdFrac = FMath::Clamp(GetVelocity().Size2D() / 320.f, 0.f, 1.f);
		SmoothedNPCLean = FMath::FInterpTo(SmoothedNPCLean, FMath::Clamp(-YawRate * 0.018f * SpdFrac, -5.5f, 5.5f), Dt, 7.f);
		const float IdleBreath = FMath::Sin(GetWorld()->GetTimeSeconds() * 2.0f + float(LineSalt & 15)) * 0.5f;
		GetMesh()->SetRelativeRotation(FRotator(SmoothedNPCLean, -90.f, -SpdFrac * 2.2f + IdleBreath));
	}

	BarkCooldown = FMath::Max(0.f, BarkCooldown - Dt);
	AttackCooldown = FMath::Max(0.f, AttackCooldown - Dt);
	RoleInteractCooldown = FMath::Max(0.f, RoleInteractCooldown - Dt);
	BumpCooldown = FMath::Max(0.f, BumpCooldown - Dt);
	SpaceCooldown = FMath::Max(0.f, SpaceCooldown - Dt);
	ClimbReactCooldown = FMath::Max(0.f, ClimbReactCooldown - Dt);
	ContrabandSpotCooldown = FMath::Max(0.f, ContrabandSpotCooldown - Dt);
	RainBarkCooldown = FMath::Max(0.f, RainBarkCooldown - Dt);
	if (BumpCount > 0)
	{
		BumpDecayTimer -= Dt;
		if (BumpDecayTimer <= 0.f) { BumpCount = FMath::Max(0, BumpCount - 1); BumpDecayTimer = 14.f; }
	}
	if (FlashTimer > 0.f)
	{
		FlashTimer -= Dt;
		if (CameraFlash) CameraFlash->SetIntensity(FlashTimer > 0.f ? 26000.f * (FlashTimer / 0.14f) : 0.f);
	}

	// Billboard compact nametag ONLY when player is within 5.5 m AND has unobstructed line-of-sight (never through walls/ceilings!)
	if (APlayerCameraManager* CM = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector CamLoc = CM->GetCameraLocation();
		const FVector TagLoc = Tag->GetComponentLocation();
		const float CamDist = FVector::Dist(CamLoc, GetActorLocation());
		bool bShowTag = false;
		if (CamDist < 550.f)
		{
			FHitResult LOS;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRNPCTagLOS), false, this);
			if (APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0)) Q.AddIgnoredActor(PP);
			bShowTag = !GetWorld()->LineTraceSingleByChannel(LOS, CamLoc, TagLoc, ECC_WorldStatic, Q);
		}
		Tag->SetVisibility(bShowTag);
		if (bShowTag)
		{
			FVector ToCam = CamLoc - TagLoc;
			ToCam.Z = 0.f;
			if (!ToCam.IsNearlyZero()) Tag->SetWorldRotation(ToCam.Rotation());
		}
	}

	if (!HasAuthority())
	{
		return; // AI, patrol, dodging & combat run authoritatively on the Listen Server
	}

	if (bRagdoll)
	{
		RagdollLeft -= Dt;
		if (RagdollLeft <= 0.f)
		{
			bRagdoll = false;
			Health = FMath::Max(Health, 60.f);
			RecoverNPCRagdoll(this);
			if (AActor* Grudge = PendingGrudge.Get())
			{
				PendingGrudge.Reset();
				FocusTarget = Grudge;
				if (bBrave || JobRole == EPWRRole::SecurityOfficer)
				{
					State = EPWRNPCState::Hostile;
					StateTimer = 26.f;
					SayLine(TEXT("YOU'RE NOT GETTING AWAY WITH THAT!!"), FColor(255, 85, 65), 4.f);
				}
				else
				{
					State = EPWRNPCState::Fleeing;
					StateTimer = 14.f;
					DangerOrigin = Grudge->GetActorLocation();
					SayLine(TEXT("OH GOD — STAY AWAY FROM ME!!"), FColor(255, 190, 90), 3.8f);
				}
				UpdateTag();
			}
		}
		return;
	}

	// Global security alert tick (run once via first security officer or player check)
	if (JobRole == EPWRRole::SecurityOfficer && GSecurityAlert > 0)
	{
		APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0);
		const bool bClose = PP && FVector::Dist(PP->GetActorLocation(), GetActorLocation()) < 3800.f;
		if (bClose && State != EPWRNPCState::Hostile && DetentionGuardTimer <= 0.f)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 25.f;
			FocusTarget = PP;
			UpdateTag();
		}
		TickGlobalAlert(Dt * 0.15f, bClose);
	}

	// ---- ACTIVE DETENTION GUARD DUTY (standing outside Holding Cell 01 watching the detainee!)
	if (DetentionGuardTimer > 0.f)
	{
		DetentionGuardTimer -= Dt;
		UCharacterMovementComponent* MvGuard = GetCharacterMovement();
		if (MvGuard) MvGuard->MaxWalkSpeed = PaceSpeed;
		const float DistToPost = FVector::Dist2D(GetActorLocation(), DetentionPostLoc);
		if (DistToPost > 45.f)
		{
			const FVector PostDir = (DetentionPostLoc - GetActorLocation()).GetSafeNormal2D();
			AddMovementInput(PostDir, 1.f);
		}
		else if (AActor* Det = DetentionTarget.Get())
		{
			FaceActor(Det, Dt, 9.f);
		}
		if (DetentionGuardTimer <= 0.f)
		{
			ReleaseDetentionGuard();
		}
		return;
	}

	// Physical bump/sprint-slam, personal space, eye-contact, car-climbing, open-contraband sighting & rain awareness!
	TickPlayerBumpAndSocialAwareness(Dt);
	if (bRagdoll) return;

	// Active oncoming vehicle dodge scan (5 Hz)
	TrafficScanAccum += Dt;
	if (TrafficScanAccum >= 0.18f && State != EPWRNPCState::Dodging)
	{
		TrafficScanAccum = 0.f;
		FVector DDir;
		if (CheckOncomingTraffic(DDir))
		{
			State = EPWRNPCState::Dodging;
			StateTimer = 1.2f;
			DodgeDir = DDir;
			if (BarkCooldown <= 0.f)
			{
				BarkCooldown = 3.5f;
				SpeakVoiced(TEXT("witness_1"), TEXT("Whoa! Watch it!"), FColor(255, 220, 90), 2.5f);
			}
			UpdateTag();
		}
	}

	UCharacterMovementComponent* Mv = GetCharacterMovement();

	// ---- DODGING ONCOMING CARS
	if (State == EPWRNPCState::Dodging)
	{
		StopRoleAnim();
		Mv->MaxWalkSpeed = 520.f;
		AddMovementInput(AvoidSteer(DodgeDir), 1.f);
		StateTimer -= Dt;
		if (StateTimer <= 0.f)
		{
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
		}
		return;
	}

	// ---- FIRE BRIGADE: SPRINT TO BURNING CAR & EXTINGUISH FIRE!
	if (State == EPWRNPCState::Extinguishing)
	{
		APWRVehicle* BurnCar = TargetFireCar.Get();
		StateTimer -= Dt;
		if (!BurnCar || !BurnCar->bOnFire || StateTimer <= 0.f)
		{
			StopRoleAnim();
			TargetFireCar.Reset();
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
			return;
		}
		const FVector ToCar = BurnCar->GetActorLocation() - GetActorLocation();
		const float DistCar = ToCar.Size2D();
		if (DistCar > 440.f)
		{
			StopRoleAnim();
			Mv->MaxWalkSpeed = 485.f;
			AddMovementInput(AvoidSteer(ToCar.GetSafeNormal2D()), 1.f);
		}
		else
		{
			Mv->StopMovementImmediately();
			FaceActor(BurnCar, Dt, 10.f);
			if (!bPlayingRoleAnim)
			{
				PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"), true);
			}
			if (BurnCar->ExtinguishFire(Dt))
			{
				SayLine(TEXT("Fire's out! Scene is safe — watch the hot hood."), FColor(135, 240, 155), 4.f);
				StopRoleAnim();
				TargetFireCar.Reset();
				State = EPWRNPCState::Routine;
				UpdateTag();
			}
		}
		return;
	}

	// ---- ACTIVE ROLE INTERACTION (Security badge check, HP frisking, Shift briefing, Coworker chat!)
	if (State == EPWRNPCState::RoleActing)
	{
		Mv->StopMovementImmediately();
		FaceActor(FocusTarget.Get(), Dt, 9.f);
		StateTimer -= Dt;
		if (JobRole == EPWRRole::HealthPhysicist)
		{
			// Gentle Geiger-wand sweep across the person being frisked
			const float Sweep = FMath::Sin(GetWorld()->GetTimeSeconds() * 3.8f) * 18.f;
			AddActorLocalRotation(FRotator(0.f, Sweep * Dt, 0.f));
		}
		if (StateTimer <= 0.f || !FocusTarget.IsValid() || FVector::Dist2D(FocusTarget->GetActorLocation(), GetActorLocation()) > 750.f)
		{
			StopRoleAnim();
			FocusTarget.Reset();
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
		}
		return;
	}

	// ---- FLEEING / PANICKING
	if (State == EPWRNPCState::Fleeing)
	{
		StopRoleAnim();
		Mv->MaxWalkSpeed = 475.f;
		const FVector Away = (GetActorLocation() - DangerOrigin).GetSafeNormal2D();
		AddMovementInput(AvoidSteer(Away.IsNearlyZero() ? GetActorForwardVector() : Away), 1.f);
		StateTimer -= Dt;
		if (StateTimer <= 0.f || FVector::Dist2D(GetActorLocation(), DangerOrigin) > 3600.f)
		{
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
		}
		return;
	}

	// ---- HOSTILE / CHASING / FIGHTING / PULLING PLAYER OUT OF STOPPED CAR!
	if (State == EPWRNPCState::Hostile)
	{
		APawn* CurrentPlayer = UGameplayStatics::GetPlayerPawn(this, 0);
		AActor* Target = CurrentPlayer ? Cast<AActor>(CurrentPlayer) : FocusTarget.Get();
		StateTimer -= Dt;
		if (!Target || StateTimer <= 0.f || FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()) > 5200.f)
		{
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
			return;
		}
		Mv->MaxWalkSpeed = (JobRole == EPWRRole::SecurityOfficer) ? 460.f : 420.f;
		const FVector To = Target->GetActorLocation() - GetActorLocation();
		const float Dist = To.Size2D();
		FaceActor(Target, Dt, 12.f);

		if (APWRVehicle* PlayerCar = Cast<APWRVehicle>(Target))
		{
			// Run toward driver-side door of the player's car!
			const FVector DoorPos = PlayerCar->GetActorLocation() - PlayerCar->GetActorRightVector() * 145.f;
			const FVector ToDoor = DoorPos - GetActorLocation();
			if (ToDoor.Size2D() > 120.f)
			{
				AddMovementInput(AvoidSteer(ToDoor.GetSafeNormal2D()), 1.f);
			}
			else if (PlayerCar->SpeedCms() < 320.f && AttackCooldown <= 0.f)
			{
				AttackCooldown = 2.8f;
				SayLine(TEXT("GET OUT OF THAT CAR RIGHT NOW!!"), FColor(255, 80, 60), 3.5f);
				PlayerCar->YankDriverOutByNPC(this);
			}
		}
		else
		{
			if (APWRCharacter* PC = Cast<APWRCharacter>(Target))
			{
				if (PC->IsArrested())
				{
					State = EPWRNPCState::Routine;
					FocusTarget.Reset();
					Mv->MaxWalkSpeed = PaceSpeed;
					UpdateTag();
					return;
				}
			}

			if (Dist > 145.f)
			{
				AddMovementInput(AvoidSteer(To.GetSafeNormal2D()), 1.f);
			}
			else if (AttackCooldown <= 0.f)
			{
				// Plant Security Officers ARREST suspects (handcuff & detain at SAF Security) instead of endlessly beating them up!
				if (JobRole == EPWRRole::SecurityOfficer)
				{
					if (APWRCharacter* PC = Cast<APWRCharacter>(Target))
					{
						const float TargetSpd = PC->GetVelocity().Size2D();
						if (TargetSpd < 360.f || PC->IsRagdolling() || PC->GetPlayerHealth() <= 68.f)
						{
							AttackCooldown = 3.0f;
							const FString Reason = (PC->GetEquippedItemMask() & EPWRItem::Contraband)
								? TEXT("Prohibited Contraband / Security Breach")
								: ((GSecurityAlert >= 2) ? TEXT("Reckless Endangerment / Assault on Plant Grounds") : TEXT("Trespassing / Plant Security Violation"));
							State = EPWRNPCState::Routine;
							FocusTarget.Reset();
							Mv->MaxWalkSpeed = PaceSpeed;
							PC->TriggerArrest(this, Reason);
							UpdateTag();
							return;
						}
						else
						{
							// Suspect sprinting away -> non-lethal security takedown to bring them to a stop for cuffing!
							AttackCooldown = 1.6f;
							SpeakDetentionVoiced(TEXT("arrest_takedown"), TEXT("Stop resisting! Get on the ground right now!"), PC, 3.8f, false);
							PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack.MM_ChargedAttack"), false);
							LaunchCharacter(To.GetSafeNormal2D() * 240.f, false, false);
							PC->PWRRagdoll(To.GetSafeNormal2D() * 340.f + FVector(0, 0, 90.f), 2.4f);
							return;
						}
					}
				}

				// Non-security brave civilians still defend themselves with melee punches
				AttackCooldown = 1.25f;
				static const TCHAR* NpcPunches[3] = {
					TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"),
					TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"),
					TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03.MM_Attack_03")
				};
				PlayRoleAnim(NpcPunches[(LineSalt++) % 3], false);
				LaunchCharacter(To.GetSafeNormal2D() * 180.f, false, false);
				if (APWRCharacter* PC = Cast<APWRCharacter>(Target))
				{
					PC->ReceiveNPCMeleeHit(this, To.GetSafeNormal2D() * 290.f + FVector(0, 0, 120.f));
				}
			}
			else if (AttackCooldown < 0.65f && bPlayingRoleAnim)
			{
				StopRoleAnim();
			}
		}
		return;
	}

	// ---- GAWKING AT CRASH / FIRE
	if (State == EPWRNPCState::Gawking)
	{
		FVector To = DangerOrigin - GetActorLocation();
		To.Z = 0.f;
		if (To.SizeSquared() > 10.f)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, 6.f));
		}
		StateTimer -= Dt;
		if (StateTimer <= 0.f)
		{
			State = EPWRNPCState::Routine;
			UpdateTag();
		}
		return;
	}

	// ---- TALKING / ANNOYED
	if (State == EPWRNPCState::Talking || State == EPWRNPCState::Annoyed)
	{
		FaceActor(FocusTarget.Get(), Dt, 8.f);
		StateTimer -= Dt;
		if (StateTimer <= 0.f || !FocusTarget.IsValid() || FVector::Dist2D(FocusTarget->GetActorLocation(), GetActorLocation()) > 650.f)
		{
			State = EPWRNPCState::Routine;
			FocusTarget.Reset();
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
		}
		return;
	}

	// ---- ROUTINE PATROL / WORK
	const bool bRaining = CachedWeather.IsValid() && CachedWeather->Rain > 0.35f;
	Mv->MaxWalkSpeed = bRaining ? (PaceSpeed * 1.35f) : PaceSpeed;

	// Proactive role awareness while on duty!
	if (RoleInteractCooldown <= 0.f)
	{
		// 1) Firefighters actively scan for any burning car within 55m
		if (JobRole == EPWRRole::Firefighter)
		{
			for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
			{
				if (It->bOnFire && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 5500.f)
				{
					TargetFireCar = *It;
					State = EPWRNPCState::Extinguishing;
					StateTimer = 30.f;
					StopRoleAnim();
					SpeakVoiced(TEXT("fire_resp"), TEXT("Fire brigade responding! Clear the area!"), FColor(255, 145, 55), 3.8f);
					UpdateTag();
					return;
				}
			}
		}

		// 2) Security Officers & Health Physicists interact naturally when the player approaches on foot!
		if (APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const float PDist = FVector::Dist2D(PP->GetActorLocation(), GetActorLocation());
			if (JobRole == EPWRRole::SecurityOfficer && PDist < 360.f && GSecurityAlert == 0)
			{
				RoleInteractCooldown = 34.f;
				State = EPWRNPCState::RoleActing;
				StateTimer = 3.6f;
				FocusTarget = PP;
				const int32 Idx = PickFreshVariant(GetWorld(), TEXT("sec"), 3, LineSalt++);
				static const TCHAR* SecLines[] = {
					TEXT("Badge. Keep it visible at all times."),
					TEXT("Stay on the marked paths and out of restricted zones."),
					TEXT("No trouble on my shift. Understand?"),
				};
				SpeakVoiced(FString::Printf(TEXT("sec_%d"), Idx), SecLines[Idx], FColor(180, 220, 255), 3.6f);
				UpdateTag();
				return;
			}
			if (JobRole == EPWRRole::HealthPhysicist && PDist < 320.f && Cast<APWRCharacter>(PP))
			{
				RoleInteractCooldown = 38.f;
				State = EPWRNPCState::RoleActing;
				StateTimer = 3.8f;
				FocusTarget = PP;
				PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"), true);
				const int32 Idx = PickFreshVariant(GetWorld(), TEXT("hp"), 3, LineSalt++);
				static const TCHAR* HPLines[] = {
					TEXT("Frisk out when you leave the radiation control area. No exceptions."),
					TEXT("Stay behind the yellow rope. Dose rate is elevated."),
					TEXT("Got your dosimeter clipped on? Good."),
				};
				SpeakVoiced(FString::Printf(TEXT("hp_%d"), Idx), HPLines[Idx], FColor(255, 240, 120), 4.f);
				UpdateTag();
				return;
			}
		}

		// 3) Shift Supervisors & coworkers pause briefly to coordinate when passing each other (anti-echo varied lines!)
		if (!bDwelling && (JobRole == EPWRRole::ShiftSupervisor || JobRole == EPWRRole::Engineer || JobRole == EPWRRole::FieldOperator))
		{
			for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
			{
				APWRNPC* Other = *It;
				if (!Other || Other == this || Other->State != EPWRNPCState::Routine || Other->bRagdoll) continue;
				if (FVector::Dist2D(Other->GetActorLocation(), GetActorLocation()) < 220.f)
				{
					RoleInteractCooldown = 32.f;
					Other->RoleInteractCooldown = 32.f;
					State = EPWRNPCState::RoleActing;
					StateTimer = 3.0f;
					FocusTarget = Other;
					Other->State = EPWRNPCState::RoleActing;
					Other->StateTimer = 3.0f;
					Other->FocusTarget = this;
					UpdateTag();
					Other->UpdateTag();
					if (APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0))
					{
						if (FVector::Dist2D(PP->GetActorLocation(), GetActorLocation()) < 1350.f)
						{
							static const TCHAR* ChatLines[] = {
								TEXT("Morning! Everything looking steady on your end?"),
								TEXT("Hey, did you catch the shift turnover notes?"),
								TEXT("Nice ocean breeze coming off the Pacific today."),
								TEXT("Unit 2's running smooth. Knock on wood."),
								TEXT("Gotta grab some coffee before the next walkdown."),
								TEXT("Quiet shift so far — hope it stays that way."),
								TEXT("How's the afternoon treating you?"),
								TEXT("Traffic on I-5 was brutal coming in this morning."),
								TEXT("Can't beat this coastal weather, honestly."),
								TEXT("You heading over to the turbine deck later?"),
								TEXT("Almost halfway through the shift — hanging in there."),
								TEXT("Hey, good seeing you. Stay safe out there."),
							};
							const int32 Idx = PickFreshVariant(GetWorld(), TEXT("chat"), 12, LineSalt++, &LastSpokenLineId);
							SpeakVoiced(FString::Printf(TEXT("chat_%d"), Idx), ChatLines[Idx], FColor(215, 235, 255), 3.4f);
						}
					}
					return;
				}
			}
		}
	}

	if (Stops.Num() == 0) return;

	const FPWRStop& S = Stops[StopIdx];
	if (bDwelling)
	{
		DwellLeft -= Dt;
		TickRoleDwellBehavior(Dt);
		if (DwellLeft <= 0.f)
		{
			StopRoleAnim();
			bDwelling = false;
			if (bPingPong)
			{
				StopIdx += Dir;
				if (StopIdx >= Stops.Num()) { StopIdx = FMath::Max(0, Stops.Num() - 2); Dir = -1; }
				else if (StopIdx < 0) { StopIdx = FMath::Min(1, Stops.Num() - 1); Dir = 1; }
			}
			else
			{
				StopIdx = (StopIdx + 1) % Stops.Num();
			}
			StuckT = 0.f;
			UpdateTag();
		}
		return;
	}

	StopRoleAnim();
	const FVector Cur = GetActorLocation();
	FVector To = S.Location - Cur;
	To.Z = 0.f;
	const float Dist = To.Size();
	if (Dist < 95.f)
	{
		bDwelling = true;
		DwellLeft = S.Dwell;
		RoleActionTimer = 0.f;
		BaseDwellYaw = (S.FaceYaw > -500.f) ? S.FaceYaw : GetActorRotation().Yaw;
		Mv->StopMovementImmediately();
		UpdateTag();
		return;
	}
	AddMovementInput(AvoidSteer(To / Dist), 1.f);

	// Net-displacement stuck detection over 1.5s windows (defeats back-and-forth corner twitching!)
	if (ProgressAnchor.IsNearlyZero()) ProgressAnchor = Cur;
	ProgressTimer += Dt;
	if (ProgressTimer >= 1.5f)
	{
		const float NetMoved = FVector::Dist2D(Cur, ProgressAnchor);
		ProgressAnchor = Cur;
		ProgressTimer = 0.f;
		if (NetMoved < 75.f)
		{
			StuckT += 1.5f;
			if (StuckT >= 3.0f)
			{
				StopIdx = (StopIdx + 1) % Stops.Num();
				StuckT = 0.f;
				LastAvoidSign = -LastAvoidSign;
				SmoothedSteerDir = FVector::ZeroVector;
				UpdateTag();
			}
		}
		else
		{
			StuckT = 0.f;
		}
	}
	LastPos = Cur;
}

void APWRNPC::TickRoleDwellBehavior(float Dt)
{
	RoleActionTimer += Dt;
	const float T = RoleActionTimer;

	APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bPlayerNear = PP && (FVector::Dist2D(PP->GetActorLocation(), GetActorLocation()) < 1350.f);

	switch (JobRole)
	{
	case EPWRRole::SecurityOfficer:
	{
		// Active perimeter watch: face approaching visitor briskly when close, otherwise sweep checkpoint/access road
		float TargetYaw = BaseDwellYaw + FMath::Sin(T * 0.85f) * 42.f;
		if (PP && FVector::Dist2D(PP->GetActorLocation(), GetActorLocation()) < 360.f && FMath::Abs(PP->GetActorLocation().Z - GetActorLocation().Z) < 120.f)
		{
			TargetYaw = (PP->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		}
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, TargetYaw, 0.f), Dt, 4.8f));
		if (bPlayerNear && BarkCooldown <= 0.f && T > 4.f)
		{
			BarkCooldown = 18.f;
			SayLine(TEXT("Control, Post 2 — perimeter clear, normal shift traffic."), FColor(190, 220, 255), 3.4f);
		}
		break;
	}
	case EPWRRole::HealthPhysicist:
	{
		// Hold yellow Geiger-Muller wand out and sweep slowly side-to-side surveying surfaces!
		if (!bPlayingRoleAnim)
		{
			PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"), true);
		}
		const float SweepYaw = BaseDwellYaw + FMath::Sin(T * 1.4f) * 38.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, SweepYaw, 0.f), Dt, 5.f));
		if (bPlayerNear && BarkCooldown <= 0.f && T > 3.f)
		{
			BarkCooldown = 16.f;
			SayLine(TEXT("Survey reading 0.08 mrem/hr — smear test clean."), FColor(255, 240, 120), 3.4f);
		}
		break;
	}
	case EPWRRole::Maintenance:
	{
		// Face equipment and perform periodic wrenching / tightening work motions!
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, BaseDwellYaw, 0.f), Dt, 4.5f));
		if (FMath::Fmod(T, 2.8f) < 0.12f && !bPlayingRoleAnim)
		{
			PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"), false);
		}
		else if (FMath::Fmod(T, 2.8f) > 1.1f && bPlayingRoleAnim)
		{
			StopRoleAnim();
		}
		if (bPlayerNear && BarkCooldown <= 0.f && T > 3.f)
		{
			BarkCooldown = 16.f;
			SayLine(TEXT("Torquing flange bolts to spec — work order almost signed off."), FColor(235, 220, 175), 3.4f);
		}
		break;
	}
	case EPWRRole::Visitor:
	{
		// Raise handheld camera, pan across the containment domes, and fire visible camera flashes!
		if (!bPlayingRoleAnim)
		{
			PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"), true);
		}
		const float PanYaw = BaseDwellYaw + FMath::Sin(T * 0.7f) * 32.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, PanYaw, 0.f), Dt, 3.5f));
		if (FMath::Fmod(T, 3.6f) < Dt * 1.5f && T > 1.2f)
		{
			FlashTimer = 0.14f; // Visible white camera flash!
			if (bPlayerNear && BarkCooldown <= 0.f)
			{
				BarkCooldown = 14.f;
				SayLine(TEXT("*CLICK* Whoa, awesome shot of the containment domes!"), FColor(240, 240, 255), 3.2f);
			}
		}
		break;
	}
	case EPWRRole::ControlRoomOperator:
	{
		// Scan gauges left-right across the main control boards and call out live PWR readings!
		const float BoardYaw = BaseDwellYaw + FMath::Sin(T * 0.9f) * 20.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, BoardYaw, 0.f), Dt, 4.f));
		if (bPlayerNear && BarkCooldown <= 0.f && T > 3.5f)
		{
			BarkCooldown = 14.f;
			static const TCHAR* Readings[] = {
				TEXT("RCS pressure holding 2,235 psig — pressurizer level 56%."),
				TEXT("Unit 2 turbine output steady at 1,120 MWe, T-avg 580 degrees F."),
				TEXT("Steam Generator B narrow-range level nominal, boron 1,180 ppm."),
			};
			SayLine(Readings[FMath::RandHelper(3)], FColor(160, 235, 255), 3.8f);
		}
		break;
	}
	case EPWRRole::Firefighter:
	{
		// Inspect hydrants / extinguishers sweeping left-right at fire watch stations
		const float InspectYaw = BaseDwellYaw + FMath::Sin(T * 1.1f) * 28.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, InspectYaw, 0.f), Dt, 4.f));
		if (bPlayerNear && BarkCooldown <= 0.f && T > 4.f)
		{
			BarkCooldown = 18.f;
			SayLine(TEXT("Hydrant pressure verified — fire main at 135 psig, ready."), FColor(255, 190, 130), 3.4f);
		}
		break;
	}
	case EPWRRole::Chemist:
	{
		// Draw & inspect water sample flask
		if (!bPlayingRoleAnim)
		{
			PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"), true);
		}
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, BaseDwellYaw, 0.f), Dt, 4.f));
		if (bPlayerNear && BarkCooldown <= 0.f && T > 4.f)
		{
			BarkCooldown = 16.f;
			SayLine(TEXT("Secondary sample clear — pH 9.2, conductivity right on spec."), FColor(175, 245, 235), 3.4f);
		}
		break;
	}
	default: // ShiftSupervisor, FieldOperator, Engineer
	{
		const float LookYaw = BaseDwellYaw + FMath::Sin(T * 0.75f) * 24.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, LookYaw, 0.f), Dt, 3.5f));
		break;
	}
	}
}

void APWRNPC::TickPlayerBumpAndSocialAwareness(float Dt)
{
	UWorld* W = GetWorld();
	if (!W || bRagdoll || State == EPWRNPCState::SeatedDriver) return;

	const FVector MyLoc = GetActorLocation();

	// 1) Natural NPC-to-NPC gentle lateral sidestep so walking workers never clip straight through each other
	if (State == EPWRNPCState::Routine && !bDwelling)
	{
		for (TActorIterator<APWRNPC> It(W); It; ++It)
		{
			APWRNPC* Other = *It;
			if (!Other || Other == this || Other->bRagdoll || Other->State == EPWRNPCState::SeatedDriver) continue;
			const FVector Delta = MyLoc - Other->GetActorLocation();
			const float D2 = Delta.Size2D();
			if (D2 > 5.f && D2 < 82.f && FMath::Abs(Delta.Z) < 110.f)
			{
				AddMovementInput(Delta.GetSafeNormal2D(), 0.75f);
				break;
			}
		}
	}

	// 2) Rain / storm human reaction (hurry along & occasional voiced remark)
	if (CachedWeather.IsValid() && CachedWeather->Rain > 0.35f && RainBarkCooldown <= 0.f
		&& State == EPWRNPCState::Routine)
	{
		if (APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			if (FVector::Dist2D(PP->GetActorLocation(), MyLoc) < 850.f && !WasSpokenRecently(W, TEXT("rain_0"), 45.0))
			{
				RainBarkCooldown = 90.f;
				SpeakVoiced(TEXT("rain_0"), TEXT("Great, rain on my shift. Better get moving."), FColor(185, 215, 245), 3.6f);
			}
		}
	}

	// All remaining checks interact with the on-foot player character
	APWRCharacter* PC = Cast<APWRCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!PC || PC->IsRagdolling()) return;

	const FVector PLoc = PC->GetActorLocation();
	const FVector FromPlayer = MyLoc - PLoc;
	const float Dist2D = FromPlayer.Size2D();
	const float Dz = FMath::Abs(FromPlayer.Z);

	// 3) PHYSICAL BUMP / RUNNING INTO NPC (walk bump vs hard sprint slam!)
	if (Dist2D < 88.f && Dz < 115.f && BumpCooldown <= 0.f)
	{
		const FVector PVel = PC->GetVelocity();
		const FVector PushDir = (Dist2D > 4.f) ? FromPlayer.GetSafeNormal2D() : PC->GetActorForwardVector().GetSafeNormal2D();
		const float ApproachSpeed = FVector::DotProduct(FVector(PVel.X, PVel.Y, 0.f), PushDir);

		if (ApproachSpeed > 330.f)
		{
			// Hard sprint slam!
			BumpCooldown = 2.6f;
			BumpDecayTimer = 18.f;
			BumpCount += 2;
			FocusTarget = PC;
			StopRoleAnim();

			static const TCHAR* SlamLines[] = {
				TEXT("Hey! Slow down, you almost flattened me!"),
				TEXT("Whoa! What's the rush? Watch where you're going!"),
				TEXT("Are you kidding me? No running on the deck!"),
				TEXT("Oof! Take it easy — you're gonna hurt somebody!"),
				TEXT("Jesus! Look where you're sprinting!"),
				TEXT("Hey! This isn't a racetrack — slow down!"),
			};
			const int32 Idx = PickFreshVariant(W, TEXT("slam"), 6, LineSalt++, &LastSpokenLineId);
			SpeakVoiced(FString::Printf(TEXT("slam_%d"), Idx), SlamLines[Idx], FColor(255, 165, 80), 3.8f);

			if (ApproachSpeed > 490.f)
			{
				PendingGrudge = (BumpCount >= 4) ? Cast<AActor>(PC) : nullptr;
				PWRRagdoll(PushDir * 360.f + FVector(0.f, 0.f, 95.f), 2.4f);
				return;
			}
			LaunchCharacter(PushDir * 290.f + FVector(0.f, 0.f, 85.f), true, false);
			if (BumpCount >= 4)
			{
				if (bBrave || JobRole == EPWRRole::SecurityOfficer)
				{
					State = EPWRNPCState::Hostile;
					StateTimer = 16.f;
					if (JobRole == EPWRRole::SecurityOfficer) AddSecurityAlert(1);
				}
				else
				{
					State = EPWRNPCState::Fleeing;
					StateTimer = 11.f;
					DangerOrigin = PLoc;
				}
			}
			else
			{
				State = EPWRNPCState::Annoyed;
				StateTimer = 4.2f;
			}
			UpdateTag();
			return;
		}
		else if (ApproachSpeed > 65.f || Dist2D < 64.f)
		{
			// Walk / jog bump: step back, stop, face player, natural voiced reaction!
			BumpCooldown = 2.2f;
			BumpDecayTimer = 16.f;
			++BumpCount;
			FocusTarget = PC;
			StopRoleAnim();
			GetCharacterMovement()->StopMovementImmediately();
			LaunchCharacter(PushDir * 135.f + FVector(0.f, 0.f, 35.f), false, false);

			if (BumpCount >= 4)
			{
				if (bBrave || JobRole == EPWRRole::SecurityOfficer)
				{
					State = EPWRNPCState::Hostile;
					StateTimer = 16.f;
					SpeakVoiced(TEXT("fight_0"), TEXT("Alright, that's enough! Step up!"), FColor(255, 110, 80), 3.6f);
				}
				else
				{
					State = EPWRNPCState::Fleeing;
					StateTimer = 10.f;
					DangerOrigin = PLoc;
					SpeakVoiced(TEXT("flee_0"), TEXT("Whoa — leave me alone!"), FColor(255, 190, 95), 3.6f);
				}
			}
			else if (BumpCount == 3)
			{
				State = EPWRNPCState::Annoyed;
				StateTimer = 4.8f;
				const int32 Idx = PickFreshVariant(W, TEXT("warn"), 3, LineSalt++);
				static const TCHAR* WarnLines[] = {
					TEXT("Excuse me? What is your problem?"),
					TEXT("Hey — back off before I call Security."),
					TEXT("Whoa, easy! Keep walking."),
				};
				SpeakVoiced(FString::Printf(TEXT("warn_%d"), Idx), WarnLines[Idx], FColor(255, 185, 95), 3.8f);
			}
			else
			{
				State = EPWRNPCState::Talking;
				StateTimer = 2.8f;
				static const TCHAR* BumpLines[] = {
					TEXT("Whoa, hey — watch where you're going!"),
					TEXT("Oh, excuse me!"),
					TEXT("Easy there, plenty of room on the walkway."),
					TEXT("Careful! Almost knocked me right over."),
					TEXT("Hey, watch it!"),
					TEXT("Oof — pardon you."),
					TEXT("Whoa, heads up! Almost spilled my coffee."),
					TEXT("Easy, easy — didn't see me standing here?"),
					TEXT("Hey now, look up when you're walking."),
					TEXT("Jeez, a little warning next time, huh?"),
				};
				const int32 Idx = PickFreshVariant(W, TEXT("bump"), 10, LineSalt++, &LastSpokenLineId);
				SpeakVoiced(FString::Printf(TEXT("bump_%d"), Idx), BumpLines[Idx], FColor(255, 230, 160), 3.2f);
			}
			UpdateTag();
			return;
		}
	}

	// 4) PERSONAL SPACE / STARING AWARENESS & NATURAL EYE CONTACT
	if (State == EPWRNPCState::Routine && Dist2D < 120.f && Dz < 110.f && PC->GetVelocity().Size2D() < 95.f)
	{
		const FVector ToNPC = FromPlayer.GetSafeNormal2D();
		const float FacingDot = FVector::DotProduct(PC->GetActorForwardVector().GetSafeNormal2D(), ToNPC);
		if (FacingDot > 0.55f)
		{
			PersonalSpaceTimer += Dt;
			if (PersonalSpaceTimer >= 2.6f && SpaceCooldown <= 0.f)
			{
				PersonalSpaceTimer = 0.f;
				SpaceCooldown = 18.f;
				FocusTarget = PC;
				State = EPWRNPCState::Talking;
				StateTimer = 3.5f;
				LaunchCharacter(ToNPC * 90.f, false, false);
				static const TCHAR* SpaceLines[] = {
					TEXT("Uh... can I help you with something?"),
					TEXT("You're standing a little close there, pal."),
					TEXT("Need something, or are you just staring?"),
					TEXT("Hey, mind giving me a little breathing room?"),
					TEXT("Everything alright? You're kinda in my bubble."),
					TEXT("Can I point you somewhere, or...?"),
				};
				const int32 Idx = PickFreshVariant(W, TEXT("space"), 6, LineSalt++, &LastSpokenLineId);
				SpeakVoiced(FString::Printf(TEXT("space_%d"), Idx), SpaceLines[Idx], FColor(225, 235, 255), 3.5f);
				UpdateTag();
				return;
			}
		}
	}
	else
	{
		PersonalSpaceTimer = FMath::Max(0.f, PersonalSpaceTimer - Dt * 1.5f);
	}

	// Subtle natural glance/turn toward nearby player while idling/dwelling within 3.2 m
	if (State == EPWRNPCState::Routine && bDwelling && !bPlayingRoleAnim && Dist2D < 320.f && Dz < 110.f)
	{
		FaceActor(PC, Dt, 2.5f);
	}

	// 5) CLIMBING ON TOP OF A VEHICLE REACTION
	if (ClimbReactCooldown <= 0.f && Dist2D < 950.f
		&& (State == EPWRNPCState::Routine || State == EPWRNPCState::Talking))
	{
		bool bStandingOnCar = false;
		if (UCharacterMovementComponent* PMv = PC->GetCharacterMovement())
		{
			if (Cast<APWRVehicle>(PMv->CurrentFloor.HitResult.GetActor()))
			{
				bStandingOnCar = true;
			}
		}
		if (bStandingOnCar && !WasSpokenRecently(W, TEXT("climb_0"), 9.0))
		{
			ClimbReactCooldown = 16.f;
			FocusTarget = PC;
			State = EPWRNPCState::Annoyed;
			StateTimer = 4.0f;
			static const TCHAR* ClimbLines[] = {
				TEXT("Hey! Get off that vehicle!"),
				TEXT("Whoa, what are you doing? Get down from there!"),
				TEXT("Hey, that's plant property — get off the hood!"),
				TEXT("Are you serious right now? Off the car!"),
			};
			const int32 Idx = PickFreshVariant(W, TEXT("climb"), 4, LineSalt++, &LastSpokenLineId);
			SpeakVoiced(FString::Printf(TEXT("climb_%d"), Idx), ClimbLines[Idx], FColor(255, 200, 100), 3.6f);
			UpdateTag();
			return;
		}
	}

	// 6) OPEN CONTRABAND SIGHTING BY SECURITY OFFICERS
	if (JobRole == EPWRRole::SecurityOfficer && ContrabandSpotCooldown <= 0.f
		&& Dist2D < 900.f && Dz < 220.f && PWRHasProhibited(PC->GetEquippedItemMask()))
	{
		FHitResult LOS;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRContrabandLOS), false, this);
		Q.AddIgnoredActor(PC);
		const bool bVisible = !W->LineTraceSingleByChannel(LOS, MyLoc + FVector(0, 0, 55.f), PLoc + FVector(0, 0, 45.f), ECC_WorldStatic, Q);
		if (bVisible)
		{
			ContrabandSpotCooldown = 12.f;
			FocusTarget = PC;
			State = EPWRNPCState::Hostile;
			StateTimer = 22.f;
			AddSecurityAlert(1);
			SpeakVoiced(TEXT("sec_contraband_sight"),
				TEXT("Hey! What are you carrying there?! Put that away and step back!"),
				FColor(255, 70, 55), 4.8f);
			UpdateTag();
		}
	}
}

void APWRNPC::AssignDetentionGuard(AActor* Detainee, const FVector& PostLoc, float DurationSec)
{
	SetActorTickInterval(0.f);
	if (UCharacterMovementComponent* Mv = GetCharacterMovement())
	{
		Mv->SetComponentTickInterval(0.f);
		Mv->StopMovementImmediately();
	}
	DetentionTarget = Detainee;
	DetentionPostLoc = PostLoc;
	DetentionGuardTimer = FMath::Max(1.f, DurationSec);
	State = EPWRNPCState::Talking;
	FocusTarget = Detainee;
	StopRoleAnim();
	if (FVector::Dist(GetActorLocation(), PostLoc) > 350.f)
	{
		SetActorLocation(PostLoc, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (Detainee)
	{
		const FRotator Look = (Detainee->GetActorLocation() - GetActorLocation()).Rotation();
		SetActorRotation(FRotator(0.f, Look.Yaw, 0.f));
	}
	UpdateTag();
}

void APWRNPC::ReleaseDetentionGuard()
{
	DetentionGuardTimer = 0.f;
	DetentionTarget.Reset();
	State = EPWRNPCState::Routine;
	FocusTarget.Reset();
	if (UCharacterMovementComponent* Mv = GetCharacterMovement())
	{
		Mv->MaxWalkSpeed = PaceSpeed;
	}
	UpdateTag();
}

void APWRNPC::SayDetentionLine(const FString& Line, const FColor& Col, float Dur)
{
	SayLine(Line, Col, Dur);
}

void APWRNPC::SpeakDetentionVoiced(const FString& LineId, const FString& DisplayText, APWRCharacter* Detainee, float Dur, bool bPlay2DFallback)
{
	// Always play the real Microsoft Neural human voice clip clearly at pure 1.0x pitch!
	if (!LineId.IsEmpty())
	{
		FString ResolvedId = LineId;
		if (USoundWave* Wave = LoadVoiceClip(VoiceProfile, LineId, GetWorld(), LineSalt++, &ResolvedId))
		{
			if (UWorld* W = GetWorld()) GRecentVoiceLineTimes.Add(ResolvedId, W->GetTimeSeconds());
			LastSpokenLineId = ResolvedId;
			if (bPlay2DFallback || !VoiceAudio)
			{
				UGameplayStatics::PlaySound2D(this, Wave, 1.15f, 1.0f);
			}
			else
			{
				if (VoiceAudio->IsPlaying()) VoiceAudio->Stop();
				VoiceAudio->SetSound(Wave);
				VoiceAudio->SetPitchMultiplier(1.0f);
				VoiceAudio->SetVolumeMultiplier(1.45f);
				VoiceAudio->Play();
			}
		}
	}
	if (Detainee && !DisplayText.IsEmpty())
	{
		Detainee->SetOfficerSubtitle(FString::Printf(TEXT("OFFICER %s"), *PersonName.ToUpper()), DisplayText, Dur);
	}
}


