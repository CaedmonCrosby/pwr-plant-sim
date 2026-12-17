// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRWeather.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "Engine/PostProcessVolume.h"

APWRWeather::APWRWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* R = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(R);
	RainISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Rain"));
	RainISM->SetupAttachment(R);
	RainISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainISM->SetCastShadow(false);
	RainISM->bAffectDistanceFieldLighting = false;
	RainISM->bAffectDynamicIndirectLighting = false;
	RainISM->SetMobility(EComponentMobility::Movable);
}

void APWRWeather::Cache()
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = *It;
		break;
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		Sky = *It;
		break;
	}
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		HFog = *It;
		if (UExponentialHeightFogComponent* C = It->GetComponent())
		{
			BaseFogDensity = C->FogDensity;
		}
		break;
	}
	bCached = true;
}

void APWRWeather::BeginPlay()
{
	Super::BeginPlay();
	Cache();
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		RainISM->SetStaticMesh(M);
	}
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PWRSite/Materials/M_Rain.M_Rain")))
	{
		RainISM->SetMaterial(0, Mat);
	}
	SmoothOvercast = Overcast;
	SmoothRain = Rain;
	SmoothFog = Fog;
	ApplySun();
}

FString APWRWeather::GetClockString() const
{
	const int32 H = (int32)TimeOfDay % 24;
	const int32 M = (int32)((TimeOfDay - FMath::FloorToFloat(TimeOfDay)) * 60.f);
	return FString::Printf(TEXT("%02d:%02d"), H, M);
}

void APWRWeather::SnapWeather()
{
	SmoothOvercast = Overcast;
	SmoothRain = Rain;
	SmoothFog = Fog;
	ApplySun();
	UE_LOG(LogTemp, Warning, TEXT("PWRW snap oc=%.2f rain=%.2f fog=%.2f mesh=%d mat=%s inst=%d sun=%d"), SmoothOvercast, SmoothRain, SmoothFog, RainISM->GetStaticMesh() != nullptr, RainISM->GetMaterial(0) ? *RainISM->GetMaterial(0)->GetName() : TEXT("none"), RainISM->GetInstanceCount(), Sun.IsValid());
}

void APWRWeather::SetPreset(const FString& Name)
{
	if (Name.Equals(TEXT("clear"), ESearchCase::IgnoreCase)) { Overcast = 0.1f; Rain = 0.f; Fog = 0.f; Wind = 2.f; }
	else if (Name.Equals(TEXT("cloudy"), ESearchCase::IgnoreCase)) { Overcast = 0.7f; Rain = 0.f; Fog = 0.1f; Wind = 5.f; }
	else if (Name.Equals(TEXT("rain"), ESearchCase::IgnoreCase)) { Overcast = 0.85f; Rain = 0.6f; Fog = 0.25f; Wind = 7.f; }
	else if (Name.Equals(TEXT("storm"), ESearchCase::IgnoreCase)) { Overcast = 1.f; Rain = 1.f; Fog = 0.4f; Wind = 14.f; }
	else if (Name.Equals(TEXT("fog"), ESearchCase::IgnoreCase)) { Overcast = 0.5f; Rain = 0.f; Fog = 1.f; Wind = 1.f; }
}

void APWRWeather::ApplySun()
{
	if (!bCached)
	{
		Cache();
	}
	// elevation: sunrise 06:00, noon 12:00 (68 deg, southern California), sunset 18:00
	const float Phase = (TimeOfDay - 6.f) / 12.f * PI;     // 0 at sunrise, PI at sunset
	const float Elev = 68.f * FMath::Sin(Phase);           // negative at night
	const float Yaw = SunYawOffset + (TimeOfDay / 24.f) * 360.f - 90.f;
	const float Daylight = FMath::Clamp((Elev + 4.f) / 14.f, 0.f, 1.f);
	const float Clear = 1.f - 0.82f * SmoothOvercast;
	if (ADirectionalLight* S = Sun.Get())
	{
		if (UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(S->GetLightComponent()))
		{
			C->SetWorldRotation(FRotator(-FMath::Max(Elev, -4.f), Yaw, 0.f));
			// warmer when low
			const float Warm = FMath::Clamp(1.f - Elev / 35.f, 0.f, 1.f);
			C->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.97f, 0.93f), FLinearColor(1.f, 0.62f, 0.35f), Warm * 0.8f));
			C->SetIntensity(SunIntensityNoon * Daylight * Clear * FMath::Clamp(0.25f + Elev / 40.f, 0.25f, 1.f));
		}
	}
	if (ASkyLight* K = Sky.Get())
	{
		if (USkyLightComponent* C = K->GetLightComponent())
		{
			C->SetIntensity(FMath::Lerp(0.04f, 1.f, Daylight) * FMath::Lerp(1.f, 0.7f, SmoothOvercast));
		}
	}
	if (!PPV.IsValid())
	{
		for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It) { PPV = *It; break; }
	}
	if (APostProcessVolume* P = PPV.Get())
	{
		P->Settings.bOverride_AutoExposureBias = true;
		P->Settings.AutoExposureBias = 0.5f - 1.6f * SmoothOvercast * Daylight - 0.6f * SmoothRain;
	}
	if (AExponentialHeightFog* F = HFog.Get())
	{
		if (UExponentialHeightFogComponent* C = F->GetComponent())
		{
			C->SetFogDensity(BaseFogDensity * (1.f + 14.f * SmoothFog * SmoothFog + 2.f * SmoothRain));
			C->SetFogInscatteringColor(FMath::Lerp(FLinearColor(0.45f, 0.62f, 0.9f), FLinearColor(0.35f, 0.38f, 0.42f), FMath::Max(SmoothOvercast, SmoothFog)) * FMath::Lerp(0.08f, 1.f, Daylight));
		}
	}
}

