#include "../src/Blokaroka.h"

#include <cstdio>

volatile bool g_bIsAppAlive = true;
float g_fDeltaT = 1.0f / 60.0f;
float g_fElapsedTime = 0.0f;

static bool LeftEdgeIsVisible()
{
    const MonitorLayout &layout = RENDER.GetLayout();
    for (int i = 0; i < layout.MonitorCount(); ++i)
    {
        const MonitorRect monitor = layout.VirtualRect(i);
        if (monitor.left != 0)
            continue;

        // Place the slanted side flush with the first column. The next row
        // of probes checks the single-pixel drawing path used for outlines.
        const int y = monitor.top + monitor.Height() / 2;
        const BrickSize size = layout.BrickSizeAt({0, y});
        const int sideWidth = size.width / 2 - 1;
        Blok brick(COLOR_RED, sideWidth, y);
        brick.ResizeConstruction(size);
        brick.DrawBlok();
        const int outlineY = y + size.height + 3;
        RENDER.SetPixel(0, outlineY, COLOR_RED);
        RENDER.PresentFrame();
        GdiFlush();

        auto hit = [&](int x, int row) {
            LayoutPoint screen = layout.VirtualToScreen(x, row);
            return WindowFromPoint(POINT{screen.x, screen.y});
        };
        HWND overlay = hit(sideWidth + size.width / 2, y);
        wchar_t name[32]{};
        if (!GetClassNameW(overlay, name, ARRAYSIZE(name)) ||
            lstrcmpW(name, L"Blokaroka") != 0)
            return false;
        for (int x = 0; x <= sideWidth; ++x)
            if (hit(x, y) != overlay)
                return false;
        return hit(0, outlineY) == overlay && hit(1, outlineY) != overlay;
    }
    return false;
}

static WNDPROC controlsProc;
static int menuOpenCount;

static LRESULT CALLBACK ObserveControls(HWND window, UINT message, WPARAM wParam,
                                        LPARAM lParam)
{
    if (message == WM_INITMENUPOPUP)
    {
        HMENU menu = reinterpret_cast<HMENU>(wParam);
        if (GetMenuState(menu, MENU_AUTO_SNAP, MF_BYCOMMAND) != UINT(-1) &&
            GetMenuState(menu, MENU_EXIT, MF_BYCOMMAND) != UINT(-1))
            ++menuOpenCount;
    }
    if (message == WM_ENTERIDLE && wParam == MSGF_MENU)
        EndMenu();
    return CallWindowProcW(controlsProc, window, message, wParam, lParam);
}

static bool TaskbarOpensMenu()
{
    HWND controls = FindWindowW(L"BlokarokaControls", nullptr);
    if (!controls || !IsIconic(controls) ||
        !(GetWindowLongPtrW(controls, GWL_EXSTYLE) & WS_EX_APPWINDOW))
        return false;
    HWND overlay = nullptr;
    while ((overlay = FindWindowExW(nullptr, overlay, L"Blokaroka", nullptr)))
        if (!(GetWindowLongPtrW(overlay, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
            return false;

    // Exercise the same restore that Explorer requests. Dismiss the real
    // popup twice to verify the next click can open it again.
    controlsProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        controls, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ObserveControls)));
    if (!controlsProc)
        return false;
    for (int i = 0; i < 2; ++i)
    {
        ShowWindow(controls, SW_RESTORE);
        RENDER.HandleWindows();
    }
    SetWindowLongPtrW(controls, GWLP_WNDPROC,
                      reinterpret_cast<LONG_PTR>(controlsProc));
    return menuOpenCount == 2 && IsIconic(controls) &&
           IsWindowVisible(RENDER.hWnd) && !IsIconic(RENDER.hWnd) && g_bIsAppAlive;
}

int main()
{
    // Exercise actual layered windows on a private desktop. The user keeps
    // their input desktop and cursor, and the game does not open their save.
    wchar_t name[64];
    swprintf_s(name, L"BlokarokaInputTest%lu", GetCurrentProcessId());
    HDESK desktop =
        CreateDesktopW(name, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop))
    {
        std::printf("Private Windows desktop unavailable (%lu)\n",
                    GetLastError());
        return 77;
    }

    HINSTANCE instance = GetModuleHandleW(nullptr);
    // SS_NOTIFY makes the background a real hit-test target in empty space.
    HWND background = CreateWindowExW(
        0, L"STATIC", L"Background", WS_POPUP | WS_VISIBLE | SS_NOTIFY, 0, 0,
        500, 500, nullptr, nullptr, instance, nullptr);
    if (!background || !RENDER.InitRenderer(instance))
        return 1;
    PHYSICS.Init();
    LayoutPoint at = RENDER.GetLayout().ScreenToVirtual(200, 200);
    GAMESTATE.m_vpoBloks.push_back(new Blok(COLOR_RED, at.x, at.y));
    GAMESTATE.Update(RENDER.GetLayout());
    RENDER.RenderFrame();
    RENDER.PresentFrame();
    GdiFlush();

    POINT face{203, 207};
    bool brickReceivesHover = WindowFromPoint(face) == RENDER.hWnd;
    bool desktopReceivesHover = WindowFromPoint(POINT{260, 260}) == background;

    // Deliver window messages directly to our own overlay. No system-wide
    // pointer injection or movement is needed to check the capture lifecycle.
    ScreenToClient(RENDER.hWnd, &face);
    LPARAM click = MAKELPARAM(face.x, face.y);
    SendMessageW(RENDER.hWnd, WM_LBUTTONDOWN, MK_LBUTTON, click);
    bool dragging = GetCapture() == RENDER.hWnd &&
                    GAMESTATE.GetState() == GameState::GS_Drag_Free;
    bool tracked = true;
    LPARAM target = click;
    for (LayoutPoint delta : {LayoutPoint{130, 75}, {-30, 60}, {90, -50}})
    {
        target = MAKELPARAM(face.x + delta.x, face.y + delta.y);
        SendMessageW(RENDER.hWnd, WM_MOUSEMOVE, MK_LBUTTON, target);
        GAMESTATE.Update(RENDER.GetLayout());
        Blok *brick = GAMESTATE.m_vpoBloks.front();
        if (brick->GetRenderX() != at.x + delta.x ||
            brick->GetRenderY() != at.y + delta.y)
            tracked = false;
    }
    SendMessageW(RENDER.hWnd, WM_LBUTTONUP, 0, target);
    bool released =
        !GetCapture() && GAMESTATE.GetState() == GameState::GS_Static;

    GAMESTATE.ClearBloks();
    RENDER.RenderFrame();
    const bool leftEdge = LeftEdgeIsVisible();
    const bool taskbarMenu = TaskbarOpensMenu();
    RENDER.Shutdown();
    DestroyWindow(background);
    if (brickReceivesHover && desktopReceivesHover && dragging && tracked &&
        released && leftEdge && taskbarMenu)
        return 0;
    std::fprintf(
        stderr, "Brick hover %d, background hover %d, capture %d, tracked %d, release %d, left edge %d, taskbar menu %d\n",
        brickReceivesHover, desktopReceivesHover, dragging, tracked, released, leftEdge, taskbarMenu);
    return 1;
}
