#include "Objects/CCTVMonitorSchedulerSubsystem.h"

#include "Algo/Count.h"
#include "CoreGlobals.h"
#include "Engine/World.h"
#include "Objects/CCTVMonitor.h"

bool UCCTVMonitorSchedulerSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

bool UCCTVMonitorSchedulerSubsystem::IsTickable() const
{
	return Super::IsTickable() && !Schedules.IsEmpty();
}

TStatId UCCTVMonitorSchedulerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCCTVMonitorSchedulerSubsystem, STATGROUP_Tickables);
}

void UCCTVMonitorSchedulerSubsystem::Deinitialize()
{
	Schedules.Reset();
	LastRefreshFrame = MAX_uint64;
	Super::Deinitialize();
}

void UCCTVMonitorSchedulerSubsystem::RegisterMonitor(ACCTVMonitor& Monitor, double Interval)
{
	for (FSchedule& Entry : Schedules)
	{
		if (Entry.Monitor.Get() == &Monitor)
		{
			Entry.Interval = Interval;
			return;
		}
	}
	Schedules.Add({&Monitor, Interval, {}});
}

void UCCTVMonitorSchedulerSubsystem::UnregisterMonitor(const ACCTVMonitor& Monitor)
{
	Schedules.RemoveAll([&Monitor](const FSchedule& Entry)
	{
		return !Entry.Monitor.IsValid() || Entry.Monitor.Get() == &Monitor;
	});
}

ACCTVMonitor* UCCTVMonitorSchedulerSubsystem::TakeNext(double Now, uint64 Frame)
{
	if (Frame == LastRefreshFrame)
	{
		return nullptr;
	}

	Schedules.RemoveAll([](const FSchedule& Entry) { return !Entry.Monitor.IsValid(); });
	const int32 Pending = Algo::CountIf(Schedules, [](const FSchedule& Entry) { return !Entry.Due.IsSet(); });
	int32 Index = 0;
	FSchedule* Next = nullptr;
	for (FSchedule& Entry : Schedules)
	{
		if (!Entry.Due.IsSet())
		{
			Entry.Due = Now + Entry.Interval * Index++ / Pending;
		}
		const double Due = Entry.Due.GetValue();
		if (Due > Now || (Next && Due >= Next->Due.GetValue()))
		{
			continue;
		}
		if (!Entry.Monitor->NeedsRefresh())
		{
			// Poll inactive screens at their own rate without spending a refresh slot.
			Entry.Due = Now + Entry.Interval;
			continue;
		}
		Next = &Entry;
	}
	if (!Next)
	{
		return nullptr;
	}

	// Skip missed intervals after a hitch. Do not keep array references across refresh.
	Next->Due = Now + Next->Interval;
	LastRefreshFrame = Frame;
	return Next->Monitor.Get();
}

void UCCTVMonitorSchedulerSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UWorld* World = GetWorld();
	if (World && World->HasBegunPlay())
	{
		if (ACCTVMonitor* Monitor = TakeNext(World->GetTimeSeconds(), GFrameCounter))
		{
			Monitor->RefreshScreen();
		}
	}
}
