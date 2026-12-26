// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRSecurityPortal.h"
#include "PWRCharacter.h"
#include "PWRNPC.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWaveProcedural.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

// ============================================================================
// Item Helpers
// ============================================================================

FString PWRItemLabel(uint32 ItemBit)
{
	switch (ItemBit)
	{
	case EPWRItem::Badge:      return TEXT("Plant Badge");
	case EPWRItem::Wrench:     return TEXT("Steel Wrench");
	case EPWRItem::Radio:      return TEXT("Radio");
	case EPWRItem::Geiger:     return TEXT("Geiger Counter");
	case EPWRItem::Keycard:    return TEXT("MCR Keycard");
	case EPWRItem::Contraband: return TEXT("Prohibited Device");
	default:                   return TEXT("Item");
	}
}

FString PWRListMetalItems(uint32 Mask)
{
	TArray<FString> Found;
	if (Mask & EPWRItem::Contraband) Found.Add(TEXT("Prohibited Device"));
	if (Mask & EPWRItem::Wrench)     Found.Add(TEXT("Steel Wrench"));
	if (Mask & EPWRItem::Radio)      Found.Add(TEXT("Radio"));
	if (Mask & EPWRItem::Geiger)     Found.Add(TEXT("Geiger Counter"));
	return FString::Join(Found, TEXT(", "));
}

// ============================================================================
// APWRSecurityPortal (Reactive SAF Metal Detector / Contraband Screening Arch)
// ============================================================================

APWRSecurityPortal::APWRSecurityPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	StatusBeacon = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusBeacon"));
	StatusBeacon->SetupAttachment(Root);
	StatusBeacon->SetRelativeLocation(FVector(0.f, 0.f, 255.f));
	StatusBeacon->SetLightColor(FLinearColor(0.15f, 1.0f, 0.35f));
	StatusBeacon->SetIntensity(350.f);
	StatusBeacon->SetAttenuationRadius(340.f);
	StatusBeacon->SetCastShadows(false);

	AlarmAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("AlarmAudio"));
	AlarmAudio->SetupAttachment(Root);
	AlarmAudio->bAutoActivate = false;
	AlarmAudio->bAllowSpatialization = true;
	AlarmAudio->bOverrideAttenuation = true;
	AlarmAudio->AttenuationOverrides.FalloffDistance = 2200.f;
	AlarmAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(300.f);
}

void APWRSecurityPortal::EnsureSAFPortalsSpawned(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client) return;
	// Always ensure the SAF Security Detention Holding Cell exists beside SAF Plaza!
	APWRHoldingCell::GetOrSpawn(World);

	for (TActorIterator<APWRSecurityPortal> It(World); It; ++It)
	{
		return; // Already spawned
	}
	// Exact world UE positions of the 4 SAF walk-through portal arches (siteb.py saf local_build at -10,-148 rot +90, arches at lx=+3.5)
	static const FVector ArchLocs[4] = {
		FVector(-550.f,  14450.f, 1000.f),
		FVector(-850.f,  14450.f, 1000.f),
		FVector(-1150.f, 14450.f, 1000.f),
		FVector(-1450.f, 14450.f, 1000.f),
	};
	for (int32 i = 0; i < 4; ++i)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APWRSecurityPortal* Portal = World->SpawnActor<APWRSecurityPortal>(ArchLocs[i], FRotator::ZeroRotator, P))
		{
			Portal->LaneIndex = i + 1;
		}
	}
}

