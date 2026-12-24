// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRGateArm.h"
#include "PWRCharacter.h"
#include "PWRSecurityPortal.h"
#include "PWRVehicle.h"
#include "PWRNPC.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"

APWRGateArm::APWRGateArm()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// Pivot shaft sits on the lane-facing side of the motorized cabinet (Z = +98 cm above curb)
	ArmPivot = CreateDefaultSubobject<USceneComponent>(TEXT("ArmPivot"));
	ArmPivot->SetupAttachment(Root);
	ArmPivot->SetRelativeLocation(FVector(-12.f, 0.f, 98.f));

	// Solid lane-blocking collision box spanning 880 cm along -X (100% across both Sally Port lanes!)
	BarrierBlock = CreateDefaultSubobject<UBoxComponent>(TEXT("BarrierBlock"));
	BarrierBlock->SetupAttachment(ArmPivot);
	BarrierBlock->SetRelativeLocation(FVector(-445.f, 0.f, 0.f));
	BarrierBlock->SetBoxExtent(FVector(440.f, 16.f, 36.f));
	BarrierBlock->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	BarrierBlock->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
}

void APWRGateArm::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRGateArm, bTargetOpen);
	DOREPLIFETIME(APWRGateArm, bSnapped);
	DOREPLIFETIME(APWRGateArm, BeaconMode);
}

