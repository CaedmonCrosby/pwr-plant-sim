// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRContainmentAccess.h"
#include "PWRCharacter.h"
#include "PWRNPC.h"
#include "PWRSecurityPortal.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float kFloorZ = 1000.f;
	constexpr float kReach = 280.f;
}

APWRContainmentAccess::APWRContainmentAccess()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	// These doors sit far from the default gate spawn. A spatially loaded runtime
	// actor can keep its gameplay object while World Partition drops the meshes.
	// SetIsSpatiallyLoaded is editor-only; the packaged game keeps runtime spawns loaded.
#if WITH_EDITOR
	SetIsSpatiallyLoaded(false);
#endif
}

FVector APWRContainmentAccess::UE(float BX, float BY, float BZ)
{
	return FVector(BX * 100.f, -BY * 100.f, BZ * 100.f);
}

void APWRContainmentAccess::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRContainmentAccess, OpenMask);
}

void APWRContainmentAccess::KeepLoaded()
{
#if WITH_EDITOR
	SetIsSpatiallyLoaded(false);
#endif
	SetActorHiddenInGame(false);
	TArray<UStaticMeshComponent*> Meshes;
	GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (!Mesh) continue;
		Mesh->SetHiddenInGame(false);
		Mesh->SetVisibility(true, true);
		Mesh->MarkRenderStateDirty();
	}
}

void APWRContainmentAccess::BeginPlay()
{
	Super::BeginPlay();
	KeepLoaded();
	BuildDoors();
	KeepLoaded();
}

APWRContainmentAccess* APWRContainmentAccess::Find(UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<APWRContainmentAccess> It(World); It; ++It) return *It;
	return nullptr;
}

void APWRContainmentAccess::EnsureSpawned(UWorld* World)
{
	if (!World || Find(World)) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APWRContainmentAccess* Access = World->SpawnActor<APWRContainmentAccess>(APWRContainmentAccess::StaticClass(), FVector(-5370.f, 6735.f, 1100.f), FRotator::ZeroRotator, P))
	{
		Access->KeepLoaded();
	}
}

int32 APWRContainmentAccess::AddDoor(const FVector& ClosedLoc, const FVector& OpenOffset, const FVector& Extent, const FLinearColor& Color)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel.MI_steel"));
	if (!Base) Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel_dark.MI_steel_dark"));
	UMaterialInterface* StripeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel.MI_steel"));
	UMaterialInterface* GlassMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_anodized_black.MI_anodized_black"));
	if (!GlassMat) GlassMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel.MI_steel"));

	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetRelativeLocation(ClosedLoc - GetActorLocation());
	Mesh->SetRelativeScale3D(FVector(Extent.X / 50.f, Extent.Y / 50.f, Extent.Z / 50.f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Base) Mesh->SetMaterial(0, Base);
	Mesh->RegisterComponent();

	(void)StripeMat;
	(void)GlassMat;

	UBoxComponent* Block = NewObject<UBoxComponent>(this);
	Block->SetMobility(EComponentMobility::Movable);
	Block->SetupAttachment(RootComponent);
	Block->SetRelativeLocation(ClosedLoc - GetActorLocation());
	Block->SetBoxExtent(Extent);
	Block->SetCollisionProfileName(TEXT("BlockAll"));
	Block->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Block->RegisterComponent();

	DoorMeshes.Add(Mesh);
	DoorBlocks.Add(Block);

	FDoor D;
	D.Mesh = Mesh;
	D.Block = Block;
	D.ClosedLoc = ClosedLoc;
	D.OpenOffset = OpenOffset;
	Doors.Add(D);
	return Doors.Num() - 1;
}

