// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PWRNPC.generated.h"

class UTextRenderComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EPWRRole : uint8
{
	ControlRoomOperator,
	ShiftSupervisor,
	FieldOperator,
	SecurityOfficer,
	Maintenance,
	Engineer,
	HealthPhysicist,
	Firefighter,
	Chemist,
	Visitor,
};

USTRUCT(BlueprintType)
struct FPWRStop
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Location = FVector::ZeroVector;
	/** seconds to stand here doing the activity */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Dwell = 6.f;
	/** shown on the name tag while here */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Activity;
	/** degrees, <-360 = keep heading */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float FaceYaw = -999.f;
};

/**
 * A plant worker. Follows a daily route of stops (a job), pausing at each to perform an activity, with a name tag
 * showing JobRole and activity. Uses the same mannequin as the player until MetaHuman assets are wired in.
 */
UCLASS()
class PWRCONTROLROOM_API APWRNPC : public ACharacter
{
	GENERATED_BODY()

public:
	APWRNPC();
	virtual void Tick(float Dt) override;
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") EPWRRole JobRole = EPWRRole::FieldOperator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") FString PersonName = TEXT("Worker");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") TArray<FPWRStop> Stops;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") bool bPingPong = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") float PaceSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") bool bFemale = false;

	UFUNCTION(BlueprintPure, Category = "PWR") FString GetSpeech() const;
	UFUNCTION(BlueprintPure, Category = "PWR") FString GetRoleTitle() const;
	UFUNCTION(BlueprintPure, Category = "PWR") FString GetActivity() const;
	UFUNCTION(BlueprintCallable, Category = "PWR") void PWRRagdoll(FVector Impulse, float DurationSec = 6.f);

protected:
	void ApplyLook();
	void UpdateTag();
	bool bRagdoll = false;
	float RagdollLeft = 0.f;

	UPROPERTY() TObjectPtr<UTextRenderComponent> Tag;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hat;

	int32 StopIdx = 0;
	int32 Dir = 1;
	float DwellLeft = 0.f;
	bool bDwelling = false;
	float StuckT = 0.f;
	FVector LastPos = FVector::ZeroVector;
};
