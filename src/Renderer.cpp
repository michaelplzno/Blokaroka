#include "Renderer.h"
#include "TrainCar.h"
#include "TrainVisit.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{

typedef BOOL(WINAPI *PFN_SetProcessDpiAwarenessContext)(void *);
typedef HRESULT(WINAPI *PFN_GetDpiForMonitor)(HMONITOR, int, UINT *, UINT *);

PFN_GetDpiForMonitor ResolveGetDpiForMonitor()
{
    static PFN_GetDpiForMonitor fn = []() -> PFN_GetDpiForMonitor {
        HMODULE shcore = LoadLibraryW(L"Shcore.dll");
        if (!shcore)
        {
            return NULL;
        }
        return (PFN_GetDpiForMonitor)GetProcAddress(shcore, "GetDpiForMonitor");
    }();
    return fn;
}

BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdcMonitor,
                              LPRECT lprcMonitor, LPARAM dwData)
{
    std::vector<MonitorInfo> *monitors = (std::vector<MonitorInfo> *)dwData;

    MONITORINFOEXW info;
    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(hMonitor, &info))
    {
        return TRUE;
    }

    MonitorInfo monitor;
    monitor.bounds.left = info.rcMonitor.left;
    monitor.bounds.top = info.rcMonitor.top;
    monitor.bounds.right = info.rcMonitor.right;
    monitor.bounds.bottom = info.rcMonitor.bottom;
    monitor.work.left = info.rcWork.left;
    monitor.work.top = info.rcWork.top;
    monitor.work.right = info.rcWork.right;
    monitor.work.bottom = info.rcWork.bottom;
    monitor.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;

    // Effective DPI (MDT_EFFECTIVE_DPI == 0), resolved at runtime so
    // the app still loads on Windows versions predating Shcore.dll.
    PFN_GetDpiForMonitor getDpi = ResolveGetDpiForMonitor();
    UINT dpiX = 96;
    UINT dpiY = 96;
    if (getDpi && SUCCEEDED(getDpi(hMonitor, 0, &dpiX, &dpiY)) && dpiX > 0 &&
        dpiY > 0)
    {
        monitor.dpiX = (int)dpiX;
        monitor.dpiY = (int)dpiY;
    }

    monitors->push_back(monitor);
    return TRUE;
}

} // namespace

b2Vec2 Renderer::Pixel::ToPhysics()
{
    b2Vec2 ret;
    ret.x = m_iX * PIXELS_TO_PHYSICS;
    ret.y = (RENDER.GetHeight() - m_iY) * PIXELS_TO_PHYSICS;
    return ret;
}

Renderer::Pixel::Pixel(b2Vec2 physicsPoint)
{
    SetFromPhysics(physicsPoint);
}

void Renderer::Pixel::SetFromPhysics(b2Vec2 physicsPoint)
{
    m_iX = static_cast<int>(std::lround(physicsPoint.x * PHYSICS_TO_PIXELS));
    m_iY = RENDER.GetHeight() -
           static_cast<int>(std::lround(physicsPoint.y * PHYSICS_TO_PIXELS));
}

// While a menu or file picker is open, Escape belongs to Windows.
static bool controlsOpen = false;
static bool choosingCar = false;

static void SaveTrainCar(HWND owner, const TrainCar::Export &car)
{
    if (!car.error.empty())
    {
        MessageBoxW(owner, car.error.c_str(), L"Can't export this train car",
                    MB_OK | MB_ICONWARNING);
        return;
    }
    wchar_t path[MAX_PATH] = L"train-car.json";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = L"Export a local copy of this train car";
    dialog.lpstrFile = path;
    dialog.nMaxFile = ARRAYSIZE(path);
    dialog.lpstrFilter = L"Blokaroka train car (*.json)\0*.json\0";
    dialog.lpstrDefExt = L"json";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog))
        return;
    std::ofstream file(path, std::ios::binary);
    file << car.json;
    file.close();
    if (!file)
        MessageBoxW(owner, L"Could not write the train car file.",
                    L"Export failed", MB_OK | MB_ICONERROR);
}

