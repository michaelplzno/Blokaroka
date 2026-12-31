#define NOMINMAX
#include "../src/TrainCar.h"
#include "../src/TrainVisit.h"
#include "offscreen_scene.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <roapi.h>

volatile bool g_bIsAppAlive = true;
float g_fDeltaT = 1.0f / 60.0f;
float g_fElapsedTime = 0;

namespace
{
void Check(bool ok, const char *message)
{
    if (!ok)
    {
        std::cerr << message << " (Win32 " << GetLastError() << ")\n";
        std::exit(1);
    }
}

void CheckFeed()
{
    const auto feed = Train::Decode(R"([
        {"number":995,"cargo":{"version":1,"pieces":[[0,0,1,0,0]]}},
        {"number":996,"cargo":{"version":1,"pieces":[[0,0,2,0,0],[1,0,1,1,0]]}},
        {"number":997,"cargo":{"version":1,"pieces":[[0,0,1,0,0],[0,1,1,1,0]]}},
        {"number":998,"cargo":{"version":1,"pieces":[[15,0,2,0,0]]}},
        {"number":999,"expiresAtUnix":1,"cargo":{"version":1,"pieces":[[0,0,1,0,0]]}},
        {"number":1000,"cargo":{"version":1,"pieces":[[0,0,1,0,0]]}}
    ])",
                                    995);
    Check(feed.cars.size() == 2 && feed.cars.back().number == 1000,
          "Invalid or expired builds reached the train");
    Check(Train::Decode("[]", 0).cars.empty(), "Empty feed");
    Check(Train::Decode("bad JSON", 0).cars.empty(), "Malformed JSON");
    std::string batch = "[";
    for (int i = 992; i <= 1000; ++i)
    {
        if (i != 992)
            batch += ',';
        batch += "{\"number\":" + std::to_string(i) +
                 R"(,"cargo":{"version":1,"pieces":[[0,0,1,0,0]]}})";
    }
    batch += ']';
    const auto page = Train::Decode(batch, 996);
    Check(page.cars.size() == 5 && page.cars.front().number == 996 &&
              page.cars.back().number == 1000,
          "Numbered visit must begin with the requested car");
    Check(Train::Decode(batch, 991).cars.empty(), "Missing target replaced");
    Check(Train::Decode(batch, 0).cars.size() == 5, "Visit too long");
}

std::filesystem::path TestSignalFile()
{
    return std::filesystem::temp_directory_path() /
           (L"BlokarokaSignal-" + std::to_wstring(GetCurrentProcessId()) +
            L"-" + std::to_wstring(GetTickCount64()) + L".txt");
}

void CheckArrivals()
{
    using Train::ArrivalSignal;
    const auto file = TestSignalFile();
    ArrivalSignal signal;
    signal.Start(file.wstring());
    Check(signal.Enabled() && !signal.Observe(Train::Unavailable, 50) &&
              !signal.Observe(20, 100) && signal.Frame(100) == -1,
          "First valid check must be silent");
    Check(signal.Observe(22, 200) && signal.Frame(200) == 0 &&
              signal.Frame(2200) == ArrivalSignal::Still,
          "New car did not wave and settle");
    Check(!signal.Observe(22, 2300) && !signal.Observe(Train::Unavailable, 2400) &&
              signal.Frame(2400) == ArrivalSignal::Still,
          "Repeat or failure disturbed the signal");
    Check(!signal.Observe(1200, 60000) && signal.Frame(60000) == 0,
          "Busy train should wave without repeating the bell");
    Train::Feed ride;
    ride.cars.push_back({1200});
    ride.samples = true;
    signal.Visited(ride);
    ride.samples = false;
    ride.pending = true;
    signal.Visited(ride);
    ride.pending = false;
    ride.cars.back().number = 1199;
    signal.Visited(ride);
    Check(signal.Frame(70000) == ArrivalSignal::Still,
          "Sample, pending or older visit cleared a new car");
    ArrivalSignal restart;
    restart.Start(file.wstring());
    Check(restart.Frame(80000) == ArrivalSignal::Still &&
              !restart.Observe(1200, 81000),
          "Relaunch lost or re-announced an unseen car");
    ride.cars.back().number = 1200;
    signal.Visited(ride);
    Check(signal.Frame(90000) < 0 && !signal.Observe(1199, 91000) &&
              signal.Observe(1201, 1000000),
          "Acknowledgement, stale reply or bell cooldown");
    Check(!signal.Observe(1200, 1100000) && signal.Frame(1100000) < 0,
          "A withdrawn car left the lamp on");
    signal.Toggle();
    ArrivalSignal muted;
    muted.Start(file.wstring());
    Check(!muted.Enabled() && !muted.Observe(1300, 2000000) &&
              !muted.Poll(2000000), "Disabled signal did not stay off");
    std::filesystem::remove(file);
    Check(FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_STATION_BELL), L"WAVE"),
          "Missing station bell");
}

