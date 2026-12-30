#include "Objects/Gas/GasRoomVolume.h"

AGasRoomVolume::AGasRoomVolume()
{
    bEnableOxygenSimulation = false;
    bEnableEmergencyResponse = false;
    bEnableRoomPropagation = false;
    bEnableTemperature = false;
    PrimaryActorTick.bStartWithTickEnabled = false;
}
