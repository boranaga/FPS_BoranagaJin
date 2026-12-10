#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SphericalScanSchedulerSubsystem.generated.h"

class ASphericalScanDetector;

/** Spreads synchronous detector queries across frames in a gameplay world. */
UCLASS()
class FPS_BORANAGAJIN_API USphericalScanSchedulerSubsystem : public UTickableWorldSubsystem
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
	friend class ASphericalScanDetector;

	void RegisterDetector(ASphericalScanDetector& Detector, double Interval);
	void UnregisterDetector(const ASphericalScanDetector& Detector);

	struct FDetectorSchedule
	{
		TWeakObjectPtr<ASphericalScanDetector> Detector;
		double Interval;
		TOptional<double> NextScanTime;
	};

	TArray<FDetectorSchedule> Schedules;
	uint64 LastScanFrame = MAX_uint64;
};
