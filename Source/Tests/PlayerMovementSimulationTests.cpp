// Standalone C++17 test; deliberately kept outside Unreal Source/.
#include "PlayerMovementSimulation.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

int main()
{
    using namespace PlayerMovementSimulation;
    int checks = 0;
    auto verify = [&](bool Condition) { assert(Condition); ++checks; };
    const double Target = static_cast<float>(1.0 / 60.0);
    verify(GetStepCount(static_cast<float>(1.0 / 30.0), Target, 8, true) == 2);
    verify(GetStepCount(static_cast<float>(1.0 / 60.0), Target, 8, true) == 1);
    verify(GetStepCount(static_cast<float>(1.0 / 120.0), Target, 8, true) == 1);
    verify(GetStepCount(static_cast<float>(1.0 / 240.0), Target, 8, true) == 1);
    verify(GetStepCount(0.2, Target, 8, true) == 8);
    verify(GetStepCount(0.2, Target, 8, false) == 1);
    verify(GetStepCount(0.2, Target, 1, true) == 1);
    verify(GetStepCount(0.0, Target, 8, true) == 1);
    verify(GetStepCount(-0.1, Target, 8, true) == 1);
    verify(GetStepCount(std::numeric_limits<double>::infinity(), Target, 8, true) == 1);
    verify(GetStepCount(0.1, std::numeric_limits<double>::quiet_NaN(), 8, true) == 1);
    verify(GetStepCount(0.1, 0.0, 8, true) == 1);
    verify(GetStepCount(0.1, Target, 0, true) == 1);
    verify(GetStepCount(1e300, Target, 8, true) == 8);
    std::mt19937 Random(20261203);
    std::uniform_real_distribution<double> Deltas(0.0001, 0.5);
    std::uniform_real_distribution<double> Targets(0.001, 0.1);
    std::uniform_real_distribution<double> ClockSpan(0.0, 2.0);
    std::uniform_int_distribution<int> Limits(1, 32);
    for (int i = 0; i < 10000; ++i)
    {
        const double dt = Deltas(Random), target = Targets(Random);
        const int limit = Limits(Random), n = GetStepCount(dt, target, limit, true);
        verify(n >= 1 && n <= limit);
        verify(n == limit || dt / n <= target * (1.0 + 1e-6));
        const float frameDelta = static_cast<float>(dt);
        const float stepDelta = frameDelta / n;
        double simulated = 0.0;
        for (int j = 0; j < n; ++j) simulated += stepDelta;
        verify(std::abs(simulated - frameDelta) <= 1e-7);
        const double start = 1000.0, end = start + ClockSpan(Random);
        double previous = start;
        for (int j = 0; j < n; ++j)
        {
            const double t = GetStepEndTime(start, end, j, n);
            assert(t >= previous && t <= end);
            previous = t;
        }
        verify(previous == end);
    }
    std::cout << "Passed " << checks << " checks (10,000 randomized partitions and 14 edge cases).\n";
}