void APWRSecurityPortal::PlayPortalTone(int32 Mode)
{
	if (!AlarmAudio) return;
	const TCHAR* Path = TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_accept.sfx_badge_accept");
	float Vol = 0.80f;
	if (Mode == 1)      { Path = TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_deny.sfx_badge_deny");     Vol = 0.85f; }
	else if (Mode == 2) { Path = TEXT("/Game/PWRSite/Audio/SFX/sfx_metal_detect.sfx_metal_detect"); Vol = 0.90f; }
	else if (Mode >= 3) { Path = TEXT("/Game/PWRSite/Audio/SFX/sfx_zone_alarm.sfx_zone_alarm");     Vol = 0.95f; }

	if (USoundWave* W = LoadObject<USoundWave>(nullptr, Path))
	{
		AlarmAudio->SetSound(W);
		AlarmAudio->SetVolumeMultiplier(Vol);
		AlarmAudio->Play();
	}
}

void APWRSecurityPortal::MulticastPortalFeedback_Implementation(int32 Mode, float Duration)
{
	BeaconState = (Mode == 3) ? 3 : (Mode == 0 ? 1 : 2);
	BeaconTimer = Duration;
	PlayPortalTone(Mode);
}

void APWRSecurityPortal::ScanActor(AActor* Actor, uint32 ItemMask, const FString& ActorName, bool bIsPlayer)
{
	if (!Actor || !HasAuthority()) return;
	if (ScanCooldowns.Contains(Actor)) return;
	ScanCooldowns.Add(Actor, 3.2f);

	const FVector ArchPos = GetActorLocation();
	const bool bProhibited = PWRHasProhibited(ItemMask);
	const bool bMetal = PWRHasMetal(ItemMask);
	const bool bHasBadge = (ItemMask & EPWRItem::Badge) != 0;

	if (bProhibited)
	{
		MulticastPortalFeedback(3, 4.5f);
		if (bIsPlayer && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor(255, 50, 40),
				FString::Printf(TEXT("SAF PORTAL %d ALARM: PROHIBITED ITEM DETECTED (%s)!"), LaneIndex, *PWRListMetalItems(ItemMask)));
		}
		// Alert nearby SAF Security Officers to respond!
		if (UWorld* W = GetWorld())
		{
			for (TActorIterator<APWRNPC> It(W); It; ++It)
			{
				if (It->JobRole == EPWRRole::SecurityOfficer && FVector::Dist(It->GetActorLocation(), ArchPos) < 2200.f)
				{
					It->OnSecurityPortalAlarm(Actor, ArchPos, true, PWRListMetalItems(ItemMask));
					break;
				}
			}
		}
		return;
	}

	if (bMetal)
	{
		MulticastPortalFeedback(2, 3.0f);
		const FString MetalStr = PWRListMetalItems(ItemMask);
		if (bIsPlayer && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.5f, FColor(255, 185, 45),
				FString::Printf(TEXT("METAL DETECTOR ALARM (Lane %d): %s detected — unequip with [2]/[3]/[4] before screening!"), LaneIndex, *MetalStr));
		}
		if (UWorld* W = GetWorld())
		{
			for (TActorIterator<APWRNPC> It(W); It; ++It)
			{
				if (It->JobRole == EPWRRole::SecurityOfficer && FVector::Dist(It->GetActorLocation(), ArchPos) < 1800.f)
				{
					It->OnSecurityPortalAlarm(Actor, ArchPos, false, MetalStr);
					break;
				}
			}
		}
		return;
	}

	if (!bHasBadge)
	{
		MulticastPortalFeedback(1, 2.5f);
		if (bIsPlayer && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor(255, 160, 60),
				FString::Printf(TEXT("SAF PORTAL %d: NO PLANT BADGE DETECTED — press [1] to equip your Plant Badge!"), LaneIndex));
		}
		if (bIsPlayer)
		{
			if (UWorld* W = GetWorld())
			{
				for (TActorIterator<APWRNPC> It(W); It; ++It)
				{
					if (It->JobRole == EPWRRole::SecurityOfficer && FVector::Dist(It->GetActorLocation(), ArchPos) < 1800.f)
					{
						It->OnSecurityPortalAlarm(Actor, ArchPos, false, TEXT("NO_BADGE"));
						break;
					}
				}
			}
		}
		return;
	}

	// Clean passage!
	MulticastPortalFeedback(0, 2.0f);
	if (bIsPlayer && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor(85, 240, 120),
			FString::Printf(TEXT("SAF PORTAL %d CLEARED — Protected Area access granted."), LaneIndex));
	}
}

