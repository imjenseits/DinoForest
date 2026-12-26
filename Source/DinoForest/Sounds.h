#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundAttenuation.h"

/** How far a sound carries: at full strength up to Full, gone after Silent more. */
inline USoundAttenuation* MakeRange(UObject* Owner, float Full, float Silent)
{
	USoundAttenuation* Sound = NewObject<USoundAttenuation>(Owner);
	Sound->Attenuation.AttenuationShapeExtents = FVector(Full);
	Sound->Attenuation.FalloffDistance = Silent;
	return Sound;
}
