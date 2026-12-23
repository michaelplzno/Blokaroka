#define NOMINMAX
#include "TrainVisit.h"
#include "TrainCar.h"
#include <algorithm>
#include <chrono>

namespace Train
{
Visit Express;

namespace
{
LRESULT CALLBACK DockProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN)
    {
        Express.ClickSignal(window, message == WM_RBUTTONDOWN);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

LRESULT CALLBACK CargoProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_LBUTTONDOWN)
    {
        Express.Grab(window, {GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        return 0;
    }
    if (message == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    return DefWindowProcW(window, message, w, l);
}

LayoutPoint Center(const MonitorInfo &monitor)
{
    const auto &r = monitor.bounds;
    return {r.left + r.Width() / 2, r.top + r.Height() / 2};
}

// A small sign sits above the wagon during loading. After the server
// accepts a shipment, move the sign above the engine to clear the cargo.
enum class Sign
{
    Practice,
    Ready,
    Pending
};
bool PlatformSign(Image &image, double scale, Sign sign)
{
    auto px = [scale](int value) { return int(std::round(value * scale)); };
    const bool pending = sign == Sign::Pending;
    RECT area{px(pending ? 4 : 139), px(3), px(pending ? 185 : 377), px(55)};
    if (area.right > image.width || area.bottom > image.height)
        return false;
    const wchar_t *label = L"Practice ride\nHold Shift for public review";
    if (sign == Sign::Ready)
        label = L"Release for public review\nWithdraw with your private ticket";
    if (pending)
        label = L"Sent for review\nCtrl-click signal to recover";
    auto old = SelectObject(image.hdc, image.hBitmap);
    auto font =
        CreateFontW(-px(13), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    auto prior = SelectObject(image.hdc, font);
    SetDCBrushColor(image.hdc,
                    sign == Sign::Practice ? RGB(22, 32, 57) : RGB(21, 91, 68));
    FillRect(image.hdc, &area, (HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(image.hdc, TRANSPARENT);
    SetTextColor(image.hdc, RGB(255, 239, 175));
    RECT text = area;
    text.top += px(7);
    const bool drawn =
        DrawTextW(image.hdc, label, -1, &text, DT_CENTER | DT_NOPREFIX) > 0;
    SelectObject(image.hdc, prior);
    DeleteObject(font);
    SelectObject(image.hdc, old);
    GdiFlush();
    // GDI writes RGB only. Restore opacity within the sign, keeping the
    // rest of the layered window transparent for desktop clicks.
    for (int y = area.top; y < area.bottom; ++y)
        for (int x = area.left; x < area.right; ++x)
            image.pPixels[y * image.pitch + x * 4 + 3] = 255;
    return drawn;
}
} // namespace

bool Visit::Surface::Create(Role role, const Route &route)
{
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = role == Role::Dock    ? DockProc
                     : role == Role::Cargo ? CargoProc
                                           : DefWindowProcW;
    wc.hCursor = LoadCursor(nullptr, IDC_HAND);
    wc.lpszClassName = role == Role::Dock    ? L"BlokarokaDock"
                       : role == Role::Cargo ? L"BlokarokaCargo"
                                             : L"BlokarokaTrain";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return false;
    DWORD style =
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (role == Role::Train)
        style |= WS_EX_TRANSPARENT;
    window =
        CreateWindowExW(style, wc.lpszClassName, L"Taskbar Express", WS_POPUP,
                        0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    return window && ImageCreate(&bitmap, route.width, route.height);
}

bool Visit::Surface::Present(const Route &route, int origin)
{
    // Crop both ends. In particular, an incoming train must not first
    // travel through the display to the right of the chosen monitor.
    const int left = std::max(route.work.left, origin);
    const int right = std::min(route.work.right, origin + route.width);
    if (left >= right)
    {
        ShowWindow(window, SW_HIDE);
        return true;
    }
    const int height = std::min(route.height, route.work.Height());
    POINT dest{left, route.work.bottom - height};
    POINT source{left - origin, route.height - height};
    SIZE size{right - left, height};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    auto old = SelectObject(bitmap.hdc, bitmap.hBitmap);
    BOOL ok = UpdateLayeredWindow(window, nullptr, &dest, &size, bitmap.hdc,
                                  &source, 0, &blend, ULW_ALPHA);
    SelectObject(bitmap.hdc, old);
    if (ok && !IsWindowVisible(window))
        ShowWindow(window, SW_SHOWNOACTIVATE);
    return ok != FALSE;
}

void Visit::Surface::Close()
{
    if (window)
        DestroyWindow(window);
    window = nullptr;
    ImageDestroy(&bitmap);
}

void Visit::Call(const MonitorInfo &monitor, Number start, bool earlier)
{
    if (Active() || download.valid())
        return;
    target = Center(monitor);
    dockHidden = false;
    if (dockState != DockState::Calling)
        dock.Close();
    outbound = false;
    started = GetTickCount64();
    status = nullptr;
    try
    {
        download =
            std::async(std::launch::async, Fetch, start, earlier ? first : 0);
        waiting = true;
    }
    catch (const std::exception &)
    {
        status = L"Train unavailable";
    }
}

bool Visit::Prepare(const MonitorInfo &monitor)
{
    dock.Close();
    builds.reset();
    cargo.Close();
    train.Close();
    route = Plan(monitor, feed);
    target = Center(monitor);
    cargoChanged = true;
    return route.width > 0 && route.height > 0 &&
           train.Create(Role::Train, route) && cargo.Create(Role::Cargo, route);
}

void Visit::Begin(Feed cars, const MonitorInfo &monitor, ULONGLONG now)
{
    waiting = false;
    feed = std::move(cars);
    if (feed.cars.empty() || !Prepare(monitor))
    {
        Dismiss();
        status = L"No cars available for this visit";
        return;
    }
    first = feed.cars.front().number;
    started = now;
    lastFrame = 0;
    status = feed.pending   ? L"Awaiting review · Ctrl-click signal to recover"
             : feed.samples ? L"Offline sample train"
                            : nullptr;
}

void Visit::ClickSignal(HWND window, bool hide)
{
    if (window != dock.window || dockState != DockState::Idle || Active() ||
        download.valid())
        return;
    if (hide)
    {
        dockHidden = true;
        dock.Close();
        return;
    }
    const auto &layout = RENDER.GetLayout();
    if (Sharing() && GetKeyState(VK_CONTROL) < 0)
    {
        const auto folder = TicketFolder();
        wchar_t path[MAX_PATH]{};
        OPENFILENAMEW pick{};
        pick.lStructSize = sizeof(pick);
        pick.hwndOwner = window;
        pick.lpstrFile = path;
        pick.nMaxFile = ARRAYSIZE(path);
        pick.lpstrTitle = L"Call back a build from your private ticket";
        pick.lpstrFilter = L"Private train tickets\0*.blokticket\0";
        pick.lpstrInitialDir = folder.c_str();
        pick.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&pick))
            return;
        target = Center(layout.Monitor(layout.PrimaryIndex()));
        started = GetTickCount64();
        try
        {
            download =
                std::async(std::launch::async, Recover, std::wstring(path));
            waiting = true;
            dock.Close();
        }
        catch (const std::exception &)
        {
            status = L"Couldn't open ticket";
        }
        return;
    }
    dockState = DockState::Calling;
    GAMESTATE.PlayAttach();
    Call(layout.Monitor(layout.PrimaryIndex()));
}

void Visit::StartDrag(LayoutPoint at)
{
    // A click on a blok already in the corner must never ship it.
    grip = at;
    moved = false;
    shareArmed = false;
}

bool Visit::OverWagon(POINT screen) const
{
    RECT bounds{};
    if (!dock.window || !GetWindowRect(dock.window, &bounds))
        return false;
    bounds.left = bounds.right - int(dockRoute.pitch * dockRoute.scale);
    bounds.top = bounds.bottom - int(118 * dockRoute.scale);
    return PtInRect(&bounds, screen);
}

void Visit::Park(const MonitorLayout &layout, ULONGLONG now)
{
    if (std::abs(RENDER.m_iLastMouseX - grip.x) >=
            GetSystemMetrics(SM_CXDRAG) ||
        std::abs(RENDER.m_iLastMouseY - grip.y) >= GetSystemMetrics(SM_CYDRAG))
        moved = true;
    const bool dragging = moved &&
                          GAMESTATE.GetState() == GameState::GS_Drag_Free &&
                          !RENDER.m_bRight && GetCapture();
    if (dockHidden ||
        (!dragging && GAMESTATE.GetState() != GameState::GS_Static))
    {
        dock.Close();
        return;
    }
    const auto point =
        layout.VirtualToScreen(RENDER.m_iLastMouseX, RENDER.m_iLastMouseY);
    const int index =
        dragging ? layout.MonitorIndexAtScreen(point.x, point.y) : -1;
    const auto &monitor =
        layout.Monitor(index < 0 ? layout.PrimaryIndex() : index);
    const bool idle = !dragging;
    const bool resize = !dock.window ||
                        idle != (dockState == DockState::Idle) ||
                        !(BrickSize::ForDisplay(monitor) == dockRoute.size);
    // Check only while the signal is out. The bell's worker never owns
    // the download slot, so a player can always call the train immediately.
    if (idle && arrivals.Poll(now))
        PlaySoundW(MAKEINTRESOURCEW(IDR_STATION_BELL), GetModuleHandleW(nullptr),
                   SND_RESOURCE | SND_ASYNC | SND_NODEFAULT | SND_NOSTOP);
    const int frame = idle ? arrivals.Frame(now) : -1;
    // Both the red and gold lamps settle to a still image. Only the
    // little signal repaints during its two-second wave.
    if (!resize && idle && frame == signalFrame &&
        monitor.work.right == dockRoute.work.right &&
        monitor.work.bottom == dockRoute.work.bottom)
        return;
    if (!resize && !idle && now - dockFrame < 50)
        return;
    dockFrame = now;
    if (resize)
    {
        dock.Close();
        dockRoute = PlanDock(monitor, idle);
        if (!dock.Create(Role::Dock, dockRoute))
        {
            dock.Close();
            return;
        }
    }
    dockRoute.work = monitor.work;
    dockState = idle ? DockState::Idle : DockState::Loading;
    if (dragging && !resize && OverWagon({point.x, point.y}))
    {
        const auto *held = GAMESTATE.HeldBlok();
        dockState = held && TrainCar::Capture(*held).error.empty()
                        ? DockState::Ready
                        : DockState::TooLarge;
    }
    signalFrame = frame;
    PaintDock(reinterpret_cast<unsigned *>(dock.bitmap.pPixels), dockRoute,
              frame >= 0 ? DockState::Arrival : dockState,
              frame >= 0 ? frame * ArrivalSignal::FrameMs / 1000.0
                         : now / 1000.0);
    shareArmed = false;
    if (dragging && Sharing())
    {
        const bool ready =
            dockState == DockState::Ready && GetKeyState(VK_SHIFT) < 0;
        shareArmed = PlatformSign(dock.bitmap, dockRoute.scale,
                                  ready ? Sign::Ready : Sign::Practice) &&
                     ready;
    }
    if (!dock.Present(dockRoute, monitor.work.right - dockRoute.width))
        shareArmed = false;
}

void Visit::Drop(POINT screen)
{
    if (Active() || download.valid() || dockState != DockState::Ready ||
        !OverWagon(screen) || GAMESTATE.GetState() != GameState::GS_Drag_Free)
        return;
    const auto *held = GAMESTATE.HeldBlok();
    if (!held)
        return;
    auto copy = TrainCar::Capture(*held);
    if (!copy.error.empty() || !GAMESTATE.LoadShipment())
        return;
    // The build is already off the desktop. Only its portable description
    // travels to the worker, never live bloks or desktop coordinates.
    try
    {
        // Both the last visible sign and the release must agree. Pressing
        // Shift for a single stray frame cannot make a build public.
        const bool publish =
            shareArmed && Sharing() && GetKeyState(VK_SHIFT) < 0;
        download = std::async(std::launch::async, publish ? Submit : Ship,
                              std::move(copy.json));
        target = {screen.x, screen.y};
        started = GetTickCount64();
        waiting = outbound = true;
        GAMESTATE.PlayAttach();
    }
    catch (const std::exception &)
    {
        GAMESTATE.ReturnShipment();
        status = L"Couldn't load the train";
    }
}

Feed Visit::Receive()
{
    Feed result;
    try
    {
        result = download.get();
    }
    catch (const std::exception &)
    {
        // A failed worker has no receipt. Dismiss returns the load.
    }
    if (outbound && !result.samples && !result.cars.empty())
        GAMESTATE.ConfirmShipment();
    return result;
}

void Visit::Tick(const MonitorLayout &layout, ULONGLONG now)
{
    if (layout.Empty())
        return;
    if (!download.valid() && !train.window)
    {
        Park(layout, now);
        return;
    }
    // Monitor indexes may change after a disconnect. Keep the physical
    // destination when possible, otherwise continue on the primary screen.
    int index = layout.MonitorIndexAtScreen(target.x, target.y);
    const auto &display =
        layout.Monitor(index < 0 ? layout.PrimaryIndex() : index);
    // Fetch during the swing. Even an instant local response leaves
    // enough time to see the arm rise and the signal turn green.
    if (waiting && dock.window && dockState == DockState::Calling &&
        now - started < 650)
    {
        if (now - dockFrame >= 16)
        {
            dockFrame = now;
            PaintDock(reinterpret_cast<unsigned *>(dock.bitmap.pPixels),
                      dockRoute, dockState, (now - started) / 1000.0);
            dock.Present(dockRoute, dockRoute.work.right - dockRoute.width);
        }
        return;
    }
    if (download.valid() &&
        download.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        Feed result = Receive();
        // Never display a cancelled request or a response delayed by sleep.
        if (waiting && now - started < 10000)
        {
            if (outbound && result.cars.empty())
            {
                Dismiss();
                status = L"Build returned · Check your ticket before retrying";
                return;
            }
            Begin(std::move(result), display, now);
            if (!outbound && train.window)
                arrivals.Visited(feed);
            // A shipment starts at the platform, already fully on screen.
            if (outbound && train.window)
                started -= ULONGLONG(1000 * route.seconds * route.width /
                                     (route.work.Width() + route.width));
        }
        else
            Dismiss();
    }
    if (!train.window || now - lastFrame < 16)
        return;
    lastFrame = now;
    const double elapsed = (now - started) / 1000.0;
    if (elapsed >= route.seconds)
    {
        Dismiss();
        return;
    }
    const auto &work = display.work;
    if (work.left != route.work.left || work.top != route.work.top ||
        work.right != route.work.right || work.bottom != route.work.bottom ||
        !(BrickSize::ForDisplay(display) == route.size))
    {
        const double progress = elapsed / route.seconds;
        if (!Prepare(display))
        {
            Dismiss();
            return;
        }
        started = now - ULONGLONG(progress * route.seconds * 1000);
    }

    const double time = (now - started) / 1000.0;
    const int origin =
        work.right - int(time / route.seconds * (work.Width() + route.width));
    sourceX = std::max(0, work.left - origin);
    Paint(reinterpret_cast<unsigned *>(train.bitmap.pPixels), route, feed,
          time);
    if (feed.pending)
        PlatformSign(train.bitmap, route.scale, Sign::Pending);
    // The cargo moves with its window. Only repaint on pickup or resize.
    if (cargoChanged)
    {
        builds = std::make_unique<Cargo>(
            reinterpret_cast<unsigned *>(cargo.bitmap.pPixels), route, feed);
        cargoChanged = false;
    }
    if (!train.Present(route, origin) || !cargo.Present(route, origin))
        Dismiss();
}

void Visit::Grab(HWND window, POINT client)
{
    if (!builds || window != cargo.window || GetCapture() ||
        GAMESTATE.GetState() != GameState::GS_Static)
        return;
    size_t index = 0;
    const int sourceY = std::max(0, route.height - route.work.Height());
    LayoutPoint pixel{client.x + sourceX, client.y + sourceY};
    auto *blok = builds->At(pixel.x, pixel.y, index);
    if (!blok || !ClientToScreen(window, &client))
        return;
    const auto &layout = RENDER.GetLayout();
    auto at = layout.ScreenToVirtual(client.x, client.y);
    auto &car = feed.cars[index];
    LayoutPoint origin{at.x - pixel.x, at.y - pixel.y};
    // Temporarily empty this car. A blocked pickup can still be put back.
    pickupIndex = index;
    pickupIsPractice = outbound && feed.samples;
    pickupPieces.swap(car.pieces);
    cargoChanged = true;
    lastFrame = 0;
    if (GAMESTATE.GrabCargo(builds->loads[index], blok, origin, at, layout))
    {
        // Transfer capture to the persistent overlay. This drag must
        // survive even if the last car exits while the button is down.
        // Showing the ride never changes focus. After a deliberate grab
        // Windows requires a foreground window for full desktop capture.
        SetForegroundWindow(RENDER.hWnd);
        SetCapture(RENDER.hWnd);
        if (GetCapture() != RENDER.hWnd)
            GAMESTATE.CancelDrag();
    }
    else
        ResolvePickup(false);
}

void Visit::ResolvePickup(bool placed)
{
    // An offline shipment still has its original until the player actually
    // takes it. If the train has gone, return that original on cancellation.
    if (pickupIsPractice)
    {
        if (placed)
            GAMESTATE.ConfirmShipment();
        else if (pickupPieces.empty())
            GAMESTATE.ReturnShipment();
    }
    if (!placed && !pickupPieces.empty())
    {
        feed.cars[pickupIndex].pieces.swap(pickupPieces);
        cargoChanged = true;
        lastFrame = 0;
    }
    pickupIsPractice = false;
    pickupPieces.clear();
}

void Visit::Dismiss()
{
    waiting = false;
    // Escape can dismiss a ride, but cannot recall an in-flight request.
    // Resolve its receipt even if the player closes the game meanwhile.
    if (outbound && !download.valid())
    {
        if (!pickupIsPractice)
            GAMESTATE.ReturnShipment();
        outbound = false;
    }
    pickupPieces.clear();
    dock.Close();
    builds.reset();
    status = nullptr;
    cargo.Close();
    train.Close();
    feed = {};
}

void Visit::Shutdown()
{
    if (GAMESTATE.GetState() == GameState::GS_Drag_Lifting)
        GAMESTATE.CancelDrag();
    arrivals.Stop();
    if (download.valid())
        Receive();
    Dismiss();
}
} // namespace Train
