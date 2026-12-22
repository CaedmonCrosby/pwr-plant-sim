// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRLadder.h"
#include "Components/SceneComponent.h"

APWRLadder::APWRLadder()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

bool APWRLadder::IsInClimbReach(const FVector& PlayerLoc, float MaxDistXY) const
{
	const FVector Origin = GetActorLocation();
	const float BottomZ = Origin.Z;
	const float TopZ = Origin.Z + LadderHeightCm;
	const float FeetZ = PlayerLoc.Z - 92.f;

	// Allow boarding from the bottom, anywhere along the shaft, or from the top landing lip
	if (FeetZ < BottomZ - 90.f || FeetZ > TopZ + 120.f)
	{
		return false;
	}

	const FVector Delta = PlayerLoc - Origin;
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = GetActorRightVector().GetSafeNormal2D();
	const float AlongFwd = FVector::DotProduct(Delta, Fwd);
	const float AlongRight = FMath::Abs(FVector::DotProduct(Delta, Right));

	if (AlongRight > 85.f)
	{
		return false;
	}

	// Near the top landing, player can approach from the upper platform side (+Fwd up to 145 cm)
	const bool bNearTop = (FeetZ >= TopZ - 95.f);
	if (bNearTop)
	{
		return AlongFwd > -MaxDistXY && AlongFwd < MaxDistXY;
	}
	// Otherwise player approaches from the climbing face (-Fwd side)
	return AlongFwd > -MaxDistXY && AlongFwd < 55.f;
}

FVector APWRLadder::GetClimbLocationAtZ(float Z) const
{
	const FVector Origin = GetActorLocation();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const float MinZ = Origin.Z + 94.f;
	const float MaxZ = Origin.Z + LadderHeightCm + 28.f;
	return FVector(Origin.X - Fwd.X * 52.f, Origin.Y - Fwd.Y * 52.f, FMath::Clamp(Z, MinZ, MaxZ));
}

FRotator APWRLadder::GetClimbRotation() const
{
	return FRotator(0.f, GetActorRotation().Yaw, 0.f);
}

FVector APWRLadder::GetTopExitLocation() const
{
	const FVector Origin = GetActorLocation();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	return Origin + Fwd * 82.f + FVector(0.f, 0.f, LadderHeightCm + 98.f);
}

FVector APWRLadder::GetBottomExitLocation() const
{
	const FVector Origin = GetActorLocation();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	return Origin - Fwd * 88.f + FVector(0.f, 0.f, 96.f);
}
