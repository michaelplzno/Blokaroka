#include "../src/Blokaroka.h"
#include "offscreen_scene.h"

#include <cmath>
#include <cstdio>
#include <cstring>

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

void CheckJoinedBrickLayering()
{
    OffscreenScene frame(160, 120, 96);
    auto *left = new Blok(COLOR_RED, 40, 50);
    auto *right = new Blok(COLOR_RED, 55, 50);
    left->AttachRight(right, false);
    GAMESTATE.m_vpoBloks = {right, left};
    RENDER.RenderFrame();
    const auto rightFirst = frame.pixels;
    GAMESTATE.m_vpoBloks = {left, right};
    RENDER.RenderFrame();
    Check(rightFirst == frame.pixels,
          "Reordering the studs of one brick changed its visible faces");
    const size_t seam = (58 * 160 + 53) * 4;
    Check(frame.pixels[seam + 2] == GetRValue(COLOR_RED),
          "A hidden side face covered the front of a joined brick");
    GAMESTATE.ClearBloks();
}

void CheckPartialFrames()
{
    OffscreenScene scene(960, 240, 96);
    scene.Monitors({Display({-320, 0, 0, 240}, false), Display({0, 0, 320, 240}, true),
                    Display({320, 0, 640, 240}, false)});
    auto *a = new Blok(COLOR_RED, 100, 100);
    auto *b = new Blok(COLOR_BLUE, 112, 110);
    GAMESTATE.m_vpoBloks = {a, b};

    // Compare after every transition, including depth that might not show up
    // until another construction passes behind the changed region.
    auto compare = [&]() {
        const auto pixels = scene.pixels;
        const auto depth = scene.Depth();
        scene.ForceFullDraw();
        RENDER.RenderFrame();
        Check(pixels == scene.pixels, "Incremental artwork differs from a full redraw");
        Check(depth == scene.Depth(), "Incremental redraw left stale depth");
        scene.Presented();
    };
    RENDER.RenderFrame();
    compare();
    RENDER.RenderFrame();
    for (const RECT &r : scene.Pending())
        Check(IsRectEmpty(&r), "An idle frame presented a monitor");
    a->SetBlokRenderPosition(315, 55);
    RENDER.RenderFrame();
    const auto &dirty = scene.Pending();
    Check(dirty[0].right == 320 && dirty[1].left == 0 &&
              dirty[1].right == 11 && IsRectEmpty(&dirty[2]),
          "Dirty region crossed a seam incorrectly");
    compare();
    for (int width = 1; width <= 20; ++width)
    {
        a->SetPopWidth(width);
        RENDER.RenderFrame();
        compare();
    }
    a->SetRenderState(Blok::BRS_NO_ATTACH);
    RENDER.RenderFrame();
    compare();
    a->SetRenderState(Blok::BRS_GLOW);
    a->SetBlokRenderPosition(112, 110);
    RENDER.RenderFrame();
    compare();
    std::swap(GAMESTATE.m_vpoBloks[0], GAMESTATE.m_vpoBloks[1]);
    RENDER.RenderFrame();
    compare();
    a->ResizeConstruction({45, 54});
    a->SetBlokRenderPosition(957, 239);
    RENDER.RenderFrame();
    compare();
    b->SetColorForMenu(MENU_TOPAZ);
    RENDER.RenderFrame();
    compare();
    // Repeated small moves, long jumps, occlusion, and display edges.
    for (int n = 0; n < 80; ++n)
    {
        a->SetBlokRenderPosition((n * 137) % 1010 - 25, (n * 43) % 264 - 12);
        if (n % 3 == 0)
            b->SetBlokRenderPosition(100 + n, 100 - n);
        RENDER.RenderFrame();
        compare();
    }
    a->ResizeConstruction(b->Size());
    a->AttachTop(b);
    RENDER.RenderFrame();
    compare();
    GAMESTATE.ClearBloks();
    RENDER.RenderFrame();
    compare();
}

