// Standalone tests for MonitorLayout (no Win32 needed).
// Build: g++ -std=c++17 -I src tests/monitor_layout_test.cpp
//        src/MonitorLayout.cpp -o /tmp/monitor_layout_test
#include "../src/MonitorLayout.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                            \
    do                                                                         \
    {                                                                          \
        g_checks++;                                                            \
        if (!(cond))                                                           \
        {                                                                      \
            g_failures++;                                                      \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
        }                                                                      \
    } while (0)

static MonitorInfo MakeMonitor(int left, int top, int right, int bottom,
                               int dpi, bool primary)
{
    MonitorInfo m;
    m.bounds.left = left;
    m.bounds.top = top;
    m.bounds.right = right;
    m.bounds.bottom = bottom;
    m.work = m.bounds;
    m.dpiX = dpi;
    m.dpiY = dpi;
    m.primary = primary;
    return m;
}

static bool HasWall(const std::vector<WallSegment> &walls, bool horizontal,
                    int fixed, int from, int to)
{
    for (size_t i = 0; i < walls.size(); i++)
    {
        if (walls[i].horizontal == horizontal && walls[i].fixed == fixed &&
            walls[i].from == from && walls[i].to == to)
        {
            return true;
        }
    }
    return false;
}

static void TestSingleMonitorWithTaskbar()
{
    MonitorInfo m = MakeMonitor(0, 0, 1920, 1080, 96, true);
    m.work.bottom = 1040; // 40 px taskbar at the bottom
    MonitorLayout layout;
    layout.SetMonitors(std::vector<MonitorInfo>(1, m));

    CHECK(layout.VirtualLeft() == 0);
    CHECK(layout.VirtualTop() == 0);
    CHECK(layout.VirtualWidth() == 1920);
    CHECK(layout.VirtualHeight() == 1080);
    CHECK(layout.PrimaryIndex() == 0);

    LayoutPoint v = layout.ScreenToVirtual(500, 600);
    CHECK(v.x == 500 && v.y == 600);

    std::vector<WallSegment> walls = layout.ExteriorWalls();
    CHECK(walls.size() == 4);
    CHECK(HasWall(walls, true, 0, 0, 1920));       // top
    CHECK(HasWall(walls, true, 1040, 0, 1920));    // bottom rests on taskbar
    CHECK(HasWall(walls, false, 0, 0, 1040));      // left
    CHECK(HasWall(walls, false, 1920, 0, 1040));   // right
}

static void TestSideBySideDifferentDpi()
{
    // Primary 2560x1440 at 150% (144 dpi), secondary 1920x1080 at 100%
    // physically adjacent to its right.
    MonitorLayout layout;
    layout.SetMonitors(std::vector<MonitorInfo>{
        MakeMonitor(0, 0, 2560, 1440, 144, true),
        MakeMonitor(2560, 0, 4480, 1080, 96, false)});

    CHECK(layout.VirtualWidth() == 4480);
    CHECK(layout.VirtualHeight() == 1440);
    CHECK(layout.MonitorIndexAtScreen(3000, 100) == 1);
    CHECK(layout.MonitorIndexAtScreen(100, 100) == 0);
    CHECK(std::fabs(layout.Monitor(0).ScaleX() - 1.5) < 1e-9);
    CHECK(std::fabs(layout.Monitor(1).ScaleX() - 1.0) < 1e-9);

    LayoutPoint v = layout.ScreenToVirtual(3000, 100);
    CHECK(v.x == 3000 && v.y == 100);
    LayoutPoint s = layout.VirtualToScreen(v.x, v.y);
    CHECK(s.x == 3000 && s.y == 100);

    std::vector<WallSegment> walls = layout.ExteriorWalls();
    // 7 walls: the shared edge (y 0..1080 at x=2560) must be open so
    // bloks can cross; only the exposed part of it is walled.
    CHECK(walls.size() == 7);
    CHECK(HasWall(walls, false, 2560, 1080, 1440));
    CHECK(!HasWall(walls, false, 2560, 0, 1080));
    CHECK(HasWall(walls, true, 0, 0, 2560));
    CHECK(HasWall(walls, true, 0, 2560, 4480));
    CHECK(HasWall(walls, true, 1080, 2560, 4480));
    CHECK(HasWall(walls, false, 4480, 0, 1080));
}