void APWRContainmentAccess::BuildDoors()
{
	if (Doors.Num() > 0) return;

	const FLinearColor Steel(0.22f, 0.23f, 0.24f);
	const FVector VestExtent(16.f, 152.f, 132.f);
	const FVector LockExtent(22.f, 122.f, 128.f);
	const FVector DieselRoadExtent(18.f, 152.f, 150.f);
	const FVector DieselSideExtent(152.f, 18.f, 162.f);
	const FVector DieselEquipExtent(252.f, 20.f, 228.f);

	auto MakeUnit = [&](int32 UnitNumber, float Cy, float DieselCy)
	{
		FUnit U;
		U.UnitNumber = UnitNumber;
		U.VestX = -5060.f;
		U.VestY = -(Cy - 1.47f) * 100.f;
		U.DoorY = U.VestY;
		const float ZVest = kFloorZ + 132.f;
		const float ZLock = kFloorZ + 128.f;
		// Vestibule west entry and east exit. Doors slide sideways along UE Y (Blender Y).
		U.OuterVest = AddDoor(FVector(-5370.f, U.DoorY, ZVest), FVector(0.f, 175.f, 0.f), VestExtent, Steel);
		U.InnerVest = AddDoor(FVector(-4750.f, U.DoorY, ZVest), FVector(0.f, 175.f, 0.f), VestExtent, Steel);
		// Personnel airlock outer and inner pressure doors. Both stay shut; the interlock opens only one.
		U.OuterLock = AddDoor(FVector(-4766.f, U.DoorY, ZLock), FVector(0.f, 155.f, 0.f), LockExtent, Steel);
		U.InnerLock = AddDoor(FVector(-4166.f, U.DoorY, ZLock), FVector(0.f, 155.f, 0.f), LockExtent, Steel);
		// Diesel building was rotated 90 deg: local north faces the west road, local west faces south.
		const float RoadDoorY = DieselCy + 8.f;
		const float SouthFaceY = DieselCy - 15.f;
		const float NorthFaceY = DieselCy + 15.f;
		U.DieselDoor = AddDoor(UE(-56.60f, RoadDoorY, 10.f) + FVector(0.f, 0.f, 150.f), FVector(0.f, 175.f, 0.f), DieselRoadExtent, Steel);
		U.DieselSouth = AddDoor(UE(-51.60f, SouthFaceY, 10.f) + FVector(0.f, 0.f, 228.f), FVector::ZeroVector, DieselEquipExtent, Steel);
		U.DieselNorth = AddDoor(UE(-51.60f, NorthFaceY, 10.f) + FVector(0.f, 0.f, 162.f), FVector::ZeroVector, DieselSideExtent, Steel);
		U.DieselEast = AddDoor(UE(-46.60f, DieselCy - 9.f, 10.f) + FVector(0.f, 0.f, 162.f), FVector::ZeroVector, DieselRoadExtent, Steel);
		Units.Add(U);
	};

	MakeUnit(2, -65.88f, -112.f);
	MakeUnit(3, 65.88f, 112.f);

	// Radwaste vestibule uses the same closed-door rule. West door faces the yard at Blender x=2.0.
	FUnit RW;
	RW.UnitNumber = 0;
	RW.VestX = 510.f;
	RW.VestY = 0.f;
	RW.DoorY = 0.f;
	RW.OuterVest = AddDoor(UE(2.00f, 0.f, 10.f) + FVector(0, 0, 128.f), FVector(0.f, 170.f, 0.f), VestExtent, Steel);
	RW.InnerVest = AddDoor(UE(8.20f, 0.f, 10.f) + FVector(0, 0, 128.f), FVector(0.f, 170.f, 0.f), VestExtent, Steel);
	RW.OuterLock = INDEX_NONE;
	RW.InnerLock = INDEX_NONE;
	RW.DieselDoor = INDEX_NONE;
	Units.Add(RW);
}

void APWRContainmentAccess::ApplyDoor(FDoor& Door)
{
	const FVector Loc = Door.ClosedLoc + Door.OpenOffset * Door.Alpha - GetActorLocation();
	if (Door.Mesh) Door.Mesh->SetRelativeLocation(Loc);
	if (Door.Block)
	{
		Door.Block->SetRelativeLocation(Loc);
		const bool bBlocking = Door.Alpha < 0.82f;
		Door.Block->SetCollisionEnabled(bBlocking ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

void APWRContainmentAccess::SetDoorOpen(int32 Index, bool bOpen, float HoldSec)
{
	if (!Doors.IsValidIndex(Index)) return;
	Doors[Index].bWantOpen = bOpen;
	Doors[Index].HoldSec = bOpen ? HoldSec : 0.f;
	if (bOpen) OpenMask |= (1u << Index);
	else OpenMask &= ~(1u << Index);
}

bool APWRContainmentAccess::DoorIsShut(int32 Index) const
{
	return Doors.IsValidIndex(Index) && Doors[Index].Alpha < 0.08f && !Doors[Index].bWantOpen;
}

void APWRContainmentAccess::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Doors.Num() == 0) BuildDoors();

	if (!HasAuthority())
	{
		for (int32 i = 0; i < Doors.Num(); ++i)
		{
			Doors[i].bWantOpen = (OpenMask & (1u << i)) != 0;
		}
	}

	for (FDoor& Door : Doors)
	{
		if (HasAuthority() && Door.bWantOpen && Door.HoldSec > 0.f)
		{
			Door.HoldSec -= Dt;
			if (Door.HoldSec <= 0.f) Door.bWantOpen = false;
		}
		Door.Alpha = FMath::FInterpConstantTo(Door.Alpha, Door.bWantOpen ? 1.f : 0.f, Dt, 1.6f);
		ApplyDoor(Door);
	}

	if (HasAuthority())
	{
		OpenMask = 0;
		for (int32 i = 0; i < Doors.Num(); ++i)
		{
			if (Doors[i].bWantOpen) OpenMask |= (1u << i);
		}
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<APWRCharacter> It(World); It; ++It)
			{
				EnforceContainmentBoundary(*It);
			}
		}
	}
}

