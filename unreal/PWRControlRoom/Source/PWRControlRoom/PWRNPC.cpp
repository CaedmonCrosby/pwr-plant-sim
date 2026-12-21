// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRNPC.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRTraffic.h"
#include "PWRSecurityPortal.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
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
#include "Engine/Engine.h"

static int32 GSecurityAlert = 0;
static float GSecurityDecayTimer = 0.f;
static TWeakObjectPtr<UWorld> GAlertWorld;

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
	CameraFlash->SetLightColor(FLinearColor(0.95f, 0.97f, 1.f));
	CameraFlash->SetCastShadows(false);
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
	const TCHAR* HatMesh = TEXT("hardhat_white");
	bool bWearHat = true;
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: Cloth = TEXT("MI_cloth_navy"); HatMesh = TEXT("hardhat_white"); break;
	case EPWRRole::ShiftSupervisor:     Cloth = TEXT("MI_cloth_white"); HatMesh = TEXT("hardhat_white"); break;
	case EPWRRole::FieldOperator:       Cloth = TEXT("MI_cloth_navy"); HatMesh = TEXT("hardhat_yellow"); break;
	case EPWRRole::SecurityOfficer:     Cloth = TEXT("MI_paint_black"); HatMesh = TEXT("hardhat_navy"); break;
	case EPWRRole::Maintenance:         Cloth = TEXT("MI_cloth_denim"); HatMesh = TEXT("hardhat_yellow"); break;
	case EPWRRole::Engineer:            Cloth = TEXT("MI_cloth_khaki"); HatMesh = TEXT("hardhat_white"); break;
	case EPWRRole::HealthPhysicist:     Cloth = TEXT("MI_cloth_white"); HatMesh = TEXT("hardhat_yellow"); break;
	case EPWRRole::Firefighter:         Cloth = TEXT("MI_cloth_orange"); HatMesh = TEXT("hardhat_orange"); break;
	case EPWRRole::Chemist:             Cloth = TEXT("MI_cloth_white"); bWearHat = false; break;
	case EPWRRole::Visitor:             Cloth = TEXT("MI_cloth_denim"); bWearHat = false; break;
	}

	USkeletalMeshComponent* M = GetMesh();
	UMaterialInterface* Skin = LoadMI(Skins[FMath::Clamp(SkinTone, 0, 3)]);
	UMaterialInterface* Uni = LoadMI(Cloth);
	if (M)
	{
		const int32 N = M->GetNumMaterials();
		for (int32 i = 0; i < N; ++i)
		{
			M->SetMaterial(i, (i == 0 && Skin) ? Skin : (Uni ? Uni : Skin));
		}
		if (N >= 2 && Skin && Uni)
		{
			M->SetMaterial(0, Skin);
			for (int32 i = 1; i < N; ++i) M->SetMaterial(i, Uni);
		}
	}

	if (bWearHat)
	{
		if (UStaticMesh* HM = LoadMesh(HatMesh))
		{
			Hat->SetStaticMesh(HM);
			Hat->SetRelativeLocation(FVector(-8.f, 0.f, 168.f));
			Hat->SetRelativeRotation(FRotator(0, 90.f, 0));
			Hat->SetRelativeScale3D(FVector(1.2f));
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
		Hair->SetRelativeLocation(FVector(-4.f, 0.f, 162.f));
		Hair->SetRelativeRotation(FRotator(0, 90.f, 0));
		Hair->SetRelativeScale3D(FVector(bWearHat ? 1.0f : 1.1f));
		Hair->SetVisibility(true);
	}
	SetupRoleProp();
}