// Windows hit-tests the alpha channel of each layered window. A visible brick
// receives ordinary mouse messages. Transparent desktop pixels pass straight
// through. Capture keeps an active drag working across brick and monitor edges.
static void HandleBrickMouse(HWND window, UINT message, LPARAM position)
{
    POINT screen{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
    ClientToScreen(window, &screen);
    LayoutPoint at = RENDER.GetLayout().ScreenToVirtual(screen.x, screen.y);
    Renderer::Pixel pixel(at.x, at.y);

    if (message == WM_MOUSEMOVE)
    {
        if (GetCapture() == window &&
            GAMESTATE.GetState() != GameState::GS_Static)
        {
            PHYSICS.OnMouseMove(pixel.ToPhysics());
            GAMESTATE.MoveSelected(at.x, at.y, at.x - RENDER.m_iLastMouseX,
                                   at.y - RENDER.m_iLastMouseY);
        }
    }
    else if (message == WM_LBUTTONUP || message == WM_RBUTTONUP)
    {
        if (GetCapture() == window &&
            (message == WM_RBUTTONUP) == RENDER.m_bRight)
        {
            if (message == WM_LBUTTONUP)
                Train::Express.Drop(screen);
            PHYSICS.OnMouseUp();
            GAMESTATE.SetState(GameState::GS_Static);
            RENDER.m_bRight = false;
            ReleaseCapture();
        }
    }
    else if (!controlsOpen && GAMESTATE.GetState() == GameState::GS_Static)
    {
        const bool split = message == WM_RBUTTONDOWN;
        if (choosingCar)
        {
            choosingCar = false;
            // Right-click cancels the pick without detaching anything.
            if (split)
                return;
            const auto *brick = GAMESTATE.GetBlokAt(at.x, at.y);
            if (!brick)
                return;
            // Take a complete copy before entering the modal dialog loop.
            controlsOpen = true;
            SaveTrainCar(window, TrainCar::Capture(*brick));
            controlsOpen = false;
            return;
        }
        if (split)
        {
            Blok *brick = GAMESTATE.GetBlokAt(at.x, at.y);
            if (!brick)
                return;
            if (brick->CanDetachUp())
                brick->DetachUp();
            else if (brick->CanDetachDown())
                brick->DetachDown();
            GAMESTATE.RegenPhysics();
        }
        PHYSICS.OnMouseMove(pixel.ToPhysics());
        if (Blok *brick = PHYSICS.OnMouseDown(pixel.ToPhysics()))
        {
            RENDER.m_bRight = split;
            if (split)
                GAMESTATE.SetSplitDragging(brick, at.x, at.y);
            else
                GAMESTATE.SetDragging(brick, at.x, at.y);
            SetCapture(window);
        }
    }
    RENDER.m_iLastMouseX = at.x;
    RENDER.m_iLastMouseY = at.y;
}

static void HandleEscape()
{
    if (choosingCar)
        choosingCar = false;
    else if (Train::Express.Active())
        Train::Express.Dismiss();
    else
        g_bIsAppAlive = false;
}

LRESULT CALLBACK KeyHookWndProc(int nCode, WPARAM wParam, LPARAM lParam)
{ // WH_MOUSE hook procedure

    if (!(nCode < 0))
    { // Process hook

        KBDLLHOOKSTRUCT hook = *(PKBDLLHOOKSTRUCT)lParam;

        switch (wParam)
        {
        case WM_KEYDOWN: {
            if (hook.vkCode == VK_ESCAPE && !controlsOpen)
            {
                HandleEscape();

                return 1;
            }
        }
        }
    }

    // Call next hook
    return CallNextHookEx(NULL, nCode, wParam, lParam);
}

// The thumbnail button is optional. Explorer may be unavailable, for example
// when the desktop session is starting. The full menu also offers gravity.
static void AddGravityThumbnailButton(HWND window, HINSTANCE instance)
{
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return;

    ITaskbarList3 *taskbar = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr,
                                   CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&taskbar))))
    {
        if (SUCCEEDED(taskbar->HrInit()))
        {
            THUMBBUTTON button{};
            button.dwMask = THB_ICON | THB_TOOLTIP | THB_FLAGS;
            button.iId = SUBMENU_GRAVITY;
            button.hIcon = LoadIcon(instance, MAKEINTRESOURCE(IDI_ICON2));
            wcscpy_s(button.szTip, L"Toggle gravity");
            button.dwFlags = THBF_ENABLED;
            taskbar->ThumbBarAddButtons(window, 1, &button);
        }
        taskbar->Release();
    }
    CoUninitialize();
}

static int TrainMonitor()
{
    const auto &layout = RENDER.GetLayout();
    POINT point{};
    GetCursorPos(&point);
    int index = layout.MonitorIndexAtScreen(point.x, point.y);
    return index < 0 ? layout.PrimaryIndex() : index;
}

// The quick action uses the taskbar under the pointer. This dialog also
// lets players with one taskbar send a visit to a different monitor.
static INT_PTR CALLBACK TrainOptions(HWND dialog, UINT message, WPARAM w, LPARAM)
{
    const auto &layout = RENDER.GetLayout();
    if (message == WM_INITDIALOG)
    {
        for (int i = 0; i < layout.MonitorCount(); ++i)
        {
            const auto &m = layout.Monitor(i);
            auto name = L"Display " + std::to_wstring(i + 1) + L"  (" +
                        std::to_wstring(m.bounds.Width()) + L" x " +
                        std::to_wstring(m.bounds.Height()) + L")";
            if (m.primary)
                name += L"  Primary";
            SendDlgItemMessageW(dialog, IDC_TRAIN_DISPLAY, CB_ADDSTRING, 0,
                                reinterpret_cast<LPARAM>(name.c_str()));
        }
        SendDlgItemMessageW(dialog, IDC_TRAIN_DISPLAY, CB_SETCURSEL, TrainMonitor(), 0);
        SendDlgItemMessageW(dialog, IDC_CAR_NUMBER, EM_SETLIMITTEXT, 17, 0);
        return TRUE;
    }
    if (message != WM_COMMAND)
        return FALSE;
    if (LOWORD(w) == IDOK)
    {
        wchar_t text[18]{};
        GetDlgItemTextW(dialog, IDC_CAR_NUMBER, text, ARRAYSIZE(text));
        wchar_t *end;
        Train::Number number = std::wcstoll(text, &end, 10);
        if (*text && (*end || number < 1 || number > Train::MaxNumber))
        {
            MessageBoxW(dialog, L"Enter a positive car number or leave it blank.",
                        L"Call the train", MB_OK);
            return TRUE;
        }
        int index = int(SendDlgItemMessageW(dialog, IDC_TRAIN_DISPLAY,
                                             CB_GETCURSEL, 0, 0));
        if (index >= 0 && index < layout.MonitorCount())
            Train::Express.Call(layout.Monitor(index), number);
    }
    else if (LOWORD(w) != IDCANCEL)
        return FALSE;
    EndDialog(dialog, LOWORD(w));
    return TRUE;
}

// Keep the less common browsing and file tools together. Calling the
// train and loading a creation both work directly on the desktop.
static void AddTrainTools(HMENU parent)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    if (Train::Express.Status())
        AppendMenuW(menu, MF_GRAYED, 0, Train::Express.Status());
    if (Train::Express.Active())
        AppendMenuW(menu, MF_STRING, MENU_TRAIN_DISMISS, L"Dismiss train");
    else
    {
        AppendMenuW(menu, MF_STRING, MENU_TRAIN, L"Call the train");
        AppendMenuW(menu, MF_STRING, MENU_TRAIN_OPTIONS,
                    L"Choose a car number or display...");
        if (Train::Express.HasEarlier())
            AppendMenuW(menu, MF_STRING, MENU_TRAIN_EARLIER, L"Call earlier cars");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const auto &alerts = Train::Express.arrivals;
    if (alerts.Available())
        AppendMenuW(menu, MF_STRING | (alerts.Enabled() ? MF_CHECKED : 0),
                    MENU_TRAIN_ALERTS, L"New car alerts");
    AppendMenuW(menu, MF_STRING, MENU_EXPORT_CAR,
                L"Export train car... (click a blok, Esc to cancel)");
    if (!AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(menu),
                     L"Taskbar Express"))
        DestroyMenu(menu);
}

