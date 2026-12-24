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
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

APWRWeather::APWRWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4.f);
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
		if (It->ActorHasTag(TEXT("Moon")))
		{
			Moon = *It;
		}
		else if (!Sun.IsValid())
		{
			Sun = *It;
		}
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		Sky = *It;
		break;
	}
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("Stars")))
		{
			StarDome = *It;
			if (UStaticMeshComponent* SM = It->FindComponentByClass<UStaticMeshComponent>())
			{
				StarMID = SM->CreateDynamicMaterialInstance(0);
			}
			break;
		}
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
	NightComps.Reset();
	NightBase.Reset();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("NightLight")))
		{
			continue;
		}
		TArray<ULightComponent*> Ls;
		It->GetComponents<ULightComponent>(Ls);
		for (ULightComponent* L : Ls)
		{
			float BaseInt = L->Intensity;
			if (const float* Saved = KnownNightBase.Find(L))
			{
				BaseInt = *Saved;
			}
			else
			{
				KnownNightBase.Add(L, BaseInt);
			}
			NightComps.Add(L);
			NightBase.Add(BaseInt);
		}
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
	MarineLayer = 0.f;
	if (Name.Equals(TEXT("marine"), ESearchCase::IgnoreCase)) { Overcast = 0.45f; MarineLayer = 0.85f; Rain = 0.f; Fog = 0.12f; Wind = 4.f; return; }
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
	// Real solar position for the site (declination from day of year; TimeOfDay is local solar time).
	const float Rad = PI / 180.f;
	const float Decl = 23.44f * FMath::Sin(2.f * PI * (284.f + DayOfYear) / 365.f);
	const float HourAng = 15.f * (TimeOfDay - 12.f);
	const float SinElev = FMath::Sin(Latitude * Rad) * FMath::Sin(Decl * Rad) + FMath::Cos(Latitude * Rad) * FMath::Cos(Decl * Rad) * FMath::Cos(HourAng * Rad);
	const float Elev = FMath::Asin(FMath::Clamp(SinElev, -1.f, 1.f)) / Rad;
	// azimuth, compass bearing clockwise from north
	const float AzY = FMath::Sin(HourAng * Rad);
	const float AzX = FMath::Cos(HourAng * Rad) * FMath::Sin(Latitude * Rad) - FMath::Tan(Decl * Rad) * FMath::Cos(Latitude * Rad);
	const float Az = FMath::Fmod(FMath::Atan2(AzY, AzX) / Rad + 180.f + 360.f, 360.f);
	SunElevDeg = Elev;
	// plant +x axis points at compass bearing SeaBearing; UE yaw of a compass bearing B is (B - SeaBearing). The light travels away from the sun.
	const float LightYaw = (Az + 180.f) - SeaBearing + SunYawOffset;
	const float Daylight = FMath::Clamp((Elev + 3.f) / 12.f, 0.f, 1.f);
	const float Night = 1.f - FMath::Clamp((Elev + 12.f) / 12.f, 0.f, 1.f); // 1 deep night
	const float Mar = FMath::Max(MarineLayer, 0.f);
	const float OC = FMath::Clamp(SmoothOvercast + 0.5f * Mar, 0.f, 1.f);
	const float Clear = 1.f - 0.82f * OC;
	if (ADirectionalLight* S = Sun.Get())
	{
		if (UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(S->GetLightComponent()))
		{
			if (!bCSMConfigured)
			{
				C->DynamicShadowDistanceMovableLight = 32000.f;
				C->DynamicShadowCascades = 4;
				C->CascadeDistributionExponent = 2.8f;
				C->CascadeTransitionFraction = 0.12f;
				C->ShadowBias = 0.45f;
				C->ShadowSlopeBias = 0.85f;
				C->bUseInsetShadowsForMovableObjects = false;
			}
			// Keep a grazing twilight angle near sunset so UE5 SkyAtmosphere produces a real deep indigo-violet & rose twilight sky
			const float PitchElev = FMath::Max(Elev, -2.5f);
			const FRotator NewSunRot(-PitchElev, LightYaw, 0.f);
			// Only rotate directional light when angle moves >= 0.15 deg to eliminate continuous CSM shadow crawl!
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(LastSunRot.Pitch, NewSunRot.Pitch)) >= 0.15f ||
				FMath::Abs(FMath::FindDeltaAngleDegrees(LastSunRot.Yaw,   NewSunRot.Yaw))   >= 0.15f)
			{
				C->SetWorldRotation(NewSunRot);
				LastSunRot = NewSunRot;
			}
			const bool bSunShadows = (Elev > -2.0f);
			if (C->CastShadows != bSunShadows)
			{
				C->SetCastShadows(bSunShadows);
			}
			// warm/gold near the horizon (Rayleigh reddening), shifting smoothly without oversaturated red cast on galvanized steel towers
			const float Warm = FMath::Clamp(1.f - Elev / 28.f, 0.f, 1.f);
			C->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.96f, 0.90f), FLinearColor(1.f, 0.62f, 0.40f), Warm * Warm * 0.88f));
			const float Air = FMath::Clamp(FMath::Sin(FMath::Max(Elev, 0.f) * Rad) * 2.2f, 0.14f, 1.f);
			const float Twi = FMath::Clamp((Elev + 3.5f) / 5.5f, 0.f, 1.f);
			C->SetIntensity(FMath::Max(SunIntensityNoon * Daylight * Clear * Air, 0.42f * Twi * Twi * Clear));
		}
	}
	const float TwiFactor = FMath::Clamp(1.f - FMath::Abs(Elev + 2.5f) / 10.f, 0.f, 1.f);
	if (ADirectionalLight* M = Moon.Get())
	{
		if (UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(M->GetLightComponent()))
		{
			if (!bCSMConfigured)
			{
				C->DynamicShadowDistanceMovableLight = 24000.f;
				C->DynamicShadowCascades = 3;
				C->CascadeDistributionExponent = 3.0f;
				C->ShadowBias = 0.50f;
				C->ShadowSlopeBias = 0.90f;
				C->bUseInsetShadowsForMovableObjects = false;
			}
			// Crisp cool-blue moonlight opposite the sun; NEVER cast shadows simultaneously with the Sun!
			const float MoonElev = FMath::Clamp(-Elev, 12.f, 58.f);
			const FRotator NewMoonRot(-MoonElev, LightYaw + 180.f, 0.f);
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(LastMoonRot.Pitch, NewMoonRot.Pitch)) >= 0.15f ||
				FMath::Abs(FMath::FindDeltaAngleDegrees(LastMoonRot.Yaw,   NewMoonRot.Yaw))   >= 0.15f)
			{
				C->SetWorldRotation(NewMoonRot);
				LastMoonRot = NewMoonRot;
			}
			const bool bMoonShadows = (Elev <= -2.0f && Night > 0.05f);
			if (C->CastShadows != bMoonShadows)
			{
				C->SetCastShadows(bMoonShadows);
			}
			C->SetLightColor(FLinearColor(0.52f, 0.66f, 1.0f));
			C->SetIntensity(0.42f * Night * (1.f - 0.72f * OC));
		}
	}
	bCSMConfigured = true;
	if (ASkyLight* K = Sky.Get())
	{
		if (USkyLightComponent* C = K->GetLightComponent())
		{
			// Keep deep indigo-violet twilight ambient (Image #8 bar!) and readable blue-slate moonlight ambient at night
			const float SkyInt = FMath::Lerp(0.18f, 1.0f, Daylight) + 0.14f * TwiFactor;
			C->SetIntensity(SkyInt * FMath::Lerp(1.0f, 0.72f, OC));
			const FLinearColor DaySky(1.0f, 1.0f, 1.0f);
			const FLinearColor TwiSky(0.56f, 0.44f, 0.86f);
			const FLinearColor NightSky(0.24f, 0.34f, 0.68f);
			const FLinearColor BaseSky = FLinearColor::LerpUsingHSV(DaySky, NightSky, Night);
			C->SetLightColor(FLinearColor::LerpUsingHSV(BaseSky, TwiSky, TwiFactor * 0.75f));
		}
	}
	if (!PPV.IsValid())
	{
		for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It) { PPV = *It; break; }
	}
	if (APostProcessVolume* P = PPV.Get())
	{
		P->Settings.bOverride_AutoExposureBias = true;
		P->Settings.AutoExposureBias = FMath::Lerp(0.15f, -0.55f, Night) + 0.05f * TwiFactor - 1.2f * OC * Daylight - 0.5f * SmoothRain;
		P->Settings.bOverride_AutoExposureMinBrightness = true;
		P->Settings.bOverride_AutoExposureMaxBrightness = true;
		// Balanced EV100 floor so sodium floodlights & domes glow richly against deep violet-indigo sky with ZERO white pavement clipping!
		P->Settings.AutoExposureMinBrightness = FMath::Lerp(ExpMinDay, ExpMinNight, Night);
		P->Settings.AutoExposureMaxBrightness = ExpMax;
		// Cinematic sodium-vapor halation & bloom lift at dusk/night (Image #8 nuclear twilight photography bar!)
		P->Settings.bOverride_BloomIntensity = true;
		P->Settings.BloomIntensity = FMath::Lerp(0.18f, 0.48f, FMath::Max(Night, TwiFactor * 0.90f));
	}
	if (AExponentialHeightFog* F = HFog.Get())
	{
		if (UExponentialHeightFogComponent* C = F->GetComponent())
		{
			// Clean coastal twilight/night atmosphere: keeps starry midnight sky deep cobalt-indigo (zero sepia wash!)
			const float DuskHaze = 1.f + 0.18f * FMath::Max(Night, TwiFactor);
			C->SetFogDensity(BaseFogDensity * DuskHaze * (1.f + 14.f * SmoothFog * SmoothFog + 2.f * SmoothRain + 2.5f * Mar));
			const FLinearColor DayFog(0.45f, 0.62f, 0.90f);
			const FLinearColor GreyFog(0.55f, 0.58f, 0.62f);
			const FLinearColor TwiFog(0.38f, 0.22f, 0.54f);    // deep royal-violet & amethyst Pacific twilight (Image #8!)
			const FLinearColor NightFog(0.025f, 0.055f, 0.165f); // crisp cobalt-indigo Pacific night sky (zero muddy brown!)
			FLinearColor DayMix = FMath::Lerp(DayFog, GreyFog, FMath::Clamp(FMath::Max(OC, SmoothFog), 0.f, 1.f));
			FLinearColor FinalFog = FMath::Lerp(NightFog, DayMix, Daylight);
			FinalFog = FMath::Lerp(FinalFog, TwiFog, TwiFactor * 0.78f * (1.f - 0.5f * OC));
			C->SetFogInscatteringColor(FinalFog);
		}
	}
	// night sky dome: visible once the sun is well below the horizon; spins about the celestial pole (tilted by latitude)
	if (AActor* SD = StarDome.Get())
	{
		const float StarVis = FMath::Clamp((-Elev - 6.f) / 10.f, 0.f, 1.f) * (1.f - OC);
		SD->SetActorHiddenInGame(StarVis <= 0.005f);
		if (StarMID)
		{
			StarMID->SetScalarParameterValue(TEXT("Gain"), 340.f * StarVis);
		}
		const float NorthYaw = FMath::DegreesToRadians(-SeaBearing);
		const float Lat = FMath::DegreesToRadians(Latitude);
		const FVector Pole(FMath::Cos(Lat) * FMath::Cos(NorthYaw), FMath::Cos(Lat) * FMath::Sin(NorthYaw), FMath::Sin(Lat));
		const FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, Pole);
		const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(-15.f * TimeOfDay));
		SD->SetActorRotation(Tilt * Spin);
	}
	// yard floodlights, dome uplights, street lamps & aviation lights: come alive strongly through golden hour & blue-hour twilight (elev < 8 deg)
	const float Lamp = 1.f - FMath::Clamp((Elev - 0.5f) / 7.5f, 0.f, 1.f);
	for (int32 i = 0; i < NightComps.Num(); ++i)
	{
		if (ULightComponent* L = NightComps[i].Get())
		{
			L->SetVisibility(Lamp > 0.01f);
			L->SetIntensity(NightBase[i] * FMath::Lerp(0.0f, 0.56f, Lamp));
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

void APWRWeather::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRWeather, TimeOfDay);
	DOREPLIFETIME(APWRWeather, TimeSpeed);
	DOREPLIFETIME(APWRWeather, Overcast);
	DOREPLIFETIME(APWRWeather, Rain);
	DOREPLIFETIME(APWRWeather, Fog);
	DOREPLIFETIME(APWRWeather, Wind);
	DOREPLIFETIME(APWRWeather, MarineLayer);
}

