// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRNPC.h"
#include "PWRCharacter.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"

APWRNPC::APWRNPC()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	GetCapsuleComponent()->InitCapsuleSize(36.f, 92.f);
	UCharacterMovementComponent* Mv = GetCharacterMovement();
	Mv->bOrientRotationToMovement = true;
	Mv->RotationRate = FRotator(0, 280.f, 0);
	Mv->MaxWalkSpeed = PaceSpeed;
	Mv->BrakingDecelerationWalking = 1800.f;
	Mv->bCanWalkOffLedges = false;
	bUseControllerRotationYaw = false;

	Tag = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Tag"));
	Tag->SetupAttachment(RootComponent);
	Tag->SetRelativeLocation(FVector(0, 0, 125.f));
	Tag->SetHorizontalAlignment(EHTA_Center);
	Tag->SetWorldSize(10.f);
	Tag->SetTextRenderColor(FColor(235, 240, 255));
	Tag->SetCastShadow(false);

	Hat = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hat"));
	Hat->SetupAttachment(GetMesh());
	Hat->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hat->SetCastShadow(true);

	Hair = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hair"));
	Hair->SetupAttachment(GetMesh());
	Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hair->SetCastShadow(true);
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
	if (SkinTone < 0)
	{
		SkinTone = (int32)(Seed % 4);
	}
	if (HairStyle < 0)
	{
		HairStyle = (int32)((Seed / 7) % 4);
	}
	const float Scale = 0.94f + float((Seed / 13) % 15) * 0.01f;
	SetActorScale3D(FVector(Scale));

	static const TCHAR* Skins[] = {TEXT("MI_skin_light"), TEXT("MI_skin_med"), TEXT("MI_skin_tan"), TEXT("MI_skin_deep")};
	static const TCHAR* Hairs[] = {TEXT("MI_hair_black"), TEXT("MI_hair_brown"), TEXT("MI_hair_blonde"), TEXT("MI_hair_grey")};
	static const TCHAR* HairMeshes[] = {TEXT("hair_short_brown"), TEXT("hair_buzz_black"), TEXT("hair_long_brown"), TEXT("hair_pony_black")};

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
			// slot 0 tends to be body/skin on mannequin; rest clothes — apply both for coverage
			M->SetMaterial(i, (i == 0 && Skin) ? Skin : (Uni ? Uni : Skin));
		}
		if (N >= 2 && Skin && Uni)
		{
			M->SetMaterial(0, Skin);
			for (int32 i = 1; i < N; ++i)
			{
				M->SetMaterial(i, Uni);
			}
		}
	}

	// hard hat (real mesh, not a sphere) — attached in mesh space at head height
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

	const TCHAR* HairName = HairMeshes[FMath::Clamp(HairStyle, 0, 3)];
	static const TCHAR* HairByTone[] = {
		TEXT("hair_short_blonde"), TEXT("hair_short_brown"), TEXT("hair_short_black"), TEXT("hair_short_black")
	};
	if (SkinTone >= 0)
	{
		HairName = (HairStyle == 1) ? TEXT("hair_buzz_black") : (HairStyle == 2) ? TEXT("hair_long_brown") : (HairStyle == 3) ? TEXT("hair_pony_black") : HairByTone[FMath::Clamp(SkinTone, 0, 3)];
	}
	if (UStaticMesh* Hs = LoadMesh(HairName))
	{
		Hair->SetStaticMesh(Hs);
		Hair->SetRelativeLocation(FVector(-4.f, 0.f, 162.f));
		Hair->SetRelativeRotation(FRotator(0, 90.f, 0));
		Hair->SetRelativeScale3D(FVector(bWearHat ? 1.0f : 1.1f));
		Hair->SetVisibility(true);
	}
}

void APWRNPC::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->MaxWalkSpeed = PaceSpeed;
	LastPos = GetActorLocation();
	LineSalt = GetTypeHash(PersonName);
	if (Stops.Num() > 0)
	{
		StopIdx = 0;
		bDwelling = false;
	}
	UpdateTag();
}

