#include "TrainSignal.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace Train
{
constexpr ArrivalSignal::Time Minute = 60000;

void ArrivalSignal::Start(std::wstring path)
{
    file = std::move(path);
    if (!Available())
        return;

    enabled = true;
    std::ifstream input{std::filesystem::path(file)};
    bool on;
    Number visited, latest;
    if (input >> on >> visited >> latest && visited >= Unavailable &&
        latest >= visited && latest <= MaxNumber)
    {
        enabled = on;
        seen = visited;
        announced = latest;
    }
}

void ArrivalSignal::Save() const
{
    // A missing or unwritable profile should never prevent a train ride.
    std::filesystem::path path(file);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream(path) << enabled << ' ' << seen << ' ' << announced << '\n';
}

void ArrivalSignal::Toggle()
{
    if (!Available())
        return;
    enabled = !enabled;
    nextCheck = 0;
    Save();
}

bool ArrivalSignal::Observe(Number latest, Time now)
{
    if (!enabled || latest < 0 || latest > MaxNumber)
        return false;

    // A first launch establishes a silent baseline, even on an empty
    // train. Never interpret a gap in the numbering as a count of cars.
    if (seen == Unavailable)
    {
        seen = announced = latest;
        Save();
        return false;
    }
    if (latest <= announced)
    {
        // If all unseen cars were withdrawn, put the signal back down.
        // Published numbers are never reused, even after a withdrawal.
        if (latest <= seen && seen < announced)
        {
            seen = announced;
            Save();
        }
        return false;
    }
    announced = latest;
    Save();
    wave = now;
    if (now < nextBell)
        return false;
    nextBell = now + 15 * Minute;
    return true;
}

void ArrivalSignal::Visited(const Feed &feed)
{
    if (!enabled || feed.samples || feed.pending || feed.cars.empty())
        return;
    const Number last = feed.cars.back().number;
    if (last > 0 && last > seen)
    {
        seen = last;
        announced = std::max(announced, seen);
        Save();
    }
}

int ArrivalSignal::Frame(Time now) const
{
    if (!enabled || announced <= seen)
        return -1;
    return wave ? int(std::min<Time>((now - wave) / FrameMs, Still)) : Still;
}

bool ArrivalSignal::Poll(Time now)
{
    if (!enabled || now < nextCheck)
        return false;
    try
    {
        if (!check.valid())
        {
            // Recheck the actual end while the lamp is lit so withdrawals
            // are noticed too. No worker touches the signal or the bloks.
            check = std::async(std::launch::async, LatestCar,
                               announced > seen ? 0 : seen);
            checkStarted = now;
            return false;
        }
        if (check.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready)
            return false;
        const auto latest = check.get();
        // The PC may have slept or the signal may have been hidden.
        // Recheck instead of ringing for a stale snapshot.
        if (now - checkStarted >= Minute)
            return false;
        if (latest != Unavailable)
        {
            nextCheck = now + Minute;
            return Observe(latest, now);
        }
    }
    catch (const std::exception &)
    {
        // Network and worker failures never substitute sample cars.
    }
    nextCheck = now + 5 * Minute;
    return false;
}

void ArrivalSignal::Stop()
{
    if (check.valid())
        check.wait();
}
} // namespace Train