static UINT ShowControlsMenu(HWND window)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return 0;

    AppendMenuW(menu, MF_STRING, MENU_BASIC,
                L"Basic Colors");
    AppendMenuW(menu, MF_STRING, MENU_AMETHYST,
                L"Amethyst");
    AppendMenuW(menu, MF_STRING, MENU_TOPAZ, L"Topaz");
    AppendMenuW(menu, MF_STRING, MENU_PERIDOT,
                L"Peridot");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(
        menu,
        MF_STRING |
            (GAMESTATE.AutoSnapEnabled() ? MF_CHECKED : MF_UNCHECKED),
        MENU_AUTO_SNAP, L"Auto-snap on impact or when stacked");
    if (PHYSICS.IsGravityOn())
        AppendMenuW(menu, MF_STRING, MENU_G_OFF,
                    L"Turn Gravity OFF");
    else
        AppendMenuW(menu, MF_STRING, MENU_G_ON,
                    L"Turn Gravity ON");
    if (PHYSICS.IsDebugRenderOn())
        AppendMenuW(menu, MF_STRING, MENU_DEBUG_DRAW_OFF,
                    L"Turn Debug Draw OFF");
    else
        AppendMenuW(menu, MF_STRING, MENU_DEBUG_DRAW_ON,
                    L"Turn Debug Draw ON");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    if (HMENU achievements = CreatePopupMenu())
    {
        auto add = [&](GameState::Milestone goal, const wchar_t *label) {
            UINT check = GAMESTATE.HasMilestone(goal) ? MF_CHECKED : MF_UNCHECKED;
            AppendMenuW(achievements, MF_STRING | MF_GRAYED | check, 0, label);
        };
        add(GameState::FirstSnap, L"First Snap - Join two bloks");
        add(GameState::HighFive, L"High Five - Build a column five bloks tall");
        add(GameState::ColorTheory, L"Color Theory - Join three colors in one build");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(achievements), L"Achievements");
    }
    AddTrainTools(menu);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, MENU_RESET, L"Reset");
    AppendMenuW(menu, MF_STRING, MENU_SAVE, L"Save");
    AppendMenuW(menu, MF_STRING, MENU_LOAD, L"Load");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, MENU_EXIT, L"Exit");

    POINT point{};
    GetCursorPos(&point);
    UINT command = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_WORKAREA,
                                    point.x, point.y, window, nullptr);
    DestroyMenu(menu);
    return command;
}

