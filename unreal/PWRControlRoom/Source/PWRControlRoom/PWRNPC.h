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
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Dwell = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Activity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float FaceYaw = -999.f;
};

/**
 * Plant worker: varied look (skin/hair/hardhat), routes with obstacle avoidance, GTA-style talk lines.
 * Stops and faces the player when spoken to.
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
	/** 0..3 skin tone index, set by level builder or randomized in ApplyLook */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") int32 SkinTone = -1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR") int32 HairStyle = -1;

	UFUNCTION(BlueprintPure, Category = "PWR") FString GetSpeech() const;
	UFUNCTION(BlueprintPure, Category = "PWR") FString GetRoleTitle() const;
	UFUNCTION(BlueprintPure, Category = "PWR") FString GetActivity() const;
	/** Player pressed E nearby: stop, face them, return a spoken line. */
	UFUNCTION(BlueprintCallable, Category = "PWR") FString TalkToPlayer(AActor* Player);
	UFUNCTION(BlueprintCallable, Category = "PWR") void PWRRagdoll(FVector Impulse, float DurationSec = 6.f);

protected:
	void ApplyLook();
	void UpdateTag();
	FVector AvoidSteer(const FVector& DesiredDir) const;

	UPROPERTY() TObjectPtr<UTextRenderComponent> Tag;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hat;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hair;

	int32 StopIdx = 0;
	int32 Dir = 1;
	float DwellLeft = 0.f;
	bool bDwelling = false;
	float StuckT = 0.f;
	FVector LastPos = FVector::ZeroVector;
	bool bRagdoll = false;
	float RagdollLeft = 0.f;

	bool bTalking = false;
	float TalkLeft = 0.f;
	TWeakObjectPtr<AActor> TalkTarget;
	mutable int32 LineSalt = 0;
	float NearBarkCooldown = 0.f;
};