void APWRSecurityPortal::Tick(float Dt)
{
	Super::Tick(Dt);

	// Decay per-actor cooldowns
	for (auto It = ScanCooldowns.CreateIterator(); It; ++It)
	{
		It.Value() -= Dt;
		if (It.Value() <= 0.f || !It.Key().IsValid()) It.RemoveCurrent();
	}

	// Update top LED beacon color & flash
	if (StatusBeacon)
	{
		if (BeaconTimer > 0.f)
		{
			BeaconTimer -= Dt;
			const bool bFlash = FMath::Fmod(GetWorld()->GetTimeSeconds() * 8.f, 1.f) < 0.55f;
			if (BeaconState == 3)
			{
				StatusBeacon->SetLightColor(FLinearColor(1.0f, 0.06f, 0.04f));
				StatusBeacon->SetIntensity(bFlash ? 3200.f : 200.f);
			}
			else if (BeaconState == 2)
			{
				StatusBeacon->SetLightColor(FLinearColor(1.0f, 0.55f, 0.05f));
				StatusBeacon->SetIntensity(bFlash ? 2400.f : 300.f);
			}
			else
			{
				StatusBeacon->SetLightColor(FLinearColor(0.10f, 1.0f, 0.35f));
				StatusBeacon->SetIntensity(1800.f);
			}
		}
		else
		{
			BeaconState = 0;
			StatusBeacon->SetLightColor(FLinearColor(0.15f, 0.90f, 0.35f));
			StatusBeacon->SetIntensity(320.f);
		}
	}

	// Scan all players & NPCs walking through the arch opening on the server
	if (!HasAuthority()) return;
	UWorld* W = GetWorld();
	if (!W) return;
	const FVector Pos = GetActorLocation();

	for (TActorIterator<APWRCharacter> It(W); It; ++It)
	{
		APWRCharacter* PC = *It;
		if (!PC || PC->IsHidden()) continue;
		const FVector D = PC->GetActorLocation() - Pos;
		if (FMath::Abs(D.X) < 75.f && FMath::Abs(D.Y) < 80.f && D.Z > -40.f && D.Z < 240.f)
		{
			ScanActor(PC, PC->GetEquippedItemMask(), PC->GetPlayerCallsign(), true);
		}
	}

	for (TActorIterator<APWRNPC> It(W); It; ++It)
	{
		if (It->IsSeatedInCar() || It->IsRagdolling()) continue;
		const FVector D = It->GetActorLocation() - Pos;
		if (FMath::Abs(D.X) < 75.f && FMath::Abs(D.Y) < 80.f && D.Z > -40.f && D.Z < 240.f)
		{
			ScanActor(*It, It->CarriedItems, It->PersonName, false);
		}
	}
}

// ============================================================================
// APWRHoldingCell — Physical, Walkable SAF Security Detention Annex & Cell 01
// ============================================================================

static UMaterialInterface* LoadCellMat(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
}

APWRHoldingCell::APWRHoldingCell()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	// Arrest teleports the player here from anywhere on the site. A spatially loaded
	// cell can be unloaded while the player is away, which drops them through the world.
	// SetIsSpatiallyLoaded is editor-only; the packaged game keeps runtime spawns loaded.
#if WITH_EDITOR
	SetIsSpatiallyLoaded(false);
#endif

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	CellDoorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("CellDoorPivot"));
	CellDoorPivot->SetupAttachment(Root);
	CellDoorPivot->SetRelativeLocation(FVector(10.f, 0.f, 0.f));

	CellInteriorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CellInteriorLight"));
	CellInteriorLight->SetupAttachment(Root);
	CellInteriorLight->SetRelativeLocation(FVector(160.f, 0.f, 290.f));
	CellInteriorLight->SetLightColor(FLinearColor(0.84f, 0.92f, 1.0f));
	CellInteriorLight->SetIntensity(2800.f);
	CellInteriorLight->SetAttenuationRadius(780.f);
	CellInteriorLight->MaxDrawDistance = 3600.f;
	CellInteriorLight->MaxDistanceFadeRange = 600.f;
	CellInteriorLight->SetCastShadows(false);

	CorridorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CorridorLight"));
	CorridorLight->SetupAttachment(Root);
	CorridorLight->SetRelativeLocation(FVector(-155.f, 0.f, 290.f));
	CorridorLight->SetLightColor(FLinearColor(1.0f, 0.97f, 0.90f));
	CorridorLight->SetIntensity(2600.f);
	CorridorLight->SetAttenuationRadius(780.f);
	CorridorLight->MaxDrawDistance = 3600.f;
	CorridorLight->MaxDistanceFadeRange = 600.f;
	CorridorLight->SetCastShadows(false);

	LockBeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("LockBeaconLight"));
	LockBeaconLight->SetupAttachment(Root);
	LockBeaconLight->SetRelativeLocation(FVector(-18.f, 0.f, 268.f));
	LockBeaconLight->SetLightColor(FLinearColor(0.12f, 1.0f, 0.35f));
	LockBeaconLight->SetIntensity(650.f);
	LockBeaconLight->SetAttenuationRadius(340.f);
	LockBeaconLight->MaxDrawDistance = 2600.f;
	LockBeaconLight->MaxDistanceFadeRange = 400.f;
	LockBeaconLight->SetCastShadows(false);

	// Exterior & interior signage
	auto MakeSign = [this, Root](const TCHAR* Name, const FVector& Loc, const FRotator& Rot, const TCHAR* Text, float Size, FColor Col) -> UTextRenderComponent*
	{
		UTextRenderComponent* T = CreateDefaultSubobject<UTextRenderComponent>(Name);
		T->SetupAttachment(Root);
		T->SetRelativeLocation(Loc);
		T->SetRelativeRotation(Rot);
		T->SetHorizontalAlignment(EHTA_Center);
		T->SetVerticalAlignment(EVRTA_TextCenter);
		T->SetWorldSize(Size);
		T->SetTextRenderColor(Col);
		T->SetText(FText::FromString(Text));
		T->SetCastShadow(false);
		return T;
	};

	MakeSign(TEXT("ExtSignMain"), FVector(-326.f, 0.f, 286.f), FRotator(0.f, 180.f, 0.f),
		TEXT("SONGS SECURITY DETENTION"), 24.f, FColor(235, 242, 255));
	MakeSign(TEXT("ExtSignSub"), FVector(-326.f, 0.f, 256.f), FRotator(0.f, 180.f, 0.f),
		TEXT("SAF HOLDING CELL 01  |  BOOKING ANNEX"), 12.5f, FColor(120, 195, 255));
	MakeSign(TEXT("IntSignCell"), FVector(-2.f, 0.f, 286.f), FRotator(0.f, 180.f, 0.f),
		TEXT("HOLDING CELL 01"), 16.f, FColor(225, 235, 248));
	StatusSignText = MakeSign(TEXT("StatusSignText"), FVector(-2.f, 0.f, 254.f), FRotator(0.f, 180.f, 0.f),
		TEXT("DOOR: UNLOCKED"), 11.f, FColor(95, 245, 130));

	BuildCellGeometry();
}

