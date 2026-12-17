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
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

APWRNPC::APWRNPC()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	GetCapsuleComponent()->InitCapsuleSize(36.f, 92.f);
	UCharacterMovementComponent* Mv = GetCharacterMovement();
	Mv->bOrientRotationToMovement = true;
	Mv->RotationRate = FRotator(0, 240.f, 0);
	Mv->MaxWalkSpeed = PaceSpeed;
	Mv->BrakingDecelerationWalking = 1500.f;
	bUseControllerRotationYaw = false;

	Tag = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Tag"));
	Tag->SetupAttachment(RootComponent);
	Tag->SetRelativeLocation(FVector(0, 0, 125.f));
	Tag->SetHorizontalAlignment(EHTA_Center);
	Tag->SetWorldSize(11.f);
	Tag->SetTextRenderColor(FColor(235, 240, 255));
	Tag->SetCastShadow(false);

	Hat = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hat"));
	Hat->SetupAttachment(GetMesh(), TEXT("head"));
	Hat->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hat->SetCastShadow(true);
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

void APWRNPC::ApplyLook()
{
	const TCHAR* Uniform = TEXT("MI_fabric_grey");
	const TCHAR* HatMat = TEXT("MI_paint_white");
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: Uniform = TEXT("MI_fabric_blue"); HatMat = TEXT("MI_fabric_blue"); break;
	case EPWRRole::ShiftSupervisor:     Uniform = TEXT("MI_paint_white"); HatMat = TEXT("MI_paint_white"); break;
	case EPWRRole::FieldOperator:       Uniform = TEXT("MI_paint_green"); HatMat = TEXT("MI_paint_yellow"); break;
	case EPWRRole::SecurityOfficer:     Uniform = TEXT("MI_paint_black"); HatMat = TEXT("MI_paint_black"); break;
	case EPWRRole::Maintenance:         Uniform = TEXT("MI_paint_blue"); HatMat = TEXT("MI_paint_yellow"); break;
	case EPWRRole::Engineer:            Uniform = TEXT("MI_fabric_grey"); HatMat = TEXT("MI_paint_white"); break;
	case EPWRRole::HealthPhysicist:     Uniform = TEXT("MI_paint_yellow"); HatMat = TEXT("MI_paint_white"); break;
	case EPWRRole::Firefighter:         Uniform = TEXT("MI_paint_red"); HatMat = TEXT("MI_paint_red"); break;
	case EPWRRole::Chemist:             Uniform = TEXT("MI_paint_white"); HatMat = TEXT("MI_paint_blue"); break;
	case EPWRRole::Visitor:             Uniform = TEXT("MI_plaster_tan"); HatMat = TEXT("MI_paint_green"); break;
	}
	if (UMaterialInterface* M = LoadMI(Uniform))
	{
		for (int32 i = 0; i < GetMesh()->GetNumMaterials(); ++i)
		{
			GetMesh()->SetMaterial(i, M);
		}
	}
	if (UStaticMesh* S = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		Hat->SetStaticMesh(S);
		Hat->SetRelativeScale3D(FVector(0.27f, 0.27f, 0.18f));
		Hat->SetRelativeLocation(FVector(9.f, 0.f, 3.f));
		if (UMaterialInterface* HM = LoadMI(HatMat))
		{
			Hat->SetMaterial(0, HM);
		}
		Hat->SetVisibility(JobRole != EPWRRole::Visitor || true);
	}
}

void APWRNPC::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->MaxWalkSpeed = PaceSpeed;
	LastPos = GetActorLocation();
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
	if (Stops.IsValidIndex(StopIdx))
	{
		return bDwelling ? Stops[StopIdx].Activity : FString::Printf(TEXT("Heading to: %s"), *Stops[StopIdx].Activity);
	}
	return TEXT("On shift");
}

FString APWRNPC::GetSpeech() const
{
	FString Line;
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: Line = TEXT("Unit is steady at power. Watching the boards."); break;
	case EPWRRole::ShiftSupervisor: Line = TEXT("Shift turnover is at 0600. Everything is in the green."); break;
	case EPWRRole::FieldOperator: Line = TEXT("Doing my rounds on the aux building, logging pump readings."); break;
	case EPWRRole::SecurityOfficer: return FString::Printf(TEXT("%s (%s): Badge and escort required past this point."), *PersonName, *GetRoleTitle());
	case EPWRRole::Maintenance: Line = TEXT("Work order's open on this one. Tagout is hung."); break;
	case EPWRRole::Engineer: Line = TEXT("Reviewing the trend data on the feed pumps."); break;
	case EPWRRole::HealthPhysicist: Line = TEXT("Surveying for contamination. Make sure you frisk out."); break;
	case EPWRRole::Firefighter: Line = TEXT("Fire watch. Walking down the extinguishers."); break;
	case EPWRRole::Chemist: Line = TEXT("Pulling a secondary-side sample for the lab."); break;
	case EPWRRole::Visitor: Line = TEXT("Wow. It's a lot bigger up close."); break;
	}
	return FString::Printf(TEXT("%s (%s): %s"), *PersonName, *GetRoleTitle(), *Line);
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

	// face the camera with the tag, hide when far
	if (APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector CamLoc = PCM->GetCameraLocation();
		const FVector To = CamLoc - Tag->GetComponentLocation();
		const float D = To.Size();
		Tag->SetVisibility(D < 1800.f);
		if (D < 1800.f)
		{
			Tag->SetWorldRotation(FRotator(0, To.Rotation().Yaw, 0));
			Tag->SetWorldSize(FMath::Clamp(D / 110.f, 8.f, 16.f));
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
	if (To.Size() < 85.f)
	{
		bDwelling = true;
		DwellLeft = S.Dwell;
		UpdateTag();
		return;
	}
	AddMovementInput(To.GetSafeNormal(), 1.f);

	// stuck handling: hop, then give up on the stop
	StuckT += Dt;
	if (StuckT > 1.2f)
	{
		if (FVector::Dist2D(Loc, LastPos) < 40.f)
		{
			if (StuckT > 4.f)
			{
				bDwelling = true;
				DwellLeft = 0.5f;
				StuckT = 0.f;
			}
			else
			{
				Jump();
			}
		}
		else
		{
			StuckT = 0.f;
			LastPos = Loc;
		}
	}
}
