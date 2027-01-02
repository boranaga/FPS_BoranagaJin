#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "PowerSwitchInterface.generated.h"

UENUM(BlueprintType)
enum class EPowerSwitchState : uint8
{
	Off,
	On,
	/** Switched on or off, but it gets no power from its generator. */
	NoPower,
	Broken
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UPowerSwitchInterface : public UInterface
{
	GENERATED_BODY()
};

/** A machine that an APowerSwitchPanel turns on and off. */
class FPS_BORANAGAJIN_API IPowerSwitchInterface
{
	GENERATED_BODY()

public:
	virtual EPowerSwitchState GetPowerSwitchState() const = 0;
	virtual void SetSwitchedOn(bool bOn) = 0;
	/** Broadcast whenever GetPowerSwitchState may have changed, also after a save is loaded. */
	virtual FSimpleMulticastDelegate& OnPowerSwitchStateChanged() = 0;
};
