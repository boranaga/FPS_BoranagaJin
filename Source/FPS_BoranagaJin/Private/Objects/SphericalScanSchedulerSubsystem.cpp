#include "Objects/SphericalScanSchedulerSubsystem.h"

#include "Algo/Count.h"
#include "CoreGlobals.h"
#include "Engine/World.h"
#include "Objects/SphericalScanDetector.h"

bool USphericalScanSchedulerSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

bool USphericalScanSchedulerSubsystem::IsTickable() const
{
	return Super::IsTickable() && !Schedules.IsEmpty();
}

TStatId USphericalScanSchedulerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USphericalScanSchedulerSubsystem, STATGROUP_Tickables);
}

void USphericalScanSchedulerSubsystem::Deinitialize()
{
	Schedules.Reset();
	LastScanFrame = MAX_uint64;
	Super::Deinitialize();
}

void USphericalScanSchedulerSubsystem::RegisterDetector(ASphericalScanDetector& Detector, double Interval)
{
	for (FDetectorSchedule& Schedule : Schedules)
	{
		if (Schedule.Detector.Get() == &Detector)
		{
			Schedule.Interval = Interval;
			return;
		}
	}
	Schedules.Add({&Detector, Interval, {}});
}

void USphericalScanSchedulerSubsystem::UnregisterDetector(const ASphericalScanDetector& Detector)
{
	Schedules.RemoveAll([&Detector](const FDetectorSchedule& Schedule)
	{
		return !Schedule.Detector.IsValid() || Schedule.Detector.Get() == &Detector;
	});
}

void USphericalScanSchedulerSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay() || LastScanFrame == GFrameCounter)
	{
		return;
	}

	Schedules.RemoveAll([](const FDetectorSchedule& Schedule)
	{
		return !Schedule.Detector.IsValid();
	});
	const int32 PendingCount = Algo::CountIf(Schedules, [](const FDetectorSchedule& Schedule)
	{
		return !Schedule.NextScanTime.IsSet();
	});

	const double Now = World->GetTimeSeconds();
	int32 PendingIndex = 0;
	FDetectorSchedule* Next = nullptr;
	for (FDetectorSchedule& Schedule : Schedules)
	{
		if (!Schedule.NextScanTime.IsSet())
		{
			// Distribute newly registered detectors across their first scan intervals.
			const double Phase = static_cast<double>(PendingIndex++) / PendingCount;
			Schedule.NextScanTime = Now + Phase * Schedule.Interval;
		}

		const double DueTime = Schedule.NextScanTime.GetValue();
		if (DueTime <= Now && (!Next || DueTime < Next->NextScanTime.GetValue()))
		{
			Next = &Schedule;
		}
	}

	if (Next)
	{
		ASphericalScanDetector* Detector = Next->Detector.Get();
		// Advance before broadcasting. Scan callbacks can change the registry.
		if (Detector->bContinuousScan)
		{
			Next->NextScanTime = Now + Next->Interval;
		}
		else
		{
			Schedules.RemoveAt(Next - Schedules.GetData());
		}
		LastScanFrame = GFrameCounter;
		Detector->Scan();
	}
}
