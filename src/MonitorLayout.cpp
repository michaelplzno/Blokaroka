#include "MonitorLayout.h"

#include <algorithm>

namespace
{

/*
 * Subtract the covered [coverFrom, coverTo) intervals from
 * [from, to) and append each remaining run to `out`.
 */
void AppendUncovered(std::vector<std::pair<int, int>> &covered, int from,
                     int to, std::vector<std::pair<int, int>> &out)
{
    std::sort(covered.begin(), covered.end());

    int cursor = from;
    for (size_t i = 0; i < covered.size(); i++)
    {
        int coverFrom = std::max(covered[i].first, from);
        int coverTo = std::min(covered[i].second, to);
        if (coverFrom >= coverTo)
        {
            continue;
        }
        if (coverFrom > cursor)
        {
            out.push_back(std::make_pair(cursor, coverFrom));
        }
        cursor = std::max(cursor, coverTo);
    }
    if (cursor < to)
    {
        out.push_back(std::make_pair(cursor, to));
    }
}

} // namespace

void MonitorLayout::SetMonitors(const std::vector<MonitorInfo> &monitors)
{
    m_monitors = monitors;
    m_left = m_top = 0;
    m_width = m_height = 0;

    if (m_monitors.empty())
    {
        return;
    }

    int left = m_monitors[0].bounds.left;
    int top = m_monitors[0].bounds.top;
    int right = m_monitors[0].bounds.right;
    int bottom = m_monitors[0].bounds.bottom;

    for (size_t i = 1; i < m_monitors.size(); i++)
    {
        left = std::min(left, m_monitors[i].bounds.left);
        top = std::min(top, m_monitors[i].bounds.top);
        right = std::max(right, m_monitors[i].bounds.right);
        bottom = std::max(bottom, m_monitors[i].bounds.bottom);
    }

    m_left = left;
    m_top = top;
    m_width = right - left;
    m_height = bottom - top;
}

int MonitorLayout::PrimaryIndex() const
{
    for (size_t i = 0; i < m_monitors.size(); i++)
    {
        if (m_monitors[i].primary)
        {
            return (int)i;
        }
    }
    return m_monitors.empty() ? -1 : 0;
}

LayoutPoint MonitorLayout::ScreenToVirtual(int screenX, int screenY) const
{
    LayoutPoint point;
    point.x = screenX - m_left;
    point.y = screenY - m_top;
    return point;
}

LayoutPoint MonitorLayout::VirtualToScreen(int virtualX, int virtualY) const
{
    LayoutPoint point;
    point.x = virtualX + m_left;
    point.y = virtualY + m_top;
    return point;
}

int MonitorLayout::MonitorIndexAtScreen(int screenX, int screenY) const
{
    for (size_t i = 0; i < m_monitors.size(); i++)
    {
        if (m_monitors[i].bounds.Contains(screenX, screenY))
        {
            return (int)i;
        }
    }
    return -1;
}

int MonitorLayout::MonitorIndexAtVirtual(int virtualX, int virtualY) const
{
    LayoutPoint screen = VirtualToScreen(virtualX, virtualY);
    return MonitorIndexAtScreen(screen.x, screen.y);
}

MonitorRect MonitorLayout::VirtualRect(int index) const
{
    MonitorRect rect = m_monitors[index].bounds;
    rect.left -= m_left;
    rect.right -= m_left;
    rect.top -= m_top;
    rect.bottom -= m_top;
    return rect;
}

MonitorRect MonitorLayout::PrimaryVirtualRect() const
{
    int index = PrimaryIndex();
    if (index < 0)
    {
        MonitorRect empty = {0, 0, m_width, m_height};
        return empty;
    }
    return VirtualRect(index);
}

