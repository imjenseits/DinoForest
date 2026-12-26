#include "ForestPlants.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FeatheredDinosaur.h"

AForestPlants::AForestPlants()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

template <class T>
T* AForestPlants::Add(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Place, bool bShadow, float WindDistance)
{
	T* Part = NewObject<T>(this, NAME_None, RF_Transactional);
	Part->SetMobility(EComponentMobility::Static);
	Part->SetupAttachment(RootComponent);
	Part->SetRelativeTransform(Place);
	Part->SetStaticMesh(Mesh);
	if (Material)
	{
		Part->SetMaterial(0, Material);
	}
	Part->SetCastShadow(bShadow);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt(WindDistance));
	Part->SetCanEverAffectNavigation(false);
	AddInstanceComponent(Part);
	Part->RegisterComponent();
	return Part;
}

void AForestPlants::AddCopies(UStaticMesh* Mesh, UMaterialInterface* Material, const TArray<FTransform>& Places, float CullDistance, bool bShadow, float WindDistance, bool bTouch)
{
	UHierarchicalInstancedStaticMeshComponent* Part = Add<UHierarchicalInstancedStaticMeshComponent>(Mesh, Material, FTransform::Identity, bShadow, WindDistance);
	Part->SetCullDistances(FMath::RoundToInt(CullDistance * 0.8f), FMath::RoundToInt(CullDistance));
	if (bTouch)
	{
		Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Part->SetCollisionResponseToAllChannels(ECR_Ignore);
		Part->SetCollisionResponseToChannel(FArms::Touch, ECR_Block);
	}
	// Thousands of leaves on the ground would fill the atlas in which Lumen keeps the surfaces that throw light back.
	Part->SetAffectDynamicIndirectLighting(Mesh->GetBounds().SphereRadius > 260.f);
	Part->AddInstances(Places, false);
}

void AForestPlants::AddSingle(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Place, bool bShadow, float WindDistance)
{
	Add<UStaticMeshComponent>(Mesh, Material, Place, bShadow, WindDistance);
}

void AForestPlants::MakeSolid(UStaticMeshComponent* Part, bool bClimb)
{
	Part->SetVisibility(false);
	Part->SetHiddenInGame(true);
	Part->SetCollisionProfileName(TEXT("BlockAll"));
	if (bClimb)
	{
		Part->ComponentTags.Add(AFeatheredDinosaur::ClimbTag);
	}
}

void AForestPlants::AddSolid(UStaticMesh* Mesh, const FTransform& Place, bool bClimb)
{
	MakeSolid(Add<UStaticMeshComponent>(Mesh, nullptr, Place, false, 0.f), bClimb);
}

void AForestPlants::AddSolids(UStaticMesh* Mesh, const TArray<FTransform>& Places, bool bClimb, bool bStand)
{
	UInstancedStaticMeshComponent* Part = Add<UInstancedStaticMeshComponent>(Mesh, nullptr, FTransform::Identity, false, 0.f);
	MakeSolid(Part, bClimb);
	if (!bStand)
	{
		Part->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
	}
	Part->AddInstances(Places, false);
}