static void TestNegativeOriginLShaped()
{
    // Secondary left of the primary, third above the primary: the
    // virtual origin is negative and the union is L shaped.
    MonitorLayout layout;
    layout.SetMonitors(std::vector<MonitorInfo>{
        MakeMonitor(0, 0, 1920, 1080, 96, true),
        MakeMonitor(-1920, 0, 0, 1080, 120, false),
        MakeMonitor(0, -1080, 1920, 0, 192, false)});

    CHECK(layout.VirtualLeft() == -1920);
    CHECK(layout.VirtualTop() == -1080);
    CHECK(layout.VirtualWidth() == 3840);
    CHECK(layout.VirtualHeight() == 2160);

    LayoutPoint v = layout.ScreenToVirtual(-1920, -1080);
    CHECK(v.x == 0 && v.y == 0);
    LayoutPoint s = layout.VirtualToScreen(3839, 2159);
    CHECK(s.x == 1919 && s.y == 1079);

    CHECK(layout.MonitorIndexAtScreen(-100, 100) == 1);  // left monitor
    CHECK(layout.MonitorIndexAtScreen(100, -100) == 2);  // top monitor
    CHECK(layout.MonitorIndexAtScreen(-100, -100) == -1); // the notch gap
    CHECK(layout.MonitorIndexAtVirtual(0, 0) == -1);     // notch corner
    CHECK(layout.MonitorIndexAtVirtual(0, 1080) == 1);   // left monitor

    // Notch edges are exterior walls (bloks cannot enter the gap).
    std::vector<WallSegment> walls = layout.ExteriorWalls();
    CHECK(HasWall(walls, true, 1080, 0, 1920));    // top of left monitor
    CHECK(HasWall(walls, false, 1920, 0, 1080));   // left of top monitor
    // Shared edges are open: left|primary seam and primary|top seam.
    CHECK(!HasWall(walls, false, 1920, 1080, 2160));
    CHECK(!HasWall(walls, true, 1080, 1920, 3840));
}

static void TestStackedOffsetMonitors()
{
    // Second monitor below the first, shifted right by half its width.
    MonitorLayout layout;
    layout.SetMonitors(std::vector<MonitorInfo>{
        MakeMonitor(0, 0, 1920, 1080, 96, true),
        MakeMonitor(960, 1080, 2880, 2160, 192, false)});

    CHECK(layout.VirtualWidth() == 2880);
    CHECK(layout.VirtualHeight() == 2160);

    std::vector<WallSegment> walls = layout.ExteriorWalls();
    // Exposed part of the primary bottom edge.
    CHECK(HasWall(walls, true, 1080, 0, 960));
    // Exposed part of the lower monitor top edge.
    CHECK(HasWall(walls, true, 1080, 1920, 2880));
    // The overlapping seam x 960..1920 at y=1080 stays open.
    CHECK(!HasWall(walls, true, 1080, 960, 1920));
}

static void TestLayoutChangeDetection()
{
    MonitorLayout a;
    a.SetMonitors(std::vector<MonitorInfo>{
        MakeMonitor(0, 0, 1920, 1080, 96, true)});

    MonitorLayout b;
    b.SetMonitors(std::vector<MonitorInfo>{
        MakeMonitor(0, 0, 1920, 1080, 96, true)});
    CHECK(a == b);

    // Same rect, different DPI: layout must be considered changed so
    // windows/DIBs get rebuilt.
    MonitorLayout c;
    c.SetMonitors(std::vector<MonitorInfo>{
        MakeMonitor(0, 0, 1920, 1080, 144, true)});
    CHECK(!(a == c));
}

static void TestSteppedWorkArea()
{
    auto left = MakeMonitor(-500, -100, 0, 700, 144, false);
    auto middle = MakeMonitor(0, 0, 500, 600, 192, true);
    middle.work.bottom = 560;
    MonitorLayout layout;
    layout.SetMonitors({left, middle});

    // Virtual x=500 is the seam. Virtual y=660 is only the middle floor.
    CHECK(layout.ContainsWorkArea({485, 639, 515, 657}));
    CHECK(!layout.ContainsWorkArea({485, 650, 515, 668}));
    auto shift = layout.FitConstruction({{445, 672, 475, 708}, {500, 648, 530, 684}});
    CHECK(shift.x == 0 && shift.y == -24);
}

int main()
{
    TestSingleMonitorWithTaskbar();
    TestSideBySideDifferentDpi();
    TestNegativeOriginLShaped();
    TestStackedOffsetMonitors();
    TestLayoutChangeDetection();
    TestSteppedWorkArea();

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
