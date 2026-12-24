// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "PWRSeatedAnimInstance.generated.h"

/**
 * Custom AnimInstanceProxy that evaluates a clean seated driving pose directly in C++
 * (hips flexed 88 deg forward on the seat cushion, knees bent 84 deg down so feet rest
 * cleanly ON the floorboard, arms reaching forward toward the steering wheel).
 */
struct FPWRSeatedAnimInstanceProxy : public FAnimInstanceProxy
{
	FPWRSeatedAnimInstanceProxy() : FAnimInstanceProxy() {}
	explicit FPWRSeatedAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	float PelvisDropCm = 16.f;

	virtual bool Evaluate(FPoseContext& Output) override;
};

UCLASS()
class PWRCONTROLROOM_API UPWRSeatedAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** How far (cm) to drop pelvis from standing ref pose onto the seat cushion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Seated")
	float PelvisDropCm = 16.f;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override
	{
		FPWRSeatedAnimInstanceProxy* Proxy = new FPWRSeatedAnimInstanceProxy(this);
		Proxy->PelvisDropCm = PelvisDropCm;
		return Proxy;
	}
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override
	{
		delete InProxy;
	}
};