FString APWRNPC::GetRoleTitle() const
{
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: return TEXT("Reactor Operator");
	case EPWRRole::ShiftSupervisor: return TEXT("Shift Supervisor");
	case EPWRRole::FieldOperator: return TEXT("Auxiliary Operator");
	case EPWRRole::SecurityOfficer: return TEXT("Security Officer");
	case EPWRRole::Maintenance: return TEXT("Maintenance Technician");
	case EPWRRole::Engineer: return TEXT("System Engineer");
	case EPWRRole::HealthPhysicist: return TEXT("Radiation Protection Tech");
	case EPWRRole::Firefighter: return TEXT("Fire Brigade");
	case EPWRRole::Chemist: return TEXT("Chemistry Technician");
	case EPWRRole::Visitor: return TEXT("Visitor");
	}
	return TEXT("Staff");
}

FString APWRNPC::GetActivity() const
{
	if (bTalking)
	{
		return TEXT("Talking");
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
		TEXT("Yeah? Boards are quiet. We're holding steady."),
		TEXT("Don't lean on that panel — it's live."),
		TEXT("Shift's been smooth. Knock on wood."),
		TEXT("You need something from the SRO, or just looking around?"),
		TEXT("Keep your hands off the switches. Seriously."),
	};
	static TArray<FString> SRO = {
		TEXT("What's up? Make it quick — turnover's coming."),
		TEXT("If you're not on the access list, I need you escorted."),
		TEXT("Everything's in the green. Don't make me regret saying that."),
		TEXT("Walk with me. I want eyes on the west board."),
	};
	static TArray<FString> Aux = {
		TEXT("Hey. Just logging pump readings — don't trip over the hose."),
		TEXT("Watch your step, oil slick by the strainer."),
		TEXT("You lost? Aux building's a maze the first dozen times."),
		TEXT("Give me a sec… okay. What do you need?"),
		TEXT("If Facilities sent you, tell them the drain's still clogged."),
		TEXT("Heard that bearing's running hot again. Maintenance is on it."),
		TEXT("Radio's quiet today. Knock on wood."),
	};
	static TArray<FString> Sec = {
		TEXT("Badge. Now. And keep it visible."),
		TEXT("You're clear — stay on the yellow path."),
		TEXT("No photos of the protected area. Pocket the phone."),
		TEXT("Visitor escort only past this point. You with someone?"),
		TEXT("Slow down. Gate's busy."),
	};
	static TArray<FString> Maint = {
		TEXT("Yeah, work order's open. Tagout's hung — don't touch it."),
		TEXT("Looking for a 3/4 wrench? Me too."),
		TEXT("Break's in ten. You want coffee, cafeteria's that way."),
		TEXT("Careful — live bus behind that panel."),
		TEXT("If you're the parts runner, you're late."),
	};
	static TArray<FString> Eng = {
		TEXT("Oh — hey. You see the feed-pump trend? It's been weird since Tuesday."),
		TEXT("Don't mind me, just walking down the calc."),
		TEXT("Got a minute? No? Cool, neither do I."),
	};
	static TArray<FString> HP = {
		TEXT("Frisk out when you leave. No exceptions."),
		TEXT("Stay behind the rope. Dose rate's elevated."),
		TEXT("You got a dosimeter on? Good."),
		TEXT("Smear survey — don't kick the dust."),
	};
	static TArray<FString> Fire = {
		TEXT("Fire watch. Extinguishers are good on this side."),
		TEXT("Hydrant's tagged — use the next one down."),
		TEXT("You smell smoke, you pull the box. Don't be a hero."),
	};
	static TArray<FString> Chem = {
		TEXT("Pulling a secondary sample. Don't bump the cart."),
		TEXT("Lab's that way if you're looking for results."),
	};
	static TArray<FString> Vis = {
		TEXT("Man… pictures don't do it justice."),
		TEXT("Is that the containment? Wild."),
		TEXT("Thanks for the tour. I think. Am I still on the tour?"),
	};
	switch (R)
	{
	case EPWRRole::ControlRoomOperator: return RO;
	case EPWRRole::ShiftSupervisor: return SRO;
	case EPWRRole::FieldOperator: return Aux;
	case EPWRRole::SecurityOfficer: return Sec;
	case EPWRRole::Maintenance: return Maint;
	case EPWRRole::Engineer: return Eng;
	case EPWRRole::HealthPhysicist: return HP;
	case EPWRRole::Firefighter: return Fire;
	case EPWRRole::Chemist: return Chem;
	default: return Vis;
	}
}