void APWRGateArm::BeginPlay()
{
	Super::BeginPlay();

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl  = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* RedMat    = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_paint_red.MI_paint_red"));
	UMaterialInterface* WhiteMat  = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_paint_white.MI_paint_white"));
	UMaterialInterface* DarkMat   = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel_dark.MI_steel_dark"));
	UMaterialInterface* SteelMat  = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel.MI_steel"));
	UMaterialInterface* YellowMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_paint_yellow.MI_paint_yellow"));
	UMaterialInterface* BlackMat  = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_paint_black.MI_paint_black"));

	auto AddPart = [&](USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale,
		UMaterialInterface* Mat, const FRotator& Rot = FRotator::ZeroRotator, bool bSolid = false) -> UStaticMeshComponent*
	{
		if (!Mesh || !Parent) return nullptr;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(Scale);
		if (bSolid)
		{
			C->SetCollisionProfileName(TEXT("BlockAll"));
		}
		else
		{
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (Mat) C->SetMaterial(0, Mat);
		C->RegisterComponent();
		return C;
	};

	if (Cube && Cyl && Root)
	{
		// ---- 1) Heavy Industrial Motorized Barrier Cabinet (safety-yellow + dark plinth + inspection door + pivot hub)
		AddPart(Root, Cube, FVector(0.f, 0.f, 6.f),   FVector(0.56f, 0.52f, 0.12f), DarkMat,   FRotator::ZeroRotator, true);  // Anchor plinth
		AddPart(Root, Cube, FVector(0.f, 0.f, 60.f),  FVector(0.44f, 0.40f, 0.98f), YellowMat, FRotator::ZeroRotator, true);  // Main housing
		AddPart(Root, Cube, FVector(0.f, 0.f, 112.f), FVector(0.48f, 0.44f, 0.06f), DarkMat);                                 // Weather top cap
		AddPart(Root, Cube, FVector(0.f, 21.f, 56.f), FVector(0.32f, 0.02f, 0.72f), DarkMat);                                 // Front service panel
		AddPart(Root, Cube, FVector(0.f,-21.f, 56.f), FVector(0.32f, 0.02f, 0.72f), DarkMat);                                 // Rear service panel
		// Stainless steel pivot shaft & circular hub flange
		AddPart(Root, Cyl,  FVector(-23.f, 0.f, 98.f), FVector(0.18f, 0.18f, 0.08f), SteelMat, FRotator(0.f, 0.f, 90.f));

		// ---- 2) Dual-Lens Industrial Traffic Signal Mast (Red STOP / Green GO lenses with sun visors)
		const float MastY = bIsOuterGate ? 44.f : -44.f;
		AddPart(Root, Cyl,  FVector(12.f, MastY, 115.f), FVector(0.08f, 0.08f, 2.30f), DarkMat);                              // Signal pole
		AddPart(Root, Cube, FVector(12.f, MastY, 212.f), FVector(0.24f, 0.22f, 0.56f), BlackMat);                             // Signal head box
		// Top RED lens + sun visor (visible from both sides of the gate)
		RedLensMesh = AddPart(Root, Cyl, FVector(12.f, MastY, 224.f), FVector(0.16f, 0.16f, 0.25f), RedMat, FRotator(90.f, 0.f, 0.f));
		AddPart(Root, Cube, FVector(12.f, MastY, 234.f), FVector(0.22f, 0.34f, 0.025f), BlackMat);                            // Top visor
		// Bottom GREEN lens + sun visor
		GreenLensMesh = AddPart(Root, Cyl, FVector(12.f, MastY, 200.f), FVector(0.16f, 0.16f, 0.25f), DarkMat, FRotator(90.f, 0.f, 0.f));
		AddPart(Root, Cube, FVector(12.f, MastY, 210.f), FVector(0.22f, 0.34f, 0.025f), BlackMat);                            // Lower visor

		// ---- 3) Far-Side Catch Fork / Tip Rest Post on the west curb (X = -890 cm)
		AddPart(Root, Cube, FVector(-890.f, 0.f, 5.f),   FVector(0.24f, 0.24f, 0.10f), DarkMat, FRotator::ZeroRotator, true); // Base plate
		AddPart(Root, Cube, FVector(-890.f, 0.f, 48.f),  FVector(0.10f, 0.10f, 0.86f), DarkMat, FRotator::ZeroRotator, true); // Catch post
		AddPart(Root, Cube, FVector(-890.f, 0.f, 70.f),  FVector(0.11f, 0.11f, 0.16f), YellowMat);                            // Reflective collar
		// U-shaped rubber-lined cradle fork that the boom tip lowers directly into
		AddPart(Root, Cube, FVector(-890.f, 0.f, 90.f),  FVector(0.12f, 0.22f, 0.04f), BlackMat);                             // Cradle base
		AddPart(Root, Cube, FVector(-890.f, 10.f, 98.f), FVector(0.12f, 0.03f, 0.16f), BlackMat);                             // Fork side +Y
		AddPart(Root, Cube, FVector(-890.f,-10.f, 98.f), FVector(0.12f, 0.03f, 0.16f), BlackMat);                             // Fork side -Y

		// ---- 4) Driver-Window Gooseneck RFID Badge Reader Pedestal (offset ahead on approach side)
		const float ReaderY = bIsOuterGate ? 185.f : -185.f;
		AddPart(Root, Cube, FVector(-8.f, ReaderY, 4.f),   FVector(0.22f, 0.22f, 0.08f), DarkMat);
		AddPart(Root, Cube, FVector(-8.f, ReaderY, 58.f),  FVector(0.08f, 0.08f, 1.08f), DarkMat);                            // Stanchion
		AddPart(Root, Cube, FVector(-20.f, ReaderY, 112.f), FVector(0.26f, 0.08f, 0.08f), DarkMat);                           // Gooseneck reach
		AddPart(Root, Cube, FVector(-33.f, ReaderY, 115.f), FVector(0.06f, 0.18f, 0.26f), BlackMat, FRotator(0.f, 0.f, -12.f)); // Reader box
		ReaderLedMesh = AddPart(Root, Cube, FVector(-36.5f, ReaderY, 122.f), FVector(0.015f, 0.12f, 0.04f), RedMat);          // Status LED bar
	}

	// ---- 5) Reflective Octagonal Aluminum Boom Arm + Counterweight + Bottom Rubber Safety Edge + LED Strip
	if (Cube && ArmPivot)
	{
		// Clamp bracket & counterweight on +X side
		AddPart(ArmPivot, Cube, FVector(28.f, 0.f, 0.f), FVector(0.68f, 0.14f, 0.16f), SteelMat);
		AddPart(ArmPivot, Cube, FVector(58.f, 0.f, 0.f), FVector(0.22f, 0.18f, 0.22f), YellowMat);

		// 11 crisp 80 cm alternating reflective red & white aluminum boom segments spanning X = -10 .. -890 cm
		constexpr int32 NumSegs = 11;
		constexpr float SegLen = 80.f;
		for (int32 i = 0; i < NumSegs; ++i)
		{
			UMaterialInterface* M = (i % 2 == 0) ? RedMat : WhiteMat;
			AddPart(ArmPivot, Cube, FVector(-10.f - (i + 0.5f) * SegLen, 0.f, 1.5f),
				FVector(SegLen / 100.f, 0.055f, 0.105f), M);
		}
		// Continuous dark rubber bottom safety bumper strip along the full boom length
		AddPart(ArmPivot, Cube, FVector(-450.f, 0.f, -4.8f), FVector(8.80f, 0.065f, 0.030f), BlackMat);
		// Subtle red LED warning light strip along the underside of the boom (glows when lowered)
		BoomLedStrip = AddPart(ArmPivot, Cube, FVector(-450.f, 0.f, -6.5f), FVector(8.40f, 0.025f, 0.015f), RedMat);
	}

	ApplyBeaconVisual();
}

void APWRGateArm::EnsureSallyPortGatesSpawned(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client) return;
	for (TActorIterator<APWRGateArm> It(World); It; ++It)
	{
		return; // Already spawned
	}

	// Sally Port east curb coordinates (road centerline is Blender x=-43.0, width 8.0m -> x=-47..-39):
	// Pivot at x=-38.5 -> arm spans x=-38.6..-47.4 (100% across both Sally Port vehicle lanes into the west catch fork!)
	struct FGateDef { FVector Loc; const TCHAR* Name; bool bOuter; };
	static const FGateDef Defs[] = {
		{ FVector(-3850.f, 15700.f, 1000.f), TEXT("OUTER SALLY PORT GATE"),    true  },
		{ FVector(-3850.f, 14900.f, 1000.f), TEXT("INNER PA SALLY PORT GATE"), false },
	};
	for (const FGateDef& D : Defs)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APWRGateArm* G = World->SpawnActor<APWRGateArm>(D.Loc, FRotator::ZeroRotator, SP))
		{
			G->GateName = D.Name;
			G->bIsOuterGate = D.bOuter;
		}
	}
}

