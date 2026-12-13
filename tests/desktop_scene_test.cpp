#include "../src/Blokaroka.h"

#include <cmath>
#include <cstdio>

// The scene runs without a window or the real desktop event loop.
volatile bool g_bIsAppAlive = true;
float g_fDeltaT = 1.0f / 60.0f;
float g_fElapsedTime = 0;

namespace
{
int failures = 0;

void Check(bool ok, const char *message)
{
    if (!ok)
    {
        std::fprintf(stderr, "%s\n", message);
        ++failures;
    }
}

MonitorInfo Display(MonitorRect bounds, bool primary)
{
    MonitorInfo info;
    info.bounds = info.work = bounds;
    info.primary = primary;
    return info;
}

void CheckSaveOrigin(const MonitorLayout &layout, bool legacy)
{
    // This fixture lives in the test build directory, away from the user's
    // save.
    const char *path = "test-display-origin.blok";
    {
        std::ofstream save(path);
        if (!legacy)
            save << "~o -800 0\n";
        save << "0 120 75 255\n1 135 75 255\n-1\n"
                "0 -1 -1 1 -1\n1 0 -1 -1 -1\n";
    }
    bool read = GAMESTATE.ReadGamestate(L"test-display-origin.blok", layout);
    std::remove(path);
    Check(read && GAMESTATE.m_vpoBloks.size() == 2,
          "Could not load the connected pair");
    if (read && GAMESTATE.m_vpoBloks.size() == 2)
    {
        Blok *first = GAMESTATE.m_vpoBloks.front();
        Check(first->GetX() == (legacy ? 920 : 120),
              "Save moved to the wrong monitor");
        Check(first->GetRight() == GAMESTATE.m_vpoBloks.back(),
              "Save lost its connection");
    }
    GAMESTATE.ClearBloks();
}

void CheckUnplug(const MonitorLayout &remaining)
{
    auto *first = new Blok(COLOR_RED, 120, 75);
    auto *second = new Blok(COLOR_BLUE, 135, 75);
    first->AttachRight(second, false);
    GAMESTATE.m_vpoBloks = {first, second};

    b2BodyId body = PHYSICS.GenerateBody();
    first->InitPhysics(body);
    const b2Vec2 velocity{0.5f, 0.25f};
    b2Body_SetLinearVelocity(body, velocity);
    const b2Vec2 before = b2Body_GetPosition(body);

    GAMESTATE.AdjustToDisplays(remaining, -800, 0, -200);
    Check(first->GetX() == 0 && second->GetX() == BLOK_WIDTH,
          "Unplugging the left display should recover the pair together");
    Check(first->GetRenderX() == first->GetX(),
          "Drawing and physics positions diverged");
    b2Vec2 after = b2Body_GetPosition(body);
    Check(std::abs(after.x - before.x + 120 * PIXELS_TO_PHYSICS) < 0.0001f &&
              std::abs(after.y - before.y + 200 * PIXELS_TO_PHYSICS) < 0.0001f,
          "Shared body must move exactly once when the desktop origin and "
          "height change");
    Check(b2Body_GetLinearVelocity(body).x == velocity.x,
          "Changing displays stopped a moving brick");
    GAMESTATE.ClearBloks();
}
} // namespace

int main()
{
    MonitorLayout both, primary;
    const auto right = Display({0, 0, 1000, 600}, true);
    both.SetMonitors({Display({-800, 0, 0, 800}, false), right});
    primary.SetMonitors({right});
    PHYSICS.Init();
    CheckSaveOrigin(both, false);
    CheckSaveOrigin(both, true);
    CheckUnplug(primary);
    return failures ? 1 : 0;
}