void CheckAchievementSave(const MonitorLayout &layout)
{
    const wchar_t *path = L"test-steam-layout.blok";
    Blok *top = new Blok(COLOR_GREEN, 200, 120);
    GAMESTATE.m_vpoBloks.push_back(top);
    Blok *base = top;
    for (COLORREF color : {COLOR_BLUE, COLOR_RED, COLOR_GREEN, COLOR_BLUE})
    {
        auto *next = new Blok(color, 200, 120);
        base->AttachBottom(next);
        GAMESTATE.m_vpoBloks.push_back(next);
        base = next;
    }
    Check(!GAMESTATE.HasMilestone(GameState::FirstSnap),
          "Loading or creating bricks unlocked an achievement");
    GAMESTATE.RecordJoin(*base);
    Check(GAMESTATE.HasMilestone(GameState::FirstSnap) &&
              GAMESTATE.HasMilestone(GameState::HighFive) &&
              GAMESTATE.HasMilestone(GameState::ColorTheory),
          "A five-high, three-color construction did not earn its milestones");
    Check(GAMESTATE.DumpGamestate(path), "Could not write the cloud layout");
    GAMESTATE.ClearBloks();
    Check(GAMESTATE.ReadGamestate(path, layout) && GAMESTATE.m_vpoBloks.size() == 5,
          "The cloud layout did not round-trip");
    std::ifstream saved(path);
    std::string text((std::istreambuf_iterator<char>(saved)), {});
    Check(text.find("~a 7") != std::string::npos, "Achievement progress was not saved");
    saved.close();
    std::ofstream(path) << "0 100 100 255\n-1\n0 -1 -1";
    Check(!GAMESTATE.ReadGamestate(path, layout) && GAMESTATE.m_vpoBloks.size() == 5,
          "Loading an incomplete sync replaced the current bricks");
    _wremove(path);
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
    Check(first->GetX() == 0 && second->GetX() == BrickSize::baseWidth,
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

void CheckCrowdedUnplug(const MonitorLayout &remaining)
{
    // Three separate bodies from a lost monitor would all clamp to the
    // same spot as the last brick, which is already on the primary display.
    OffscreenScene scene(1000, 600, 96);
    auto *left = new Blok(COLOR_RED, 1100, 200);
    auto *right = new Blok(COLOR_RED, 1115, 200);
    left->AttachRight(right, false);
    auto *resident = new Blok(COLOR_GREEN, 985, 200);
    GAMESTATE.m_vpoBloks = {left, right, new Blok(COLOR_BLUE, 1200, 200),
                            new Blok(COLOR_BLUE, 1300, 200), resident};
    MonitorLayout both;
    both.SetMonitors(
        {remaining.Monitor(0), Display({1000, 0, 1800, 600}, false)});
    PHYSICS.RebuildWalls(both);
    GAMESTATE.Update(both);
    for (Blok *brick : GAMESTATE.m_vpoBloks)
        b2Body_SetAwake(brick->Body(), false);
    GAMESTATE.AdjustToDisplays(remaining, 0, 0, 0);
    PHYSICS.RebuildWalls(remaining);
    GAMESTATE.Update(remaining);
    Check(resident->GetX() == 985 && resident->GetY() == 200,
          "Recovering a monitor displaced an existing brick");
    Check(left->GetRight() == right && right->GetX() == left->GetX() + 15,
          "Recovery broke a connected pair");
    for (Blok *a : GAMESTATE.m_vpoBloks)
    {
        const auto r = a->CollisionBounds();
        Check(remaining.ContainsWorkArea(r),
              "Recovered body is outside the desktop");
        for (Blok *b : GAMESTATE.m_vpoBloks)
        {
            if (B2_ID_EQUALS(a->Body(), b->Body()))
                continue;
            const auto s = b->CollisionBounds();
            Check(
                r.right <= s.left || s.right <= r.left || r.bottom <= s.top ||
                    s.bottom <= r.top,
                "Display recovery piled separate bodies on top of one another");
        }
    }
    GAMESTATE.ClearBloks();
    PHYSICS.RebuildWalls({});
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
    b2Polygon brick =
        b2MakeBox(BrickSize::baseWidth * 0.5f * PIXELS_TO_PHYSICS,
                  BrickSize::baseHeight * 0.5f * PIXELS_TO_PHYSICS);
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
        Check(std::abs(restY - (bottom - BrickSize::baseHeight / 2)) <= 2,
              "A brick hit a false ledge or fell through its taskbar");
    }
    PHYSICS.ChangeGravity(0);
    // Slide into the exposed vertical wall below the middle monitor and
    // check that the brick travels back into the monitor it came from.
    Check(SimulateBrick(layout, -40, 2100, {2, 0}).x < -40,
          "The brick stopped against the monitor edge instead of bouncing");

    Check(SimulateBrick(layout, -80, 40, {2, 0}).x > 50,
          "The upper left corner blocks the open seam");
    Check(SimulateBrick(layout, 3920, 40, {-2, 0}).x < 3790,
          "The upper right corner blocks the open seam");
    Check(SimulateBrick(layout, -80, 2100, {1, 0}).x < 0,
          "A brick entered the center taskbar from the left screen");
    Check(SimulateBrick(layout, 3920, 2100, {-1, 0}).x > 3840,
          "A brick entered the center taskbar from the right screen");
    Check(SimulateBrick(layout, -80, -100, {1, 0}).x < 0,
          "A brick escaped into the gap above the center screen");
}

// The headless renderer has height zero. Place the floor explicitly in its
// pixel space so the real solver and the simulated Windows work area agree.
b2BodyId MakeTestFloor(int y, int left = 0, int right = 800)
{
    b2BodyId floor = PHYSICS.GenerateBody();
    b2Body_SetType(floor, b2_staticBody);
    b2Segment edge{Renderer::Pixel(left, y).ToPhysics(),
                   Renderer::Pixel(right, y).ToPhysics()};
    auto shape = b2DefaultShapeDef();
    shape.restitution = 0.4f;
    b2CreateSegmentShape(floor, &shape, &edge);
    return floor;
}

void CheckAutomaticSnap()
{
    MonitorLayout layout;
    layout.SetMonitors({Display({0, 0, 800, 600}, true)});
    for (bool enabled : {false, true})
    {
        PHYSICS.ChangeGravity(0);
        PHYSICS.RebuildWalls({});
        GAMESTATE.SetAutoSnap(enabled);
        auto *upper = new Blok(COLOR_RED, 300, 150);
        auto *lower = new Blok(COLOR_BLUE, 300, 245);
        GAMESTATE.m_vpoBloks = {upper, lower};
        GAMESTATE.Update(layout);
        b2Body_SetLinearVelocity(upper->Body(), {0, -7});
        for (int i = 0; i < 90; ++i)
            GAMESTATE.Update(layout);
        Check((upper->GetBottom() == lower) == enabled,
              "Impact snapping did not respect the selected mode");
        GAMESTATE.ClearBloks();
    }

    // The upper half supplies the links even when our grip is on the lower
    // half. Both directions must transfer the grip to the replacement body.
    for (bool holdUpper : {false, true})
    {
        auto *upper = new Blok(COLOR_RED, 300, 150);
        auto *lower = new Blok(COLOR_BLUE, 300, 245);
        GAMESTATE.m_vpoBloks = {upper, lower};
        GAMESTATE.Update(layout);
        auto *held = holdUpper ? upper : lower;
        auto *incoming = holdUpper ? lower : upper;
        RENDER.m_iLastMouseX = 305;
        RENDER.m_iLastMouseY = held->GetY() + 5;
        PHYSICS.Hold(held, Renderer::Pixel(305, RENDER.m_iLastMouseY).ToPhysics());
        GAMESTATE.SetDragging(held, 305, RENDER.m_iLastMouseY);
        b2Body_SetLinearVelocity(incoming->Body(), {0, holdUpper ? 7.f : -7.f});
        for (int frame = 0; frame < 90 && !upper->HasBottom(); ++frame)
            GAMESTATE.Update(layout);
        Check(upper->GetBottom() == lower && GAMESTATE.HeldBlok() == held &&
                  GAMESTATE.GetState() == GameState::GS_Drag_Free,
              "An impact dropped the held construction");
        PHYSICS.OnMouseMove(Renderer::Pixel(345, RENDER.m_iLastMouseY).ToPhysics());
        GAMESTATE.Update(layout);
        Check(std::abs(upper->GetX() - 340) <= 1 && upper->GetX() == lower->GetX(),
              "The grip did not transfer to the impact join");
        GAMESTATE.CancelDrag();
        GAMESTATE.ClearBloks();
    }

    // Manual align-and-push still works with automatic snapping turned off.
    GAMESTATE.SetAutoSnap(false);
    auto *pushed = new Blok(COLOR_RED, 300, 200);
    auto *base = new Blok(COLOR_BLUE, 300, 229);
    GAMESTATE.m_vpoBloks = {pushed, base};
    GAMESTATE.Update(layout);
    GAMESTATE.SetDragging(pushed, 300, 200);
    GAMESTATE.MoveSelected(300, 201, 0, 1);
    Check(GAMESTATE.GetState() == GameState::GS_Drag_Mating,
          "Manual alignment lost its preview");
    GAMESTATE.MoveSelected(300, 215, 0, 14);
    Check(pushed->GetBottom() == base,
          "Pushing the aligned preview should join the pair");
    Check(GAMESTATE.HeldBlok() == pushed &&
              GAMESTATE.GetState() == GameState::GS_Drag_Free,
          "Pushing the join dropped the construction before mouse-up");
    PHYSICS.OnMouseMove(Renderer::Pixel(370, 215).ToPhysics());
    GAMESTATE.Update(layout);
    Check(std::abs(base->GetX() - 370) <= 1 && pushed->GetX() == base->GetX(),
          "The joined pair did not follow the rest of the drag");
    auto *third = new Blok(COLOR_GREEN, base->GetX(), base->GetY() + 30);
    GAMESTATE.m_vpoBloks.push_back(third);
    GAMESTATE.Update(layout);
    GAMESTATE.MoveSelected(370, 216, 0, 1);
    GAMESTATE.MoveSelected(370, 230, 0, 14);
    Check(base->GetBottom() == third && GAMESTATE.HeldBlok() == pushed &&
              B2_ID_EQUALS(pushed->Body(), third->Body()),
          "A second connection needed a new mouse-down");
    GAMESTATE.CancelDrag();
    GAMESTATE.ClearBloks();
    GAMESTATE.SetAutoSnap(true);

    b2BodyId floor = MakeTestFloor(600);
    PHYSICS.ChangeGravity(-10);
    auto *foot = new Blok(COLOR_BLUE, 320, 582);
    auto *middle = new Blok(COLOR_RED, 320, 552);
    auto *top = new Blok(COLOR_BLUE, 320, 522);
    GAMESTATE.m_vpoBloks = {foot, middle, top};
    for (int i = 0; i < 300; ++i)
        GAMESTATE.Update(layout);
    Check(foot->GetTop() == middle && middle->GetTop() == top,
          "A settled gravity tower should snap from top to bottom");
    GAMESTATE.ClearBloks();
    PHYSICS.DestroyBody(floor);
    PHYSICS.RebuildWalls({});
    PHYSICS.ChangeGravity(0);
}

// A hook can meet an exposed stud while its far foot is already on the floor.
// The final snap moves every brick in the hook down by the stud height.
void CheckSnapAtTaskbar()
{
    auto display = Display({0, 0, 800, 600}, true);
    display.work.bottom = 548;
    MonitorLayout layout;
    layout.SetMonitors({display});
    PHYSICS.RebuildWalls({});
    PHYSICS.ChangeGravity(0);
    GAMESTATE.SetAutoSnap(true);
    b2BodyId floor = MakeTestFloor(display.work.bottom);
    auto *upper = new Blok(COLOR_RED, 300, 410);
    auto *arm = new Blok(COLOR_RED, 315, 410);
    auto *end = new Blok(COLOR_RED, 330, 410);
    auto *leg = new Blok(COLOR_BLUE, 330, 428);
    auto *toe = new Blok(COLOR_BLUE, 330, 446);
    auto *lower = new Blok(COLOR_GREEN, 300, 520);
    upper->AttachRight(arm, false);
    arm->AttachRight(end, false);
    end->AttachBottom(leg, false);
    leg->AttachBottom(toe, false);
    GAMESTATE.m_vpoBloks = {upper, arm, end, leg, toe, lower};
    GAMESTATE.Update(layout);
    lower->SetStatic(true);
    b2Body_SetLinearVelocity(upper->Body(), {0, -8});
    for (int i = 0; i < 90; ++i)
        GAMESTATE.Update(layout);
    Check(!upper->HasBottom(),
          "Auto-snap pulled the far foot of a hook into the taskbar");
    GAMESTATE.ClearBloks();

    PHYSICS.DestroyBody(floor);
    auto *top = new Blok(COLOR_RED, 340, 520);
    auto *foot = new Blok(COLOR_BLUE, 340, 538);
    top->AttachBottom(foot, false);
    GAMESTATE.m_vpoBloks = {top, foot};
    GAMESTATE.AdjustToDisplays(layout, 0, 0, 0);
    Check(foot->GetY() + foot->Size().height == display.work.bottom &&
              top->GetY() == foot->GetY() - foot->Size().height &&
              top->GetBottom() == foot,
          "A saved tower still straddles the taskbar after loading");
    GAMESTATE.ClearBloks();
}

// At a monitor seam, the front face can fit on the taller display while
// the shaded side would slide down through its neighbour's taskbar.
void CheckGravitySnapAtStep()
{
    auto left = Display({0, 0, 400, 600}, true);
    auto right = Display({400, 0, 800, 640}, false);
    left.work.bottom = 548;
    right.work.bottom = 571;
    MonitorLayout layout;
    layout.SetMonitors({left, right});
    PHYSICS.RebuildWalls({});
    PHYSICS.ChangeGravity(-10);
    GAMESTATE.SetAutoSnap(true);
    b2BodyId lowFloor = MakeTestFloor(right.work.bottom, 400, 800);
    b2BodyId highFloor = MakeTestFloor(left.work.bottom, 0, 400);
    for (int x : {417, 435})
    {
        auto *base = new Blok(COLOR_BLUE, x, 553);
        auto *upper = new Blok(COLOR_GREEN, x, 480);
        auto *wing = new Blok(COLOR_GREEN, x - 15, 480);
        upper->AttachLeft(wing, false);
        GAMESTATE.m_vpoBloks = {base, upper, wing};
        for (int frame = 0; frame < 240; ++frame)
            GAMESTATE.Update(layout);
        Check((upper->GetBottom() == base) == (x == 435),
              "Gravity snap ignored the shaded side at a taskbar step or rejected a clear stack");
        GAMESTATE.ClearBloks();
    }
    PHYSICS.DestroyBody(lowFloor);
    PHYSICS.DestroyBody(highFloor);
    PHYSICS.ChangeGravity(0);
}

void CheckStartingBricks()
{
    auto primary = Display({0, 0, 800, 600}, true);
    primary.work = {0, 40, 800, 540};
    primary.dpiX = primary.dpiY = 192;
    MonitorLayout layout;
    layout.SetMonitors({Display({-400, -60, 0, 580}, false), primary});
    GAMESTATE.GenerateRandomBloks(layout);
    bool allFit = !GAMESTATE.m_vpoBloks.empty();
    for (const Blok *brick : GAMESTATE.m_vpoBloks)
    {
        const LayoutPoint at = layout.VirtualToScreen(brick->GetX(), brick->GetY());
        const BrickSize size = brick->Size();
        allFit = allFit && at.x - size.width / 2 >= primary.work.left &&
                 at.y - size.width / 2 - size.height / 4 >= primary.work.top &&
                 at.x + size.width < primary.work.right &&
                 at.y + size.height < primary.work.bottom;
    }
    Check(allFit, "A new brick started outside the primary work area");
    GAMESTATE.ClearBloks();

    // Reset repeatedly, including while a construction is still in hand.
    // Exercise the same group layout used during the startup pop.
    layout.SetMonitors({Display({0, 0, 1920, 1080}, true)});
    PHYSICS.RebuildWalls(layout);
    for (int cycle = 0; cycle < 12; ++cycle)
    {
        GAMESTATE.GenerateRandomBloks(layout);
        for (int width : {1, 20, BrickSize::baseWidth})
        {
            for (Blok *blok : GAMESTATE.m_vpoBloks)
                blok->SetPopWidth(width);
            Check(GAMESTATE.DrawOrder().size() == GAMESTATE.m_vpoBloks.size(),
                  "Reset lost part of a row during the pop");
        }
        GAMESTATE.Update(layout);
        int rows = 0;
        for (const Blok *blok : GAMESTATE.m_vpoBloks)
            if (blok->IsBodyAnchor())
                ++rows;
        Check(rows == 100, "Reset did not create 100 independent rows");
        auto *first = GAMESTATE.m_vpoBloks.front();
        PHYSICS.Hold(first, first->GetPhysicsPos());
        GAMESTATE.SetDragging(first, first->GetX(), first->GetY());
        GAMESTATE.ClearBloks();
        Check(!GAMESTATE.HeldBlok() && GAMESTATE.DrawOrder().empty() &&
                  GAMESTATE.GetState() == GameState::GS_Static,
              "Reset left a stale drag or render pointer");
    }
    PHYSICS.RebuildWalls({});
}

void CheckPinnedPile()
{
    MonitorLayout layout;
    layout.SetMonitors({Display({0, 0, 1000, 600}, true)});
    PHYSICS.RebuildWalls({});
    PHYSICS.ChangeGravity(0);
    auto *moving = new Blok(COLOR_RED, 300, 200);
    auto *middle = new Blok(COLOR_BLUE, 340, 200);
    auto *stop = new Blok(COLOR_RED, 370, 200);
    GAMESTATE.m_vpoBloks = {moving, middle, stop};
    GAMESTATE.Update(layout);
    stop->SetStatic(true);
    Check(PHYSICS.OnMouseDown(Renderer::Pixel(304, 205).ToPhysics()) == moving,
          "Could not grab the brick for the pinned-pile test");
    PHYSICS.OnMouseMove(Renderer::Pixel(470, 205).ToPhysics());
    for (int i = 0; i < 45; ++i)
        GAMESTATE.Update(layout);
    auto facesOverlap = [](Blok *a, Blok *b) {
        return std::abs(a->GetX() - b->GetX()) < a->Size().width - 1 &&
               std::abs(a->GetY() - b->GetY()) < a->Size().height - 1;
    };
    Check(!facesOverlap(moving, middle) && !facesOverlap(middle, stop),
          "Dragging into a pinned pile forced brick faces through one another");
    PHYSICS.OnMouseUp();
    for (int i = 0; i < 60; ++i)
        GAMESTATE.Update(layout);
    Check(!facesOverlap(moving, stop) && !facesOverlap(moving, middle) &&
              !facesOverlap(middle, stop),
          "Releasing a jam left brick faces overlapped");
    GAMESTATE.ClearBloks();
}

void CheckCrowdedPickup()
{
    MonitorLayout layout;
    layout.SetMonitors({Display({0, 0, 800, 600}, true)});
    PHYSICS.ChangeGravity(0);
    PHYSICS.RebuildWalls(layout);
    auto *tower = new Blok(COLOR_BLUE, 315, 400);
    GAMESTATE.m_vpoBloks = {tower};
    GAMESTATE.Update(layout);

    // Only the far end of the load is blocked. It must stay out of the
    // solver and the desktop save until the entire row has room.
    std::vector<std::unique_ptr<Blok>> cargo;
    cargo.push_back(std::make_unique<Blok>(COLOR_RED, 0, 0));
    cargo.push_back(std::make_unique<Blok>(COLOR_RED, 15, 0));
    auto *held = cargo.front().get();
    held->AttachRight(cargo.back().get(), false);
    Check(GAMESTATE.GrabCargo(cargo, held, {300, 400}, {305, 407}, layout),
          "Could not lift a row from a crowded train");
    Check(!held->PhysicsInited() && GAMESTATE.m_vpoBloks.size() == 1,
          "Cargo was created inside the tower");
    GAMESTATE.MoveSelected(305, 307, 0, -100);
    RENDER.m_iLastMouseY = 307;
    GAMESTATE.Update(layout);
    Check(held->PhysicsInited() && GAMESTATE.HeldBlok() == held &&
              GAMESTATE.m_vpoBloks.size() == 3 &&
              std::abs(held->GetY() - 300) <= 1 &&
              std::abs(held->GetX() - 300) <= 1,
          "A clear pickup lost its grip or its connected bloks");
    Check(tower->GetX() == 315 && tower->GetY() == 400,
          "Lifting a train build moved the tower behind it");
    GAMESTATE.CancelDrag();

    // Carry a second preview to a 200% screen. Its far end now reaches
    // farther than it would at the departure scale.
    auto high = Display({800, 0, 1800, 800}, false);
    high.dpiX = high.dpiY = 192;
    layout.SetMonitors({Display({0, 0, 800, 600}, true), high});
    PHYSICS.RebuildWalls(layout);
    GAMESTATE.m_vpoBloks.push_back(new Blok(COLOR_BLUE, 1050, 400));
    GAMESTATE.Update(layout);
    cargo.push_back(std::make_unique<Blok>(COLOR_RED, 0, 0));
    cargo.push_back(std::make_unique<Blok>(COLOR_RED, 15, 0));
    held = cargo.front().get();
    held->AttachRight(cargo.back().get(), false);
    Check(GAMESTATE.GrabCargo(cargo, held, {300, 400}, {305, 407}, layout),
          "Could not grab the second row");
    RENDER.m_iLastMouseX = 1010;
    RENDER.m_iLastMouseY = 414;
    GAMESTATE.Update(layout);
    Check(!held->PhysicsInited() && held->Size().width == 30 &&
              held->GetRenderX() == 1000 && held->GetRight()->GetRenderX() == 1030,
          "Preview ignored the scaled grip or the obstacle on the next monitor");
    RENDER.m_iLastMouseY = 314;
    GAMESTATE.Update(layout);
    Check(held->PhysicsInited() && held->GetY() == 300 &&
              held->GetRight()->GetX() == 1030,
          "Crossing onto a clear monitor changed the pickup grip");
    GAMESTATE.CancelDrag();
    GAMESTATE.ClearBloks();
    PHYSICS.RebuildWalls({});
}

void CheckBlockedSnap()
{
    // The left column has room to connect, but its right neighbour would
    // occupy the same cell as the blue construction's raised corner.
    auto *moving = new Blok(COLOR_RED, 100, 100);
    auto *right = new Blok(COLOR_RED, 115, 100);
    auto *base = new Blok(COLOR_BLUE, 100, 125);
    auto *foot = new Blok(COLOR_BLUE, 115, 125);
    auto *raised = new Blok(COLOR_BLUE, 115, 107);
    moving->AttachRight(right, false);
    base->AttachRight(foot, false);
    foot->AttachTop(raised, false);
    GAMESTATE.m_vpoBloks = {moving, right, base, foot, raised};
    Check(
        moving->FindMate({}) == nullptr,
        "Snapping would permanently fuse overlapping bricks on the same body");
    GAMESTATE.ClearBloks();
}

void CheckFallAccuracy()
{
    PHYSICS.RebuildWalls({});
    PHYSICS.ChangeGravity(-10);
    for (int fps : {30, 60, 120})
    {
        auto *blok = new Blok(COLOR_BLUE, 200, 200);
        GAMESTATE.m_vpoBloks = {blok};
        auto body = PHYSICS.GenerateBody();
        b2Body_SetTransform(body, blok->GetPhysicsPos(), b2Rot_identity);
        b2Body_SetUserData(body, blok);
        blok->InitPhysics(body);
        const float start = b2Body_GetPosition(body).y;
        g_fDeltaT = 1.0f / fps;
        for (int frame = 0; frame < fps; ++frame)
            PHYSICS.Update();
        // At 10 m/s² a one-second fall from rest should travel five metres.
        const float error = std::abs(start - b2Body_GetPosition(body).y - 5.0f);
        std::printf("Free fall at %d Hz: %.4f m error\n", fps, error);
        Check(error < 0.012f, "Free fall accuracy degraded at low frame rates");
        GAMESTATE.ClearBloks();
    }
    PHYSICS.ChangeGravity(0);
    g_fDeltaT = 1.0f / 60;
}

void CheckZeroGravityDrift()
{
    PHYSICS.RebuildWalls({});
    PHYSICS.ChangeGravity(-10);
    auto *brick = new Blok(COLOR_RED, 200, 200);
    GAMESTATE.m_vpoBloks = {brick};
    b2BodyId body = PHYSICS.GenerateBody();
    b2Body_SetTransform(body, brick->GetPhysicsPos(), b2Rot_identity);
    b2Body_SetUserData(body, brick);
    brick->InitPhysics(body);
    Check(b2Body_GetLinearDamping(body) == 0,
          "Gravity-on bricks must fall freely");
    PHYSICS.ToggleGravity();
    for (int fps : {30, 60, 120})
    {
        b2Body_SetLinearVelocity(body, {2, 0});
        g_fDeltaT = 1.0f / fps;
        for (int i = 0; i < fps; ++i)
            PHYSICS.Update();
        float speed = b2Body_GetLinearVelocity(body).x;
        Check(speed > 0.95f && speed < 1.15f,
              "Zero-gravity damping changed with frame rate");
    }
    g_fDeltaT = 1.0f / 60;
    for (int i = 0; i < 720; ++i)
        PHYSICS.Update();
    Check(!b2Body_IsAwake(body), "A drifting brick never came to rest");
    Check(PHYSICS.AtRest(), "Idle desktop would keep polling sleeping bloks");
    PHYSICS.ToggleGravity();
    Check(b2Body_IsAwake(body) && b2Body_GetLinearDamping(body) == 0,
          "Enabling gravity should wake the brick and remove drift damping");
    GAMESTATE.ClearBloks();
    PHYSICS.ChangeGravity(0);
}

void CheckStuckConstructions()
{
    OffscreenScene scene(480, 320, 96);
    const auto &layout = RENDER.GetLayout();
    PHYSICS.RebuildWalls(layout);
    PHYSICS.ChangeGravity(0);
    GAMESTATE.SetAutoSnap(false);
    auto *base = new Blok(COLOR_RED, 160, 150);
    auto *middle = new Blok(COLOR_RED, 175, 150);
    auto *end = new Blok(COLOR_RED, 190, 150);
    base->AttachRight(middle, false);
    middle->AttachRight(end, false);
    auto *part = new Blok(COLOR_BLUE, 320, 150);
    auto *tip = new Blok(COLOR_BLUE, 335, 150);
    part->AttachRight(tip, false);
    GAMESTATE.m_vpoBloks = {part, base, middle, tip, end};
    GAMESTATE.Update(layout);

    // Simulate a bad display restore. The two bodies sleep in place and
    // several faces overlap, but the pair should accumulate time only once.
    auto place = [&](int x) {
        part->SetBlokPosition(x, 150);
        b2Body_SetAwake(part->Body(), false);
        b2Body_SetAwake(base->Body(), false);
    };
    auto advance = [&](int frames) {
        for (int i = 0; i < frames; ++i)
            GAMESTATE.Update(layout);
    };
    g_fDeltaT = 1.0f / 20;
    place(204); // One pixel of rounding at the end of the red row.
    advance(50);
    Check(part->GetX() == 204 && part->GetY() == 150,
          "Ordinary edge contact triggered recovery");
    place(165);
    PHYSICS.Hold(part, part->GetPhysicsPos());
    GAMESTATE.SetDragging(part, 165, 150);
    place(165);
    advance(50);
    Check(part->GetX() == 165 && part->GetY() == 150 &&
              GAMESTATE.HeldBlok() == part && base->GetX() == 160 &&
              !GAMESTATE.AnimatingRecovery(),
          "Recovery moved a construction during a drag");
    GAMESTATE.CancelDrag();
    place(165);
    advance(28);
    Check(part->GetX() == 165 && part->GetY() == 150,
          "A brief overlap triggered recovery");
    place(320);
    advance(1);
    place(165);
    advance(39);
    Check(part->GetX() == 165 && part->GetY() == 150,
          "Separate overlaps shared a timer");
    const int shake = part->GetRenderX() - part->GetX();
    Check(GAMESTATE.AnimatingRecovery() && shake != 0 &&
              base->GetRenderX() - base->GetX() == -shake &&
              tip->GetRenderX() == part->GetRenderX() + 15,
          "The windup should shake both builds in opposite directions");
    RENDER.RenderFrame();
    advance(1);
    RENDER.RenderFrame();
    Check(GAMESTATE.SpringPops().size() == 1 && part->GetRenderX() == 165 &&
              part->GetRenderY() == 150,
          "Release skipped the spring or fired more than once per pair");
    const int dx = part->GetX() - 165, dy = part->GetY() - 150;
    auto along = [&](Blok *brick) {
        return dx * (brick->GetRenderX() - brick->GetX()) +
               dy * (brick->GetRenderY() - brick->GetY());
    };
    advance(1);
    RENDER.RenderFrame();
    Check(along(base) < 0 && along(part) < 0 &&
              along(part) > -dx * dx - dy * dy,
          "The larger build should recoil while the smaller one springs away");
    advance(1);
    RENDER.RenderFrame();
    Check(along(part) > 0 && tip->GetRenderX() == part->GetRenderX() + 15,
          "The smaller build should overshoot as one piece");
    for (auto *brick : {part, tip})
    {
        const auto r = brick->CollisionBounds();
        Check(layout.ContainsWorkArea(r) &&
                  (r.right <= base->CollisionBounds().left ||
                   r.left >= end->CollisionBounds().right ||
                   r.bottom <= base->CollisionBounds().top ||
                   r.top >= base->CollisionBounds().bottom),
              "Sleeping constructions stayed jammed after two seconds");
    }
    Check(base->GetX() == 160 && base->GetY() == 150 &&
              part->GetRight() == tip && tip->GetX() == part->GetX() + 15 &&
              tip->GetY() == part->GetY() &&
              B2_ID_EQUALS(part->Body(), tip->Body()),
          "Unsticking a pair disturbed the larger build or split its links");
    const auto resting = part->BodyAnchor();
    advance(60);
    Check(part->GetX() == resting.x && part->GetY() == resting.y &&
              !GAMESTATE.AnimatingRecovery() && along(part) == 0 &&
              along(base) == 0,
          "Recovery left a lingering impulse or kept moving a clear build");
    RENDER.RenderFrame();
    const auto settled = scene.pixels;
    OffscreenScene::ForceFullDraw();
    RENDER.RenderFrame();
    Check(scene.pixels == settled, "Spring motion or sparks left stray pixels");
    GAMESTATE.ClearBloks();
    PHYSICS.RebuildWalls({});
    GAMESTATE.SetAutoSnap(true);
    g_fDeltaT = 1.0f / 60;
}

void CheckSuspend()
{
    // No desktop windows or real power transitions. The main loop only
    // advances the game when the message pump allows the frame through.
    MonitorLayout layout;
    layout.SetMonitors({Display({0, 0, 800, 600}, true)});
    auto *brick = new Blok(COLOR_BLUE, 240, 200);
    GAMESTATE.m_vpoBloks = {brick};
    GAMESTATE.Update(layout);
    PHYSICS.Hold(brick, brick->GetPhysicsPos());
    GAMESTATE.SetDragging(brick, 240, 200);
    b2Body_SetLinearVelocity(brick->Body(), {50, 0});
    RENDER.OnPowerBroadcast(PBT_APMSUSPEND, 0);
    RENDER.RequestDisplayRefresh();
    Check(!RENDER.HandleWindows() && !GAMESTATE.HeldBlok() &&
              b2Body_GetLinearVelocity(brick->Body()).x == 0,
          "Suspend left a drag active or retained its throw velocity");

    // Automatic resume can happen while the physical screen is still off.
    // The SDK declares the variable-length Data field with a single byte.
    alignas(POWERBROADCAST_SETTING)
        BYTE buffer[sizeof(POWERBROADCAST_SETTING) + sizeof(DWORD)]{};
    auto *screen = reinterpret_cast<POWERBROADCAST_SETTING *>(buffer);
    screen->PowerSetting = GUID_CONSOLE_DISPLAY_STATE;
    screen->DataLength = sizeof(DWORD);
    auto displayPower = [&](DWORD state) {
        std::memcpy(screen->Data, &state, sizeof(state));
        RENDER.OnPowerBroadcast(PBT_POWERSETTINGCHANGE,
                                reinterpret_cast<LPARAM>(screen));
    };
    displayPower(PowerMonitorOff);
    RENDER.OnPowerBroadcast(PBT_APMRESUMEAUTOMATIC, 0);
    Check(!RENDER.HandleWindows() && !RENDER.HandleWindows(),
          "Automatic resume advanced physics with the screen off");
    displayPower(PowerMonitorOn);
    Check(!RENDER.HandleWindows() && RENDER.HandleWindows(),
          "A wake should discard one frame before resuming play");

    // A missed power broadcast must not convert hours into a step or
    // allow an old drag target to pull the brick across the desktop.
    PHYSICS.ChangeGravity(-10);
    PHYSICS.Hold(brick, brick->GetPhysicsPos());
    GAMESTATE.SetDragging(brick, 240, 200);
    PHYSICS.OnMouseMove(Renderer::Pixel(700, 200).ToPhysics());
    const auto before = b2Body_GetPosition(brick->Body());
    g_fDeltaT = 8 * 60 * 60;
    if (RENDER.HandleWindows())
        GAMESTATE.Update(layout);
    Check(b2Body_GetPosition(brick->Body()).y == before.y,
          "A long clock gap advanced a falling brick");
    g_fDeltaT = 1.0f / 60;
    if (RENDER.HandleWindows())
        GAMESTATE.Update(layout);
    const auto after = b2Body_GetPosition(brick->Body());
    Check(after.y < before.y && after.x == before.x && !GAMESTATE.HeldBlok(),
          "A long clock gap left a stale drag or stopped gravity");
    GAMESTATE.ClearBloks();
    PHYSICS.ChangeGravity(0);
}

void CheckSameFrameDrag()
{
    MonitorLayout layout;
    layout.SetMonitors({Display({0, 0, 1600, 600}, true)});
    PHYSICS.RebuildWalls({});
    auto *brick = new Blok(COLOR_BLUE, 300, 100);
    GAMESTATE.m_vpoBloks = {brick};
    b2BodyId body = PHYSICS.GenerateBody();
    b2Body_SetTransform(body, brick->GetPhysicsPos(), b2Rot_identity);
    b2Body_SetUserData(body, brick);
    brick->InitPhysics(body);
    Renderer::Pixel grip(305, 105);
    Check(PHYSICS.OnMouseDown(grip.ToPhysics()) == brick,
          "Drag could not acquire the brick");
    PHYSICS.OnMouseMove(Renderer::Pixel(405, 105).ToPhysics());
    GAMESTATE.Update(layout);
    int simulatedX = static_cast<int>(
        std::lround(b2Body_GetPosition(body).x * PHYSICS_TO_PIXELS));
    Check(brick->GetRenderX() == simulatedX && simulatedX > 300,
          "The first mouse movement must be drawn on the same step as the "
          "physics outline");
    // Turn twice and stop while still holding the same off-centre point.
    // Each sample fits in one physics step, including the sharp reversal.
    for (LayoutPoint target :
         {LayoutPoint{545, 200}, {395, 245}, {1480, 155}, {340, 78}, {340, 78}})
    {
        PHYSICS.OnMouseMove(Renderer::Pixel(target.x, target.y).ToPhysics());
        GAMESTATE.Update(layout);
        Check(std::abs(brick->GetX() + 5 - target.x) <= 1 &&
                  std::abs(brick->GetY() + 5 - target.y) <= 1,
              "The grabbed point lagged or orbited after a rapid change of "
              "direction");
    }
    b2BodyId floor = MakeTestFloor(240);
    PHYSICS.OnMouseMove(Renderer::Pixel(340, 460).ToPhysics());
    bool crossedFloor = false;
    for (int frame = 0; frame < 30; ++frame)
    {
        GAMESTATE.Update(layout);
        if (brick->GetY() + brick->Size().height > 241)
            crossedFloor = true;
    }
    Check(
        !crossedFloor &&
            std::abs(brick->GetY() + brick->Size().height - 240) <= 1,
        "A fast drag through the floor should stop the held face on the floor");
    PHYSICS.OnMouseMove(Renderer::Pixel(400, 75).ToPhysics());
    GAMESTATE.Update(layout);
    Check(brick->GetX() == 395 && brick->GetY() == 70,
          "Pulling away from a blocked drag should follow the cursor "
          "immediately");
    GAMESTATE.ClearBloks();
    PHYSICS.DestroyBody(floor);
}

void CheckDpiAndContacts()
{
    auto standard = Display({0, 0, 800, 600}, true);
    auto high = Display({800, 0, 1600, 600}, false);
    high.dpiX = high.dpiY = 192;
    MonitorLayout layout;
    layout.SetMonitors({standard, high});
    PHYSICS.ChangeGravity(0);
    PHYSICS.RebuildWalls({}); // This headless scene has no desktop framebuffer.

    auto *anchor = new Blok(COLOR_RED, 300, 140);
    auto *next = new Blok(COLOR_BLUE, 315, 140);
    anchor->AttachRight(next, false);
    GAMESTATE.m_vpoBloks = {anchor, next};
    GAMESTATE.Update(layout);
    Check(anchor->Size() == BrickSize{15, 18},
          "100% changed the original brick size");
    Renderer::Pixel grip(next->GetX() + 4, next->GetY() + 3);
    Blok *selected = PHYSICS.OnMouseDown(grip.ToPhysics());
    Check(selected == anchor, "Could not grab the second brick in the row");
    if (selected)
    {
        GAMESTATE.SetDragging(selected, grip.m_iX, grip.m_iY);
        RENDER.m_iLastMouseX = 920;
        RENDER.m_iLastMouseY = 140;
        PHYSICS.OnMouseMove(Renderer::Pixel(920, 140).ToPhysics());
        for (int i = 0; i < 120; ++i)
        {
            GAMESTATE.Update(layout);
        }
        GAMESTATE.Update(layout);
        Check(anchor->Size() == BrickSize{30, 36} &&
                  next->Size() == anchor->Size(),
              "Dragging to 200% must resize the entire row");
        Check(std::abs(next->GetX() - anchor->GetX() - 30) <= 1,
              "A DPI change opened a gap in a connected row");
        Check(next->CursorIntersectsPoint(920, 140),
              "Resizing lost the grabbed brick");
        GAMESTATE.CancelDrag();
        GAMESTATE.Update(layout);
        Check(next->Size().width == 30,
              "Releasing the row lost its destination scale");
        Renderer::Pixel corner(next->GetX() + 28, next->GetY() + 32);
        Check(PHYSICS.OnMouseDown(corner.ToPhysics()) == anchor,
              "The visible bottom-right corner of a high-DPI brick must be "
              "solid");
        PHYSICS.OnMouseUp();
        high.dpiX = high.dpiY = 120;
        layout.SetMonitors({standard, high});
        GAMESTATE.Update(layout);
        Check(anchor->Size() == BrickSize{19, 23} &&
                  next->Size() == anchor->Size(),
              "A live change to 125% must resize both bricks");
    }
    GAMESTATE.ClearBloks();

    // Enlarging a resting brick can create an overlap with its neighbour
    // without any drag. Both bodies must wake and clear that overlap.
    auto *first = new Blok(COLOR_RED, 1060, 100);
    auto *second = new Blok(COLOR_BLUE, 1087, 100);
    GAMESTATE.m_vpoBloks = {first, second};
    GAMESTATE.Update(layout);
    high.dpiX = high.dpiY = 192;
    layout.SetMonitors({standard, high});
    for (int i = 0; i < 120; ++i)
        GAMESTATE.Update(layout);
    Check(std::abs(first->GetX() - second->GetX()) >= 30 ||
              std::abs(first->GetY() - second->GetY()) >= 36,
          "Enlarged bricks stayed inside each other after a DPI change");
    GAMESTATE.ClearBloks();

    // Start in a worst-case jam. Two independent bodies must recover even
    // with gravity off and no mouse input to pull them apart.
    auto *a = new Blok(COLOR_RED, 300, 300);
    auto *b = new Blok(COLOR_BLUE, 300, 300);
    GAMESTATE.m_vpoBloks = {a, b};
    for (int frame = 0; frame < 120; ++frame)
    {
        GAMESTATE.Update(layout);
    }
    Check(std::abs(a->GetX() - b->GetX()) >= a->Size().width ||
              std::abs(a->GetY() - b->GetY()) >= a->Size().height,
          "Bricks starting in the same position stayed overlapped");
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
    CheckJoinedBrickLayering();
    CheckPartialFrames();
    CheckSaveOrigin(both, false);
    CheckSaveOrigin(both, true);
    CheckAchievementSave(primary);
    CheckUnplug(primary);
    CheckCrowdedUnplug(primary);
    CheckConcaveCorners();
    CheckDpiAndContacts();
    CheckSameFrameDrag();
    CheckAutomaticSnap();
    CheckSnapAtTaskbar();
    CheckGravitySnapAtStep();
    CheckStartingBricks();
    CheckPinnedPile();
    CheckCrowdedPickup();
    CheckBlockedSnap();
    CheckFallAccuracy();
    CheckZeroGravityDrift();
    CheckStuckConstructions();
    CheckSuspend();
    return failures ? 1 : 0;
}
