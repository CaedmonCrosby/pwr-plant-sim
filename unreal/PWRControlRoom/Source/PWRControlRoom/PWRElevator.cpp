// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRElevator.h"
#include "PWRCharacter.h"
#include "PWRMultiplayer.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"

static float GetElevSfxVol(const AActor* Ctx)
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

static UMaterialInterface* LoadElevMI(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
}

APWRElevator::APWRElevator()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	CabRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CabRoot"));
	CabRoot->SetupAttachment(Root);

	MotorAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("MotorAudio"));
	MotorAudio->SetupAttachment(CabRoot);
	MotorAudio->bAutoActivate = false;
	MotorAudio->bAllowSpatialization = true;
}

void APWRElevator::BeginPlay()
{
	Super::BeginPlay();
	BuildElevatorGeometry();
	UpdateDoorsVisual(0.f);
	UpdateFloorIndicators();
}

APWRElevator* APWRElevator::GetOrSpawnControlElevator(UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<APWRElevator> It(World); It; ++It)
	{
		return *It;
	}
	// Exact architectural location of Control Building Elevator Shaft:
	// Blender (-49.6 m, +7.25 m, Z=10.0 m) -> UE (-4960 cm, -725 cm, +1004 cm) facing North (+Y_ue) into the vestibule!
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APWRElevator* Elev = World->SpawnActor<APWRElevator>(
		APWRElevator::StaticClass(),
		FVector(-4960.f, -725.f, 1004.f),
		FRotator::ZeroRotator,
		SP);
	return Elev;
}

