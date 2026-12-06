#pragma once

#include <cmath>

namespace PlayerMovementSimulation
{
    // Bound CPU work without silently dropping simulation time. Target step may be
    // exceeded on a hitch when the iteration budget is exhausted.
    inline int GetStepCount(double DeltaTime, double TargetStep, int MaxIterations, bool bEnabled)
    {
        if (!bEnabled || !std::isfinite(DeltaTime) || DeltaTime <= 0.0 ||
            !std::isfinite(TargetStep) || TargetStep <= 0.0 || MaxIterations <= 1) return 1;
        const double Ratio = DeltaTime / TargetStep - 1.e-6;
        if (Ratio <= 1.0) return 1;
        if (Ratio >= MaxIterations) return MaxIterations;
        return static_cast<int>(std::ceil(Ratio));
    }

    // Use world time for wall cooldowns, jump buffers and damage timers, even
    // when custom actor time dilation makes simulation dt differ from world dt.
    inline double GetStepEndTime(double Start, double End, int Index, int Count)
    {
        return Index + 1 == Count ? End : Start + (End - Start) * (Index + 1) / Count;
    }
}
