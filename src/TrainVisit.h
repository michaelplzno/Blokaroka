#pragma once

#include "Blokaroka.h"
#include "TrainArt.h"
#include "TrainSignal.h"
#include <future>

namespace Train
{
class Visit
{
  public:
    ArrivalSignal arrivals;
    bool Active() const
    {
        return waiting || train.window;
    }
    bool Loading() const
    {
        return waiting;
    }
    bool HasEarlier() const
    {
        return first > 1;
    }
    const wchar_t *Status() const
    {
        return status;
    }
    void Call(const MonitorInfo &monitor, Number start = 0,
              bool earlier = false);
    void Tick(const MonitorLayout &layout, ULONGLONG now);
    void Dismiss();
    void Shutdown();

    // Playback is independent of transport. Only the cargo window receives
    // input. Its fully transparent pixels pass through to the desktop.
    void Begin(Feed cars, const MonitorInfo &monitor, ULONGLONG now);
    void Grab(HWND window, POINT client);
    void ResolvePickup(bool placed);
    void ClickSignal(HWND window, bool hide);
    void StartDrag(LayoutPoint grip);
    void Drop(POINT screen);

  private:
    enum class Role
    {
        Train,
        Cargo,
        Dock
    };
    struct Surface
    {
        HWND window = nullptr;
        Image bitmap{};
        bool Create(Role role, const Route &route);
        bool Present(const Route &route, int origin);
        void Close();
    };
    Surface train, cargo, dock;
    Route dockRoute;
    DockState dockState = DockState::Idle;
    ULONGLONG dockFrame = 0;
    int signalFrame = -1;
    bool outbound = false;
    size_t pickupIndex = 0;
    std::vector<Piece> pickupPieces;
    bool pickupIsPractice = false;
    bool dockHidden = false;
    LayoutPoint grip{};
    bool moved = false;
    bool shareArmed = false;
    void Park(const MonitorLayout &layout, ULONGLONG now);
    bool OverWagon(POINT screen) const;
    std::unique_ptr<Cargo> builds;
    std::future<Feed> download;
    bool waiting = false;
    bool cargoChanged = true;
    Number first = 0;
    LayoutPoint target{};
    Route route;
    Feed feed;
    ULONGLONG started = 0, lastFrame = 0;
    int sourceX = 0;
    const wchar_t *status = nullptr;

    bool Prepare(const MonitorInfo &monitor);
    Feed Receive();
};

extern Visit Express;
} // namespace Train