static void HandleMenuCommand(HWND owner, WPARAM wParam)
{
    if (wParam == MENU_EXIT)
    {
        g_bIsAppAlive = false;
    }
    else if (wParam == MENU_TRAIN || wParam == MENU_TRAIN_EARLIER)
        Train::Express.Call(RENDER.GetLayout().Monitor(TrainMonitor()), 0,
                            wParam == MENU_TRAIN_EARLIER);
    else if (wParam == MENU_TRAIN_ALERTS)
        Train::Express.arrivals.Toggle();
    else if (wParam == MENU_TRAIN_OPTIONS)
        DialogBoxW(RENDER.m_hInstance, MAKEINTRESOURCEW(IDD_CALL_TRAIN),
                   owner, TrainOptions);
    else if (wParam == MENU_TRAIN_DISMISS)
        Train::Express.Dismiss();
    else if (wParam == MENU_EXPORT_CAR)
        choosingCar = true;
    else if (wParam == MENU_RESET)
    {
        int answer =
            MessageBoxW(owner,
                        L"Are you sure you want to reset your bloks? This "
                        L"cannot be undone.",
                        L"Reset Your Bloks?", MB_YESNO | MB_ICONQUESTION);
        if (answer == IDYES)
        {
            GAMESTATE.ClearBloks();
            GAMESTATE.GenerateRandomBloks(RENDER.GetLayout());
            RENDER.m_bNeedsPop = true;
        }
    }
    else if (wParam == MENU_SAVE)
    {
        OPENFILENAMEW ofn;       // common dialog box structure
        wchar_t szFile[260];     // buffer for file name


        // Initialize OPENFILENAME
        ZeroMemory(&ofn, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFile = szFile;
        // Set lpstrFile[0] to '\0' so that GetOpenFileName does not
        // use the contents of szFile to initialize itself.
        ofn.lpstrFile[0] = '\0';
        ofn.nMaxFile = sizeof(szFile);
        ofn.lpstrFilter = L".blok";
        ofn.lpstrDefExt = L"blok";
        ofn.nFilterIndex = 0;
        ofn.lpstrFileTitle = NULL;
        ofn.nMaxFileTitle = 0;
        ofn.lpstrInitialDir = NULL;
        ofn.Flags = OFN_PATHMUSTEXIST;

        // Display the Open dialog box.

        if (GetSaveFileNameW(&ofn) == TRUE)
        {

            int answer = IDYES;

            WIN32_FIND_DATAW FindFileData;
            HANDLE handle = FindFirstFileW(szFile, &FindFileData);

            if (handle != INVALID_HANDLE_VALUE)
            {
                MessageBoxW(owner,
                            L"This file already exists, are you sure you "
                            L"want to overwrite it?",
                            L"Overwrite Save File?",
                            MB_YESNO | MB_ICONQUESTION);
            }

            if (answer == IDYES)
            {
                std::wstringstream wss;
                wss << szFile;
                GAMESTATE.DumpGamestate(wss.str());
            }
        }
    }
    else if (wParam == MENU_LOAD)
    {
        OPENFILENAMEW ofn;       // common dialog box structure
        wchar_t szFile[260];     // buffer for file name


        // Initialize OPENFILENAME
        ZeroMemory(&ofn, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFile = szFile;
        // Set lpstrFile[0] to '\0' so that GetOpenFileName does not
        // use the contents of szFile to initialize itself.
        ofn.lpstrFile[0] = '\0';
        ofn.nMaxFile = sizeof(szFile);
        ofn.lpstrFilter = L"Blok\0*.blok\0Text\0*.TXT\0All\0*.*";
        ofn.lpstrDefExt = L"blok";
        ofn.nFilterIndex = 1;
        ofn.lpstrFileTitle = NULL;
        ofn.nMaxFileTitle = 0;
        ofn.lpstrInitialDir = NULL;
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

        // Display the Open dialog box.

        if (GetOpenFileNameW(&ofn) == TRUE)
        {
            std::wstringstream wss;
            wss << szFile;
            if (!GAMESTATE.ReadGamestate(wss.str(), RENDER.GetLayout()))
                MessageBoxW(owner, L"Could not read that brick layout.", L"Blokaroka", MB_OK);

            RENDER.RenderFrame();
            RENDER.PresentFrame();
        }
    }
    else if (wParam == MENU_BASIC || wParam == MENU_AMETHYST ||
             wParam == MENU_TOPAZ || wParam == MENU_PERIDOT)
    {
        GAMESTATE.SetColorsForMenu(wParam);
    }
    else if (wParam == MENU_AUTO_SNAP)
    {
        GAMESTATE.SetAutoSnap(!GAMESTATE.AutoSnapEnabled());
    }
    else if (wParam == MENU_G_ON)
    {
        PHYSICS.ChangeGravity(-10.0f);
    }
    else if (wParam == MENU_G_OFF)
    {
        PHYSICS.ChangeGravity(0.0f);
    }
    else if (wParam == MENU_DEBUG_DRAW_ON)
    {
        PHYSICS.ToggleDebugRender();
    }
    else if (wParam == MENU_DEBUG_DRAW_OFF)
    {
        PHYSICS.ToggleDebugRender();
    }
    else if (LOWORD(wParam) == SUBMENU_GRAVITY)
    {
        PHYSICS.ToggleGravity();
    }
    else
    {
        // This case should never be reached.
        std::stringstream ss;
        ss << "You pressed option:" << wParam;
        std::string s = ss.str();
        std::wstring ws(s.begin(), s.end());
        MessageBoxW(NULL, ws.c_str(), L"Blockaroka Alert", MB_OK);
    }
}

// Explorer restores this small window when the user selects the taskbar
// button. The monitor overlays stay visible while the controls are minimized.
static LRESULT CALLBACK ControlsProc(HWND window, UINT message, WPARAM wParam,
                                     LPARAM lParam)
{
    static const UINT taskbarReady = RegisterWindowMessageW(L"TaskbarButtonCreated");
    constexpr UINT openMenu = WM_APP + 1;
    if (taskbarReady && message == taskbarReady)
    {
        AddGravityThumbnailButton(window, RENDER.m_hInstance);
        return 0;
    }

    switch (message)
    {
    case WM_SIZE:
        if (wParam == SIZE_RESTORED && IsWindowVisible(window))
            PostMessageW(window, openMenu, 0, 0);
        return 0;
    case openMenu:
        if (!IsIconic(window) && !controlsOpen)
        {
            controlsOpen = true;
            choosingCar = false;
            UINT command = ShowControlsMenu(window);
            if (command)
                HandleMenuCommand(window, command);
            ShowWindow(window, SW_MINIMIZE);
            controlsOpen = false;
        }
        return 0;
    case WM_COMMAND:
        HandleMenuCommand(window, wParam);
        return 0;
    case WM_CLOSE:
        g_bIsAppAlive = false;
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam)
{
    // Switch the windows message to figure out what it is
    switch (uMessage)
    {
    case WM_SETCURSOR:
        if (choosingCar && LOWORD(lParam) == HTCLIENT)
        {
            SetCursor(LoadCursor(nullptr, IDC_CROSS));
            return TRUE;
        }
        return DefWindowProc(hWnd, uMessage, wParam, lParam);
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        HandleBrickMouse(hWnd, uMessage, lParam);
        return 0;
    case WM_CAPTURECHANGED:
        GAMESTATE.CancelDrag();
        return 0;
    case WM_POWERBROADCAST:
        // Every overlay receives the broadcast. The primary survives rebuilds.
        if (hWnd == RENDER.hWnd)
            RENDER.OnPowerBroadcast(wParam, lParam);
        return TRUE;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
    case WM_SETTINGCHANGE:
        RENDER.RequestDisplayRefresh();
        return 0;
    case WM_KEYDOWN: // User pressed a key.
    {
        if (wParam == VK_ESCAPE && !controlsOpen)
        {
            HandleEscape();
            return 1;
        }

        return 0;
    }

    case WM_PAINT: {
        // Windows retains the last layered image. Acknowledge this
        // request so Windows can deliver the next paint when needed.
        ValidateRect(hWnd, nullptr);
        return 0;
    }

    case WM_DESTROY:
    case WM_CLOSE:
        if (hWnd == RENDER.hWnd)
            g_bIsAppAlive = false;
        return 0;

    default: // Some other message
    {
        // Let windows handle this message
        return DefWindowProc(hWnd, uMessage, wParam, lParam);
    }
    }
}

Renderer RENDER;

Renderer::Renderer(unsigned *pixels, int width, int height) : Renderer()
{
    m_Width = m_Image.width = width;
    m_Height = m_Image.height = height;
    m_Image.pitch = width * sizeof(unsigned);
    m_Image.pPixels = reinterpret_cast<BYTE *>(pixels);
    const size_t count = static_cast<size_t>(width) * height;
    m_depthBuffer.resize(count);
    std::fill_n(pixels, count, 0u);
}

unsigned Renderer::DepthAt(int x, int y) const
{
    if (x < 0 || y < 0 || x >= m_Width || y >= m_Height ||
        !m_Image.pPixels[y * m_Image.pitch + x * 4 + 3])
        return 0;
    return m_depthBuffer[y * m_Width + x];
}

void Renderer::CancelDesktopDrag()
{
    // A lost button-up must not throw a brick with the last cursor velocity.
    Blok *held = GAMESTATE.HeldBlok();
    if (held && held->PhysicsInited())
        b2Body_SetLinearVelocity(held->Body(), b2Vec2_zero);
    GAMESTATE.CancelDrag();
    HWND capture = GetCapture();
    if (std::find(m_windows.begin(), m_windows.end(), capture) !=
        m_windows.end())
        ReleaseCapture();
}

void Renderer::OnPowerBroadcast(WPARAM event, LPARAM data)
{
    const bool wasPaused = m_suspended || m_displayOff;
    switch (event)
    {
    case PBT_APMSUSPEND:
        m_suspended = true;
        break;
    case PBT_APMRESUMEAUTOMATIC:
    case PBT_APMRESUMESUSPEND:
    case PBT_APMRESUMECRITICAL:
        m_suspended = false;
        m_resuming = true;
        break;
    case PBT_POWERSETTINGCHANGE: {
        auto *setting = reinterpret_cast<const POWERBROADCAST_SETTING *>(data);
        if (!setting || setting->PowerSetting != GUID_CONSOLE_DISPLAY_STATE ||
            setting->DataLength != sizeof(DWORD))
            return;
        DWORD state;
        std::memcpy(&state, setting->Data, sizeof(state));
        m_displayOff = state == PowerMonitorOff;
        break;
    }
    }
    const bool paused = m_suspended || m_displayOff;
    if (!wasPaused && paused)
        CancelDesktopDrag();
    if (wasPaused && !paused)
        m_resuming = true;
}

void Renderer::RequestDisplayRefresh()
{
    // Coalesce monitor, DPI and work-area changes before moving any bodies.
    m_refreshAfter = (std::max)(m_refreshAfter, GetTickCount64() + 1000);
}

bool Renderer::DesktopReady(ULONGLONG now)
{
    if (m_suspended || m_displayOff)
        return false;
    if (m_resuming)
    {
        // Discard the wake frame and keep the old desktop and walls while
        // monitors reconnect. Physics can run normally on the next frame.
        m_resuming = false;
        m_refreshAfter = now + 3000;
        m_fullRedraw = true;
        return false;
    }
    if (m_refreshAfter && now >= m_refreshAfter)
    {
        m_refreshAfter = 0;
        if (!ConfigureDisplays())
            RequestDisplayRefresh();
    }
    return true;
}

bool Renderer::HandleWindows()
{
    // A long clock gap can be the only wake signal. Drop stale input
    // before processing any fresh button presses in the queue.
    if (g_fDeltaT >= 1.0f)
    {
        CancelDesktopDrag();
        m_resuming = true;
    }

    // Process queued input before the next physics step.
    MSG msg;
    while (g_bIsAppAlive && PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
    {
        if (msg.message == WM_QUIT)
        {
            g_bIsAppAlive = false;
            return false;
        }

        // Change the format of certain messages
        TranslateMessage(&msg);
        // Pass the message to WndProc() for processing
        DispatchMessage(&msg);
    }
    if (!g_bIsAppAlive)
        return false;
    const bool ready = DesktopReady(GetTickCount64());
    // The train owns pending shipment receipts even while physics is paused.
    Train::Express.Tick(m_layout, GetTickCount64());
    return ready;
}

bool Renderer::Appearance::operator==(const Appearance &other) const
{
    return x == other.x && y == other.y && size == other.size &&
           color == other.color && state == other.state &&
           top == other.top && right == other.right;
}

RECT Renderer::Appearance::Bounds() const
{
    // Include the sloping left face, the raised connector and its antialias
    // pixel. Win32 excludes the right and bottom edges. DrawBlok includes them.
    return {x - size.width / 2 - 1, y - size.width - size.height / 4 - 1,
            x + size.width + 1, y + size.height + 1};
}

void Renderer::Clear(const RECT &area)
{
    for (int y = area.top; y < area.bottom; ++y)
    {
        const int count = area.right - area.left;
        std::memset(m_Image.pPixels + y * m_Image.pitch + area.left * 4, 0,
                    count * 4);
        std::fill_n(m_depthBuffer.data() + y * m_Width + area.left, count, 0u);
    }
}

void Renderer::Damage(RECT area, bool erase)
{
    const RECT desktop{0, 0, m_Width, m_Height};
    if (!IntersectRect(&area, &area, &desktop))
        return;

    // Erase only the OLD footprint. A new position already has the correct
    // background and depth unless something else moved away from it. In that
    // case its old footprint is also cleared before any artwork is drawn.
    if (erase)
        Clear(area);
    UnionRect(&m_clip, &m_clip, &area);
    for (int i = 0; i < m_layout.MonitorCount(); ++i)
    {
        const auto bounds = m_layout.VirtualRect(i);
        const RECT monitor{bounds.left, bounds.top, bounds.right, bounds.bottom};
        RECT part;
        if (IntersectRect(&part, &area, &monitor))
        {
            OffsetRect(&part, -monitor.left, -monitor.top);
            UnionRect(&m_pending[i], &m_pending[i], &part);
        }
    }
}

namespace
{
constexpr float burstDuration = 0.30f;

// A short white flash opens into gold streaks, then a few tiny four-point
// glints. Use the local brick width so the burst scales with the artwork.
void DrawBurst(Renderer &target, const GameState::SpringPop &pop)
{
    constexpr unsigned depth = 0xffffffffu;
    constexpr COLORREF gold = RGB(255, 135, 12);
    constexpr COLORREF light = RGB(255, 255, 222);
    const float t = pop.age / burstDuration;
    const float size = float(pop.width);
    const auto [x, y] = pop.center;
    auto glint = [&](int cx, int cy, int radius) {
        if (radius < 1)
            return;
        for (int j = -radius; j <= radius; ++j)
        {
            const float edge = 1 - std::abs(j) / float(radius);
            const int w = int(radius * edge * edge * edge);
            target.HorizontalLine(cx - w - 1, cx + w + 1, cy + j, gold, depth);
            target.HorizontalLine(cx - w, cx + w, cy + j, light, depth);
        }
    };
    for (int i = 0; i < 10; ++i)
    {
        const float angle = 0.22f + i * 0.62831853f;
        const float dx = std::cos(angle), dy = std::sin(angle);
        const float reach = size * (i % 2 ? 2.1f : 3.2f);
        const float head = reach * (1 - (1 - t) * (1 - t));
        const int px = x + int(std::lround(dx * head));
        const int py = y + int(std::lround(dy * head));
        const float length = (std::min)(head, 1.35f * size * (1 - t) * (1 - t));
        if (length >= 1)
        {
            const int tx = px - int(std::lround(dx * length));
            const int ty = py - int(std::lround(dy * length));
            const int ox = std::abs(dy) > std::abs(dx) ? 1 : 0;
            const int oy = 1 - ox;
            target.Line(tx + ox, ty + oy, px + ox, py + oy, gold, depth, 1);
            target.Line(tx - ox, ty - oy, px - ox, py - oy, gold, depth, 1);
            target.Line(tx, ty, px, py, light, depth, 1);
        }
        const float twinkle = 1 - std::abs(t - (i % 2 ? 0.36f : 0.62f)) * 3;
        glint(px, py, int(size * 0.32f * twinkle));
    }
    glint(x, y, int(size * (1 - 2.7f * t)));
}
} // namespace

void Renderer::RenderFrame()
{
    const auto &order = GAMESTATE.DrawOrder();
    const bool debug = PHYSICS.IsDebugRenderOn();
    const bool full = m_fullRedraw || debug;
    m_pending.resize(m_layout.MonitorCount());
    m_clip = {};
    if (full)
        Damage({0, 0, m_Width, m_Height}, true);

    // Compare in painting order, including neighbor flags that affect exposed
    // faces. A change of order matters when two bloks tie in the depth buffer.
    const size_t oldCount = m_previous.size();
    if (order.size() > oldCount)
        m_previous.resize(order.size());
    for (size_t i = 0; i < order.size(); ++i)
    {
        const Blok &b = *order[i];
        const Appearance now{b.GetRenderX(), b.GetRenderY(), b.DrawSize(),
                             b.GetColor(), b.GetRenderState(), b.HasTop(), b.HasRight()};
        if (!full)
        {
            if (i < oldCount && m_previous[i] == now)
                continue;
            if (i < oldCount)
                Damage(m_previous[i].Bounds(), true);
            Damage(now.Bounds(), false);
        }
        m_previous[i] = now;
    }
    if (!full)
        for (size_t i = order.size(); i < oldCount; ++i)
            Damage(m_previous[i].Bounds(), true);
    m_previous.resize(order.size());

    // The sparks extend beyond both builds. Erase their last footprint even
    // on the first quiet frame, then repaint any bricks underneath.
    if (!full)
        for (const auto &area : m_previousBursts)
            Damage(area, true);
    m_previousBursts.clear();
    for (const auto &pop : GAMESTATE.SpringPops())
    {
        if (pop.age >= burstDuration)
            continue;
        const auto [x, y] = pop.center;
        const int r = 4 * pop.width;
        m_previousBursts.push_back({x - r, y - r, x + r + 1, y + r + 1});
        if (!full)
            Damage(m_previousBursts.back(), false);
    }

    // Debug outlines can extend beyond the artwork, so also clear the whole
    // frame on the first draw after turning off the overlay.
    m_fullRedraw = debug;
    if (IsRectEmpty(&m_clip))
        return;

    m_drawing = true;
    for (size_t i = 0; i < order.size(); ++i)
    {
        const RECT bounds = m_previous[i].Bounds();
        RECT overlap;
        if (full || IntersectRect(&overlap, &bounds, &m_clip))
            order[i]->DrawBlok(*this);
    }
    for (const auto &pop : GAMESTATE.SpringPops())
        if (pop.age < burstDuration)
            DrawBurst(*this, pop);
    if (debug)
        PHYSICS.Draw();
    m_drawing = false;
}

void Renderer::PresentFrame()
{
    if (!m_fullRedraw && std::all_of(m_pending.begin(), m_pending.end(),
                                     [](const RECT &r) { return IsRectEmpty(&r); }))
        return;

    HGDIOBJ previous = SelectObject(m_Image.hdc, m_Image.hBitmap);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    for (int i = 0; i < m_layout.MonitorCount(); ++i)
    {
        if (!m_fullRedraw && IsRectEmpty(&m_pending[i]))
            continue;
        const auto &bounds = m_layout.Monitor(i).bounds;
        const auto local = m_layout.VirtualRect(i);
        POINT dest{bounds.left, bounds.top};
        POINT source{local.left, local.top};
        SIZE size{bounds.Width(), bounds.Height()};
        // The source offset selects the monitor in the shared DIB. Dirty
        // coordinates are local to its layered window, including at seams.
        UPDATELAYEREDWINDOWINFO info{sizeof(info), nullptr, &dest, &size,
                                     m_Image.hdc, &source, 0, &blend, ULW_ALPHA,
                                     m_fullRedraw ? nullptr : &m_pending[i]};
        if (!UpdateLayeredWindowIndirect(m_windows[i], &info) &&
            !UpdateLayeredWindow(m_windows[i], nullptr, &dest, &size,
                                 m_Image.hdc, &source, 0, &blend, ULW_ALPHA))
        {
            OutputDebugStringW(L"Blokaroka could not present a monitor window.\n");
            m_fullRedraw = true; // Retry on the next frame, even when idle.
        }
    }
    SelectObject(m_Image.hdc, previous);
    std::fill(m_pending.begin(), m_pending.end(), RECT{});
}

bool Renderer::ConfigureDisplays()
{
    std::vector<MonitorInfo> displays;
    if (!EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc,
                             reinterpret_cast<LPARAM>(&displays)) ||
        displays.empty())
        return false;
    MonitorLayout layout;
    layout.SetMonitors(displays);
    if (layout == m_layout)
    {
        // Windows may have moved an overlay to another screen temporarily.
        m_fullRedraw = true;
        return true;
    }

    // Prepare the replacement first so a failed allocation or window creation
    // leaves the previous desktop usable. Keep the primary overlay HWND throughout.
    Image bitmap{};
    if (!ImageCreate(&bitmap, layout.VirtualWidth(), layout.VirtualHeight()))
        return false;
    std::vector<unsigned int> depth;
    try
    {
        depth.resize(static_cast<size_t>(bitmap.width) * bitmap.height);
    }
    catch (const std::bad_alloc &)
    {
        ImageDestroy(&bitmap);
        return false;
    }
    std::vector<HWND> windows;
    for (int i = 0; i < layout.MonitorCount(); ++i)
    {
        HWND window = hWnd;
        if (i != layout.PrimaryIndex())
        {
            window = CreateWindowExW(
                WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"Blokaroka",
                L"Blokaroka", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr,
                m_hInstance, nullptr);
        }
        if (!window)
        {
            for (HWND created : windows)
                if (created != hWnd)
                    DestroyWindow(created);
            ImageDestroy(&bitmap);
            return false;
        }
        windows.push_back(window);
    }

    CancelDesktopDrag();
    for (HWND old : m_windows)
        if (old != hWnd)
            DestroyWindow(old);
    ImageDestroy(&m_Image);
    m_Image = bitmap;
    m_depthBuffer.swap(depth);
    m_windows.swap(windows);
    m_pending.clear();
    m_fullRedraw = true;

    int dx = m_layout.VirtualLeft() - layout.VirtualLeft();
    int dy = m_layout.VirtualTop() - layout.VirtualTop();
    int heightChange = layout.VirtualHeight() - m_Height;
    m_layout = layout;
    m_Width = bitmap.width;
    m_Height = bitmap.height;
    GAMESTATE.AdjustToDisplays(layout, dx, dy, heightChange);
    PHYSICS.RebuildWalls(layout);
    RenderFrame();
    PresentFrame();
    for (HWND window : m_windows)
        ShowWindow(window, SW_SHOWNOACTIVATE);
    return true;
}

bool Renderer::InitRenderer(HINSTANCE hInstance)
{
    m_hInstance = hInstance;

    const wchar_t appName[] = L"Blokaroka";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1));
    wc.hIconSm = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON2));
    wc.hCursor = LoadCursor(NULL, IDC_HAND);
    wc.lpszClassName = appName;
    if (!RegisterClassExW(&wc))
        return false;

    // A layered popup gives the desktop toy its transparent, borderless
    // surface. PresentFrame supplies its final size with the first bitmap.
    hWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                           appName, appName, WS_POPUP | WS_VISIBLE, 0, 0, 1280,
                           1000, nullptr, nullptr, hInstance, nullptr);
    if (!hWnd)
        return false;

    if (SetWindowsHookEx(13, KeyHookWndProc, GetModuleHandle(NULL), NULL) ==
        NULL)
    {
        MessageBox(NULL, TEXT("ok"), TEXT("Unable to load function(s)."),
                   MB_OK);
        g_bIsAppAlive = false;
        return false;
    }

    if (!ConfigureDisplays())
        return false;
    m_displayPower = RegisterPowerSettingNotification(
        hWnd, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
    wc.lpszClassName = L"BlokarokaControls";
    wc.lpfnWndProc = ControlsProc;
    if (!RegisterClassExW(&wc))
        return false;
    m_controls = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, appName,
                                 WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                                 0, 0, 1, 1, nullptr, nullptr, hInstance, nullptr);
    if (!m_controls)
        return false;
    ShowWindow(m_controls, SW_SHOWMINNOACTIVE);
    return true;
}