void CheckArtwork(const Train::Feed &feed)
{
    MonitorInfo monitor;
    monitor.bounds = {-1920, 0, 0, 1080};
    monitor.work = {-1920, 0, 0, 1030};
    for (int dpi : {96, 120, 144, 192})
    {
        monitor.dpiX = monitor.dpiY = dpi;
        const auto signal = Train::PlanDock(monitor, true);
        std::vector<unsigned> lamp(signal.width * signal.height);
        Train::PaintDock(lamp.data(), signal, Train::DockState::Idle, 0);
        const auto red = lamp;
        Train::PaintDock(lamp.data(), signal, Train::DockState::Arrival, .5);
        const auto raised = lamp;
        Train::PaintDock(lamp.data(), signal, Train::DockState::Arrival, 2);
        Check(lamp != red && lamp != raised, "Signal did not wave or stay gold");
        const auto route = Train::Plan(monitor, feed);
        Check(route.width == 760 * dpi / 96 && route.work.bottom == 1030,
              "Display scale or work area lost");
        std::vector<unsigned> pixels(route.width * route.height);
        Check(route.seconds > 20 &&
                  route.size == BrickSize::ForDisplay(monitor),
              "Train speed or blok scale changed");
        Train::Cargo cargo(pixels.data(), route, feed);
        OffscreenScene scene(route.width, route.height, dpi);
        for (const auto &load : cargo.loads)
            for (const auto &blok : load)
                blok->DrawBlok();
        Check(std::memcmp(scene.pixels.data(), pixels.data(),
                          scene.pixels.size()) == 0,
              "Train and desktop drew different bloks");
        int hits = 0;
        for (int y = 0; y < route.height; ++y)
            for (int x = 0; x < route.width; ++x)
                if (pixels[y * route.width + x] >> 24)
                {
                    size_t slot{};
                    Check(cargo.At(x, y, slot) != nullptr,
                          "Visible cargo pixel cannot be grabbed");
                    ++hits;
                }
        Check(hits > 5000, "Missing cargo");
    }
}

// Exercise the transfer in the regular test suite without posting to a
// running preview. The unrelated blok sits between two linked neighbors
// in the desktop list, just as it can after joining separate builds.
void CheckShipment()
{
    OffscreenScene scene(640, 480, 96);
    PHYSICS.Init();
    auto *top = new Blok(COLOR_BLUE, 80, 80);
    auto *other = new Blok(COLOR_RED, 300, 80);
    auto *bottom = new Blok(COLOR_GREEN, 80, 98);
    bottom->AttachTop(top, false);
    GAMESTATE.m_vpoBloks = {top, other, bottom};
    GAMESTATE.RegenPhysics();
    const auto expected = TrainCar::Capture(*top).json;
    const auto body = bottom->Body();
    GAMESTATE.SetDragging(bottom, 80, 98);
    Check(GAMESTATE.LoadShipment() && !b2Body_IsValid(body) &&
              GAMESTATE.m_vpoBloks.size() == 1 &&
              GAMESTATE.m_vpoBloks.front() == other &&
              b2Body_IsValid(other->Body()),
          "Shipment took the wrong bloks");
    GAMESTATE.ReturnShipment();
    Check(GAMESTATE.m_vpoBloks.size() == 3 && !expected.empty() &&
              b2Body_IsValid(bottom->Body()) &&
              TrainCar::Capture(*bottom).json == expected,
          "Returning a failed shipment broke its links");
    GAMESTATE.SetDragging(top, 80, 80);
    Check(GAMESTATE.LoadShipment(), "Could not reload a returned shipment");
    GAMESTATE.ConfirmShipment();
    GAMESTATE.ReturnShipment();
    Check(GAMESTATE.m_vpoBloks.size() == 1, "A delivered build came back");
    GAMESTATE.ClearBloks();
}