void APWRHoldingCell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRHoldingCell, bCellLocked);
}

void APWRHoldingCell::BuildCellGeometry()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl  = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Cube || !Cyl) return;

	UMaterialInterface* MatConcFloor = LoadCellMat(TEXT("MI_concrete_worn"));
	UMaterialInterface* MatConcWall  = LoadCellMat(TEXT("MI_concrete_new"));
	UMaterialInterface* MatConcRoof  = LoadCellMat(TEXT("MI_concrete_rough"));
	UMaterialInterface* MatSteelDark = LoadCellMat(TEXT("MI_steel_dark"));
	UMaterialInterface* MatSteelGalv = LoadCellMat(TEXT("MI_steel_galv"));
	UMaterialInterface* MatChrome    = LoadCellMat(TEXT("MI_car_chrome"));
	UMaterialInterface* MatBenchDark = LoadCellMat(TEXT("MI_mcr_bench_dark"));
	UMaterialInterface* MatLamp      = LoadCellMat(TEXT("MI_lamp_mh"));
	UMaterialInterface* MatTileFloor = LoadCellMat(TEXT("MI_tile_floor"));
	UMaterialInterface* MatScreen    = LoadCellMat(TEXT("MI_screen_green"));

	int32 PartIdx = 0;
	auto AddBox = [&](USceneComponent* Parent, const FVector& Center, const FVector& SizeCm, UMaterialInterface* Mat, bool bCollide = true) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("CellBox_%d"), PartIdx++));
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Cube);
		C->SetRelativeLocation(Center);
		C->SetRelativeScale3D(SizeCm / 100.f);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
		C->SetCastShadow(true);
		return C;
	};
	auto AddCyl = [&](USceneComponent* Parent, const FVector& Center, float RadiusCm, float HeightCm, UMaterialInterface* Mat, bool bCollide = true) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("CellCyl_%d"), PartIdx++));
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Cyl);
		C->SetRelativeLocation(Center);
		C->SetRelativeScale3D(FVector((RadiusCm * 2.f) / 100.f, (RadiusCm * 2.f) / 100.f, HeightCm / 100.f));
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
		C->SetCastShadow(true);
		return C;
	};

	USceneComponent* R = GetRootComponent();

	// ---- Concrete foundation slab (Cell floor + Booking Corridor floor + Entry apron)
	AddBox(R, FVector(165.f, 0.f, 2.f),   FVector(310.f, 480.f, 16.f), MatConcFloor, true);
	AddBox(R, FVector(-165.f, 0.f, 2.f),  FVector(350.f, 480.f, 16.f), MatTileFloor ? MatTileFloor : MatConcFloor, true);
	AddBox(R, FVector(-390.f, 0.f, 1.f),  FVector(140.f, 280.f, 12.f), MatConcWall, true);

	// ---- Reinforced concrete roof slab + dark architectural parapet fascia
	AddBox(R, FVector(0.f, 0.f, 326.f),   FVector(660.f, 500.f, 24.f), MatConcRoof, true);
	AddBox(R, FVector(0.f, 0.f, 344.f),   FVector(672.f, 512.f, 16.f), MatBenchDark ? MatBenchDark : MatSteelDark, false);

	// ---- Solid reinforced concrete outer walls (East rear with high barred detention window, North side, South side)
	// East rear wall split around a high barred cell window (Y = -75..+75, Z = 210..280) so natural daylight/sky filters in!
	AddBox(R, FVector(310.f,    0.f, 105.f), FVector(24.f, 480.f, 210.f), MatConcWall, true); // Lower East wall
	AddBox(R, FVector(310.f,    0.f, 300.f), FVector(24.f, 480.f,  40.f), MatConcWall, true); // Top lintel above window
	AddBox(R, FVector(310.f, -158.f, 245.f), FVector(24.f, 165.f,  70.f), MatConcWall, true); // South pier beside window
	AddBox(R, FVector(310.f,  158.f, 245.f), FVector(24.f, 165.f,  70.f), MatConcWall, true); // North pier beside window
	AddBox(R, FVector(310.f,    0.f, 210.f), FVector(28.f, 156.f,   6.f), MatSteelDark, true); // Steel window sill
	AddBox(R, FVector(310.f,    0.f, 280.f), FVector(28.f, 156.f,   6.f), MatSteelDark, true); // Steel window header
	for (float WY = -64.f; WY <= 66.f; WY += 16.f)
	{
		AddCyl(R, FVector(310.f, WY, 245.f), 1.6f, 70.f, MatSteelDark, true); // Vertical steel window bars
	}
	AddBox(R, FVector(0.f, -230.f, 160.f), FVector(644.f, 24.f, 320.f), MatConcWall, true); // South side wall
	AddBox(R, FVector(0.f,  230.f, 160.f), FVector(644.f, 24.f, 320.f), MatConcWall, true); // North side wall

	// ---- West front wall (with wide 180 cm open entrance doorway onto SAF Security Plaza!)
	AddBox(R, FVector(-310.f, -160.f, 160.f), FVector(24.f, 140.f, 320.f), MatConcWall, true);
	AddBox(R, FVector(-310.f,  160.f, 160.f), FVector(24.f, 140.f, 320.f), MatConcWall, true);
	AddBox(R, FVector(-310.f,    0.f, 275.f), FVector(24.f, 190.f,  90.f), MatConcWall, true); // Header over entry
	// Dark steel doorway frame
	AddBox(R, FVector(-310.f, -92.f, 118.f),  FVector(28.f,  8.f, 236.f), MatSteelDark, true);
	AddBox(R, FVector(-310.f,  92.f, 118.f),  FVector(28.f,  8.f, 236.f), MatSteelDark, true);
	AddBox(R, FVector(-310.f,   0.f, 234.f),  FVector(28.f, 192.f,  8.f), MatSteelDark, true);

	// ---- CELL 01 STEEL PRISON BAR PARTITION AT X = +10 (divides Holding Cell from Booking Corridor)
	// Header steel transom beam + concrete lintel above the cell bars (Z = 240..320)
	AddBox(R, FVector(10.f, 0.f, 280.f), FVector(20.f, 440.f, 80.f), MatConcWall, true);
	AddBox(R, FVector(10.f, 0.f, 240.f), FVector(22.f, 440.f, 10.f), MatSteelDark, true);
	// Heavy vertical steel doorposts flanking the 130 cm cell door opening (Y = -66 and Y = +66)
	AddBox(R, FVector(10.f, -68.f, 122.f), FVector(14.f, 10.f, 238.f), MatSteelDark, true);
	AddBox(R, FVector(10.f,  68.f, 122.f), FVector(14.f, 10.f, 238.f), MatSteelDark, true);

	// Fixed vertical steel prison bars on South (-212..-78) and North (+78..+212) sides
	for (float Y = -210.f; Y <= -82.f; Y += 18.f)
	{
		AddCyl(R, FVector(10.f, Y, 122.f), 2.1f, 234.f, MatSteelDark, true);
	}
	for (float Y = 82.f; Y <= 210.f; Y += 18.f)
	{
		AddCyl(R, FVector(10.f, Y, 122.f), 2.1f, 234.f, MatSteelDark, true);
	}
	// Horizontal steel crossbars tying the fixed prison bars together
	for (float ZBar : { 18.f, 122.f, 224.f })
	{
		AddBox(R, FVector(10.f, -145.f, ZBar), FVector(7.f, 146.f, 6.f), MatSteelDark, true);
		AddBox(R, FVector(10.f,  145.f, ZBar), FVector(7.f, 146.f, 6.f), MatSteelDark, true);
	}

	// ---- ANIMATED SLIDING STEEL-BARRED CELL DOOR (attached to CellDoorPivot, covers Y = -64..+64)
	// Steel door perimeter frame (top, bottom, left, right rails)
	AddBox(CellDoorPivot, FVector(0.f,   0.f,  16.f), FVector(8.f, 128.f,  8.f), MatSteelDark, true);
	AddBox(CellDoorPivot, FVector(0.f,   0.f, 122.f), FVector(8.f, 128.f,  6.f), MatSteelDark, true);
	AddBox(CellDoorPivot, FVector(0.f,   0.f, 228.f), FVector(8.f, 128.f,  8.f), MatSteelDark, true);
	AddBox(CellDoorPivot, FVector(0.f, -62.f, 122.f), FVector(8.f,   8.f, 220.f), MatSteelDark, true);
	AddBox(CellDoorPivot, FVector(0.f,  62.f, 122.f), FVector(8.f,   8.f, 220.f), MatSteelDark, true);
	// 6 vertical prison bars inside the sliding cell door
	for (float DY = -46.f; DY <= 48.f; DY += 18.5f)
	{
		AddCyl(CellDoorPivot, FVector(0.f, DY, 122.f), 2.1f, 212.f, MatSteelGalv ? MatSteelGalv : MatSteelDark, true);
	}
	// Heavy steel lock plate & sliding bolt housing on the door
	AddBox(CellDoorPivot, FVector(-3.f, -50.f, 108.f), FVector(11.f, 18.f, 26.f), MatChrome ? MatChrome : MatSteelGalv, false);

	// ---- Lock Status Indicator Beacon above the cell door
	AddBox(R, FVector(-3.f, 0.f, 268.f), FVector(10.f, 26.f, 12.f), MatSteelDark, false);
	LockBeaconLens = AddBox(R, FVector(-8.f, 0.f, 268.f), FVector(4.f, 20.f, 7.f), LoadCellMat(TEXT("MI_led_green")), false);

	// ---- HOLDING CELL 01 INTERIOR FURNISHINGS (solid walkable props!)
	UMaterialInterface* MatFabricGrey = LoadCellMat(TEXT("MI_fabric_grey"));
	UMaterialInterface* MatClothWhite = LoadCellMat(TEXT("MI_cloth_white"));
	UMaterialInterface* MatAnodBlack  = LoadCellMat(TEXT("MI_anodized_black"));
	UMaterialInterface* MatLedRed     = LoadCellMat(TEXT("MI_led_red"));
	UMaterialInterface* MatPaintYel   = LoadCellMat(TEXT("MI_paint_yellow"));

	// Wall-mounted Prison Bunk / Cot along North wall (steel frame + thin grey mattress + folded white pillow!)
	AddBox(R, FVector(165.f, 178.f, 48.f),  FVector(205.f, 82.f,  8.f), MatSteelDark, true);
	AddBox(R, FVector(165.f, 178.f, 57.f),  FVector(196.f, 76.f, 11.f), MatFabricGrey ? MatFabricGrey : MatConcWall, true);
	AddBox(R, FVector(238.f, 178.f, 67.f),  FVector(36.f,  58.f, 10.f), MatClothWhite ? MatClothWhite : MatConcWall, false);
	AddBox(R, FVector(74.f,  178.f, 24.f),  FVector(8.f,   76.f, 46.f), MatSteelDark, true);
	AddBox(R, FVector(256.f, 178.f, 24.f),  FVector(8.f,   76.f, 46.f), MatSteelDark, true);

	// Brushed steel detention bench along East wall
	AddBox(R, FVector(268.f,  15.f, 48.f),  FVector(54.f, 165.f,  7.f), MatSteelGalv ? MatSteelGalv : MatSteelDark, true);
	AddBox(R, FVector(285.f, -55.f, 24.f),  FVector(36.f,   8.f, 46.f), MatSteelDark, true);
	AddBox(R, FVector(285.f,  85.f, 24.f),  FVector(36.f,   8.f, 46.f), MatSteelDark, true);

	// Stainless steel Prison Toilet + Integrated Sink Combo Unit + Wall Mirror (SE corner of Cell 01)
	AddBox(R, FVector(272.f, -172.f, 46.f), FVector(52.f, 54.f, 92.f), MatSteelGalv ? MatSteelGalv : MatChrome, true);
	AddCyl(R, FVector(230.f, -172.f, 24.f), 20.f, 46.f, MatChrome ? MatChrome : MatSteelGalv, true); // Pedestal bowl
	AddCyl(R, FVector(230.f, -172.f, 47.f), 21.f,  4.f, MatSteelDark, true); // Toilet rim
	AddCyl(R, FVector(266.f, -172.f, 93.f), 17.f,  5.f, MatChrome ? MatChrome : MatSteelGalv, false); // Integrated sink bowl
	AddBox(R, FVector(290.f, -172.f, 102.f),FVector(10.f,  6.f, 14.f), MatChrome ? MatChrome : MatSteelGalv, false); // Push-button faucet
	AddBox(R, FVector(297.f, -172.f, 152.f),FVector(2.f,  44.f, 58.f), MatChrome ? MatChrome : MatSteelGalv, false); // Polished steel prison mirror

	// Ceiling corner CCTV security camera aimed into Cell 01 (with blinking red recording LED!)
	AddBox(R, FVector(26.f, -206.f, 294.f), FVector(16.f, 14.f, 12.f), MatAnodBlack ? MatAnodBlack : MatSteelDark, false);
	AddCyl(R, FVector(34.f, -198.f, 286.f), 8.f, 16.f, MatAnodBlack ? MatAnodBlack : MatSteelDark, false);
	CctvRecLed = AddBox(R, FVector(38.f, -192.f, 286.f), FVector(3.f, 3.f, 3.f), MatLedRed, false);

	// Overhead caged fluorescent detention light fixtures (Cell & Corridor)
	AddBox(R, FVector(160.f,  0.f, 310.f), FVector(36.f, 120.f, 6.f), MatSteelDark, false);
	AddBox(R, FVector(160.f,  0.f, 306.f), FVector(26.f, 110.f, 3.f), MatLamp, false);
	AddBox(R, FVector(-155.f, 0.f, 310.f), FVector(36.f, 120.f, 6.f), MatSteelDark, false);
	AddBox(R, FVector(-155.f, 0.f, 306.f), FVector(26.f, 110.f, 3.f), MatLamp, false);

	// ---- BOOKING CORRIDOR DESK, SECURITY TERMINAL & DETAINEE PROPERTY INTAKE BIN!
	AddBox(R, FVector(-160.f, -165.f, 42.f), FVector(120.f, 66.f, 84.f), MatBenchDark ? MatBenchDark : MatSteelDark, true);
	AddBox(R, FVector(-160.f, -165.f, 86.f), FVector(126.f, 72.f,  5.f), MatSteelGalv ? MatSteelGalv : MatConcWall, true);
	// Booking monitor
	AddBox(R, FVector(-185.f, -172.f, 108.f), FVector(46.f,  6.f, 32.f), MatSteelDark, false);
	AddBox(R, FVector(-185.f, -168.f, 108.f), FVector(40.f,  2.f, 26.f), MatScreen, false);
	// Detainee Property Intake Bin on desk (holds the detainee's confiscated hard hat & shift gear while locked in Cell 01!)
	AddBox(R, FVector(-122.f, -158.f, 97.f),  FVector(42.f, 36.f, 18.f), MatAnodBlack ? MatAnodBlack : MatSteelDark, false);
	PropertyHatMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropertyHatMesh"));
	PropertyHatMesh->SetupAttachment(R);
	if (UStaticMesh* HardHat = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PWRSite/Meshes/hat_hardhat_yellow.hat_hardhat_yellow")))
	{
		PropertyHatMesh->SetStaticMesh(HardHat);
	}
	else
	{
		PropertyHatMesh->SetStaticMesh(Cyl);
		PropertyHatMesh->SetRelativeScale3D(FVector(0.28f, 0.28f, 0.16f));
		if (MatPaintYel) PropertyHatMesh->SetMaterial(0, MatPaintYel);
	}
	PropertyHatMesh->SetRelativeLocation(FVector(-122.f, -158.f, 108.f));
	PropertyHatMesh->SetRelativeRotation(FRotator(0.f, 25.f, 0.f));
	PropertyHatMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PropertyHatMesh->SetVisibility(false);
}

