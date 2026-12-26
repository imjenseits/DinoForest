#pragma once

#include "Bones.h"

struct FArmsInput;

class FRaptorPose
{
public:
	void Setup(UPoseableMeshComponent* Mesh);
	void Prepare(FArmsInput& In, float Phase, float Lean, float Time, bool bBusy);
	void Update(const AActor& Owner, const FArmsInput& In, const FVector& Shoulders, float Phase, float Lean, float Pitch, float Seated);

private:
	struct FLeg
	{
		int32 Hip, Knee, Hock, Toes;
		TWeakObjectPtr<USceneComponent> Base;
		FTransform Contact = FTransform::Identity;
	};
	FBones Bones;
	int32 Pelvis, Breast, Skull, Jaw;
	int32 Eyes[2];
	float Run = 0.f, Weight = 0.f, Breath = 0.f, Glance = 0.f, Inspect = 0.f;
	float Impact = 0.f, Descent = 0.f, Stroke = 0.f, Trail = 0.f;
	TArray<int32> Tail;
	FLeg Legs[2];
};
