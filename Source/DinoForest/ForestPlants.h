#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ForestPlants.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/** Holds everything that grows. Art/scripts/build_level.py fills it; do not place plants in it by hand. */
UCLASS()
class DINOFOREST_API AForestPlants : public AActor
{
	GENERATED_BODY()

public:
	AForestPlants();

	/** Many small copies of one mesh. They are not drawn beyond CullDistance. bTouch: hands rest on them, nothing else stops. */
	UFUNCTION(BlueprintCallable, Category = "Forest")
	void AddCopies(UStaticMesh* Mesh, UMaterialInterface* Material, const TArray<FTransform>& Places, float CullDistance, bool bShadow, float WindDistance, bool bTouch);

	/** One large thing with its own level of detail. */
	UFUNCTION(BlueprintCallable, Category = "Forest")
	void AddSingle(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Place, bool bShadow, float WindDistance);

	/** What cannot be seen but stood on. bClimb: the player can run up it. */
	UFUNCTION(BlueprintCallable, Category = "Forest")
	void AddSolid(UStaticMesh* Mesh, const FTransform& Place, bool bClimb);

	/** The same for many copies. Without bStand one slides off its top, as from thin stems. */
	UFUNCTION(BlueprintCallable, Category = "Forest")
	void AddSolids(UStaticMesh* Mesh, const TArray<FTransform>& Places, bool bClimb, bool bStand);

private:
	template <class T> T* Add(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Place, bool bShadow, float WindDistance);
	static void MakeSolid(UStaticMeshComponent* Part, bool bClimb);
};
