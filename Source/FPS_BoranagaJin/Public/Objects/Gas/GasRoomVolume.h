#pragma once

#include "Objects/Room.h"
#include "GasRoomVolume.generated.h"

/** Compatibility class for existing gas-only Blueprint and level actors. */
UCLASS()
class FPS_BORANAGAJIN_API AGasRoomVolume : public ARoom
{
    GENERATED_BODY()
public:
    AGasRoomVolume();
};