// Windows composites a layered bitmap using premultiplied BGRA pixels.
// Encode a flat color once for a whole line or rectangle.
struct BgraPixel
{
    BYTE blue, green, red, alpha;
};

static BgraPixel MakePixel(COLORREF color, float alpha)
{
    return {static_cast<BYTE>(GetBValue(color) * alpha),
            static_cast<BYTE>(GetGValue(color) * alpha),
            static_cast<BYTE>(GetRValue(color) * alpha),
            static_cast<BYTE>(255 * alpha)};
}

void Renderer::SetPixel(int x, int y, COLORREF color, unsigned int depth,
                        float alpha)
{
    if (x < 0 || x >= m_Width || y < 0 || y >= m_Height)
        return;
    if (m_drawing)
    {
        if (x < m_clip.left || x >= m_clip.right || y < m_clip.top || y >= m_clip.bottom)
            return;
    }
    else
        m_fullRedraw = true; // Direct drawing outside the retained scene.

    unsigned int &pixelDepth = m_depthBuffer[y * m_Width + x];
    if (pixelDepth > depth)
        return;

    pixelDepth = depth;
    const BgraPixel pixel = MakePixel(color, alpha);
    std::memcpy(m_Image.pPixels + y * m_Image.pitch + x * 4, &pixel,
                sizeof(pixel));
}