std::vector<WallSegment> MonitorLayout::ExteriorWalls() const
{
    std::vector<WallSegment> walls;

    for (size_t i = 0; i < m_monitors.size(); i++)
    {
        const MonitorInfo &monitor = m_monitors[i];
        const MonitorRect &b = monitor.bounds;
        const MonitorRect &w = monitor.work;

        // A side is pulled in to the work-area edge when a taskbar (or
        // appbar) occupies the strip between work edge and bounds edge.
        struct Edge
        {
            bool horizontal;
            int fixed; // screen coordinate, work-area adjusted
            int from;  // screen coordinate along the edge
            int to;
            int outward; // -1 or +1 along the fixed axis
            int side;    // 0 top, 1 bottom, 2 left, 3 right
        };
        Edge edges[4];
        edges[0].horizontal = true;
        edges[0].fixed = (w.top > b.top && w.top < b.bottom) ? w.top : b.top;
        edges[0].from = b.left;
        edges[0].to = b.right;
        edges[0].outward = -1;
        edges[0].side = 0;

        edges[1].horizontal = true;
        edges[1].fixed =
            (w.bottom < b.bottom && w.bottom > b.top) ? w.bottom : b.bottom;
        edges[1].from = b.left;
        edges[1].to = b.right;
        edges[1].outward = 1;
        edges[1].side = 1;

        edges[2].horizontal = false;
        edges[2].fixed =
            (w.left > b.left && w.left < b.right) ? w.left : b.left;
        edges[2].from = b.top;
        edges[2].to = b.bottom;
        edges[2].outward = -1;
        edges[2].side = 2;

        edges[3].horizontal = false;
        edges[3].fixed =
            (w.right < b.right && w.right > b.left) ? w.right : b.right;
        edges[3].from = b.top;
        edges[3].to = b.bottom;
        edges[3].outward = 1;
        edges[3].side = 3;

        for (int e = 0; e < 4; e++)
        {
            // Parts of this edge touched by a neighbouring monitor are
            // interior: bloks must be able to cross there.
            std::vector<std::pair<int, int>> covered;
            for (size_t j = 0; j < m_monitors.size(); j++)
            {
                if (j == i)
                {
                    continue;
                }
                const MonitorRect &other = m_monitors[j].bounds;
                if (edges[e].side == 3 && other.left == b.right)
                {
                    covered.push_back(
                        std::make_pair(std::max(other.top, b.top),
                                       std::min(other.bottom, b.bottom)));
                }
                else if (edges[e].side == 2 && other.right == b.left)
                {
                    covered.push_back(
                        std::make_pair(std::max(other.top, b.top),
                                       std::min(other.bottom, b.bottom)));
                }
                else if (edges[e].side == 1 && other.top == b.bottom)
                {
                    covered.push_back(
                        std::make_pair(std::max(other.left, b.left),
                                       std::min(other.right, b.right)));
                }
                else if (edges[e].side == 0 && other.bottom == b.top)
                {
                    covered.push_back(
                        std::make_pair(std::max(other.left, b.left),
                                       std::min(other.right, b.right)));
                }
            }

            std::vector<std::pair<int, int>> runs;
            AppendUncovered(covered, edges[e].from, edges[e].to, runs);

            for (size_t r = 0; r < runs.size(); r++)
            {
                WallSegment wall;
                wall.horizontal = edges[e].horizontal;
                wall.monitorIndex = (int)i;
                wall.outward = edges[e].outward;
                if (edges[e].horizontal)
                {
                    wall.fixed = edges[e].fixed - m_top;
                    wall.from = runs[r].first - m_left;
                    wall.to = runs[r].second - m_left;
                }
                else
                {
                    wall.fixed = edges[e].fixed - m_left;
                    wall.from = runs[r].first - m_top;
                    wall.to = runs[r].second - m_top;
                }
                if (wall.to > wall.from)
                {
                    walls.push_back(wall);
                }
            }
        }
    }

    return walls;
}

// Find the shortest move that fits a brick in a remaining work area. This
// also handles gaps in L-shaped layouts and displays left of the primary.
LayoutPoint MonitorLayout::NearestPlacement(LayoutPoint at, int width,
                                            int height) const
{
    LayoutPoint best = at;
    double bestDistance = -1;
    for (const MonitorInfo &monitor : m_monitors)
    {
        const auto &work = monitor.work;
        int left = work.left - m_left;
        int top = work.top - m_top;
        int right = std::max(left, work.right - m_left - width);
        int bottom = std::max(top, work.bottom - m_top - height);
        LayoutPoint candidate{std::max(left, std::min(at.x, right)),
                              std::max(top, std::min(at.y, bottom))};
        double dx = double(candidate.x) - at.x;
        double dy = double(candidate.y) - at.y;
        double distance = dx * dx + dy * dy;
        if (bestDistance < 0 || distance < bestDistance)
        {
            bestDistance = distance;
            best = candidate;
        }
    }
    return best;
}