APWRHoldingCell* APWRHoldingCell::GetOrSpawn(UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<APWRHoldingCell> It(World); It; ++It)
	{
#if WITH_EDITOR
		It->SetIsSpatiallyLoaded(false);
#endif
		return *It;
	}
	if (World->GetNetMode() == NM_Client) return nullptr;
	// Clean, unobstructed concrete plaza spot immediately East of SAF Security Building
	// (clear of SAF building at X=-1800..-200, clear of PA fence at Y=15100, clear of bollards at Y=16240)
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<APWRHoldingCell>(FVector(420.f, 15650.f, 1000.f), FRotator::ZeroRotator, P);
}

FVector APWRHoldingCell::GetCellInteriorSpawn() const
{
	return GetActorLocation() + FVector(165.f, 0.f, 104.f);
}

FVector APWRHoldingCell::GetGuardPostLocation() const
{
	return GetActorLocation() + FVector(-115.f, 22.f, 104.f);
}

FVector APWRHoldingCell::GetReleaseExitLocation() const
{
	return GetActorLocation() + FVector(-420.f, 0.f, 104.f);
}

bool APWRHoldingCell::IsPointInsideCell(const FVector& WorldPos) const
{
	const FVector Local = WorldPos - GetActorLocation();
	return (Local.X >= 18.f && Local.X <= 295.f && FMath::Abs(Local.Y) <= 212.f && Local.Z >= -20.f && Local.Z <= 310.f);
}