FString APWRNPC::GetSpeech() const
{
	const TArray<FString>& L = LinesFor(JobRole);
	const FString& Line = L[(LineSalt++) % L.Num()];
	return FString::Printf(TEXT("%s: %s"), *PersonName, *Line);
}

FString APWRNPC::TalkToPlayer(AActor* Player)
{
	bTalking = true;
	TalkLeft = 5.5f;
	TalkTarget = Player;
	GetCharacterMovement()->StopMovementImmediately();
	UpdateTag();
	return GetSpeech();
}

void APWRNPC::UpdateTag()
{
	Tag->SetText(FText::FromString(FString::Printf(TEXT("%s\n%s\n%s"), *PersonName, *GetRoleTitle(), *GetActivity())));
}

void APWRNPC::PWRRagdoll(FVector Impulse, float DurationSec)
{
	if (bRagdoll)
	{
		return;
	}
	bRagdoll = true;
	RagdollLeft = DurationSec;
	bTalking = false;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetAllBodiesSimulatePhysics(true);
		M->SetAllBodiesPhysicsBlendWeight(1.f);
		M->AddImpulse(Impulse, NAME_None, true);
	}
	if (Tag)
	{
		Tag->SetVisibility(false);
	}
}

FVector APWRNPC::AvoidSteer(const FVector& DesiredDir) const
{
	UWorld* W = GetWorld();
	if (!W)
	{
		return DesiredDir;
	}
	const FVector Start = GetActorLocation();
	const float Probe = 220.f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRNPCAvoid), false, this);
	Q.AddIgnoredActor(this);
	const FCollisionShape Caps = FCollisionShape::MakeCapsule(34.f, 78.f);
	auto Clear = [&](const FVector& Dir) -> bool
	{
		FHitResult Hit;
		const FVector End = Start + Dir * Probe;
		if (W->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_WorldStatic, Caps, Q))
		{
			return false;
		}
		if (W->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn, Caps, Q))
		{
			return false;
		}
		if (W->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_WorldDynamic, Caps, Q))
		{
			return false;
		}
		return true;
	};
	if (Clear(DesiredDir))
	{
		return DesiredDir;
	}
	static const float Angles[] = {-35.f, 35.f, -70.f, 70.f, -105.f, 105.f, -140.f, 140.f};
	for (float A : Angles)
	{
		const FVector Try = FRotator(0, A, 0).RotateVector(DesiredDir);
		if (Clear(Try))
		{
			return Try;
		}
	}
	return FRotator(0, -90.f, 0).RotateVector(DesiredDir);
}