void APWRWeather::TickRain(float Dt)
{
	const int32 Target = (int32)(7000.f * SmoothRain);
	if (!RainISM->GetStaticMesh() || Target <= 0)
	{
		if (RainISM->GetInstanceCount() > 0)
		{
			RainISM->ClearInstances();
			Drops.Reset();
		}
		return;
	}
	APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!PCM)
	{
		return;
	}
	const FVector C = PCM->GetCameraLocation();
	const float Half = 1500.f, Height = 1200.f;
	if (Drops.Num() != Target)
	{
		Drops.SetNum(Target);
		for (FVector& D : Drops)
		{
			D = C + FVector(FMath::FRandRange(-Half, Half), FMath::FRandRange(-Half, Half), FMath::FRandRange(-300.f, Height));
		}
		RainISM->ClearInstances();
		for (int32 i = 0; i < Target; ++i)
		{
			RainISM->AddInstance(FTransform(Drops[i]), true);
		}
	}
	const FVector WindV(Wind * 40.f, Wind * 15.f, 0.f);
	const FVector Fall = FVector(0, 0, -2000.f) + WindV;
	const FRotator Tilt = Fall.Rotation() + FRotator(90.f, 0, 0);
	const FVector Sc(0.012f, 0.012f, 1.2f);
	TArray<FTransform> Tf;
	Tf.SetNumUninitialized(Target);
	for (int32 i = 0; i < Target; ++i)
	{
		FVector& D = Drops[i];
		D += Fall * Dt;
		if (D.Z < C.Z - 400.f)
		{
			D = FVector(C.X + FMath::FRandRange(-Half, Half), C.Y + FMath::FRandRange(-Half, Half), C.Z + FMath::FRandRange(200.f, Height));
		}
		// keep within a box around the camera
		if (FMath::Abs(D.X - C.X) > Half) D.X = C.X - FMath::Sign(D.X - C.X) * Half;
		if (FMath::Abs(D.Y - C.Y) > Half) D.Y = C.Y - FMath::Sign(D.Y - C.Y) * Half;
		Tf[i] = FTransform(Tilt, D, Sc);
	}
	RainISM->BatchUpdateInstancesTransforms(0, Tf, true, true, true);
}

void APWRWeather::Tick(float Dt)
{
	Super::Tick(Dt);
	TimeOfDay += TimeSpeed * Dt / 60.f;
	if (TimeOfDay >= 24.f)
	{
		TimeOfDay -= 24.f;
	}
	SmoothOvercast = FMath::FInterpTo(SmoothOvercast, Overcast, Dt, 0.4f);
	SmoothRain = FMath::FInterpTo(SmoothRain, Rain, Dt, 0.5f);
	SmoothFog = FMath::FInterpTo(SmoothFog, Fog, Dt, 0.4f);
	static float Acc = 0.f;
	Acc += Dt;
	if (Acc > 0.25f)
	{
		Acc = 0.f;
		ApplySun();
	}
	TickRain(Dt);
	static float Lg = 0.f; Lg += Dt;
	if (Lg > 1.f) { Lg = 0.f; UE_LOG(LogTemp, Warning, TEXT("PWRW tick tod=%.2f rain=%.2f inst=%d sunI=%.2f"), TimeOfDay, SmoothRain, RainISM->GetInstanceCount(), Sun.IsValid() ? Sun->GetLightComponent()->Intensity : -1.f); }
}