void APWRGateArm::PlayGateSFX(const TCHAR* AssetPath, float Vol, float Pitch)
{
	if (USoundWave* W = LoadObject<USoundWave>(nullptr, AssetPath))
	{
		UGameplayStatics::PlaySoundAtLocation(this, W, GetActorLocation() + FVector(-200.f, 0.f, 110.f), Vol, Pitch);
	}
}

void APWRGateArm::ApplyBeaconVisual()
{
	const uint8 Mode = BeaconMode;
	if (Mode == LastBeaconApplied && Mode != 2) return;
	LastBeaconApplied = Mode;

	const bool bGreen = (Mode == 1);
	const bool bFlashRed = (Mode == 2) && (FMath::Fmod(FlashAccum, 0.5f) < 0.25f);
	UMaterialInterface* LedRed   = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_led_red_big.MI_led_red_big"));
	UMaterialInterface* LedGreen = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_led_green.MI_led_green"));
	UMaterialInterface* OffMat   = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/MI_steel_dark.MI_steel_dark"));

	const bool bRedLit = (!bGreen && (Mode != 2 || bFlashRed));
	if (RedLensMesh && LedRed && OffMat)
	{
		RedLensMesh->SetMaterial(0, bRedLit ? LedRed : OffMat);
	}
	if (GreenLensMesh && LedGreen && OffMat)
	{
		GreenLensMesh->SetMaterial(0, bGreen ? LedGreen : OffMat);
	}
	if (ReaderLedMesh && LedRed && LedGreen && OffMat)
	{
		ReaderLedMesh->SetMaterial(0, bGreen ? LedGreen : (bRedLit ? LedRed : OffMat));
	}
	if (BoomLedStrip && LedRed && OffMat)
	{
		BoomLedStrip->SetMaterial(0, bGreen ? OffMat : (bRedLit ? LedRed : OffMat));
	}
}