void APWRNPC::SetupRoleProp()
{
	if (!ToolProp || !GetMesh()) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl  = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Cube || !Cyl) return;

	const FName SocketName = GetMesh()->DoesSocketExist(TEXT("hand_r")) ? FName(TEXT("hand_r")) : NAME_None;
	if (SocketName != NAME_None)
	{
		ToolProp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName);
	}

	UStaticMesh* Chosen = Cube;
	const TCHAR* MatName = TEXT("MI_steel_dark");
	FVector Loc(10.f, 4.f, 0.f);
	FRotator Rot(0.f, 0.f, 0.f);
	FVector Sc(0.18f, 0.06f, 0.24f);

	switch (JobRole)
	{
	case EPWRRole::Firefighter: // Bright red fire extinguisher canister!
		Chosen = Cyl; MatName = TEXT("MI_paint_red");
		Loc = FVector(12.f, 4.f, -8.f); Rot = FRotator(15.f, 0.f, 0.f); Sc = FVector(0.16f, 0.16f, 0.42f);
		break;
	case EPWRRole::HealthPhysicist: // Yellow Geiger-Muller survey wand!
		Chosen = Cube; MatName = TEXT("MI_paint_yellow");
		Loc = FVector(18.f, 2.f, 2.f); Rot = FRotator(0.f, 0.f, 0.f); Sc = FVector(0.32f, 0.09f, 0.09f);
		break;
	case EPWRRole::Maintenance: // Heavy steel wrench!
		Chosen = Cube; MatName = TEXT("MI_steel_dark");
		Loc = FVector(16.f, 2.f, 0.f); Rot = FRotator(0.f, 20.f, 0.f); Sc = FVector(0.34f, 0.06f, 0.04f);
		break;
	case EPWRRole::SecurityOfficer: // Dark tactical flashlight / patrol radio!
		Chosen = Cyl; MatName = TEXT("MI_paint_black");
		Loc = FVector(14.f, 2.f, 0.f); Rot = FRotator(80.f, 0.f, 0.f); Sc = FVector(0.06f, 0.06f, 0.26f);
		break;
	case EPWRRole::Engineer: // Blue engineering tablet!
		Chosen = Cube; MatName = TEXT("MI_car_blue");
		Loc = FVector(12.f, 4.f, 4.f); Rot = FRotator(25.f, 0.f, 0.f); Sc = FVector(0.24f, 0.18f, 0.025f);
		break;
	case EPWRRole::Chemist: // Cyan glass sample flask!
		Chosen = Cyl; MatName = TEXT("MI_glass_blue");
		Loc = FVector(10.f, 2.f, 6.f); Rot = FRotator(0.f, 0.f, 0.f); Sc = FVector(0.09f, 0.09f, 0.20f);
		break;
	case EPWRRole::Visitor: // Black handheld camera!
		Chosen = Cube; MatName = TEXT("MI_paint_black");
		Loc = FVector(11.f, 2.f, 3.f); Rot = FRotator(0.f, 0.f, 0.f); Sc = FVector(0.11f, 0.16f, 0.11f);
		break;
	default: // ControlRoomOperator, ShiftSupervisor, FieldOperator: shift log clipboard!
		Chosen = Cube; MatName = TEXT("MI_plaster_grey");
		Loc = FVector(12.f, 5.f, 4.f); Rot = FRotator(22.f, 0.f, 0.f); Sc = FVector(0.26f, 0.20f, 0.02f);
		break;
	}

	ToolProp->SetStaticMesh(Chosen);
	if (UMaterialInterface* MI = LoadMI(MatName)) ToolProp->SetMaterial(0, MI);
	ToolProp->SetRelativeLocation(Loc);
	ToolProp->SetRelativeRotation(Rot);
	ToolProp->SetRelativeScale3D(Sc);
	ToolProp->SetVisibility(true);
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
	// Reset global Security Alert cleanly whenever a new world / play session starts!
	if (GAlertWorld.Get() != GetWorld())
	{
		GAlertWorld = GetWorld();
		GSecurityAlert = 0;
		GSecurityDecayTimer = 0.f;
	}
	GetCharacterMovement()->MaxWalkSpeed = PaceSpeed;
	LastPos = GetActorLocation();
	LineSalt = GetTypeHash(PersonName);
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

void APWRNPC::SayLine(const FString& Text, const FColor& Col, float Dur)
{
	APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Dist = PP ? FVector::Dist(PP->GetActorLocation(), GetActorLocation()) : 99999.f;
	if (Dist > 1400.f) return; // Never spam speech from NPCs out of earshot!
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, Dur, Col, FString::Printf(TEXT("%s: \"%s\""), *PersonName, *Text));
	}
	PWRSpeakVoiceAsync(Text, bFemale, Dist, (GetTypeHash(PersonName) % 3) - 1);
}