void APWRElevator::BuildElevatorGeometry()
{
	if (bBuilt) return;
	bBuilt = true;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl  = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Cube) return;

	UMaterialInterface* SteelMat   = LoadElevMI(TEXT("MI_steel_galv"));
	UMaterialInterface* DarkFrame  = LoadElevMI(TEXT("MI_mcr_bench_dark"));
	UMaterialInterface* WallMat    = LoadElevMI(TEXT("MI_mcr_desk_walnut"));
	UMaterialInterface* FloorMat   = LoadElevMI(TEXT("MI_tile_floor"));
	UMaterialInterface* CeilMat    = LoadElevMI(TEXT("MI_mcr_ceil_tile"));
	UMaterialInterface* LampMat    = LoadElevMI(TEXT("MI_lamp"));
	UMaterialInterface* CyanLed    = LoadElevMI(TEXT("MI_mcr_crt_cyan"));
	UMaterialInterface* GreenLed   = LoadElevMI(TEXT("MI_mcr_led_green"));
	UMaterialInterface* ChromeMat  = LoadElevMI(TEXT("MI_car_chrome"));
	if (!ChromeMat) ChromeMat = SteelMat;

	auto AddBox = [&](USceneComponent* Parent, const TCHAR* Name, const FVector& Loc, const FVector& SizeCm, UMaterialInterface* Mat, bool bCollide = true) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, FName(Name));
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Cube);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(SizeCm / 100.f);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		C->SetCollisionResponseToAllChannels(bCollide ? ECR_Block : ECR_Ignore);
		C->RegisterComponent();
		return C;
	};

	// ---- 1) Moving Elevator Cab (240 cm wide X, 250 cm deep Y, 255 cm tall Z; opening faces +Y toward vestibule!)
	// Solid floor platform (player rides smoothly on top!)
	AddBox(CabRoot, TEXT("CabFloor"),  FVector(0.f, 0.f, -8.f),    FVector(246.f, 256.f, 16.f), FloorMat, true);
	AddBox(CabRoot, TEXT("CabCeil"),   FVector(0.f, 0.f, 254.f),   FVector(246.f, 256.f, 14.f), CeilMat,  true);
	// Warm diffused cab ceiling panel
	AddBox(CabRoot, TEXT("CabLamp"),   FVector(0.f, 0.f, 246.f),   FVector(150.f, 130.f, 3.f),  LampMat,  false);

	// Cab Back Wall (-Y) + Side Walls (-X, +X) with brushed steel base + warm architectural paneling + handrails
	AddBox(CabRoot, TEXT("CabWallBack"), FVector(0.f, -124.f, 125.f), FVector(244.f, 10.f, 250.f), WallMat, true);
	AddBox(CabRoot, TEXT("CabWallL"),    FVector(-120.f, 0.f, 125.f), FVector(10.f, 250.f, 250.f), WallMat, true);
	AddBox(CabRoot, TEXT("CabWallR"),    FVector(120.f, 0.f, 125.f),  FVector(10.f, 250.f, 250.f), WallMat, true);
	// Brushed steel kickplates & handrails on all 3 interior walls
	AddBox(CabRoot, TEXT("CabKickB"), FVector(0.f, -118.f, 18.f), FVector(230.f, 3.f, 36.f), SteelMat, false);
	AddBox(CabRoot, TEXT("CabRailB"), FVector(0.f, -112.f, 94.f), FVector(215.f, 4.f, 4.f),  ChromeMat, false);
	AddBox(CabRoot, TEXT("CabRailL"), FVector(-110.f, 0.f, 94.f), FVector(4.f, 210.f, 4.f),  ChromeMat, false);
	AddBox(CabRoot, TEXT("CabRailR"), FVector(110.f, 0.f, 94.f),  FVector(4.f, 210.f, 4.f),  ChromeMat, false);

	// Front cab jambs flanking the 150 cm wide center-opening sliding doors (at Y = +122 cm)
	AddBox(CabRoot, TEXT("CabJambL"), FVector(-98.f, 122.f, 125.f), FVector(48.f, 12.f, 250.f), DarkFrame, true);
	AddBox(CabRoot, TEXT("CabJambR"), FVector(98.f,  122.f, 125.f), FVector(48.f, 12.f, 250.f), DarkFrame, true);
	AddBox(CabRoot, TEXT("CabHead"),  FVector(0.f,   122.f, 238.f), FVector(244.f, 14.f, 28.f), DarkFrame, true);

	// Interior Car Operating Panel (COP) on front-right jamb with backlit floor buttons
	AddBox(CabRoot, TEXT("CabCOP"),    FVector(92.f, 114.f, 122.f), FVector(24.f, 4.f, 58.f), SteelMat, false);
	AddBox(CabRoot, TEXT("CabBtnL2"),  FVector(92.f, 111.f, 134.f), FVector(8.f,  3.f, 7.f),  GreenLed, false);
	AddBox(CabRoot, TEXT("CabBtnL1"),  FVector(92.f, 111.f, 123.f), FVector(8.f,  3.f, 7.f),  CyanLed,  false);
	AddBox(CabRoot, TEXT("CabBtnL0"),  FVector(92.f, 111.f, 112.f), FVector(8.f,  3.f, 7.f),  CyanLed,  false);

	// Sliding brushed stainless inner cab doors
	CabDoorL = AddBox(CabRoot, TEXT("CabDoorL"), FVector(-39.f, 124.f, 112.f), FVector(78.f, 6.f, 224.f), SteelMat, true);
	CabDoorR = AddBox(CabRoot, TEXT("CabDoorR"), FVector(39.f,  124.f, 112.f), FVector(78.f, 6.f, 224.f), SteelMat, true);

	// Warm interior cab ceiling light
	CabLight = NewObject<UPointLightComponent>(this, TEXT("CabLight"));
	CabLight->SetupAttachment(CabRoot);
	CabLight->SetRelativeLocation(FVector(0.f, 0.f, 232.f));
	CabLight->SetIntensityUnits(ELightUnits::Lumens);
	CabLight->SetIntensity(1450.f);
	CabLight->SetAttenuationRadius(480.f);
	CabLight->SetLightColor(FLinearColor(1.0f, 0.96f, 0.88f));
	CabLight->SetCastShadows(false);
	CabLight->RegisterComponent();

	// Glowing interior floor indicator above cab doors
	CabFloorText = NewObject<UTextRenderComponent>(this, TEXT("CabFloorText"));
	CabFloorText->SetupAttachment(CabRoot);
	CabFloorText->SetRelativeLocation(FVector(0.f, 114.f, 236.f));
	CabFloorText->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	CabFloorText->SetHorizontalAlignment(EHTA_Center);
	CabFloorText->SetVerticalAlignment(EVRTA_TextCenter);
	CabFloorText->SetWorldSize(18.f);
	CabFloorText->SetTextRenderColor(FColor(95, 245, 165));
	CabFloorText->RegisterComponent();

	// ---- 2) Full 3-Storey Shaft Enclosure Walls + Synchronized Outer Landing Doors & Hall Call Panels (L0, L1, L2)
	const float ShaftH = 1420.f;
	AddBox(Root, TEXT("ShaftBack"),  FVector(0.f, -138.f, ShaftH * 0.5f - 10.f), FVector(272.f, 14.f, ShaftH), DarkFrame, true);
	AddBox(Root, TEXT("ShaftLeft"),  FVector(-136.f, 0.f, ShaftH * 0.5f - 10.f), FVector(14.f, 286.f, ShaftH), DarkFrame, true);
	AddBox(Root, TEXT("ShaftRight"), FVector(136.f,  0.f, ShaftH * 0.5f - 10.f), FVector(14.f, 286.f, ShaftH), DarkFrame, true);

	LandingDoorL.SetNum(3);
	LandingDoorR.SetNum(3);
	LandingFloorText.SetNum(3);
	HallCallGlow.SetNum(3);

	for (int32 f = 0; f < 3; ++f)
	{
		const float Zf = FloorOffsetsZ[f];
		// Architectural stainless surround frame on vestibule face (Y = +138 cm -> exact vestibule south wall at y=+5.85m!)
		AddBox(Root, *FString::Printf(TEXT("LandJambL_%d"), f), FVector(-106.f, 138.f, Zf + 125.f), FVector(62.f, 18.f, 250.f), DarkFrame, true);
		AddBox(Root, *FString::Printf(TEXT("LandJambR_%d"), f), FVector(106.f,  138.f, Zf + 125.f), FVector(62.f, 18.f, 250.f), DarkFrame, true);
		AddBox(Root, *FString::Printf(TEXT("LandHead_%d"), f),  FVector(0.f,    138.f, Zf + 266.f), FVector(274.f, 18.f, 76.f), DarkFrame, true);

		// Sliding outer landing doors
		LandingDoorL[f] = AddBox(Root, *FString::Printf(TEXT("LandDoorL_%d"), f), FVector(-39.f, 136.f, Zf + 112.f), FVector(78.f, 7.f, 224.f), SteelMat, true);
		LandingDoorR[f] = AddBox(Root, *FString::Printf(TEXT("LandDoorR_%d"), f), FVector(39.f,  136.f, Zf + 112.f), FVector(78.f, 7.f, 224.f), SteelMat, true);

		// Exterior Hall Call Station right beside the door (+X right side, facing +Y into vestibule!)
		AddBox(Root, *FString::Printf(TEXT("CallBox_%d"), f), FVector(98.f, 149.f, Zf + 118.f), FVector(18.f, 4.f, 34.f), SteelMat, false);
		HallCallGlow[f] = AddBox(Root, *FString::Printf(TEXT("CallBtn_%d"), f), FVector(98.f, 152.f, Zf + 118.f), FVector(7.f, 3.f, 10.f), GreenLed, false);

		// Digital overhead floor indicator facing into the vestibule (+Y)
		UTextRenderComponent* FT = NewObject<UTextRenderComponent>(this, FName(*FString::Printf(TEXT("LandInd_%d"), f)));
		FT->SetupAttachment(Root);
		FT->SetRelativeLocation(FVector(0.f, 149.f, Zf + 244.f));
		FT->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		FT->SetHorizontalAlignment(EHTA_Center);
		FT->SetVerticalAlignment(EVRTA_TextCenter);
		FT->SetWorldSize(18.f);
		FT->SetTextRenderColor(FColor(255, 215, 85));
		FT->RegisterComponent();
		LandingFloorText[f] = FT;
	}
}