std::string Snapshot()
{
    Check(GAMESTATE.DumpGamestate(L"test-visit.blok"), "Write test layout");
    std::ifstream file("test-visit.blok");
    return std::string(std::istreambuf_iterator<char>(file), {});
}

void CheckDesktop(const Train::Feed &feed, const std::string &mode)
{
    const bool offline = mode == "--ship-offline";
    const bool share = mode == "--share";
    const bool ship = mode == "--ship" || offline || share;
    // The release default can share. Never let this test submit to production.
    wchar_t modeName[32]{};
    if (share)
        Check(GetEnvironmentVariableW(L"BLOKAROKA_TRAIN", modeName,
                                      ARRAYSIZE(modeName)) <
                      ARRAYSIZE(modeName) &&
                  wcscmp(modeName, L"staging-share") == 0 && Train::Sharing(),
              "--share requires staging-share");
    auto instance = GetModuleHandleW(nullptr);
    Check(RENDER.InitRenderer(instance), "Renderer");
    PHYSICS.Init();
    const auto &layout = RENDER.GetLayout();
    auto monitor = layout.Monitor(layout.PrimaryIndex());
    const auto work = monitor.work;
    auto &ride = Train::Express;
    const auto route = Train::Plan(monitor, feed);
    auto *original = new Blok(COLOR_GREEN, 40, 60);
    GAMESTATE.m_vpoBloks.push_back(original);

    // Hit the lamp itself, without a taskbar command.
    if (mode == "--live")
    {
        const auto file = TestSignalFile();
        ride.arrivals.Start(file.wstring());
        Check(!ride.arrivals.Observe(0, 1), "Empty train rang the bell");
        // Exercise the real read-only worker without waiting a minute,
        // publishing a test car, or changing the player's signal history.
        const auto until = GetTickCount64() + 10000;
        while (!ride.arrivals.Poll(GetTickCount64()) && GetTickCount64() < until)
            Sleep(10);
        Check(ride.arrivals.Frame(GetTickCount64()) >= 0, "No live arrival");
        ride.Tick(layout, GetTickCount64());
        HWND signal = FindWindowW(L"BlokarokaDock", nullptr);
        POINT lamp{work.right - int(23 * route.scale),
                   work.bottom - int(53 * route.scale)};
        Check(signal && WindowFromPoint(lamp) == signal, "Signal lamp missing");
        ScreenToClient(signal, &lamp);
        SendMessageW(signal, WM_LBUTTONDOWN, MK_LBUTTON,
                     MAKELPARAM(lamp.x, lamp.y));
        ride.Tick(layout, GetTickCount64() + 350);
        Check(IsWindowVisible(signal), "Signal vanished mid-swing");
        Check(ride.Loading(), "Call did not start the worker");
        auto deadline = GetTickCount64() + 8000;
        while (ride.Loading() && GetTickCount64() < deadline)
        {
            RENDER.HandleWindows();
            Sleep(5);
        }
        Check(ride.Active() && !ride.Loading() && !ride.Status(),
              "Signal call failed or fell back to samples");
        Check(ride.arrivals.Frame(GetTickCount64()) < 0, "Lamp stayed on");
        std::filesystem::remove(file);
        SendMessageW(RENDER.hWnd, WM_KEYDOWN, VK_ESCAPE, 0);
        Check(!ride.Active() && g_bIsAppAlive, "Dismissal quit the game");
    }

    // A synthetic monitor to the left disappears during the ride. The
    // same windows should resume at the primary work area and DPI.
    MonitorInfo other = monitor;
    other.primary = false;
    other.bounds = other.work = {-30000, 0, -28000, 1200};
    other.dpiX = other.dpiY = monitor.dpiX == 192 ? 96 : 192;
    MonitorLayout both;
    both.SetMonitors({other, monitor});
    ride.Begin(feed, other, 1000);
    ride.Tick(both, 1800);
    ride.Tick(layout, 2000);
    RECT rect{};
    HWND moving = FindWindowW(L"BlokarokaTrain", nullptr);
    Check(moving && GetWindowRect(moving, &rect) &&
              rect.bottom == work.bottom && rect.right <= work.right &&
              rect.left >= work.left && rect.bottom - rect.top == route.height,
          "Train did not recover after disconnect");
    ride.Dismiss();

    for (float gravity : {0.0f, -10.0f})
    {
        PHYSICS.ChangeGravity(gravity);
        const auto before = Snapshot();
        ride.Begin(feed, monitor, 1000);
        ride.Tick(layout, 2000);
        ride.Tick(layout, 1000 + ULONGLONG(1000 * route.seconds) + 100);
        Check(!ride.Active() && before == Snapshot(), "Watching changed save");
    }

    // At mid-crossing the first car is fully visible.
    // Aim at the middle of the rocket and send only local window messages.
    ride.Begin(feed, monitor, 1000);
    auto now = 1000 + ULONGLONG(route.seconds * 500);
    ride.Tick(layout, now);
    GdiFlush();
    HWND cargo = FindWindowW(L"BlokarokaCargo", nullptr);
    const int origin = work.right - int((now - 1000) / 1000.0 / route.seconds *
                                        (work.Width() + route.width));
    POINT point{origin + int(285 * route.scale),
                work.bottom - int(36 * route.scale) - route.size.height * 3};
    Check(cargo && WindowFromPoint(point) == cargo, "Rocket hit test");
    POINT chassis{point.x, work.bottom - int(30 * route.scale)};
    Check(WindowFromPoint(chassis) != cargo &&
              WindowFromPoint(chassis) !=
                  FindWindowW(L"BlokarokaTrain", nullptr),
          "Chassis blocked desktop input");
    POINT click = point;
    ScreenToClient(cargo, &click);

    // Put a desktop blok behind the rocket. A click with nowhere to
    // lift it must leave the desktop save and this car intact.
    const auto at = layout.ScreenToVirtual(point.x, point.y);
    original->SetBlokPosition(at.x, at.y);
    original->SetBlokRenderPosition(at.x, at.y);
    const auto crowded = Snapshot();
    SendMessageW(cargo, WM_LBUTTONDOWN, MK_LBUTTON,
                 MAKELPARAM(click.x, click.y));
    Check(GAMESTATE.GetState() == GameState::GS_Drag_Lifting &&
              GetCapture() == RENDER.hWnd && Snapshot() == crowded &&
              GAMESTATE.DrawOrder().size() == 25,
          "Blocked rocket did not stay in preview");
    ride.Tick(layout, now + 20);
    GdiFlush();
    Check(WindowFromPoint(point) != cargo, "Preview left a second rocket");
    POINT release = point;
    ScreenToClient(RENDER.hWnd, &release);
    SendMessageW(RENDER.hWnd, WM_LBUTTONUP, 0, MAKELPARAM(release.x, release.y));
    ride.Tick(layout, now + 40);
    GdiFlush();
    Check(!GetCapture() && !GAMESTATE.HeldBlok() &&
              WindowFromPoint(point) == cargo && Snapshot() == crowded &&
              GAMESTATE.DrawOrder().size() == 1,
          "Blocked release did not put the rocket back on its car");
    original->SetBlokPosition(40, 60);
    original->SetBlokRenderPosition(40, 60);
    now += 40;
    click = point;
    ScreenToClient(cargo, &click);
    SendMessageW(cargo, WM_LBUTTONDOWN, MK_LBUTTON,
                 MAKELPARAM(click.x, click.y));
    Check(GAMESTATE.GetState() == GameState::GS_Drag_Free &&
              GetCapture() == RENDER.hWnd && GAMESTATE.m_vpoBloks.size() == 25,
          "Direct pickup failed");
    ride.Tick(layout, now + 20);
    GdiFlush();
    Check(WindowFromPoint(point) != cargo, "Car still occupied after pickup");
    ride.Tick(layout, now + ULONGLONG(1000 * route.seconds));
    Check(!ride.Active() && GetCapture() == RENDER.hWnd, "Exit dropped cargo");
    POINT end{point.x, point.y - 160};
    ScreenToClient(RENDER.hWnd, &end);
    auto drag = MAKELPARAM(end.x, end.y);
    SendMessageW(RENDER.hWnd, WM_MOUSEMOVE, MK_LBUTTON, drag);
    GAMESTATE.Update(layout);
    auto rocket = TrainCar::Capture(*GAMESTATE.HeldBlok());
    const auto body = GAMESTATE.HeldBlok()->Body();
    Check(!rocket.json.empty() &&
              GAMESTATE.m_vpoBloks[1]->GetY() <
                  layout.ScreenToVirtual(point.x, point.y).y - 100,
          "Grabbed build did not follow cursor");
    // --ship needs a disposable local service. --share explicitly sends
    // the bundled rocket for staging review. Change Shift only on this
    // private desktop's input queue, never on the player's desktop.
    BYTE keys[256]{};
    if (ship)
    {
        ride.Tick(layout, GetTickCount64());
        HWND dock = FindWindowW(L"BlokarokaDock", nullptr);
        Check(dock && GetWindowRect(dock, &rect) && rect.right == work.right &&
                  rect.bottom == work.bottom,
              "Loading bay missing");
        POINT bay{rect.right - int(95 * route.scale),
                  rect.bottom - int(85 * route.scale)};
        ScreenToClient(RENDER.hWnd, &bay);
        drag = MAKELPARAM(bay.x, bay.y);
        SendMessageW(RENDER.hWnd, WM_MOUSEMOVE, MK_LBUTTON, drag);
        if (share)
        {
            Check(GetKeyboardState(keys), "Keyboard state");
            keys[VK_SHIFT] = 0x80;
            Check(SetKeyboardState(keys), "Press Shift");
        }
        ride.Tick(layout, GetTickCount64() + 100);
    }
    SendMessageW(RENDER.hWnd, WM_LBUTTONUP, 0, drag);
    if (share)
    {
        keys[VK_SHIFT] = 0;
        Check(SetKeyboardState(keys), "Release Shift");
    }
    Check(!GetCapture() && GAMESTATE.GetState() == GameState::GS_Static,
          "Mouse release failed");
    if (ship)
    {
        Check(ride.Loading(), "Dropping the rocket did not start shipment");
        Check(GAMESTATE.m_vpoBloks.size() == 1 &&
                  GAMESTATE.m_vpoBloks.front() == original &&
                  !GAMESTATE.HeldBlok() && !b2Body_IsValid(body),
              "Loading left bloks or a ghost body on the desktop");
        GAMESTATE.Update(layout);
        GAMESTATE.Draw();
        // A power notification must pause brick motion without blocking a
        // pending receipt. Only the test overlay receives these messages.
        if (offline)
            SendMessageW(RENDER.hWnd, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
        auto deadline = GetTickCount64() + 8000;
        while (ride.Loading() && GetTickCount64() < deadline)
        {
            bool advance = RENDER.HandleWindows();
            Check(!offline || !advance, "Suspend allowed a physics frame");
            Sleep(5);
        }
        if (offline)
            SendMessageW(RENDER.hWnd, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
        Check(ride.Active() && !ride.Loading() &&
                  (ride.Status() != nullptr) == (offline || share) &&
                  GAMESTATE.m_vpoBloks.size() == 1,
              "Shipment failed or left a duplicate");
        Check(FindWindowW(L"BlokarokaDock", nullptr) == nullptr &&
                  IsWindowVisible(FindWindowW(L"BlokarokaCargo", nullptr)),
              "Loaded train did not depart");
        if (offline)
        {
            // The practice train can disappear while the player is still
            // holding a preview. Losing capture must return exactly one copy.
            HWND practice = FindWindowW(L"BlokarokaCargo", nullptr);
            RECT car{};
            GetClientRect(practice, &car);
            POINT grip{int(285 * route.scale),
                       car.bottom - int(36 * route.scale) - route.size.height * 3};
            POINT screen = grip;
            ClientToScreen(practice, &screen);
            const auto behind = layout.ScreenToVirtual(screen.x, screen.y);
            original->SetBlokPosition(behind.x, behind.y);
            original->SetBlokRenderPosition(behind.x, behind.y);
            SendMessageW(practice, WM_LBUTTONDOWN, MK_LBUTTON,
                         MAKELPARAM(grip.x, grip.y));
            Check(GAMESTATE.GetState() == GameState::GS_Drag_Lifting,
                  "Practice pickup ignored the desktop behind it");
            ride.Dismiss();
            Check(GetCapture() == RENDER.hWnd && GAMESTATE.m_vpoBloks.size() == 1,
                  "Practice train returned a duplicate during a lift");
            ReleaseCapture();
        }
        ride.Dismiss();
    }
    const bool delivered = ship && !offline;
    const size_t count = delivered ? 1 : 25;
    Check(GAMESTATE.m_vpoBloks.size() == count &&
              (delivered ||
               TrainCar::Capture(*GAMESTATE.m_vpoBloks.back()).json ==
                   rocket.json),
          "Unexpected construction after ride ended");
    auto copy = TrainCar::Capture(*GAMESTATE.m_vpoBloks.back());
    Snapshot();
    Check(GAMESTATE.ReadGamestate(L"test-visit.blok", layout) &&
              GAMESTATE.m_vpoBloks.size() == count &&
              TrainCar::Capture(*GAMESTATE.m_vpoBloks.back()).json == copy.json,
          "Desktop changed after reloading the save");
    _wremove(L"test-visit.blok");
    GAMESTATE.ClearBloks();
    RENDER.Shutdown();
}

// Optional review frames from the actual renderer, with no desktop capture.
// A close-up of a single notification, without contacting a train.
void PreviewArrival()
{
    MonitorInfo m;
    m.work = m.bounds = {0, 0, 960, 200};
    const auto signal = Train::PlanDock(m, true);
    std::vector<unsigned> pixels(signal.width * signal.height);
    std::ofstream frames("arrival.bgra", std::ios::binary);
    for (int frame = 0; frame < 80; ++frame)
    {
        const auto state = frame < 15 ? Train::DockState::Idle
                                      : Train::DockState::Arrival;
        Train::PaintDock(pixels.data(), signal, state, (frame - 15) / 20.0);
        frames.write(reinterpret_cast<const char *>(pixels.data()),
                     pixels.size() * 4);
    }
}

void Preview(Train::Feed feed, bool departure)
{
    MonitorInfo m;
    m.work = m.bounds = {0, 0, 960, 200};
    if (departure)
        feed.cars.resize(1);
    else
    {
        const auto signal = Train::PlanDock(m, true);
        std::vector<unsigned> pixels(signal.width * signal.height);
        std::ofstream frames("signal.bgra", std::ios::binary);
        for (int frame = 0; frame < 50; ++frame)
        {
            const auto state =
                frame < 30 ? Train::DockState::Idle : Train::DockState::Calling;
            Train::PaintDock(pixels.data(), signal, state, (frame - 30) / 30.0);
            frames.write(reinterpret_cast<const char *>(pixels.data()),
                         pixels.size() * 4);
        }
    }
    for (size_t i = 0; i < feed.cars.size(); ++i)
        feed.cars[i].number = i + 1;
    const auto route = Train::Plan(m, feed);
    std::vector<unsigned> layer(route.width * route.height),
        cargo(layer.size());
    Train::Cargo builds(cargo.data(), route, feed);
    std::cout << route.width << "x" << route.height << " " << route.seconds
              << "s" << std::endl;
    std::ofstream output("train.bgra", std::ios::binary);
    if (departure)
    {
        for (int frame = 0; frame < 90; ++frame)
        {
            auto state = frame < 60 ? Train::DockState::Loading
                                    : Train::DockState::Ready;
            Train::PaintDock(layer.data(), route, state, frame / 30.0);
            output.write(reinterpret_cast<const char *>(layer.data()),
                         layer.size() * 4);
        }
    }
    const double start =
        departure ? route.seconds * route.width / (route.width + m.work.Width())
                  : 0;
    for (int frame = 0; frame < int((route.seconds - start) * 30); ++frame)
    {
        Train::Paint(layer.data(), route, feed, start + frame / 30.0);
        for (size_t i = 0; i < cargo.size(); ++i)
            if (cargo[i])
                layer[i] = cargo[i];
        output.write(reinterpret_cast<const char *>(layer.data()),
                     layer.size() * 4);
    }
}
} // namespace

int main(int argc, char **argv)
{
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "--desktop" || mode == "--live" || mode == "--ship" ||
        mode == "--ship-offline" || mode == "--share" ||
        mode == "--pickup-rocket")
    {
        auto name = L"TrainTest" + std::to_wstring(GetCurrentProcessId());
        auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0,
                                      GENERIC_ALL, nullptr);
        if (!desktop || !SetThreadDesktop(desktop))
            return 77;
    }
    Check(SUCCEEDED(RoInitialize(RO_INIT_MULTITHREADED)), "WinRT");
    auto feed = Train::Samples();
    Check(feed.cars.size() == 3, "Missing bundled samples");
    if (mode == "--desktop" || mode == "--ship" || mode == "--ship-offline" ||
        mode == "--share")
        CheckDesktop(feed, mode);
    else if (mode == "--recover" && argc == 3)
    {
        auto saved = Train::Recover(std::filesystem::path(argv[2]).wstring());
        Check(saved.cars.size() == 1 && !saved.cars.front().number &&
                  saved.cars.front().pieces == feed.cars.front().pieces,
              "Ticket did not recover the original rocket");
    }
    else if (mode == "--pickup-rocket" && argc == 3)
    {
        // Run in a separate process after approving the staging fixture.
        // Check the actual published car before and after a direct grab.
        const auto number = std::stoll(argv[2]);
        auto published = Train::Fetch(number);
        Check(!published.cars.empty() &&
                  published.cars.front().number == number &&
                  published.cars.front().pieces == feed.cars.front().pieces,
              "Published rocket missing");
        published.cars.resize(1);
        CheckDesktop(published, mode);
        auto again = Train::Fetch(number);
        Check(!again.cars.empty() &&
                  again.cars.front().pieces == feed.cars.front().pieces,
              "Grab emptied the shared car");
    }
    else if (mode == "--offline")
    {
        Check(Train::SignalFile().empty() &&
                  Train::LatestCar(10) == Train::Unavailable,
              "Offline signal contacted a train");
        auto demo = Train::Fetch(0);
        Check(demo.samples && demo.cars.size() == 3, "Offline demo");
        Check(Train::Fetch(2).cars.empty(), "Substituted missing car");
    }
    else if (mode == "--live")
    {
        const auto newest = Train::LatestCar(1);
        Check(newest >= 2 && Train::LatestCar(newest) >= newest,
              "Cannot check for newer cars");
        auto page = Train::Fetch(2);
        Check(!page.cars.empty() && page.cars.front().number == 2,
              "Live car 2");
        auto earlier = Train::Fetch(0, 2);
        Check(earlier.cars.size() == 1 && earlier.cars.front().number == 1,
              "Earlier cars");
        CheckDesktop(feed, mode);
    }
    else if (mode == "--arrival")
        PreviewArrival();
    else if (mode == "--preview" || mode == "--departure")
        Preview(feed, mode == "--departure");
    else
    {
        SetEnvironmentVariableW(L"BLOKAROKA_TRAIN", nullptr);
        Check(Train::Sharing(), "Release train unavailable");
        for (auto modeName : {L"offline", L"local", L"staging", L"unknown"})
        {
            SetEnvironmentVariableW(L"BLOKAROKA_TRAIN", modeName);
            Check(!Train::Sharing(), "Practice mode enabled public shipping");
        }
        SetEnvironmentVariableW(L"BLOKAROKA_TRAIN", L"staging-share");
        Check(Train::Sharing(), "Staging sharing unavailable");
        CheckFeed();
        CheckArrivals();
        CheckArtwork(feed);
        CheckShipment();
    }
    RoUninitialize();
    std::cout << "Train checks passed " << mode << '\n';
}