FString APWRNPC::TalkToPlayer(AActor* Player)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return FString();
	auto SpeakReturn = [&](const FString& RawLine) -> FString
	{
		const float Dist = Player ? FVector::Dist(Player->GetActorLocation(), GetActorLocation()) : 200.f;
		PWRSpeakVoiceAsync(RawLine, bFemale, Dist, (GetTypeHash(PersonName) % 3) - 1);
		return FString::Printf(TEXT("%s: \"%s\""), *PersonName, *RawLine);
	};
	if (State == EPWRNPCState::Hostile)
	{
		return SpeakReturn(TEXT("Too late to talk now — step back!"));
	}
	if (State == EPWRNPCState::Fleeing)
	{
		return SpeakReturn(TEXT("Please, stay away from me!"));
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
		return SpeakReturn(TEXT("Hold it! You match the dispatch description — hands up!"));
	}
	if (Annoyance > 0)
	{
		Annoyance = FMath::Max(0, Annoyance - 1);
		return SpeakReturn(TEXT("Alright, alright... just keep it professional next time."));
	}
	if (GreetCount >= 3)
	{
		static const TCHAR* FollowUps[] = {
			TEXT("You still hanging around? I have work to do."),
			TEXT("Look, nice chatting, but my supervisor is watching."),
			TEXT("Do you have somewhere you need to be?"),
		};
		return SpeakReturn(FollowUps[(GreetCount) % 3]);
	}
	const TArray<FString>& L = LinesFor(JobRole);
	return SpeakReturn(L[(LineSalt++) % L.Num()]);
}

FString APWRNPC::AntagonizeByPlayer(AActor* Player)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return FString();
	auto SpeakReturn = [&](const FString& RawLine) -> FString
	{
		const float Dist = Player ? FVector::Dist(Player->GetActorLocation(), GetActorLocation()) : 200.f;
		PWRSpeakVoiceAsync(RawLine, bFemale, Dist, (GetTypeHash(PersonName) % 3) - 1);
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
			TEXT("Excuse me? What is your problem?"),
			TEXT("Hey — back off before I call Security."),
			TEXT("Whoa, easy! Don't talk to me like that."),
			TEXT("You looking for trouble on a nuclear site? Keep walking."),
		};
		return SpeakReturn(Warn[FMath::RandHelper(4)]);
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
			return SpeakReturn(TEXT("Dispatch, belligerent individual at my location — engaging!"));
		}
		static const TCHAR* FightLines[] = {
			TEXT("Alright, that's enough! Step up!"),
			TEXT("You asked for it!"),
			TEXT("I'm not putting up with this!"),
		};
		return SpeakReturn(FightLines[FMath::RandHelper(3)]);
	}
	else
	{
		State = EPWRNPCState::Fleeing;
		StateTimer = 14.f;
		DangerOrigin = Player ? Player->GetActorLocation() : GetActorLocation();
		UpdateTag();
		static const TCHAR* Scared[] = {
			TEXT("Whoa — leave me alone!"),
			TEXT("Security! This person is causing a disturbance!"),
			TEXT("I'm getting out of here!"),
		};
		return SpeakReturn(Scared[FMath::RandHelper(3)]);
	}
}

