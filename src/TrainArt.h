#pragma once
#include "Blokaroka.h"
#include "TrainFeed.h"
#include <memory>

namespace Train
{
// Coordinates in the artwork use 96-DPI pixels. The ride is clipped to
// the chosen work area before it is ever shown on the virtual desktop.
struct Route
{
    MonitorRect work{};
    double scale = 1;
    int width = 0, height = 0;
    int pitch = 190;
    BrickSize size;
    double seconds = 0;
};

Route Plan(const MonitorInfo &display, const Feed &feed);
void Paint(unsigned *pixels, const Route &route, const Feed &feed,
           double seconds);
enum class DockState
{
    Idle,
    Arrival,
    Calling,
    Loading,
    Ready,
    TooLarge
};
Route PlanDock(const MonitorInfo &display, bool signal);
void PaintDock(unsigned *pixels, const Route &route, DockState state,
               double seconds);

// These are ordinary linked bloks with no physics body until picked up.
// The same depth buffer that decides which face is visible also tells us
// which blok the player grabbed, including sloping edges and connectors.
class Cargo
{
  public:
    Cargo(unsigned *pixels, const Route &route, const Feed &feed);
    Blok *At(int x, int y, size_t &carIndex) const;
    std::vector<std::vector<std::unique_ptr<Blok>>> loads;

  private:
    Renderer target;
};
} // namespace Train
