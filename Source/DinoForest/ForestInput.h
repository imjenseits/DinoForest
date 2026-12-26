#pragma once

#include "CoreMinimal.h"
#include "ForestInput.generated.h"

class UInputAction;
class UInputMappingContext;

/** Keys, mouse and gamepad for moving, looking and jumping. The class default object is the only one: UForestInput::Get(). */
UCLASS()
class DINOFOREST_API UForestInput : public UObject
{
	GENERATED_BODY()

public:
	UForestInput();
	static const UForestInput& Get() { return *GetDefault<UForestInput>(); }

	UPROPERTY() TObjectPtr<UInputAction> Move;
	UPROPERTY() TObjectPtr<UInputAction> Stick;
	UPROPERTY() TObjectPtr<UInputAction> Mouse;
	UPROPERTY() TObjectPtr<UInputAction> Jump;
	UPROPERTY() TObjectPtr<UInputMappingContext> Keys;
};