bool APWRContainmentAccess::RoleMayEnterRCA(const APWRCharacter* Player) const
{
	if (!Player) return false;
	if ((Player->GetEquippedItemMask() & EPWRItem::Badge) == 0) return false;
	return Player->GetPlayerRole() != EPWRPlayerRole::PlantVisitor;
}

bool APWRContainmentAccess::PlayerCleared(const APWRCharacter* Player) const
{
	return Player && ClearedPlayers.Contains(const_cast<APWRCharacter*>(Player));
}

void APWRContainmentAccess::GrantClearance(APWRCharacter* Player)
{
	if (Player) ClearedPlayers.Add(Player);
}

void APWRContainmentAccess::Note(APWRCharacter* Player, const FString& Speaker, const FString& Text)
{
	if (Player && Player->IsLocallyControlled())
	{
		Player->SetOfficerSubtitle(Speaker, Text, 4.5f);
	}
}

void APWRContainmentAccess::Deny(APWRCharacter* Player, const FString& Reason)
{
	Note(Player, TEXT("ACCESS CONTROL"), Reason);
	if (!Player || !GetWorld()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	float& Last = LastDenyTime.FindOrAdd(Player);
	if (Now - Last > 8.f)
	{
		Last = Now;
		APWRNPC::AddSecurityAlert(1);
		APWRNPC::BroadcastWorldEvent(GetWorld(), Player->GetActorLocation(), 2800.f, 2, Player);
	}
}

int32 APWRContainmentAccess::NearestStation(const APWRCharacter* Player, float& OutDist) const
{
	OutDist = kReach;
	if (!Player) return INDEX_NONE;
	const FVector Loc = Player->GetActorLocation();
	int32 Best = INDEX_NONE;
	auto Consider = [&](int32 Id, const FVector& At)
	{
		const float D = FVector::Dist2D(Loc, At);
		if (D < OutDist)
		{
			OutDist = D;
			Best = Id;
		}
	};

	for (int32 u = 0; u < Units.Num(); ++u)
	{
		const FUnit& U = Units[u];
		const int32 Base = u * 10;
		if (U.UnitNumber == 0)
		{
			Consider(Base + 0, FVector(80.f, 0.f, kFloorZ));
			Consider(Base + 1, FVector(U.VestX, -140.f, kFloorZ));
		}
		else
		{
			Consider(Base + 0, FVector(-5520.f, U.DoorY, kFloorZ));
			Consider(Base + 1, FVector(U.VestX, U.VestY - 235.f, kFloorZ));
		}
		if (Doors.IsValidIndex(U.InnerVest)) Consider(Base + 2, Doors[U.InnerVest].ClosedLoc);
		if (Doors.IsValidIndex(U.OuterLock)) Consider(Base + 3, Doors[U.OuterLock].ClosedLoc);
		if (Doors.IsValidIndex(U.InnerLock)) Consider(Base + 4, Doors[U.InnerLock].ClosedLoc);
		if (Doors.IsValidIndex(U.DieselDoor)) Consider(Base + 5, Doors[U.DieselDoor].ClosedLoc);
	}
	return Best;
}

FString APWRContainmentAccess::GetInteractPromptFor(const APWRCharacter* Player) const
{
	float Dist = 0.f;
	const int32 Station = NearestStation(Player, Dist);
	if (Station == INDEX_NONE) return FString();
	const int32 Kind = Station % 10;
	const int32 Unit = Units.IsValidIndex(Station / 10) ? Units[Station / 10].UnitNumber : 0;
	const FString Where = (Unit == 0) ? TEXT("Radwaste RCA Vestibule") : FString::Printf(TEXT("Unit %d RCA Vestibule"), Unit);
	switch (Kind)
	{
	case 0: return FString::Printf(TEXT("[E] Scan badge  —  %s"), *Where);
	case 1: return FString::Printf(TEXT("[E] HP checkout  —  dosimetry and containment entry brief"));
	case 2: return (Unit == 0) ? TEXT("[E] Radwaste RCA inner door") : FString::Printf(TEXT("[E] Unit %d RCA inner door"), Unit);
	case 3: return FString::Printf(TEXT("[E] Unit %d containment airlock  —  outer door"), Unit);
	case 4: return FString::Printf(TEXT("[E] Unit %d containment airlock  —  inner door"), Unit);
	case 5: return FString::Printf(TEXT("[E] Unit %d diesel generator building door"), Unit);
	default: return FString();
	}
}

bool APWRContainmentAccess::TryInteract(APWRCharacter* Player)
{
	if (!Player) return false;
	float Dist = 0.f;
	const int32 Station = NearestStation(Player, Dist);
	if (Station == INDEX_NONE || !Units.IsValidIndex(Station / 10)) return false;
	if (!HasAuthority()) return true;

	FUnit& U = Units[Station / 10];
	const int32 Kind = Station % 10;

	if (Kind == 5)
	{
		if ((Player->GetEquippedItemMask() & EPWRItem::Badge) == 0)
		{
			Deny(Player, TEXT("Diesel building door is locked. A plant badge is required."));
			return true;
		}
		const bool bOpen = Doors.IsValidIndex(U.DieselDoor) && !Doors[U.DieselDoor].bWantOpen;
		SetDoorOpen(U.DieselDoor, bOpen, 8.f);
		Note(Player, TEXT("DIESEL BUILDING"), bOpen ? TEXT("Door unlocked.") : TEXT("Door closed."));
		return true;
	}

	if (!RoleMayEnterRCA(Player))
	{
		Deny(Player, TEXT("Containment access denied. Escorted visitors are not authorized inside the RCA or containment."));
		return true;
	}

	if (Kind == 0)
	{
		SetDoorOpen(U.OuterVest, true, 7.f);
		Note(Player, TEXT("RCA ACCESS"), TEXT("Badge accepted. Enter the vestibule and complete HP checkout before the inner door will release."));
		return true;
	}

	if (Kind == 1)
	{
		GrantClearance(Player);
		Note(Player, TEXT("HEALTH PHYSICS"), TEXT("Dosimetry issued. You are logged in. Containment entry still requires the airlock cycle."));
		return true;
	}

	if (!PlayerCleared(Player))
	{
		Deny(Player, TEXT("No HP checkout on record. Complete dosimetry at the RCA desk before this door will open."));
		return true;
	}

	if (Kind == 2)
	{
		SetDoorOpen(U.InnerVest, true, 7.f);
		Note(Player, TEXT("RCA ACCESS"), TEXT("Inner door released. The containment airlock is ahead. Both airlock doors are not opened together."));
		return true;
	}

	if (Kind == 3)
	{
		if (!DoorIsShut(U.InnerLock))
		{
			Note(Player, TEXT("AIRLOCK INTERLOCK"), TEXT("Outer door stays shut until the inner containment door is closed."));
			return true;
		}
		SetDoorOpen(U.OuterLock, true, 8.f);
		Note(Player, TEXT("PERSONNEL AIRLOCK"), TEXT("Outer door opening. Step inside. The inner door will not open until this door is shut."));
		return true;
	}

	if (Kind == 4)
	{
		if (!DoorIsShut(U.OuterLock))
		{
			Note(Player, TEXT("AIRLOCK INTERLOCK"), TEXT("Inner door stays shut until the outer door is closed."));
			return true;
		}
		SetDoorOpen(U.InnerLock, true, 8.f);
		Note(Player, TEXT("PERSONNEL AIRLOCK"), TEXT("Inner door opening. You are entering containment."));
		return true;
	}
	return true;
}

bool APWRContainmentAccess::InsideContainment(const APWRCharacter* Player, const FUnit& Unit) const
{
	if (!Player) return false;
	const FVector Loc = Player->GetActorLocation();
	const float Cy = (Unit.UnitNumber == 2) ? -65.88f : 65.88f;
	const FVector Center = UE(-20.f, Cy, 10.f);
	const float DistM = FVector::Dist2D(Loc, Center) / 100.f;
	return DistM < 22.4f && Loc.Z > 900.f && Loc.Z < 6200.f;
}

void APWRContainmentAccess::EnforceContainmentBoundary(APWRCharacter* Player)
{
	if (!Player || PlayerCleared(Player)) return;
	for (const FUnit& U : Units)
	{
		if (!InsideContainment(Player, U)) continue;
		Deny(Player, TEXT("Unauthorized containment entry. Security has been notified."));
		return;
	}
}