void APWRWeather::Tick(float Dt)
{
	Super::Tick(Dt);
	if (HasAuthority())
	{
		TimeOfDay += TimeSpeed * Dt / 60.f;
		if (TimeOfDay >= 24.f)
		{
			TimeOfDay -= 24.f;
		}
	}
	SmoothOvercast = FMath::FInterpTo(SmoothOvercast, Overcast, Dt, 0.4f);
	SmoothRain = FMath::FInterpTo(SmoothRain, Rain, Dt, 0.5f);
	SmoothFog = FMath::FInterpTo(SmoothFog, Fog, Dt, 0.4f);
	NightRefreshAccum += Dt;
	if (NightRefreshAccum > 3.5f)
	{
		NightRefreshAccum = 0.f;
		// Refresh streamed-in NightLight actors smoothly in World Partition worlds
		if (GetWorld() && GetWorld()->IsPartitionedWorld())
		{
			Cache();
		}
	}
	static float Acc = 0.f;
	Acc += Dt;
	if (Acc > 0.25f)
	{
		Acc = 0.f;
		ApplySun();
	}
	TickRain(Dt);
	// the star field is a small sphere that follows the camera (geometry far from the camera is overwritten by the sky pass)
	if (AActor* SD = StarDome.Get())
	{
		if (!SD->IsHidden())
		{
			if (APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
			{
				SD->SetActorLocation(PCM->GetCameraLocation());
			}
		}
	}
	static float Lg = 0.f; Lg += Dt;
	if (Lg > 1.f) { Lg = 0.f; UE_LOG(LogTemp, Warning, TEXT("PWRW tick tod=%.2f rain=%.2f inst=%d sunI=%.2f elev=%.1f stars=%d mid=%d hid=%d"), TimeOfDay, SmoothRain, RainISM->GetInstanceCount(), Sun.IsValid() ? Sun->GetLightComponent()->Intensity : -1.f, SunElevDeg, StarDome.IsValid(), StarMID != nullptr, StarDome.IsValid() ? (int)StarDome->IsHidden() : -1); }
}
