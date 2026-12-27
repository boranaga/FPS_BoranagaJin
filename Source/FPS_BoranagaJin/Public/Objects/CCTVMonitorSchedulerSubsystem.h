#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CCTVMonitorSchedulerSubsystem.generated.h"

class ACCTVMonitor;

/** Dispatch at most one monitor refresh per gameplay world per engine frame. */
UCLASS()
class FPS_BORANAGAJIN_API UCCTVMonitorSchedulerSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	friend class ACCTVMonitor;
	friend class FCCTVMonitorSchedulerTest;

	void RegisterMonitor(ACCTVMonitor& Monitor, double Interval);
	void UnregisterMonitor(const ACCTVMonitor& Monitor);
	ACCTVMonitor* TakeNext(double Now, uint64 Frame);

	struct FSchedule
	{
		TWeakObjectPtr<ACCTVMonitor> Monitor;
		double Interval;
		TOptional<double> Due;
	};

	TArray<FSchedule> Schedules;
	uint64 LastRefreshFrame = MAX_uint64;
};
