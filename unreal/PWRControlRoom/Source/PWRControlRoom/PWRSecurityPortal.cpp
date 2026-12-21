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
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "HAL/CriticalSection.h"
#include "HAL/Event.h"
#include "Kismet/GameplayStatics.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <sapi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#pragma comment(lib, "ole32.lib")
#endif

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
// Non-Blocking Windows SAPI Voice Thread (Real Audible NPC Speech!)
// ============================================================================

#if PLATFORM_WINDOWS
namespace
{
	struct FPWRSpeechJob
	{
		FString Text;
		bool bFemale = false;
		int32 Volume = 85;
		int32 Rate = 0;
	};

	class FPWRVoiceWorker : public FRunnable
	{
	public:
		FCriticalSection Mutex;
		TArray<FPWRSpeechJob> Queue;
		FEvent* WakeEvent = nullptr;
		FThreadSafeBool bStop = false;
		FRunnableThread* Thread = nullptr;

		FPWRVoiceWorker()
		{
			WakeEvent = FPlatformProcess::GetSynchEventFromPool(false);
			Thread = FRunnableThread::Create(this, TEXT("PWR_SAPI_VoiceWorker"), 0, TPri_BelowNormal);
		}

		void Enqueue(const FPWRSpeechJob& Job)
		{
			{
				FScopeLock Lock(&Mutex);
				// Keep only latest 2 lines so speech never backs up into stale chatter
				if (Queue.Num() >= 2) Queue.RemoveAt(0);
				Queue.Add(Job);
			}
			if (WakeEvent) WakeEvent->Trigger();
		}

		virtual uint32 Run() override
		{
			HRESULT Hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			ISpVoice* Voice = nullptr;
			if (SUCCEEDED(Hr))
			{
				CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, reinterpret_cast<void**>(&Voice));
			}

			while (!bStop)
			{
				FPWRSpeechJob Job;
				bool bHasJob = false;
				{
					FScopeLock Lock(&Mutex);
					if (Queue.Num() > 0)
					{
						Job = Queue[0];
						Queue.RemoveAt(0);
						bHasJob = true;
					}
				}
				if (!bHasJob)
				{
					if (WakeEvent) WakeEvent->Wait(250);
					continue;
				}
				if (Voice && !Job.Text.IsEmpty())
				{
					Voice->SetVolume(static_cast<USHORT>(FMath::Clamp(Job.Volume, 10, 100)));
					Voice->SetRate(FMath::Clamp(Job.Rate, -4, 4));
					// Use SSML <voice gender="..."> so female/male NPCs sound distinct automatically
					FString Safe = Job.Text;
					Safe.ReplaceInline(TEXT("&"), TEXT("and"));
					Safe.ReplaceInline(TEXT("<"), TEXT(" "));
					Safe.ReplaceInline(TEXT(">"), TEXT(" "));
					FString Xml = FString::Printf(
						TEXT("<voice required=\"Gender=%s\">%s</voice>"),
						Job.bFemale ? TEXT("Female") : TEXT("Male"),
						*Safe);
					Voice->Speak(*Xml, SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_XML, nullptr);
				}
			}

			if (Voice) Voice->Release();
			if (SUCCEEDED(Hr)) CoUninitialize();
			return 0;
		}
	};

	static FPWRVoiceWorker* GVoiceWorker = nullptr;
}
#endif

void PWRSpeakVoiceAsync(const FString& Line, bool bFemale, float DistanceCm, int32 RateOffset)
{
#if PLATFORM_WINDOWS
	if (Line.IsEmpty() || DistanceCm > 1500.f) return;
	if (!GVoiceWorker)
	{
		GVoiceWorker = new FPWRVoiceWorker();
	}
	const float Atten = 1.f - FMath::Clamp((DistanceCm - 250.f) / 1250.f, 0.f, 0.85f);
	FPWRSpeechJob Job;
	Job.Text = Line;
	Job.bFemale = bFemale;
	Job.Volume = FMath::RoundToInt(FMath::Clamp(Atten * 100.f, 18.f, 100.f));
	Job.Rate = FMath::Clamp(RateOffset, -2, 3);
	GVoiceWorker->Enqueue(Job);
#endif
}

// ============================================================================
// APWRSecurityPortal (Reactive SAF Metal Detector / Contraband Screening Arch)
// ============================================================================

APWRSecurityPortal::APWRSecurityPortal()
{
	PrimaryActorTick.bCanEverTick = true;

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
	if (!World) return;
	for (TActorIterator<APWRSecurityPortal> It(World); It; ++It)
	{
		return; // Already spawned
	}
	// Exact world UE positions of the 4 SAF walk-through portal arches (siteb.py saf local_build at -10,-166 rot +90)
	static const FVector ArchLocs[4] = {
		FVector(-550.f,  16120.f, 1000.f),
		FVector(-850.f,  16120.f, 1000.f),
		FVector(-1150.f, 16120.f, 1000.f),
		FVector(-1450.f, 16120.f, 1000.f),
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

void APWRSecurityPortal::ScanActor(AActor* Actor, uint32 ItemMask, const FString& ActorName, bool bIsPlayer)
{
	if (!Actor) return;
	if (ScanCooldowns.Contains(Actor)) return;
	ScanCooldowns.Add(Actor, 3.2f);

	const FVector ArchPos = GetActorLocation();
	const bool bProhibited = PWRHasProhibited(ItemMask);
	const bool bMetal = PWRHasMetal(ItemMask);
	const bool bHasBadge = (ItemMask & EPWRItem::Badge) != 0;

	if (bProhibited)
	{
		BeaconState = 3;
		BeaconTimer = 4.5f;
		PlayPortalTone(3);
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
		BeaconState = 2;
		BeaconTimer = 3.0f;
		PlayPortalTone(2);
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
		BeaconState = 2;
		BeaconTimer = 2.5f;
		PlayPortalTone(1);
		if (bIsPlayer && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor(255, 160, 60),
				FString::Printf(TEXT("SAF PORTAL %d: NO PLANT BADGE DETECTED — press [1] to equip your Plant Badge!"), LaneIndex));
		}
		return;
	}

	// Clean passage!
	BeaconState = 1;
	BeaconTimer = 2.0f;
	PlayPortalTone(0);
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

	// Scan player & NPCs walking through the arch opening (within ~85 cm X/Y and 240 cm Z)
	UWorld* W = GetWorld();
	if (!W) return;
	const FVector Pos = GetActorLocation();

	if (APWRCharacter* PC = Cast<APWRCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FVector D = PC->GetActorLocation() - Pos;
		if (FMath::Abs(D.X) < 75.f && FMath::Abs(D.Y) < 80.f && D.Z > -40.f && D.Z < 240.f)
		{
			ScanActor(PC, PC->GetEquippedItemMask(), TEXT("Player"), true);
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
