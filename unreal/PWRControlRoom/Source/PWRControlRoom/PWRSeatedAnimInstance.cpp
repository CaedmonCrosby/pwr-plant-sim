// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRSeatedAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"

bool FPWRSeatedAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();

	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
	const int32 NumRefBones = RefSkel.GetNum();
	if (NumRefBones <= 0)
	{
		return true;
	}

	// Build component-space reference transforms for exact Mesh-Space -> Bone-Local conversion.
	// On UE5 Mannequin (GetMesh() Yaw = -90):
	//   Mesh +Y = Character Forward, Mesh +X = Character Left, Mesh +Z = Character Up.
	// Right-hand rotation around Mesh +X: (+ angle) pitches downward limbs (-Z) FORWARD (+Y)!
	const TArray<FTransform>& RefLocal = RefSkel.GetRefBonePose();
	TArray<FTransform> RefCS;
	RefCS.SetNum(NumRefBones);
	for (int32 i = 0; i < NumRefBones; ++i)
	{
		const int32 ParentIdx = RefSkel.GetParentIndex(i);
		RefCS[i] = (ParentIdx != INDEX_NONE) ? (RefLocal[i] * RefCS[ParentIdx]) : RefLocal[i];
	}

	auto ApplyBoneDeltaCS = [&](FName BoneName, const FQuat& DeltaRotCS, const FVector& DeltaPosCS = FVector::ZeroVector)
	{
		const int32 RefIdx = RefSkel.FindBoneIndex(BoneName);
		if (RefIdx == INDEX_NONE) return;
		const FCompactPoseBoneIndex CPIdx = BoneContainer.GetCompactPoseIndexFromSkeletonIndex(RefIdx);
		if (CPIdx == INDEX_NONE) return;

		const int32 ParentIdx = RefSkel.GetParentIndex(RefIdx);
		const FQuat ParentRotCS = (ParentIdx != INDEX_NONE) ? RefCS[ParentIdx].GetRotation() : FQuat::Identity;
		const FQuat InvParentCS = ParentRotCS.Inverse();

		FTransform& BoneT = Output.Pose[CPIdx];
		if (!DeltaRotCS.IsIdentity())
		{
			const FQuat LocalDelta = InvParentCS * DeltaRotCS * ParentRotCS;
			BoneT.SetRotation((LocalDelta * BoneT.GetRotation()).GetNormalized());
		}
		if (!DeltaPosCS.IsNearlyZero())
		{
			BoneT.AddToTranslation(InvParentCS.RotateVector(DeltaPosCS));
		}
	};

	const FVector AxisRightLeft = FVector(1.f, 0.f, 0.f); // Mesh +X: +angle swings -Z limb FORWARD (+Y)
	const FVector AxisUp        = FVector(0.f, 0.f, 1.f); // Mesh +Z: yaw/splay
	const FVector AxisForward   = FVector(0.f, 1.f, 0.f); // Mesh +Y: abduction/adduction

	// 1) Drop pelvis down onto the seat cushion (natural 1.0x torso proportions!)
	ApplyBoneDeltaCS(FName("pelvis"), FQuat::Identity, FVector(0.f, 0.f, -PelvisDropCm));

	// 2) Comfortable upright driving posture
	ApplyBoneDeltaCS(FName("spine_01"), FQuat(AxisRightLeft, FMath::DegreesToRadians(-5.f)));
	ApplyBoneDeltaCS(FName("spine_02"), FQuat(AxisRightLeft, FMath::DegreesToRadians(-3.f)));

	// 3) Flex BOTH thighs ~88 deg forward so they rest horizontally ON the seat cushion
	const FQuat ThighL = FQuat(AxisUp, FMath::DegreesToRadians(-5.f)) * FQuat(AxisRightLeft, FMath::DegreesToRadians(88.f));
	const FQuat ThighR = FQuat(AxisUp, FMath::DegreesToRadians( 5.f)) * FQuat(AxisRightLeft, FMath::DegreesToRadians(88.f));
	ApplyBoneDeltaCS(FName("thigh_l"), ThighL);
	ApplyBoneDeltaCS(FName("thigh_r"), ThighR);

	// 4) Bend BOTH knees ~84 deg down so shins hang vertically in front of the seat cushion & feet rest ON the floorboard!
	const FQuat CalfBend = FQuat(AxisRightLeft, FMath::DegreesToRadians(-84.f));
	ApplyBoneDeltaCS(FName("calf_l"), CalfBend);
	ApplyBoneDeltaCS(FName("calf_r"), CalfBend);

	// 5) Relax ankles flat onto the floorboard / pedals
	const FQuat FootFlat = FQuat(AxisRightLeft, FMath::DegreesToRadians(8.f));
	ApplyBoneDeltaCS(FName("foot_l"), FootFlat);
	ApplyBoneDeltaCS(FName("foot_r"), FootFlat);

	// 6) Reach BOTH arms forward and slightly inward toward the steering wheel
	const FQuat UpperArmL = FQuat(AxisUp, FMath::DegreesToRadians(14.f))  * FQuat(AxisForward, FMath::DegreesToRadians(26.f))  * FQuat(AxisRightLeft, FMath::DegreesToRadians(52.f));
	const FQuat UpperArmR = FQuat(AxisUp, FMath::DegreesToRadians(-14.f)) * FQuat(AxisForward, FMath::DegreesToRadians(-26.f)) * FQuat(AxisRightLeft, FMath::DegreesToRadians(52.f));
	ApplyBoneDeltaCS(FName("upperarm_l"), UpperArmL);
	ApplyBoneDeltaCS(FName("upperarm_r"), UpperArmR);

	const FQuat LowerArmL = FQuat(AxisUp, FMath::DegreesToRadians(18.f))  * FQuat(AxisRightLeft, FMath::DegreesToRadians(24.f));
	const FQuat LowerArmR = FQuat(AxisUp, FMath::DegreesToRadians(-18.f)) * FQuat(AxisRightLeft, FMath::DegreesToRadians(24.f));
	ApplyBoneDeltaCS(FName("lowerarm_l"), LowerArmL);
	ApplyBoneDeltaCS(FName("lowerarm_r"), LowerArmR);

	return true;
}