FString APWRGateArm::GetInteractPromptFor(const APWRCharacter* Player) const
{
	if (!Player || bSnapped) return FString();
	const bool bHasBadge = (Player->GetEquippedItemMask() & EPWRItem::Badge) != 0;
	if (bHasBadge)
	{
		return bTargetOpen
			? FString::Printf(TEXT("[E] Close %s"), *GateName)
			: FString::Printf(TEXT("[E] Scan Badge — Open %s"), *GateName);
	}
	return FString::Printf(TEXT("[E] Scan Reader (%s — Plant Badge Required)"), *GateName);
}

bool APWRGateArm::TryBadgeScan(APWRCharacter* Player)
{
	if (!Player || bSnapped) return false;
	const bool bAuthorized = ((Player->GetEquippedItemMask() & EPWRItem::Badge) != 0)
		|| (Player->GetPlayerRole() != EPWRPlayerRole::PlantVisitor);

	if (bAuthorized)
	{
		bTargetOpen = !bTargetOpen;
		HoldOpenTimer = bTargetOpen ? 7.5f : 0.f;
		BeaconMode = bTargetOpen ? 1 : 0;
		PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_accept.sfx_badge_accept"), 0.80f, 1.0f);
		PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_gate_motor.sfx_gate_motor"), 0.65f, bTargetOpen ? 1.0f : 0.90f);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.2f, FColor(95, 235, 130),
				FString::Printf(TEXT("%s: BADGE VERIFIED — %s"), *GateName, bTargetOpen ? TEXT("RAISING BARRIER") : TEXT("LOWERING BARRIER")));
		}
		return true;
	}

	PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_deny.sfx_badge_deny"), 0.85f, 1.0f);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor(255, 90, 75),
			FString::Printf(TEXT("%s: ACCESS DENIED — VALID NUCLEAR PLANT BADGE REQUIRED [1]"), *GateName));
	}
	return true;
}

void APWRGateArm::TriggerBreach(AActor* Offender)
{
	if (bSnapped) return;
	bSnapped = true;
	bTargetOpen = false;
	BeaconMode = 2;
	BreachResetTimer = 45.f;

	PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_gate_snap.sfx_gate_snap"), 1.05f, 0.95f);
	PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_zone_alarm.sfx_zone_alarm"), 0.90f, 1.0f);

	if (BarrierBlock)
	{
		BarrierBlock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 6.0f, FColor(255, 55, 45),
			FString::Printf(TEXT("SECURITY ALERT: %s RAMMED! PLANT SECURITY RESPONDING!"), *GateName));
	}
	APWRNPC::AddSecurityAlert(2);
	for (TActorIterator<APWRNPC> It(GetWorld()); It; ++It)
	{
		if (It->JobRole == EPWRRole::SecurityOfficer && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 8500.f)
		{
			It->OnSecurityPortalAlarm(Offender, GetActorLocation(), true, GateName);
		}
	}
}