void Renderer::Rectangle(int left, int top, int right, int bottom,
                         COLORREF color, unsigned int depth, float alpha)
{
    if (left > right)
        std::swap(left, right);
    if (top > bottom)
        std::swap(top, bottom);

    // Rectangle endpoints are inclusive. A brick resting against a monitor
    // can cover column zero or the very last pixel of a row.
    // Clip even unchanged bloks crossing the boundary. Otherwise a repaint
    // could overwrite an equal-depth neighbor just outside this frame.
    if (!m_drawing)
        m_fullRedraw = true;
    left = (std::max)(left, m_drawing ? int(m_clip.left) : 0);
    right = (std::min)(right, m_drawing ? int(m_clip.right) - 1 : m_Width - 1);
    top = (std::max)(top, m_drawing ? int(m_clip.top) : 0);
    bottom = (std::min)(bottom, m_drawing ? int(m_clip.bottom) - 1 : m_Height - 1);
    if (left > right || top > bottom)
        return;

    const BgraPixel pixel = MakePixel(color, alpha);
    for (int y = top; y <= bottom; ++y)
    {
        // Pitch is the byte distance between image rows. The depth buffer
        // holds one integer per pixel, so its row length is measured in pixels.
        BYTE *row = m_Image.pPixels + y * m_Image.pitch;
        unsigned int *depthRow = m_depthBuffer.data() + y * m_Width;
        for (int x = left; x <= right; ++x)
        {
            if (depth >= depthRow[x])
            {
                depthRow[x] = depth;
                std::memcpy(row + x * 4, &pixel, sizeof(pixel));
            }
        }
    }
}