void APWRElevator::UpdateDoorsVisual(float OpenAlpha)
{
	const float SlideX = 39.f + FMath::Clamp(OpenAlpha, 0.f, 1.f) * 68.f;
	const bool bBlock = (OpenAlpha < 0.65f);

	if (CabDoorL)
	{
		CabDoorL->SetRelativeLocation(FVector(-SlideX, 124.f, 112.f));
		CabDoorL->SetCollisionEnabled(bBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
	if (CabDoorR)
	{
		CabDoorR->SetRelativeLocation(FVector(SlideX, 124.f, 112.f));
		CabDoorR->SetCollisionEnabled(bBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}

	for (int32 f = 0; f < 3; ++f)
	{
		const float A = (f == CurrentFloor && State != EPWRElevatorState::Moving) ? OpenAlpha : 0.f;
		const float LX = 39.f + FMath::Clamp(A, 0.f, 1.f) * 68.f;
		const bool bLBlock = (A < 0.65f);
		if (LandingDoorL.IsValidIndex(f) && LandingDoorL[f])
		{
			LandingDoorL[f]->SetRelativeLocation(FVector(-LX, 136.f, FloorOffsetsZ[f] + 112.f));
			LandingDoorL[f]->SetCollisionEnabled(bLBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
		if (LandingDoorR.IsValidIndex(f) && LandingDoorR[f])
		{
			LandingDoorR[f]->SetRelativeLocation(FVector(LX, 136.f, FloorOffsetsZ[f] + 112.f));
			LandingDoorR[f]->SetCollisionEnabled(bLBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
	}
}

void APWRElevator::UpdateFloorIndicators()
{
	// Determine closest floor number from current CabZ
	int32 DispFloor = 0;
	if (CabZ > 825.f) DispFloor = 2;
	else if (CabZ > 275.f) DispFloor = 1;

	const TCHAR* Arrow = (State == EPWRElevatorState::Moving)
		? ((TargetFloor > DispFloor) ? TEXT("▲") : TEXT("▼"))
		: TEXT("●");
	const FString CabStr = FString::Printf(TEXT("%s  %s"), Arrow, FloorNames[DispFloor]);
	if (CabFloorText) CabFloorText->SetText(FText::FromString(CabStr));

	const FString LandStr = FString::Printf(TEXT("%s  L%d"), Arrow, DispFloor);
	for (int32 f = 0; f < LandingFloorText.Num(); ++f)
	{
		if (LandingFloorText[f]) LandingFloorText[f]->SetText(FText::FromString(LandStr));
	}
}

void APWRElevator::PlayElevatorSfx(const TCHAR* AssetName, const FVector& Loc, float Vol)
{
	const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/SFX/%s.%s"), AssetName, AssetName);
	if (USoundBase* Sfx = LoadObject<USoundBase>(nullptr, *Path))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sfx, Loc, Vol * GetElevSfxVol(this));
	}
}

bool APWRElevator::IsPointInsideCab(const FVector& WorldLoc) const
{
	if (!CabRoot) return false;
	const FVector Local = CabRoot->GetComponentTransform().InverseTransformPosition(WorldLoc);
	return FMath::Abs(Local.X) < 118.f && FMath::Abs(Local.Y) < 120.f && Local.Z > -30.f && Local.Z < 245.f;
}

int32 APWRElevator::GetNearestLandingFloor(const FVector& WorldLoc) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLoc);
	if (FMath::Abs(Local.X) > 210.f || Local.Y < 115.f || Local.Y > 360.f) return INDEX_NONE;
	for (int32 f = 0; f < 3; ++f)
	{
		if (FMath::Abs(Local.Z - (FloorOffsetsZ[f] + 95.f)) < 165.f)
		{
			return f;
		}
	}
	return INDEX_NONE;
}

FString APWRElevator::GetInteractPromptForPlayer(const FVector& PlayerLoc) const
{
	if (IsPointInsideCab(PlayerLoc))
	{
		if (State == EPWRElevatorState::Moving)
		{
			return FString::Printf(TEXT("ELEVATOR IN TRANSIT  →  %s"), FloorNames[FMath::Clamp(TargetFloor, 0, 2)]);
		}
		const int32 Dest = (CurrentFloor == 2) ? 0 : 2;
		return FString::Printf(TEXT("[E] Elevator Panel: Ride to %s"), FloorNames[Dest]);
	}
	const int32 LandingF = GetNearestLandingFloor(PlayerLoc);
	if (LandingF != INDEX_NONE)
	{
		if (CurrentFloor == LandingF && (State == EPWRElevatorState::DoorsOpen || State == EPWRElevatorState::OpeningDoors))
		{
			return TEXT("Control Room Elevator — Step Inside Cab");
		}
		return FString::Printf(TEXT("[E] Call Control Room Elevator (%s)"), FloorNames[LandingF]);
	}
	return FString();
}

void APWRElevator::RequestFloor(int32 FloorIdx)
{
	FloorIdx = FMath::Clamp(FloorIdx, 0, 2);
	if (State == EPWRElevatorState::Moving)
	{
		QueuedFloor = FloorIdx;
		return;
	}
	if (FloorIdx == CurrentFloor)
	{
		if (State == EPWRElevatorState::IdleClosed || State == EPWRElevatorState::ClosingDoors)
		{
			State = EPWRElevatorState::OpeningDoors;
			PlayElevatorSfx(TEXT("sfx_elev_door"), CabRoot->GetComponentLocation(), 0.85f);
		}
		else if (State == EPWRElevatorState::DoorsOpen)
		{
			StateTimer = 5.5f;
		}
		return;
	}
	TargetFloor = FloorIdx;
	if (DoorOpenAlpha > 0.02f)
	{
		State = EPWRElevatorState::ClosingDoors;
		PlayElevatorSfx(TEXT("sfx_elev_door"), CabRoot->GetComponentLocation(), 0.80f);
	}
	else
	{
		State = EPWRElevatorState::Moving;
		CabVelZ = 0.f;
	}
}

bool APWRElevator::HandlePlayerInteract(APWRCharacter* Player)
{
	if (!Player) return false;
	const FVector PLoc = Player->GetActorLocation();

	if (IsPointInsideCab(PLoc))
	{
		PlayElevatorSfx(TEXT("sfx_elev_button"), CabRoot->GetComponentLocation(), 0.90f);
		// Primary destination: L0 Lobby <-> L2 Main Control Room! (Fast, intuitive direct ride to Control Room!)
		const int32 Dest = (CurrentFloor == 2) ? 0 : 2;
		RequestFloor(Dest);
		return true;
	}

	const int32 LandingF = GetNearestLandingFloor(PLoc);
	if (LandingF != INDEX_NONE)
	{
		PlayElevatorSfx(TEXT("sfx_elev_button"), PLoc, 0.90f);
		RequestFloor(LandingF);
		return true;
	}
	return false;
}

void APWRElevator::Tick(float Dt)
{
	Super::Tick(Dt);
	Dt = FMath::Min(Dt, 0.05f);

	const float PrevCabZ = CabZ;

	if (State == EPWRElevatorState::OpeningDoors)
	{
		DoorOpenAlpha = FMath::Min(1.f, DoorOpenAlpha + Dt * 0.95f);
		UpdateDoorsVisual(DoorOpenAlpha);
		if (DoorOpenAlpha >= 1.f)
		{
			State = EPWRElevatorState::DoorsOpen;
			StateTimer = 6.0f;
			PlayElevatorSfx(TEXT("sfx_elev_chime"), CabRoot->GetComponentLocation(), 0.95f);
		}
	}
	else if (State == EPWRElevatorState::DoorsOpen)
	{
		StateTimer -= Dt;
		if (StateTimer <= 0.f)
		{
			State = EPWRElevatorState::ClosingDoors;
			PlayElevatorSfx(TEXT("sfx_elev_door"), CabRoot->GetComponentLocation(), 0.80f);
		}
	}
	else if (State == EPWRElevatorState::ClosingDoors)
	{
		DoorOpenAlpha = FMath::Max(0.f, DoorOpenAlpha - Dt * 0.95f);
		UpdateDoorsVisual(DoorOpenAlpha);
		if (DoorOpenAlpha <= 0.f)
		{
			if (TargetFloor != CurrentFloor)
			{
				State = EPWRElevatorState::Moving;
				CabVelZ = 0.f;
			}
			else if (QueuedFloor != INDEX_NONE && QueuedFloor != CurrentFloor)
			{
				TargetFloor = QueuedFloor;
				QueuedFloor = INDEX_NONE;
				State = EPWRElevatorState::Moving;
				CabVelZ = 0.f;
			}
			else
			{
				State = EPWRElevatorState::IdleClosed;
			}
		}
	}
	else if (State == EPWRElevatorState::Moving)
	{
		// Smooth real-life S-curve elevator acceleration, cruise (2.4 m/s = 240 cm/s), and gentle deceleration!
		const float GoalZ = FloorOffsetsZ[FMath::Clamp(TargetFloor, 0, 2)];
		const float Diff = GoalZ - CabZ;
		const float Dir = (Diff >= 0.f) ? 1.f : -1.f;
		const float Dist = FMath::Abs(Diff);

		const float MaxCruise = 240.f;
		const float DesiredSpeed = FMath::Min(MaxCruise, FMath::Sqrt(2.f * 155.f * Dist) + 18.f);
		CabVelZ = FMath::FInterpTo(CabVelZ, Dir * DesiredSpeed, Dt, 3.8f);
		CabZ += CabVelZ * Dt;

		if (MotorAudio)
		{
			if (!MotorAudio->GetSound())
			{
				if (USoundBase* Loop = LoadObject<USoundBase>(nullptr, TEXT("/Game/PWRSite/Audio/SFX/sfx_elev_motor_loop.sfx_elev_motor_loop")))
				{
					MotorAudio->SetSound(Loop);
				}
			}
			MotorAudio->SetVolumeMultiplier(0.65f * GetElevSfxVol(this));
			MotorAudio->SetPitchMultiplier(FMath::Lerp(0.86f, 1.08f, FMath::Abs(CabVelZ) / MaxCruise));
			if (MotorAudio->GetSound() && !MotorAudio->IsPlaying()) MotorAudio->Play();
		}

		if (FMath::Abs(GoalZ - CabZ) <= 3.5f)
		{
			CabZ = GoalZ;
			CabVelZ = 0.f;
			CurrentFloor = TargetFloor;
			if (MotorAudio && MotorAudio->IsPlaying()) MotorAudio->Stop();
			State = EPWRElevatorState::OpeningDoors;
			PlayElevatorSfx(TEXT("sfx_elev_door"), CabRoot->GetComponentLocation(), 0.85f);
		}
	}
	else if (MotorAudio && MotorAudio->IsPlaying())
	{
		MotorAudio->Stop();
	}

	// Move cab and carry any players standing inside smoothly with zero jitter or floor clipping!
	const float DeltaZ = CabZ - PrevCabZ;
	if (CabRoot)
	{
		CabRoot->SetRelativeLocation(FVector(0.f, 0.f, CabZ));
	}
	if (FMath::Abs(DeltaZ) > 0.001f && GetWorld())
	{
		for (TActorIterator<APWRCharacter> It(GetWorld()); It; ++It)
		{
			if (IsPointInsideCab(It->GetActorLocation()))
			{
				It->AddActorWorldOffset(FVector(0.f, 0.f, DeltaZ), false);
			}
		}
	}

	UpdateFloorIndicators();
}
