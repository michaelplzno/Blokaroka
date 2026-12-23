#pragma once

#include "TrainFeed.h"
#include <future>

namespace Train
{
// Keep the bell independent of a visit. It never owns a window, takes
// input, starts a ride, or puts the desktop into the active render loop.
class ArrivalSignal
{
  public:
    using Time = std::uint64_t; // monotonic milliseconds
    void Start(std::wstring file);
    bool Available() const
    {
        return !file.empty();
    }
    bool Enabled() const
    {
        return enabled;
    }
    void Toggle();
    bool Poll(Time now);
    void Stop();

    // Only a successful public visit can acknowledge an arrival. Observe
    // returns true exactly when the toy bell should sound.
    bool Observe(Number latest, Time now);
    void Visited(const Feed &feed);

    // Negative is idle. The last frame stays painted without a timer.
    static constexpr int FrameMs = 50;
    static constexpr int Still = 2000 / FrameMs;
    int Frame(Time now) const;

  private:
    void Save() const;
    std::wstring file;
    bool enabled = false;
    Number seen = Unavailable;
    Number announced = Unavailable;
    Time wave = 0, nextBell = 0, nextCheck = 0, checkStarted = 0;
    std::future<Number> check;
};
} // namespace Train