void Renderer::HorizontalLine(int left, int right, int y, COLORREF color,
                              unsigned int depth, float alpha)
{
    Rectangle(left, y, right, y, color, depth, alpha);
}

void Renderer::VerticalLine(int top, int bottom, int x, COLORREF color,
                            unsigned int depth, float alpha)
{
    Rectangle(x, top, x, bottom, color, depth, alpha);
}

void Renderer::Line(Renderer::Pixel start, Renderer::Pixel end, COLORREF color,
                    unsigned int depth, float alpha)
{
    Line(start.m_iX, start.m_iY, end.m_iX, end.m_iY, color, depth, alpha);
}

void Renderer::Line(int x0, int y0, int x1, int y1, COLORREF color,
                    unsigned int depth, float alpha)
{
    /* if (x1 < x0)
     {
         int temp = x1;
         x1 = x0;
         x0 = temp;

         temp = y1;
         y1 = y0;
         y0 = temp;
     }*/

    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    int sanityBreak = 20000;
    while (sanityBreak > 0)
    {
        SetPixel(x0, y0, color, depth, alpha);
        if (x0 == x1 && y0 == y1)
        {
            break;
        }

        int e2 = 2 * err;
        if (e2 >= dy)
        {
            err += dy; /* e_xy+e_x > 0 */
            x0 += sx;
        }

        if (e2 <= dx) /* e_xy+e_y < 0 */
        {
            err += dx;
            y0 += sy;
        }

        sanityBreak--;
        if (sanityBreak == 0)
        {
            ShowInfoMessage("Infinite loop in line drawing. (%d, %d) (%d, %d)",
                            x0, y0, x1, y1);
        }
    }
}