void APWRNPC::Tick(float Dt)
{
	Super::Tick(Dt);
	if (bRagdoll)
	{
		RagdollLeft -= Dt;
		if (RagdollLeft <= 0.f)
		{
			bRagdoll = false;
			USkeletalMeshComponent* M = GetMesh();
			FVector Loc = GetActorLocation();
			if (M)
			{
				Loc = M->GetComponentLocation() + FVector(0, 0, 96.f);
				M->SetAllBodiesSimulatePhysics(false);
				M->SetAllBodiesPhysicsBlendWeight(0.f);
				M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				M->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
				M->SetRelativeLocation(FVector(0, 0, -96.f));
				M->SetRelativeRotation(FRotator(0, -90.f, 0));
			}
			SetActorLocation(Loc);
			GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
		return;
	}

	if (APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector CamLoc = PCM->GetCameraLocation();
		const FVector To = CamLoc - Tag->GetComponentLocation();
		const float D = To.Size();
		Tag->SetVisibility(D < 1600.f && !bRagdoll);
		if (D < 1600.f)
		{
			Tag->SetWorldRotation(FRotator(0, To.Rotation().Yaw, 0));
			Tag->SetWorldSize(FMath::Clamp(D / 120.f, 8.f, 14.f));
		}
	}

	if (NearBarkCooldown > 0.f)
	{
		NearBarkCooldown -= Dt;
	}

	if (bTalking)
	{
		TalkLeft -= Dt;
		if (AActor* T = TalkTarget.Get())
		{
			FVector To = T->GetActorLocation() - GetActorLocation();
			To.Z = 0.f;
			if (!To.IsNearlyZero())
			{
				SetActorRotation(FMath::RInterpTo(GetActorRotation(), To.Rotation(), Dt, 6.f));
			}
		}
		if (TalkLeft <= 0.f)
		{
			bTalking = false;
			TalkTarget.Reset();
			UpdateTag();
		}
		return;
	}

	// casual proximity bark (GTA-style "hey" when you walk past)
	if (NearBarkCooldown <= 0.f)
	{
		if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const float D = FVector::Dist(P->GetActorLocation(), GetActorLocation());
			if (D < 280.f && D > 90.f)
			{
				NearBarkCooldown = 18.f + float((LineSalt++) % 10);
				if (GEngine && (LineSalt % 3) == 0)
				{
					GEngine->AddOnScreenDebugMessage(-1, 3.5f, FColor(200, 210, 220),
						FString::Printf(TEXT("%s: %s"), *PersonName, TEXT("Hey.")));
				}
			}
		}
	}

	if (Stops.Num() == 0)
	{
		return;
	}
	const FPWRStop& S = Stops[StopIdx];
	if (bDwelling)
	{
		DwellLeft -= Dt;
		if (S.FaceYaw > -360.f)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, S.FaceYaw, 0), Dt, 4.f));
		}
		if (DwellLeft <= 0.f)
		{
			bDwelling = false;
			if (bPingPong)
			{
				if (StopIdx + Dir >= Stops.Num() || StopIdx + Dir < 0)
				{
					Dir = -Dir;
				}
				StopIdx = FMath::Clamp(StopIdx + Dir, 0, Stops.Num() - 1);
			}
			else
			{
				StopIdx = (StopIdx + 1) % Stops.Num();
			}
			StuckT = 0.f;
			LastPos = GetActorLocation();
			UpdateTag();
		}
		return;
	}

	FVector Loc = GetActorLocation();
	FVector To = S.Location - Loc;
	To.Z = 0.f;
	if (To.Size() < 90.f)
	{
		bDwelling = true;
		DwellLeft = S.Dwell;
		UpdateTag();
		return;
	}
	const FVector Steer = AvoidSteer(To.GetSafeNormal());
	AddMovementInput(Steer, 1.f);

	StuckT += Dt;
	if (StuckT > 1.0f)
	{
		if (FVector::Dist2D(Loc, LastPos) < 35.f)
		{
			if (StuckT > 3.5f)
			{
				// skip this stop instead of jumping into a wall forever
				bDwelling = true;
				DwellLeft = 0.2f;
				StuckT = 0.f;
			}
			else
			{
				// sidestep
				AddMovementInput(FRotator(0, 90.f, 0).RotateVector(Steer), 1.f);
			}
		}
		else
		{
			StuckT = 0.f;
			LastPos = Loc;
		}
	}
}
