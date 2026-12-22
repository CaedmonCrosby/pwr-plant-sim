// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PWRLadder.generated.h"

class USceneComponent;

/**
 * Climbable industrial steel vertical ladder spawned at every registered ladder in the plant
 * (Guard Towers, Containment Polar Crane/Decks, Turbine Hall Crane & MSRs, Fuel Handling Crane, Tank Farm).
 * Actor origin sits at the base center between the rails; Actor +X points INTO the ladder/wall.
 */
UCLASS()
class PWRCONTROLROOM_API APWRLadder : public AActor
{
	GENERATED_BODY()

public:
	APWRLadder();

	/** Vertical climb height from bottom rail to top landing (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Ladder")
	float LadderHeightCm = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PWR|Ladder")
	FString LadderLabel = TEXT("Industrial Ladder");

	float GetBottomZ() const { return GetActorLocation().Z; }
	float GetTopZ() const { return GetActorLocation().Z + LadderHeightCm; }

	/** True when a player at PlayerLoc is close enough to grab the ladder from the bottom, shaft, or top lip. */
	bool IsInClimbReach(const FVector& PlayerLoc, float MaxDistXY = 145.f) const;

	/** World position for the climber capsule at vertical coordinate Z (cm). */
	FVector GetClimbLocationAtZ(float Z) const;

	/** Climber facing rotation (looking into the rungs). */
	FRotator GetClimbRotation() const;

	/** Safe world location stepping off onto the upper landing/catwalk. */
	FVector GetTopExitLocation() const;

	/** Safe world location stepping off onto the ground at the base. */
	FVector GetBottomExitLocation() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Root;
};