void APWRHoldingCell::SetCellLocked(bool bLocked, bool bPlaySound)
{
	if (HasAuthority())
	{
		bCellLocked = bLocked;
		MulticastCellDoorFeedback(bLocked, bPlaySound);
	}
	else
	{
		bCellLocked = bLocked;
		UpdateLockVisuals();
		if (bPlaySound) PlayCellDoorSound(bLocked);
	}
}

void APWRHoldingCell::OnRep_CellLocked()
{
	UpdateLockVisuals();
}

void APWRHoldingCell::MulticastCellDoorFeedback_Implementation(bool bLocked, bool bPlaySound)
{
	bCellLocked = bLocked;
	UpdateLockVisuals();
	if (bPlaySound) PlayCellDoorSound(bLocked);
}

void APWRHoldingCell::UpdateLockVisuals()
{
	if (LockBeaconLight)
	{
		LockBeaconLight->SetLightColor(bCellLocked ? FLinearColor(1.0f, 0.12f, 0.08f) : FLinearColor(0.12f, 1.0f, 0.35f));
		LockBeaconLight->SetIntensity(bCellLocked ? 1400.f : 650.f);
	}
	if (LockBeaconLens)
	{
		if (UMaterialInterface* M = LoadCellMat(bCellLocked ? TEXT("MI_led_red") : TEXT("MI_led_green")))
		{
			LockBeaconLens->SetMaterial(0, M);
		}
	}
	if (StatusSignText)
	{
		StatusSignText->SetText(FText::FromString(bCellLocked ? TEXT("DOOR: LOCKED") : TEXT("DOOR: UNLOCKED")));
		StatusSignText->SetTextRenderColor(bCellLocked ? FColor(255, 85, 70) : FColor(95, 245, 130));
	}
	if (PropertyHatMesh)
	{
		PropertyHatMesh->SetVisibility(bCellLocked);
	}
}

