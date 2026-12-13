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

// Return the final screen position of a brick-sized body. Using real Box2D
// contacts catches corner intrusions that tests of the wall endpoints miss.
LayoutPoint SimulateBrick(const MonitorLayout &layout, int x, int y,
                          b2Vec2 velocity)
{
    LayoutPoint start = layout.ScreenToVirtual(x, y);
    b2BodyId body = PHYSICS.GenerateBody();
    b2Body_SetTransform(
        body,
        {start.x * PIXELS_TO_PHYSICS,
         (layout.VirtualHeight() - start.y) * PIXELS_TO_PHYSICS},
        b2Rot_identity);
    b2Polygon brick = b2MakeBox(BLOK_WIDTH * 0.5f * PIXELS_TO_PHYSICS,
                                BLOK_HEIGHT * 0.5f * PIXELS_TO_PHYSICS);
    b2ShapeDef shape = b2DefaultShapeDef();
    b2CreatePolygonShape(body, &shape, &brick);
    b2Body_SetLinearVelocity(body, velocity);
    for (int frame = 0; frame < 240; ++frame)
        PHYSICS.Update();
    b2Vec2 end = b2Body_GetPosition(body);
    PHYSICS.DestroyBody(body);
    return layout.VirtualToScreen(
        static_cast<int>(std::lround(end.x / PIXELS_TO_PHYSICS)),
        layout.VirtualHeight() -
            static_cast<int>(std::lround(end.y / PIXELS_TO_PHYSICS)));
}

void CheckConcaveCorners()
{
    auto left = Display({-2160, -885, 0, 2955}, false);
    auto center = Display({0, 0, 3840, 2160}, true);
    auto right = Display({3840, -1048, 6000, 2792}, false);
    left.work.bottom -= 72;
    center.work.bottom -= 96;
    right.work.bottom -= 72;
    MonitorLayout layout;
    layout.SetMonitors({left, center, right});
    PHYSICS.RebuildWalls(layout);

    // The shorter center floor ends at each seam. A brick just outside it
    // must fall to the corresponding side monitor's own taskbar.
    PHYSICS.ChangeGravity(-10);
    for (int x : {-64, 3904, 1920})
    {
        int bottom = x < 0
                         ? left.work.bottom
                         : (x > 3840 ? right.work.bottom : center.work.bottom);
        int restY = SimulateBrick(layout, x, 1950, {}).y;
        Check(std::abs(restY - (bottom - BLOK_HEIGHT / 2)) <= 2,
              "A brick hit a false ledge or fell through its taskbar");
    }
    PHYSICS.ChangeGravity(0);
    Check(SimulateBrick(layout, -80, 40, {1, 0}).x > 50,
          "The upper left corner blocks the open seam");
    Check(SimulateBrick(layout, 3920, 40, {-1, 0}).x < 3790,
          "The upper right corner blocks the open seam");
    Check(SimulateBrick(layout, -80, 2100, {1, 0}).x < 0,
          "A brick entered the center taskbar from the left screen");
    Check(SimulateBrick(layout, 3920, 2100, {-1, 0}).x > 3840,
          "A brick entered the center taskbar from the right screen");
    Check(SimulateBrick(layout, -80, -100, {1, 0}).x < 0,
          "A brick escaped into the gap above the center screen");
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
    CheckConcaveCorners();
    return failures ? 1 : 0;
}