void APWRNPC::ReceiveMeleeHit(AActor* Attacker, const FVector& Impulse, float Damage)
{
	if (State == EPWRNPCState::SeatedDriver) return;
	Health = FMath::Max(0.f, Health - Damage);
	const bool bPlayerAttacker = IsPlayerCrimeSource(Attacker);
	if (bPlayerAttacker) PendingGrudge = Attacker; // only the player earns a grudge; an AI car bump is an accident

	if (Health <= 35.f || Impulse.Size() > 380.f)
	{
		PWRRagdoll(Impulse, (Health <= 0.f) ? 8.f : 4.2f);
		SayLine(Health <= 0.f ? TEXT("Ugh…!") : TEXT("AAAH!!"), FColor(255, 110, 90), 3.f);
	}
	else
	{
		// Stagger back + escalate immediately!
		LaunchCharacter(Impulse * 0.65f + FVector(0, 0, 110.f), true, false);
		if (!bPlayerAttacker)
		{
			// Hit by an ordinary AI/traffic car: a startled stagger, no fight and no grudge against the player.
		}
		else if (bBrave || JobRole == EPWRRole::SecurityOfficer)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 24.f;
			FocusTarget = Attacker;
			SayLine(TEXT("YOU JUST HIT ME?! YOU'RE DEAD!"), FColor(255, 95, 70), 3.5f);
		}
		else
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 16.f;
			DangerOrigin = Attacker ? Attacker->GetActorLocation() : GetActorLocation();
			SayLine(TEXT("OW!! SOMEBODY HELP!!"), FColor(255, 180, 90), 3.5f);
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
	static const TCHAR* Yells[] = {
		TEXT("Hey! What are you doing?! Get off me!"),
		TEXT("Whoa — my car! Let go!"),
		TEXT("Stop! Help — someone is taking my car!"),
		TEXT("Hey! Get out of my car!"),
	};
	SayLine(Yells[FMath::RandHelper(4)], FColor(255, 95, 70), 4.5f);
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
		SayLine(TEXT("Ugh... need medical assistance!"), FColor(255, 70, 60), 4.f);
	}
	else
	{
		SayLine(TEXT("Oof! Watch where you're driving!"), FColor(255, 160, 75), 3.5f);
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
		SayLine(FString::Printf(TEXT("Stop right there! Portal alarm triggered for %s! Step back from the checkpoint!"), *DetectedItems), FColor(255, 70, 55), 5.f);
	}
	else
	{
		State = EPWRNPCState::Talking;
		StateTimer = 6.5f;
		SayLine(FString::Printf(TEXT("Hold on — you tripped the metal detector with %s. Please unequip metal items before passing through."), *DetectedItems), FColor(255, 200, 75), 5.f);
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
					SayLine(TEXT("FIRE BRIGADE RESPONDING — CLEAR THE AREA!"), FColor(255, 145, 55), 4.f);
				}
				UpdateTag();
				return;
			}
		}
		StopRoleAnim();
		State = EPWRNPCState::Fleeing;
		StateTimer = 16.f;
		DangerOrigin = Origin;
		if (BarkCooldown <= 0.f && Dist < 2400.f)
		{
			BarkCooldown = 6.f;
			static const TCHAR* Boom[] = {
				TEXT("WATCH OUT!! RUN!!"),
				TEXT("STAND BACK!! IT'S GOING TO BLOW!!"),
				TEXT("FIRE!! EVACUATE THE ROAD!!"),
			};
			SayLine(Boom[FMath::RandHelper(3)], FColor(255, 130, 50), 3.8f);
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
				SayLine(TEXT("Security responding to vehicle collision — stand clear!"), FColor(255, 210, 100), 3.8f);
			}
			UpdateTag();
			return;
		}
		if (Dist < 750.f)
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 8.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f)
			{
				BarkCooldown = 5.f;
				SayLine(TEXT("WHOA!! WATCH OUT!!"), FColor(255, 200, 90), 3.f);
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
				static const TCHAR* Gawk[] = {
					TEXT("Whoa! Did you see that crash?!"),
					TEXT("Somebody call medical — that looked rough!"),
					TEXT("Whoa... that car is completely wrecked!"),
				};
				SayLine(Gawk[FMath::RandHelper(3)], FColor(240, 230, 180), 3.6f);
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
			if (BarkCooldown <= 0.f)
			{
				BarkCooldown = 6.f;
				SayLine(TEXT("SECURITY! STOP RIGHT THERE!!"), FColor(255, 80, 60), 4.f);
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
				static const TCHAR* Witness[] = {
					TEXT("OH MY GOD!! CALL SECURITY!!"),
					TEXT("HE'S CRAZY!! RUN!!"),
					TEXT("WHAT IS WRONG WITH THIS GUY?!"),
				};
				SayLine(Witness[FMath::RandHelper(3)], FColor(255, 190, 100), 3.5f);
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
		if (BarkCooldown <= 0.f && Dist < 700.f)
		{
			BarkCooldown = 4.5f;
			static const TCHAR* Horn[] = {
				TEXT("Hey! Easy on the horn, pal!"),
				TEXT("Watch where you're driving!!"),
				TEXT("I'm walking here!!"),
			};
			SayLine(Horn[FMath::RandHelper(3)], FColor(255, 225, 130), 3.f);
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
	const FVector Start = GetActorLocation() + FVector(0, 0, 15.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRNPCAvoid), false, this);
	FHitResult Hit;
	const float Probe = 135.f;
	if (!W->SweepSingleByChannel(Hit, Start, Start + DesiredDir * Probe, FQuat::Identity,
		ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), Q))
	{
		return DesiredDir;
	}
	const float Angles[] = {35.f, -35.f, 70.f, -70.f, 110.f, -110.f};
	for (float Deg : Angles)
	{
		const FVector Cand = DesiredDir.RotateAngleAxis(Deg, FVector::UpVector);
		if (!W->SweepSingleByChannel(Hit, Start, Start + Cand * Probe, FQuat::Identity,
			ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), Q))
		{
			return Cand;
		}
	}
	return DesiredDir.RotateAngleAxis(150.f, FVector::UpVector);
}

