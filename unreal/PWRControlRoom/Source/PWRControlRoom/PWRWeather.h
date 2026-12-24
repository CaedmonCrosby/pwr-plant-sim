// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRWeather.generated.h"

class UInstancedStaticMeshComponent;
class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class ULightComponent;

/**
 * Time of day + weather for the plant site. Drives the level's sun, sky light and height fog and spawns rain
 * streaks around the camera. Place one in the level (the level builder does this).
 */
UCLASS()
class PWRCONTROLROOM_API APWRWeather : public AActor
{
	GENERATED_BODY()

public:
	APWRWeather();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Hours 0..24 */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float TimeOfDay = 10.5f;
	/** Game minutes per real second (0 = frozen) */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float TimeSpeed = 0.5f;
	/** Compass heading of the sun's path (degrees) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float SunYawOffset = 0.f;
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather", meta = (ClampMin = "0", ClampMax = "1")) float Overcast = 0.15f;
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather", meta = (ClampMin = "0", ClampMax = "1")) float Rain = 0.f;
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather", meta = (ClampMin = "0", ClampMax = "1")) float Fog = 0.f;
	/** Wind speed in m/s (tilts the rain) */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float Wind = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float SunIntensityNoon = 10.f;
	/** Day of year (1..365) for the sun path; 120 = end of April */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float DayOfYear = 120.f;
	/** Site latitude (San Onofre) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float Latitude = 33.37f;
	/** Compass bearing (deg) of the plant +x axis (toward the Pacific): 212.6 at SONGS */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float SeaBearing = 212.6f;
	/** Coastal marine layer (low stratus, haze) 0..1 */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather", meta = (ClampMin = "0", ClampMax = "1")) float MarineLayer = 0.f;

	/** Auto-exposure EV100 limits. Day sits near EV 3, twilight/night near EV -0.35 so sodium yard lights & domes glow realistically without clipping pavement white. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float ExpMinDay = -0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float ExpMinNight = -0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float ExpMax = 9.f;

	UFUNCTION(BlueprintCallable, Category = "PWR|Weather") void SetPreset(const FString& Name);
	UFUNCTION(BlueprintPure, Category = "PWR|Weather") FString GetClockString() const;
	UFUNCTION(BlueprintCallable, Category = "PWR|Weather") void SnapWeather();

protected:
	void Cache();
	void ApplySun();
	void TickRain(float Dt);

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> RainISM;
	TWeakObjectPtr<class APostProcessVolume> PPV;
	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ADirectionalLight> Moon;
	TArray<TWeakObjectPtr<ULightComponent>> NightComps;
	TArray<float> NightBase;
	float SunElevDeg = 60.f;
	TWeakObjectPtr<ASkyLight> Sky;
	TWeakObjectPtr<AActor> StarDome;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> StarMID;
	TWeakObjectPtr<AExponentialHeightFog> HFog;
	TArray<FVector> Drops;
	float BaseFogDensity = 0.006f;
	bool bCached = false;
	float SmoothOvercast = 0.f, SmoothRain = 0.f, SmoothFog = 0.f;
	float NightRefreshAccum = 0.f;
	TMap<TWeakObjectPtr<ULightComponent>, float> KnownNightBase;
	FRotator LastSunRot = FRotator(999.f, 999.f, 0.f);
	FRotator LastMoonRot = FRotator(999.f, 999.f, 0.f);
	bool bCSMConfigured = false;
};