void Renderer::Circle(int xCenter, int yCenter, int radius, COLORREF c,
                      unsigned int depth /*= 0*/, float fAlpha /*= 1.0f*/)
{
    int x = 0;
    int y = radius;
    int p = (5 - radius * 4) / 4;

    circlePoints(xCenter, yCenter, x, y, c, depth, fAlpha);
    while (x < y)
    {
        x++;
        if (p < 0)
        {
            p += 2 * x + 1;
        }
        else
        {
            y--;
            p += 2 * (x - y) + 1;
        }
        circlePoints(xCenter, yCenter, x, y, c, depth, fAlpha);
    }
}

void Renderer::circlePoints(int cx, int cy, int x, int y, COLORREF color,
                            unsigned int depth, float alpha)
{
    if (x == 0)
    {
        SetPixel(cx, cy + y, color, depth, alpha);
        SetPixel(cx, cy - y, color, depth, alpha);
        SetPixel(cx + y, cy, color, depth, alpha);
        SetPixel(cx - y, cy, color, depth, alpha);
    }
    else if (x == y)
    {
        SetPixel(cx + x, cy + y, color, depth, alpha);
        SetPixel(cx - x, cy + y, color, depth, alpha);
        SetPixel(cx + x, cy - y, color, depth, alpha);
        SetPixel(cx - x, cy - y, color, depth, alpha);
    }
    else if (x < y)
    {
        SetPixel(cx + x, cy + y, color, depth, alpha);
        SetPixel(cx - x, cy + y, color, depth, alpha);
        SetPixel(cx + x, cy - y, color, depth, alpha);
        SetPixel(cx - x, cy - y, color, depth, alpha);
        SetPixel(cx + y, cy + x, color, depth, alpha);
        SetPixel(cx - y, cy + x, color, depth, alpha);
        SetPixel(cx + y, cy - x, color, depth, alpha);
        SetPixel(cx - y, cy - x, color, depth, alpha);
    }
}

void Renderer::Shutdown()
{
    if (m_displayPower)
        UnregisterPowerSettingNotification(m_displayPower);
    Train::Express.Shutdown();
    DestroyWindow(m_controls);
    for (HWND window : m_windows)
        DestroyWindow(window);
    m_windows.clear();
    ImageDestroy(&m_Image);
}

void Renderer::ShowInfoMessage(const char *format, ...)
{
    char buffer[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    if (strcmp(buffer, m_lastMessage) == 0 &&
        (g_fElapsedTime - m_fLastMessageTime) < 5.0f)
    {
        return;
    }

    strcpy_s(m_lastMessage, buffer);
    m_fLastMessageTime = g_fElapsedTime;

    MessageBoxA(NULL, buffer, "INFO", MB_OK | MB_ICONINFORMATION);
}