void APWRGateArm::Tick(float Dt)
{
	Super::Tick(Dt);

	if (DenyCooldown > 0.f) DenyCooldown -= Dt;
	FlashAccum += Dt;

	if (HasAuthority())
	{
		if (bSnapped)
		{
			BreachResetTimer -= Dt;
			if (BreachResetTimer <= 0.f)
			{
				bSnapped = false;
				bTargetOpen = false;
				BeaconMode = 0;
			}
		}
		else
		{
			// Exact centerline of the Sally Port vehicle road: UE X = -4300
			const FVector LaneMid = GetActorLocation() + FVector(-450.f, 0.f, 80.f);
			bool bLaneOccupiedAuthorized = false;

			for (TActorIterator<APWRVehicle> It(GetWorld()); It; ++It)
			{
				APWRVehicle* V = *It;
				if (!IsValid(V) || V->bWrecked) continue;
				const float D = FVector::Dist2D(V->GetActorLocation(), LaneMid);
				if (D > 700.f) continue;

				const float Spd = V->GetVelocityVec().Size2D();
				bool bAuth = V->bIsElectricCart
					|| V->Kind.Equals(TEXT("police"), ESearchCase::IgnoreCase)
					|| !V->IsOccupied();
				if (APWRCharacter* Drv = Cast<APWRCharacter>(V->GetDriverPawn()))
				{
					bAuth = ((Drv->GetEquippedItemMask() & EPWRItem::Badge) != 0)
						|| (Drv->GetPlayerRole() != EPWRPlayerRole::PlantVisitor)
						|| V->bIsElectricCart
						|| V->Kind.Equals(TEXT("police"), ESearchCase::IgnoreCase);
				}

				if (bAuth)
				{
					bLaneOccupiedAuthorized = true;
					if (!bTargetOpen)
					{
						bTargetOpen = true;
						BeaconMode = 1;
						PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_accept.sfx_badge_accept"), 0.72f, 1.0f);
					}
					HoldOpenTimer = 4.2f;
				}
				else
				{
					if (!bTargetOpen && CurrentPitchDeg > -30.f && D < 280.f && Spd > 360.f)
					{
						TriggerBreach(V);
						break;
					}
					else if (!bTargetOpen && D < 540.f && DenyCooldown <= 0.f)
					{
						DenyCooldown = 4.5f;
						PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_badge_deny.sfx_badge_deny"), 0.85f, 1.0f);
						if (GEngine && V->IsLocallyControlled())
						{
							GEngine->AddOnScreenDebugMessage(-1, 4.2f, FColor(255, 110, 65),
								FString::Printf(TEXT("%s: STOP — UNAUTHORIZED VEHICLE. SHOW PLANT BADGE [1] OR USE SECURITY ACCESS FACILITY."), *GateName));
						}
					}
				}
			}

			if (bTargetOpen && !bLaneOccupiedAuthorized)
			{
				HoldOpenTimer -= Dt;
				if (HoldOpenTimer <= 0.f)
				{
					bTargetOpen = false;
					BeaconMode = 0;
				}
			}
		}
	}

	if (bTargetOpen != bPrevTargetOpen && !bSnapped)
	{
		bPrevTargetOpen = bTargetOpen;
		PlayGateSFX(TEXT("/Game/PWRSite/Audio/SFX/sfx_gate_motor.sfx_gate_motor"), 0.62f, bTargetOpen ? 1.0f : 0.90f);
	}

	// Smooth hydraulic/motor S-curve easing + gentle damped cradle settle bounce on close!
	const float TargetProg = (bTargetOpen && !bSnapped) ? 1.f : 0.f;
	const float PrevProg = ArmProgress;
	const float Speed = bTargetOpen ? 0.58f : 0.46f; // ~1.7s raise, ~2.2s lower (realistic industrial barrier speed)
	ArmProgress = FMath::FInterpConstantTo(ArmProgress, TargetProg, Dt, Speed);
	if (PrevProg > 0.01f && ArmProgress <= 0.001f && !bSnapped)
	{
		SettleBounceT = 0.45f; // trigger subtle cradle settle oscillation
	}
	float BounceDeg = 0.f;
	if (SettleBounceT > 0.f)
	{
		SettleBounceT = FMath::Max(0.f, SettleBounceT - Dt);
		const float Phase = (0.45f - SettleBounceT) * 20.f;
		BounceDeg = -FMath::Sin(Phase) * (SettleBounceT / 0.45f) * 2.4f;
	}

	const float Eased = FMath::InterpEaseInOut(0.f, 1.f, ArmProgress, 2.4f);
	CurrentPitchDeg = -86.f * Eased + BounceDeg;
	const float TargetSnapYaw = bSnapped ? 105.f : 0.f;
	CurrentSnapYaw = FMath::FInterpConstantTo(CurrentSnapYaw, TargetSnapYaw, Dt, bSnapped ? 360.f : 90.f);

	if (ArmPivot)
	{
		ArmPivot->SetRelativeRotation(FRotator(CurrentPitchDeg, CurrentSnapYaw, 0.f));
	}
	if (BarrierBlock)
	{
		const bool bSolid = !bSnapped && (CurrentPitchDeg > -42.f);
		BarrierBlock->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
	ApplyBeaconVisual();
}
