#include "FallingLeaves.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

AFallingLeaves::AFallingLeaves()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	RootComponent = Mesh;
}

void AFallingLeaves::BeginPlay()
{
	Super::BeginPlay();
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Forest/Props/SM_FallingLeaf")));
	Mesh->SetMaterial(0, Material ? Material.Get() : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Forest/Materials/MI_FallingLeaf")));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Leaves.Add({ FVector(FMath::FRandRange(-Reach, Reach), FMath::FRandRange(-Reach, Reach), FMath::FRandRange(-0.4f, 1.f) * Reach),
			FMath::FRandRange(90.f, 190.f), FMath::FRandRange(1.f, 2.6f), FMath::FRandRange(30.f, 120.f), FMath::FRandRange(0.8f, 1.2f) });
	}
	Poses.SetNum(Count);
	Mesh->AddInstances(Poses, false, true);
}

void AFallingLeaves::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn)
	{
		return;
	}
	const FVector Middle = Pawn->GetActorLocation();
	const float Time = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < Leaves.Num(); ++Index)
	{
		FLeaf& Leaf = Leaves[Index];
		const float Flying = FMath::Min(1.f, Leaf.Thrown.Size() / 200.f);
		Leaf.Place += (FVector(55.f, 20.f, -Leaf.Speed) * (1.f - Flying) + Leaf.Thrown) * DeltaSeconds;
		Leaf.Thrown = (Leaf.Thrown - FVector(0.f, 0.f, 260.f * Flying * DeltaSeconds)) * FMath::Exp(-2.4f * DeltaSeconds);
		// The box moves with the player: a leaf that leaves on one side comes back on the other.
		FVector Offset = Leaf.Place - Middle;
		Offset.X = FMath::Wrap(Offset.X, double(-Reach), double(Reach));
		Offset.Y = FMath::Wrap(Offset.Y, double(-Reach), double(Reach));
		Offset.Z = FMath::Wrap(Offset.Z, double(-0.4f * Reach), double(Reach));
		Leaf.Place = Middle + Offset;
		const float Beat = Time * Leaf.Turn + Index;
		Poses[Index] = FTransform(FRotator(FMath::Sin(Beat) * 45.f, Beat * 40.f, FMath::Cos(Beat * 1.3f) * 50.f),
			Leaf.Place + FVector(FMath::Sin(Beat), FMath::Cos(Beat * 0.8f), 0.f) * Leaf.Swing * (1.f - Flying), FVector(Leaf.Size));
	}
	Mesh->BatchUpdateInstancesTransforms(0, Poses, true, true, true);
}

void AFallingLeaves::Kick(const FVector& Place, const FVector& Along, int32 HowMany, float Speed)
{
	for (int32 Index = 0; Index < HowMany && Leaves.Num(); ++Index)
	{
		FLeaf& Leaf = Leaves[Next];
		Next = (Next + 1) % Leaves.Num();
		const FVector Out = FMath::VRandCone(FVector::UpVector, 1.1f);
		Leaf.Place = Place + FVector(Out.X, Out.Y, 0.f) * 45.f;
		Leaf.Thrown = Out * Speed * FMath::FRandRange(0.6f, 1.2f) + Along;
	}
}
