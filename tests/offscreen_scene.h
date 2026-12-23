#pragma once

#include "../src/Blokaroka.h"

// Supply the same BGRA and depth buffers used by the desktop overlay without
// opening windows. A fixture owns the buffers for its entire lifetime.
struct OffscreenScene
{
    OffscreenScene(int width, int height, int dpi)
        : pixels(static_cast<size_t>(width) * height * 4)
    {
        MonitorInfo monitor;
        monitor.bounds = monitor.work = {0, 0, width, height};
        monitor.primary = true;
        monitor.dpiX = monitor.dpiY = dpi;
        RENDER.m_layout.SetMonitors({monitor});
        RENDER.m_Width = RENDER.m_Image.width = width;
        RENDER.m_Height = RENDER.m_Image.height = height;
        RENDER.m_Image.pitch = width * 4;
        RENDER.m_Image.pPixels = pixels.data();
        RENDER.m_depthBuffer.resize(static_cast<size_t>(width) * height);
        RENDER.m_fullRedraw = true;
        RENDER.m_pending.clear();
    }

    ~OffscreenScene()
    {
        RENDER.m_Image = {};
        RENDER.m_Width = RENDER.m_Height = 0;
        RENDER.m_depthBuffer.clear();
        RENDER.m_layout = {};
    }

    OffscreenScene(const OffscreenScene &) = delete;
    static void ForceFullDraw() { RENDER.m_fullRedraw = true; }
    void Monitors(const std::vector<MonitorInfo> &monitors)
    {
        RENDER.m_layout.SetMonitors(monitors);
    }
    const auto &Depth() const { return RENDER.m_depthBuffer; }
    const auto &Pending() const { return RENDER.m_pending; }
    void Presented() { RENDER.m_pending.clear(); }
    OffscreenScene &operator=(const OffscreenScene &) = delete;
    std::vector<BYTE> pixels;
};
