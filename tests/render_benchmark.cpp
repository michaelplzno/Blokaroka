#include "offscreen_scene.h"
#include <algorithm>
#include <chrono>
#include <cstdio>

volatile bool g_bIsAppAlive = true;
float g_fDeltaT = 1.0f / 60, g_fElapsedTime = 0;

// A separate, non-interactive desktop exercises the actual layered windows.
// Check the hit mask on every monitor, including nonzero bitmap offsets.
static int WindowsBenchmark()
{
    wchar_t name[64];
    swprintf_s(name, L"BlokarokaBench%lu", GetCurrentProcessId());
    HDESK desktop = CreateDesktopW(name, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop))
        return 77;
    if (!RENDER.InitRenderer(GetModuleHandleW(nullptr)))
        return 1;
    PHYSICS.Init();
    const auto &layout = RENDER.GetLayout();
    std::printf("Virtual desktop %d x %d\n", layout.VirtualWidth(), layout.VirtualHeight());
    using Clock = std::chrono::steady_clock;
    bool ok = true;
    for (int i = 0; i < layout.MonitorCount(); ++i)
    {
        const auto area = layout.VirtualRect(i);
        const int x = area.left + area.Width() / 2, y = area.top + area.Height() / 2;
        auto *blok = new Blok(COLOR_YELLOW, x, y);
        blok->ResizeConstruction(layout.BrickSizeAt({x, y}));
        GAMESTATE.m_vpoBloks.push_back(blok);
        auto hit = [&](int dx) {
            auto p = layout.VirtualToScreen(x + dx + 3, y + 5);
            wchar_t cls[40]{};
            GetClassNameW(WindowFromPoint({p.x, p.y}), cls, 40);
            return wcscmp(cls, L"Blokaroka") == 0;
        };
        std::printf("Monitor %d: %d x %d at %d,%d\n", i, area.Width(), area.Height(), area.left, area.top);
        for (bool full : {true, false})
        {
            double draw = 0, present = 0;
            for (int n = 0; n < 24; ++n)
            {
                int dx = n % 2 ? 100 : 0;
                blok->SetBlokRenderPosition(x + dx, y);
                if (full)
                    OffscreenScene::ForceFullDraw();
                const auto start = Clock::now();
                RENDER.RenderFrame();
                const auto rendered = Clock::now();
                RENDER.PresentFrame();
                GdiFlush();
                const auto shown = Clock::now();
                if (n >= 4)
                {
                    draw += std::chrono::duration<double, std::milli>(rendered - start).count();
                    present += std::chrono::duration<double, std::milli>(shown - rendered).count();
                }
                if (!hit(dx) || hit(100 - dx))
                    ok = false;
            }
            std::printf("%s: mean draw %.3f ms, present %.3f ms, hit masks %s\n",
                        full ? "full" : "partial", draw / 20, present / 20, ok ? "ok" : "FAILED");
        }
        GAMESTATE.ClearBloks();
        RENDER.RenderFrame();
        RENDER.PresentFrame();
    }
    RENDER.Shutdown();
    return ok ? 0 : 1;
}

// The default test isolates CPU drawing from presentation, input and physics.
int main(int argc, char **argv)
{
    if (argc == 2 && std::string(argv[1]) == "--windows")
        return WindowsBenchmark();
    OffscreenScene scene(3 * 3840, 2160, 192);
    PHYSICS.Init();
    for (int i = 0; i < 300; ++i)
    {
        auto *blok = new Blok(COLOR_RED, 80 + (i % 30) * 380, 120 + (i / 30) * 200);
        blok->ResizeConstruction({30, 36});
        GAMESTATE.m_vpoBloks.push_back(blok);
    }
    using Clock = std::chrono::steady_clock;
    for (int moving : {0, 1, 30, 300})
    {
        std::vector<double> times;
        for (int n = 0; n < 65; ++n)
        {
            for (int i = 0; i < moving; ++i)
                GAMESTATE.m_vpoBloks[i]->SetBlokRenderPosition(
                    80 + (i % 30) * 380 + n, 120 + (i / 30) * 200);
            const auto start = Clock::now();
            RENDER.RenderFrame();
            const auto elapsed = Clock::now() - start;
            if (n >= 5)
                times.push_back(std::chrono::duration<double, std::milli>(elapsed).count());
        }
        std::sort(times.begin(), times.end());
        std::printf("%3d moving   median %.4f ms   p95 %.4f ms\n", moving, times[30], times[56]);
    }
    GAMESTATE.ClearBloks();
}
