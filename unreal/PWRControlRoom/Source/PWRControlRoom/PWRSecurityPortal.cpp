// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRSecurityPortal.h"
#include "PWRCharacter.h"
#include "PWRNPC.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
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
	if (!AlarmWave)
	{
		AlarmWave = NewObject<USoundWaveProcedural>(this);
		AlarmWave->SetSampleRate(22050);
		AlarmWave->NumChannels = 1;
		AlarmWave->Duration = 1.0f;
		AlarmWave->SoundGroup = SOUNDGROUP_Default;
		AlarmWave->bLooping = false;
	}
	AlarmWave->ResetAudio();

	constexpr int32 SR = 22050;
	const float Dur = (Mode == 3) ? 1.1f : (Mode == 2 ? 0.72f : 0.42f);
	const int32 N = FMath::RoundToInt(SR * Dur);
	TArray<int16> Buf;
	Buf.SetNumUninitialized(N);

	for (int32 i = 0; i < N; ++i)
	{
		const float t = static_cast<float>(i) / SR;
		float S = 0.f;
		if (Mode == 0) // Cleared: pleasant two-tone chime
		{
			const float Freq = (t < 0.16f) ? 1175.f : 1568.f;
			const float Env = FMath::Exp(-t * 7.5f);
			S = FMath::Sin(2.f * PI * Freq * t) * Env * 0.42f;
		}
		else if (Mode == 1) // No badge: low double buzz
		{
			const bool bOn = (t < 0.14f) || (t > 0.22f && t < 0.38f);
			S = bOn ? (FMath::Sin(2.f * PI * 420.f * t) * 0.45f + FMath::Sin(2.f * PI * 840.f * t) * 0.18f) : 0.f;
		}
		else if (Mode == 2) // Metal detected: sharp walk-through metal-detector triple beep!
		{
			const int32 Seg = FMath::FloorToInt(t / 0.12f);
			const bool bOn = (Seg % 2 == 0) && (Seg < 6);
			S = bOn ? (FMath::Sin(2.f * PI * 2850.f * t) * 0.55f) : 0.f;
		}
		else // Prohibited contraband: urgent alternating security alarm!
		{
			const float Freq = (FMath::FloorToInt(t / 0.11f) % 2 == 0) ? 2450.f : 1850.f;
			S = FMath::Sin(2.f * PI * Freq * t) * 0.65f;
		}
		Buf[i] = static_cast<int16>(FMath::Clamp(S, -1.f, 1.f) * 28000.f);
	}

	AlarmWave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * sizeof(int16));
	AlarmAudio->SetSound(AlarmWave);
	AlarmAudio->Play();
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