void APWRNPC::Tick(float Dt)
{
	Super::Tick(Dt);

	if (State == EPWRNPCState::SeatedDriver)
	{
		return; // Driven by vehicle attachment
	}

	BarkCooldown = FMath::Max(0.f, BarkCooldown - Dt);
	AttackCooldown = FMath::Max(0.f, AttackCooldown - Dt);
	RoleInteractCooldown = FMath::Max(0.f, RoleInteractCooldown - Dt);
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
		if (bClose && State != EPWRNPCState::Hostile)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 25.f;
			FocusTarget = PP;
			UpdateTag();
		}
		TickGlobalAlert(Dt * 0.15f, bClose);
	}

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
				SayLine(TEXT("WHOA!! WATCH IT!!"), FColor(255, 220, 90), 2.5f);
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
			if (Dist > 125.f)
			{
				AddMovementInput(AvoidSteer(To.GetSafeNormal2D()), 1.f);
			}
			else if (AttackCooldown <= 0.f)
			{
				// Throw real melee punch animation at player!
				AttackCooldown = 1.25f;
				PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"), false);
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
	Mv->MaxWalkSpeed = PaceSpeed;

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
					SayLine(TEXT("Vehicle fire spotted! Fire Brigade moving in!"), FColor(255, 145, 55), 3.8f);
					UpdateTag();
					return;
				}
			}
		}

		// 2) Security Officers & Health Physicists interact naturally when the player approaches on foot!
		if (APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const float PDist = FVector::Dist2D(PP->GetActorLocation(), GetActorLocation());
			if (JobRole == EPWRRole::SecurityOfficer && PDist < 420.f && GSecurityAlert == 0)
			{
				RoleInteractCooldown = 28.f;
				State = EPWRNPCState::RoleActing;
				StateTimer = 3.8f;
				FocusTarget = PP;
				PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"), true);
				static const TCHAR* SecCheck[] = {
					TEXT("Hold up — badge check. Keep your plant ID visible at all times."),
					TEXT("Checkpoint clear. Stay on marked pedestrian routes."),
					TEXT("All clear — proceed through the sally port."),
				};
				SayLine(SecCheck[FMath::RandHelper(3)], FColor(180, 220, 255), 3.6f);
				UpdateTag();
				return;
			}
			if (JobRole == EPWRRole::HealthPhysicist && PDist < 340.f && Cast<APWRCharacter>(PP))
			{
				RoleInteractCooldown = 32.f;
				State = EPWRNPCState::RoleActing;
				StateTimer = 4.0f;
				FocusTarget = PP;
				PlayRoleAnim(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"), true);
				SayLine(TEXT("Hold still a sec — scanning your boots with the Geiger wand... 0.06 mrem/hr, clean!"), FColor(255, 240, 120), 4.f);
				UpdateTag();
				return;
			}
		}

		// 3) Shift Supervisors & coworkers pause briefly to coordinate when passing each other!
		if (!bDwelling && (JobRole == EPWRRole::ShiftSupervisor || JobRole == EPWRRole::Engineer || JobRole == EPWRRole::FieldOperator))
		{
			for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
			{
				APWRNPC* Other = *It;
				if (!Other || Other == this || Other->State != EPWRNPCState::Routine || Other->bRagdoll) continue;
				if (FVector::Dist2D(Other->GetActorLocation(), GetActorLocation()) < 220.f)
				{
					RoleInteractCooldown = 26.f;
					Other->RoleInteractCooldown = 26.f;
					State = EPWRNPCState::RoleActing;
					StateTimer = 3.2f;
					FocusTarget = Other;
					Other->State = EPWRNPCState::RoleActing;
					Other->StateTimer = 3.2f;
					Other->FocusTarget = this;
					UpdateTag();
					Other->UpdateTag();
					if (APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0))
					{
						if (FVector::Dist2D(PP->GetActorLocation(), GetActorLocation()) < 1400.f)
						{
							if (JobRole == EPWRRole::ShiftSupervisor)
								SayLine(TEXT("Status on Unit 2 secondary side? Everything holding nominal?"), FColor(215, 235, 255), 3.4f);
							else if (JobRole == EPWRRole::Engineer)
								SayLine(TEXT("Hey — got the updated work package for the main feed pump."), FColor(215, 235, 255), 3.4f);
							else
								SayLine(TEXT("Morning! Pump bay looks quiet today."), FColor(215, 235, 255), 3.0f);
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

	if (FVector::Dist2D(Cur, LastPos) < 12.f * Dt)
	{
		StuckT += Dt;
		if (StuckT > 4.5f)
		{
			StopIdx = (StopIdx + 1) % Stops.Num();
			StuckT = 0.f;
			UpdateTag();
		}
	}
	else
	{
		StuckT = 0.f;
		LastPos = Cur;
	}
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
		// Active perimeter watch: sweep left-to-right scanning the checkpoint/access road
		const float ScanYaw = BaseDwellYaw + FMath::Sin(T * 0.85f) * 42.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, ScanYaw, 0.f), Dt, 4.f));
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

