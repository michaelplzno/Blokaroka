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
        const MonitorRect &work = m_monitors[i].work;

        // Remove only the part shared by two usable work areas. Where one
        // taskbar starts higher, the exposed step still needs a wall.
        auto addEdge = [&](bool horizontal, int fixed, int from, int to,
                           int MonitorRect::*neighbourEdge) {
            std::vector<std::pair<int, int>> covered;
            for (size_t j = 0; j < m_monitors.size(); ++j)
            {
                const MonitorRect &other = m_monitors[j].work;
                if (j != i && other.*neighbourEdge == fixed)
                {
                    if (horizontal)
                        covered.emplace_back(other.left, other.right);
                    else
                        covered.emplace_back(other.top, other.bottom);
                }
            }

            std::vector<std::pair<int, int>> runs;
            AppendUncovered(covered, from, to, runs);
            int origin = horizontal ? m_left : m_top;
            for (const auto &run : runs)
            {
                walls.push_back({horizontal, fixed - (horizontal ? m_top : m_left),
                                 run.first - origin, run.second - origin});
            }
        };

        addEdge(true, work.top, work.left, work.right, &MonitorRect::bottom);
        addEdge(true, work.bottom, work.left, work.right, &MonitorRect::top);
        addEdge(false, work.left, work.top, work.bottom, &MonitorRect::right);
        addEdge(false, work.right, work.top, work.bottom, &MonitorRect::left);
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