void APWRHoldingCell::PlayBarRattleSound()
{
	if (USoundWave* W = LoadObject<USoundWave>(nullptr, TEXT("/Game/PWRSite/Audio/SFX/sfx_cell_bars_rattle.sfx_cell_bars_rattle")))
	{
		UGameplayStatics::PlaySoundAtLocation(this, W, GetActorLocation() + FVector(10.f, 0.f, 130.f), 0.85f, FMath::FRandRange(0.94f, 1.06f));
	}
}

void APWRHoldingCell::PlayCellDoorSound(bool bLocking)
{
	const TCHAR* Path = bLocking
		? TEXT("/Game/PWRSite/Audio/SFX/sfx_cell_door_close.sfx_cell_door_close")
		: TEXT("/Game/PWRSite/Audio/SFX/sfx_cell_door_open.sfx_cell_door_open");
	if (USoundWave* W = LoadObject<USoundWave>(nullptr, Path))
	{
		UGameplayStatics::PlaySoundAtLocation(this, W, GetActorLocation() + FVector(10.f, 0.f, 130.f), 0.90f, 1.0f);
	}
}

void APWRHoldingCell::Tick(float Dt)
{
	Super::Tick(Dt);

	const float TargetOpen = bCellLocked ? 0.f : 1.f;
	if (!FMath::IsNearlyEqual(DoorOpenAlpha, TargetOpen, 0.002f))
	{
		DoorOpenAlpha = FMath::FInterpConstantTo(DoorOpenAlpha, TargetOpen, Dt, 1.85f);
		if (CellDoorPivot)
		{
			// Slide the heavy barred cell door smoothly along +Y behind the North fixed bars!
			CellDoorPivot->SetRelativeLocation(FVector(10.f, DoorOpenAlpha * 130.f, 0.f));
		}
	}
	if (CctvRecLed && GetWorld())
	{
		const bool bBlink = FMath::Fmod(GetWorld()->GetTimeSeconds(), 1.4f) < 0.7f;
		CctvRecLed->SetVisibility(bBlink);
	}
}
