// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRWeather.generated.h"

class UInstancedStaticMeshComponent;
class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;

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

	/** Hours 0..24 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float TimeOfDay = 10.5f;
	/** Game minutes per real second (0 = frozen) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float TimeSpeed = 0.5f;
	/** Compass heading of the sun's path (degrees) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float SunYawOffset = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather", meta = (ClampMin = "0", ClampMax = "1")) float Overcast = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather", meta = (ClampMin = "0", ClampMax = "1")) float Rain = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather", meta = (ClampMin = "0", ClampMax = "1")) float Fog = 0.f;
	/** Wind speed in m/s (tilts the rain) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float Wind = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Weather") float SunIntensityNoon = 10.f;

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
	TWeakObjectPtr<ASkyLight> Sky;
	TWeakObjectPtr<AExponentialHeightFog> HFog;
	TArray<FVector> Drops;
	float BaseFogDensity = 0.006f;
	bool bCached = false;
	float SmoothOvercast = 0.f, SmoothRain = 0.f, SmoothFog = 0.f;
};
