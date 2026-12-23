/**
 * @file MonitorLayout.h
 * @brief Monitor enumeration math: virtual screen bounds, DPI, walls.
 *
 * This header is deliberately free of Win32 types so the layout math can
 * be unit tested on any platform. Renderer fills a MonitorLayout from
 * EnumDisplayMonitors / GetMonitorInfo / GetDpiForMonitor, then uses it
 * to create one layered window per monitor.
 *
 * Coordinate spaces:
 * - "Screen" coordinates are physical pixels in the Windows virtual
 *   screen (what GetPhysicalCursorPos and MSLLHOOKSTRUCT report to a
 *   per-monitor DPI aware process). The primary monitor's top-left is
 *   usually (0,0); monitors to its left or above have negative
 *   coordinates, and monitors may be arranged in any neighbour layout.
 * - "Virtual" coordinates are screen coordinates shifted by the union
 *   origin, so (0,0) is the top-left of the bounding box of all
 *   monitors. Blok and physics positions live in virtual coordinates,
 *   exactly as they previously lived in screen coordinates when the
 *   origin happened to be (0,0).
 */

#ifndef __MONITOR_LAYOUT_H__
#define __MONITOR_LAYOUT_H__

#include <vector>

struct LayoutPoint
{
    int x;
    int y;
};

/* Win32 RECT semantics: right and bottom are exclusive. */
struct MonitorRect
{
    int left;
    int top;
    int right;
    int bottom;

    int Width() const
    {
        return right - left;
    }
    int Height() const
    {
        return bottom - top;
    }
    bool Contains(int x, int y) const
    {
        return x >= left && x < right && y >= top && y < bottom;
    }
    bool operator==(const MonitorRect &other) const
    {
        return left == other.left && top == other.top && right == other.right &&
               bottom == other.bottom;
    }
};

struct MonitorInfo
{
    MonitorRect bounds; // full monitor, screen coordinates
    MonitorRect work;   // bounds minus taskbar/appbars, screen coords
    int dpiX;           // physical pixels per inch (96 = 100% scaling)
    int dpiY;
    bool primary;

    MonitorInfo() : dpiX(96), dpiY(96), primary(false)
    {
        bounds.left = bounds.top = bounds.right = bounds.bottom = 0;
        work = bounds;
    }

    /* DPI relative to the 96 DPI reference (100% scaling). */
    double ScaleX() const
    {
        return dpiX / 96.0;
    }
    double ScaleY() const
    {
        return dpiY / 96.0;
    }
    bool operator==(const MonitorInfo &other) const
    {
        return bounds == other.bounds && work == other.work &&
               dpiX == other.dpiX && dpiY == other.dpiY &&
               primary == other.primary;
    }
};

/*
 * One straight run of physics wall along the outside of the monitor
 * union. Coordinates are virtual. For a horizontal wall, `fixed` is
 * the y coordinate and from/to are the x range; for a vertical wall,
 * `fixed` is the x coordinate and from/to are the y range.
 * Endpoints follow the work area so bricks rest on the taskbar and can
 * move freely between adjacent work areas.
 */
struct WallSegment
{
    bool horizontal;
    int fixed;
    int from;
    int to;
};

// Dimensions of the rectangular brick face in physical pixels. The original
// artwork was designed for the Windows reference scale of 96 DPI.
struct BrickSize
{
    static constexpr int baseWidth = 15;
    static constexpr int baseHeight = 18;
    int width = baseWidth;
    int height = baseHeight;

    static BrickSize ForDisplay(const MonitorInfo &monitor)
    {
        return {(baseWidth * monitor.dpiX + 48) / 96,
                (baseHeight * monitor.dpiY + 48) / 96};
    }

    bool operator==(BrickSize other) const
    {
        return width == other.width && height == other.height;
    }
};

class MonitorLayout
{
  public:
    void SetMonitors(const std::vector<MonitorInfo> &monitors);

    bool Empty() const
    {
        return m_monitors.empty();
    }
    int MonitorCount() const
    {
        return (int)m_monitors.size();
    }
    const MonitorInfo &Monitor(int index) const
    {
        return m_monitors[index];
    }
    int PrimaryIndex() const;

    /* Union origin and size, in screen coordinates. */
    int VirtualLeft() const
    {
        return m_left;
    }
    int VirtualTop() const
    {
        return m_top;
    }
    int VirtualWidth() const
    {
        return m_width;
    }
    int VirtualHeight() const
    {
        return m_height;
    }

    LayoutPoint ScreenToVirtual(int screenX, int screenY) const;
    LayoutPoint VirtualToScreen(int virtualX, int virtualY) const;

    /* Monitor whose bounds contain the point, or -1 for a gap. */
    int MonitorIndexAtScreen(int screenX, int screenY) const;
    int MonitorIndexAtVirtual(int virtualX, int virtualY) const;

    /* Monitor bounds shifted into virtual coordinates. */
    MonitorRect VirtualRect(int index) const;
    MonitorRect PrimaryVirtualRect() const;
    BrickSize BrickSizeAt(LayoutPoint point, BrickSize fallback = {}) const;
    bool ContainsWorkArea(MonitorRect rect) const;
    LayoutPoint FitConstruction(const std::vector<MonitorRect> &faces) const;
    LayoutPoint NearestPlacement(LayoutPoint at, int width, int height) const;

    /* Outside boundary of the monitor union, as wall segments. */
    std::vector<WallSegment> ExteriorWalls() const;

    bool operator==(const MonitorLayout &other) const
    {
        return m_monitors == other.m_monitors;
    }

  private:
    std::vector<MonitorInfo> m_monitors;
    int m_left = 0;
    int m_top = 0;
    int m_width = 0;
    int m_height = 0;
};

#endif // __MONITOR_LAYOUT_H__
