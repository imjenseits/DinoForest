#pragma once

#include "Components/PoseableMeshComponent.h"
#include "CoreMinimal.h"

/** The bones of an animal that is moved by code. Everything is in the axes of the model: X forward, Y right, Z up. */
class FBones
{
public:
	void Setup(UPoseableMeshComponent* InMesh)
	{
		Mesh = InMesh;
		All.Reset();
		for (int32 Index = 0; Mesh->GetSkinnedAsset() && Index < Mesh->GetNumBones(); ++Index)      // parents come first
		{
			const FName Name = Mesh->GetBoneName(Index);
			All.Add({ Name, Mesh->GetBoneIndex(Mesh->GetParentBone(Name)), Mesh->GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace), FTransform::Identity });
		}
	}

	int32 Num() const { return All.Num(); }
	FName Name(int32 Index) const { return All[Index].Name; }
	int32 Find(const TCHAR* Name) const { return All.IndexOfByPredicate([Name](const FBone& Bone) { return Bone.Name == Name; }); }
	/** Name0, Name1 ... as many as there are. */
	TArray<int32> Row(const TCHAR* Name) const
	{
		TArray<int32> Out;
		for (int32 Index; (Index = Find(*FString::Printf(TEXT("%s%d"), Name, Out.Num()))) != INDEX_NONE;)
		{
			Out.Add(Index);
		}
		return Out;
	}

	FVector Joint(int32 Index) const { return All[Index].Rest.GetLocation(); }
	const FTransform& Rest(int32 Index) const { return All[Index].Rest; }
	/** From the rest pose to now, for everything on this bone. */
	const FTransform& Moved(int32 Index) const { return All[Index].Moved; }

	/** Turns a bone, and all behind it, round its joint. */
	void Turn(int32 Index, const FRotator& By, const FVector& Shift = FVector::ZeroVector)
	{
		if (Index != INDEX_NONE)
		{
			const FQuat Rotation = By.Quaternion();
			const FTransform Local(Rotation, Joint(Index) - Rotation.RotateVector(Joint(Index)) + Shift);
			Set(Index, All[Index].Parent == INDEX_NONE ? Local : Local * All[All[Index].Parent].Moved);
		}
	}

	/** Puts the joint of a bone at a place, with a rotation from the rest pose. */
	void Put(int32 Index, const FVector& Place, const FQuat& Rotation)
	{
		Set(Index, FTransform(Rotation, Place - Rotation.RotateVector(Joint(Index))));
	}

private:
	struct FBone
	{
		FName Name;
		int32 Parent;
		FTransform Rest, Moved;
	};

	void Set(int32 Index, const FTransform& Moved)
	{
		All[Index].Moved = Moved;
		Mesh->SetBoneTransformByName(All[Index].Name, All[Index].Rest * Moved, EBoneSpaces::ComponentSpace);
	}

	TArray<FBone> All;
	UPoseableMeshComponent* Mesh = nullptr;
};
