#include "Renderer.h"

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
        return (PFN_GetDpiForMonitor)GetProcAddress(shcore,
                                                     "GetDpiForMonitor");
    }();
    return fn;
}

BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdcMonitor,
                              LPRECT lprcMonitor, LPARAM dwData)
{
    std::vector<MonitorInfo> *monitors =
        (std::vector<MonitorInfo> *)dwData;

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
    if (getDpi && SUCCEEDED(getDpi(hMonitor, 0, &dpiX, &dpiY)) &&
        dpiX > 0 && dpiY > 0)
    {
        monitor.dpiX = (int)dpiX;
        monitor.dpiY = (int)dpiY;
    }

    monitors->push_back(monitor);
    return TRUE;
}

/* Convert physical screen pixels to virtual (Blok) coordinates. */
void PhysicalToVirtual(int &x, int &y)
{
    LayoutPoint v = RENDER.ScreenToVirtualPoint(x, y);
    x = v.x;
    y = v.y;
}

} // namespace

void gEnablePerMonitorDpiAwareness()
{
    // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 is (void*)-4. Passing
    // it through a void* typedef avoids depending on SDK typedefs.
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32)
    {
        PFN_SetProcessDpiAwarenessContext fn =
            (PFN_SetProcessDpiAwarenessContext)GetProcAddress(
                user32, "SetProcessDpiAwarenessContext");
        if (fn && fn((void *)(LONG_PTR)-4))
        {
            return;
        }
    }

    // Fall back to the pre-Windows-10 system DPI aware declaration.
    // Fails harmlessly if awareness was already set by the manifest.
    SetProcessDPIAware();
}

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
    m_iX = (int)(physicsPoint.x * PHYSICS_TO_PIXELS);
    m_iY = RENDER.GetHeight() - (int)(physicsPoint.y * PHYSICS_TO_PIXELS);
}

typedef LRESULT(__cdecl *hookFunc)(HWND, HWND);

// Called every time the mouse is changed, moved or clicked.
LRESULT CALLBACK MouseHookWndProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (wParam == WM_LBUTTONUP) // Left mouse button up
    {
        PHYSICS.OnMouseUp();

        if (GAMESTATE.GetState() == GameState::GS_Drag_Free)
        {
            GAMESTATE.SetState(GameState::GS_Static);
            return 1;
        }

        if (GAMESTATE.GetState() == GameState::GS_Drag_Mating)
        {
            GAMESTATE.SetState(GameState::GS_Static);
            return 1;
        }
        return 0;
    }
    else if (wParam == WM_RBUTTONUP) // Right mouse button up
    {
        PHYSICS.OnMouseUp();

        if (GAMESTATE.GetState() != GameState::GS_Static)
        {
            RENDER.m_bRight = false;
            GAMESTATE.SetState(GameState::GS_Static);
            return 1;
        }
        if (RENDER.m_bRight)
        {
            RENDER.m_bRight = false;
            return 1;
        }
        return 0;
    }
    else if (wParam == WM_LBUTTONDOWN) // Left mouse button down
    {

        MSLLHOOKSTRUCT hook = *(PMSLLHOOKSTRUCT)lParam;

        int xPos = hook.pt.x;
        int yPos = hook.pt.y;

        tagPOINT result;
        GetPhysicalCursorPos(&result);
        xPos = result.x;
        yPos = result.y;
        PhysicalToVirtual(xPos, yPos);

        Renderer::Pixel p(xPos, yPos);

        PHYSICS.OnMouseMove(p.ToPhysics());

        if (GAMESTATE.GetState() != GameState::GS_Drag_Free)
        {
            Renderer::Pixel p(xPos, yPos);

            Blok *poClicked = PHYSICS.OnMouseDown(p.ToPhysics());
            if (poClicked)
            {
                GAMESTATE.SetDragging(poClicked, xPos, yPos);
                return 1;
            }
        }
        return 0;
    }
    else if (wParam == WM_RBUTTONDOWN) // Right mouse button down
    {
        MSLLHOOKSTRUCT hook = *(PMSLLHOOKSTRUCT)lParam;
        int xPos = hook.pt.x;
        int yPos = hook.pt.y;

        tagPOINT result;
        GetPhysicalCursorPos(&result);
        xPos = result.x;
        yPos = result.y;
        PhysicalToVirtual(xPos, yPos);

        Renderer::Pixel p(xPos, yPos);

        PHYSICS.OnMouseMove(p.ToPhysics());

        if (GAMESTATE.GetState() != GameState::GS_Drag_Free)
        {
            Blok *poClicked = GAMESTATE.GetBlokAt(xPos, yPos);
            int ret = 0;
            if (poClicked && poClicked->CanDetachUp())
            {
                poClicked->DetachUp();

                ret = 1;
            }
            else if (poClicked && poClicked->CanDetachDown())
            {
                poClicked->DetachDown();

                ret = 1;
            }
            else if (poClicked)
            {
                ret = 1;
            }

            if (ret == 1)
            {
                GAMESTATE.RegenPhysics();

                poClicked = PHYSICS.OnMouseDown(p.ToPhysics());
                if (poClicked)
                {
                    GAMESTATE.SetSplitDragging(poClicked, xPos, yPos);
                    RENDER.m_bRight = true;
                }

                return 1;
            }
        }
        return 0;
    }
    else if (wParam == WM_MOUSEMOVE) // Mouse moved
    {
        tagPOINT result;
        GetPhysicalCursorPos(&result);
        int xPos = result.x;
        int yPos = result.y;
        PhysicalToVirtual(xPos, yPos);

        if (GAMESTATE.GetState() == GameState::GS_Drag_Free ||
            GAMESTATE.GetState() == GameState::GS_Drag_Mating ||
            GAMESTATE.GetState() == GameState::GS_Drag_Splitting)
        {
            MSLLHOOKSTRUCT hook = *(PMSLLHOOKSTRUCT)lParam;

            Renderer::Pixel p(xPos, yPos);

            PHYSICS.OnMouseMove(p.ToPhysics());

            GAMESTATE.MoveSelected(xPos, yPos, xPos - RENDER.m_iLastMouseX,
                                   yPos - RENDER.m_iLastMouseY);
        }

        RENDER.m_iLastMouseX = xPos;
        RENDER.m_iLastMouseY = yPos;

        return 0;
    }

    // Call next hook
    return CallNextHookEx(NULL, nCode, wParam, lParam);
}

LRESULT CALLBACK KeyHookWndProc(int nCode, WPARAM wParam, LPARAM lParam)
{ // WH_MOUSE hook procedure

    if (!(nCode < 0))
    { // Process hook

        KBDLLHOOKSTRUCT hook = *(PKBDLLHOOKSTRUCT)lParam;

        switch (wParam)
        {
        case WM_KEYDOWN: {
            if (hook.vkCode == VK_ESCAPE)
            {
                PostQuitMessage(0);
                g_bIsAppAlive = false;

                return 1;
            }
        }
        }
    }

    // Call next hook
    return CallNextHookEx(NULL, nCode, wParam, lParam);
}

ITaskbarList3 *pTaskbarList = nullptr;

// Windows protocal handler function.
LRESULT CALLBACK WndProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam)
{
    // Switch the windows message to figure out what it is
    switch (uMessage)
    {
    case WM_COMMAND: // User interacted with popup menu.
    {
        if (wParam == MENU_EXIT)
        {
            g_bIsAppAlive = false;
        }
        else if (wParam == MENU_RESET)
        {
            int answer =
                MessageBoxW(0,
                            L"Are you sure you want to reset your bloks? This "
                            L"cannot be undone.",
                            L"Reset Your Bloks?", MB_YESNO | MB_ICONQUESTION);
            if (answer == IDYES)
            {
                GAMESTATE.ClearBloks();
                GAMESTATE.GenerateRandomBloks();
                RENDER.m_bNeedsPop = true;
            }
        }
        else if (wParam == MENU_SAVE)
        {
            OPENFILENAMEW ofn;       // common dialog box structure
            wchar_t szFile[260];     // buffer for file name
            HWND hwnd = RENDER.hWnd; // owner window

            // Initialize OPENFILENAME
            ZeroMemory(&ofn, sizeof(ofn));
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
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
                    MessageBoxW(0,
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
            HWND hwnd = RENDER.hWnd; // owner window

            // Initialize OPENFILENAME
            ZeroMemory(&ofn, sizeof(ofn));
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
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
                GAMESTATE.ClearBloks();
                GAMESTATE.ReadGamestate(wss.str());

                RENDER.RenderFrame();
                RENDER.PresentFrame();
            }
        }
        else if (wParam == MENU_BASIC || wParam == MENU_AMETHYST ||
                 wParam == MENU_TOPAZ || wParam == MENU_PERIDOT)
        {
            GAMESTATE.SetColorsForMenu(wParam);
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

        return 0;
    }

    case WM_TRAY_MESSAGE: // User interacted with the tray icon.
    {
        if (LOWORD(lParam) == WM_LBUTTONUP ||
            LOWORD(lParam) ==
                WM_RBUTTONUP) // User left or right clicked the tray icon.
        {
            // Generate a popup menu to ask the user what to do.
            RENDER.m_hPopupMenu = CreatePopupMenu();

            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_BASIC,
                        L"Basic Colors");
            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_AMETHYST,
                        L"Amethyst");
            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_TOPAZ, L"Topaz");
            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_PERIDOT,
                        L"Peridot");
            AppendMenuW(RENDER.m_hPopupMenu, MF_SEPARATOR, 0, NULL);
            if (PHYSICS.IsGravityOn())
                AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_G_OFF,
                            L"Turn Gravity OFF");
            else
                AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_G_ON,
                            L"Turn Gravity ON");
            if (PHYSICS.IsDebugRenderOn())
                AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_DEBUG_DRAW_OFF,
                            L"Turn Debug Draw OFF");
            else
                AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_DEBUG_DRAW_ON,
                            L"Turn Debug Draw ON");
            AppendMenuW(RENDER.m_hPopupMenu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_RESET, L"Reset");
            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_SAVE, L"Save");
            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_LOAD, L"Load");
            AppendMenuW(RENDER.m_hPopupMenu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(RENDER.m_hPopupMenu, MF_STRING, MENU_EXIT, L"Exit");

            // Popup where the mouse is.
            tagPOINT pt;
            GetPhysicalCursorPos(&pt);

            // Display the popup.
            TrackPopupMenu(RENDER.m_hPopupMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON,
                           pt.x, pt.y, 0, hWnd, NULL);

            DestroyMenu(RENDER.m_hPopupMenu);
        }
        return 0;
    }

    case WM_KEYDOWN: // User pressed a key.
    {
        if (wParam == VK_ESCAPE) // Terminate program when ESC is pressed.
        {
            g_bIsAppAlive = false;
            return 1;
        }

        return 0;
    }

    case WM_DPICHANGED: // Monitor DPI changed (dragged or settings change)
    {
        RENDER.RequestDisplayRefresh();
        return 0;
    }

    case WM_DISPLAYCHANGE: // Monitors added, removed or rearranged
    {
        RENDER.RequestDisplayRefresh();
        return 0;
    }

    case WM_PAINT: {
        return 0;
    }

    case WM_DESTROY: // The window is about to be closed
    {
        // Secondary monitor windows closing is not fatal, and during a
        // monitor rebuild every window closes on purpose.
        if (RENDER.m_bRebuildingWindows || hWnd != RENDER.hWnd)
        {
            return 0;
        }
        // Clean up Taskbar interface
        if (pTaskbarList)
        {
            pTaskbarList->Release();
            pTaskbarList = nullptr;
        }
        PostQuitMessage(0);
    }
    case WM_CLOSE: {
        if (RENDER.m_bRebuildingWindows || hWnd != RENDER.hWnd)
        {
            return 0;
        }
        // Our main (primary monitor) window is closing.  This means we
        // want our app to exit.
        g_bIsAppAlive = false;
        return 0;
    }

    default: // Some other message
    {
        // Let windows handle this message
        return DefWindowProc(hWnd, uMessage, wParam, lParam);
    }
    }
}

Renderer RENDER;

void Renderer::HandleWindows()
{
    // Deal with windows... we all have to
    MSG msg;
    if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
    {
        if (msg.message == WM_QUIT)
        {
            g_bIsAppAlive = false;
            return;
        }

        // Change the format of certain messages
        TranslateMessage(&msg);
        // Pass the message to WndProc() for processing
        DispatchMessage(&msg);
    }

    // Rebuild monitor windows outside of message handling if a DPI or
    // display change arrived.
    RefreshMonitorsIfNeeded();
}

void Renderer::ClearSurface(MonitorSurface &surface)
{
    BYTE *pPixel = NULL;
    Image &image = surface.image;

    if (image.width * 4 == image.pitch)
    {
        /* This is a special case. When the image width is already a multiple
         * of 4 the image does not require any padding bytes at the end of each
         * scan line. Consequently we do not need to address each scan line
         * separately. This is much faster than the below case where the image
         * width is not a multiple of 4.
         */
        int i = 0;
        int totalBytes = image.width * image.height * 4;

        for (i = 0; i < totalBytes; i += 4)
        {
            pPixel = &image.pPixels[i];
            pPixel[0] = 0;
            pPixel[1] = 0;
            pPixel[2] = 0;
            pPixel[3] = 0;
        }
    }
    else
    {
        /* Width of the image is not a multiple of 4. So padding bytes have
         * been included in the DIB's pixel data. Need to address each scan
         * line separately. This is much slower than the above case where the
         * width of the image is already a multiple of 4.
         */
        int x = 0;
        int y = 0;

        for (y = 0; y < image.height; ++y)
        {
            for (x = 0; x < image.width; ++x)
            {
                pPixel = &image.pPixels[(y * image.pitch) + (x * 4)];
                pPixel[0] = 0;
                pPixel[1] = 0;
                pPixel[2] = 0;
                pPixel[3] = 0;
            }
        }
    }
}

void Renderer::RenderFrame(void)
{
    // Draw the whole virtual screen once per monitor surface. SetPixel
    // clips to the surface currently being drawn, so each blok lands
    // on exactly the monitor(s) it overlaps.
    for (size_t i = 0; i < m_surfaces.size(); i++)
    {
        MonitorSurface &surface = m_surfaces[i];
        ClearSurface(surface);

        m_pCurrentSurface = &surface;
        GAMESTATE.Draw(surface.hdc);
        PHYSICS.Draw();
        m_pCurrentSurface = NULL;
    }
}

void Renderer::PresentSurface(MonitorSurface &surface)
{
    HGDIOBJ hPrevObj = NULL;
    POINT ptDest = {surface.bounds.left, surface.bounds.top};
    POINT ptSrc = {0, 0};
    SIZE client = {surface.image.width, surface.image.height};
    BLENDFUNCTION blendFunc = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};

    hPrevObj = SelectObject(surface.image.hdc, surface.image.hBitmap);

    if (UpdateLayeredWindow(surface.hWnd, surface.hdc, &ptDest, &client,
                            surface.image.hdc, &ptSrc, 0, &blendFunc,
                            ULW_ALPHA) == 0)
    {
        char buff[300];
        sprintf_s(buff, 300, "Failed to update window: 0x%x", GetLastError());

        wchar_t wbuff[300];
        size_t convertedChars = 0;
        mbstowcs_s(&convertedChars, wbuff, buff, 300);
        MessageBoxW(NULL, wbuff, L"Error", MB_OK);
    }

    SelectObject(surface.image.hdc, hPrevObj);

    // clear zbuffer;
    int total = surface.image.width * surface.image.height;
    for (int i = 0; i < total; i++)
    {
        surface.zBuffer[i] = 0;
    }
}

void Renderer::PresentFrame()
{
    for (size_t i = 0; i < m_surfaces.size(); i++)
    {
        PresentSurface(m_surfaces[i]);
    }
}

void Renderer::InitRenderer(HINSTANCE hInstance)
{
    m_hInstance = hInstance;

    // ************************ WINDOWS INIT CODE ************************ \\
    //                                                                     \\

    m_bRight = false;

    WNDCLASSEXW wc; // The window class used to create our window

    // The name of our class and also the title to our window
    LPCWSTR strAppName = L"Blokaroka";        // App Name
    char strAppNameBuffer[128] = "Blokaroka"; // Tooltip text.

    // Fill in the window class with the attributes for our main window

    // The size of this struture in bytes
    wc.cbSize = sizeof(WNDCLASSEX);

    //  The style of the window.
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    // Useless information.  Just set to zero.
    wc.cbClsExtra = 0;
    // Useless information.  Just set to zero.
    wc.cbWndExtra = 0;
    // The name of our event handler
    wc.lpfnWndProc = WndProc;
    // A handle to the applications instance
    wc.hInstance = hInstance;
    // The handle to the brush to use for the window background
    wc.hbrBackground = CreateSolidBrush(CLEAR_COLOR);
    // A handle to the icon to use for the window
    wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1));
    // A handle to a smaller version of the apps icon
    wc.hIconSm = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON2));
    // A handle to the cursor to use while the mouse is over our window
    wc.hCursor = LoadCursor(NULL, IDC_HAND);
    // A handle to the resource to use as our menu
    wc.lpszMenuName = NULL;
    // The human readable name for this class
    wc.lpszClassName = strAppName;

    // Register the class with windows
    RegisterClassExW(&wc);

    // Enumerate every monitor (bounds, work area, DPI) and create one
    // layered window per monitor, each covering exactly its monitor.
    MonitorLayout layout;
    EnumerateMonitors(layout);
    CreateMonitorSurfaces(layout, hInstance);

    if (m_surfaces.empty())
    {
        MessageBoxW(NULL, L"Failed to create any monitor window", L"Error",
                    MB_OK);
        g_bIsAppAlive = false;
        return;
    }

    if (SetWindowsHookEx(13, KeyHookWndProc, GetModuleHandle(NULL), NULL) ==
        NULL)
    {
        MessageBox(NULL, TEXT("ok"), TEXT("Unable to load function(s)."),
                   MB_OK);
        g_bIsAppAlive = false;
        return;
    }

    if (SetWindowsHookEx(14, MouseHookWndProc, GetModuleHandle(NULL), NULL) ==
        NULL)
    {
        MessageBox(NULL, TEXT("ok"), TEXT("Unable to load function(s)."),
                   MB_OK);
        g_bIsAppAlive = false;
        return;
    }

    // Create the Taskbar interface
    HRESULT hr =
        CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                         IID_PPV_ARGS(&pTaskbarList));
    if (FAILED(hr) || FAILED(pTaskbarList->HrInit()))
    {
        MessageBox(hWnd, TEXT("Failed to initialize Taskbar interface"),
                   TEXT("Error"), MB_ICONERROR);
        return;
    }

    // create Taskbar Thumbbutton image
    HICON hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_ICON2));

    // Define the Taskbar button
    THUMBBUTTON thumbButton = {};
    thumbButton.dwMask = THB_ICON | THB_TOOLTIP | THB_FLAGS;
    thumbButton.iId = SUBMENU_GRAVITY;
    thumbButton.hIcon = hIcon;
    for (int i = 0; i < 128; i++)
    {
        thumbButton.szTip[i] = strAppNameBuffer[i];
    }
    thumbButton.dwFlags = THBF_ENABLED;

    // Add the button to the taskbar thumbnail toolbar
    hr = pTaskbarList->ThumbBarAddButtons(hWnd, 1, &thumbButton);
    if (FAILED(hr))
    {
        MessageBox(hWnd, TEXT("Failed to add Taskbar button"), TEXT("Error"),
                   MB_ICONERROR);
    }

    // Display the windows we just created (all monitor surfaces)
    ShowWindow(hWnd, SW_SHOWDEFAULT);
    // Draw the window contents for the first time

    RenderFrame();
    PresentFrame();

    m_tnd.cbSize = sizeof(NOTIFYICONDATA);
    m_tnd.hWnd = hWnd;
    m_tnd.uID = 1;
    m_tnd.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    m_tnd.uCallbackMessage = WM_TRAY_MESSAGE;
    m_tnd.dwState = NIS_SHAREDICON;
    m_tnd.uVersion = NOTIFYICON_VERSION_4;
    for (int i = 0; i < 128; i++)
    {
        m_tnd.szTip[i] = strAppNameBuffer[i];
    }
    m_tnd.hIcon = wc.hIconSm;

    if (Shell_NotifyIcon(NIM_ADD, &m_tnd))
    {
        m_bTrayAdded = true;
    }
}

void Renderer::SetPixel(int x, int y, COLORREF color, unsigned int depth,
                        float fAlpha /*= 1.0f*/, float fSourceBlend)
{
    // x,y are virtual coordinates. Only pixels that fall inside the
    // monitor surface currently being drawn are written; bloks that
    // straddle a monitor seam are drawn by each surface in turn.
    if (!m_pCurrentSurface)
    {
        return;
    }
    MonitorSurface &surface = *m_pCurrentSurface;
    Image &image = surface.image;

    int localX = x - surface.virtualLeft;
    int localY = y - surface.virtualTop;

    if (localX < 0 || localX >= image.width || localY < 0 ||
        localY >= image.height)
    {
        return;
    }

    if (surface.zBuffer[localY * image.width + localX] > depth)
    {
        return;
    }

    BYTE *pPixel = NULL;

    // if(fAlpha == 1.0f)
    {
        surface.zBuffer[localY * image.width + localX] = depth;
        if (image.width * 4 == image.pitch)
        {
            /* This is a special case. When the image width is already a
             * multiple of 4 the image does not require any padding bytes at the
             * end of each scan line. Consequently we do not need to address
             * each scan line separately. This is much faster than the below
             * case where the image width is not a multiple of 4.
             */

            pPixel = &image.pPixels[localX * 4 + localY * image.width * 4];
            pPixel[0] = (BYTE)(GetBValue(color) *
                               fAlpha); // * (BYTE)((float)pPixel[3] / 255.0f);
            pPixel[1] = (BYTE)(GetGValue(color) * fAlpha);
            pPixel[2] = (BYTE)(GetRValue(color) * fAlpha);
            pPixel[3] = (BYTE)(255 * fAlpha);
        }
        else
        {
            /* Width of the image is not a multiple of 4. So padding bytes have
             * been included in the DIB's pixel data. Need to address each scan
             * line separately. This is much slower than the above case where
             * the width of the image is already a multiple of 4.
             */

            pPixel = &image.pPixels[(localY * image.pitch) + (localX * 4)];
            pPixel[0] = (BYTE)(GetBValue(color) *
                               fAlpha); // * (BYTE)((float)pPixel[3] / 255.0f);
            pPixel[1] = (BYTE)(GetGValue(color) * fAlpha);
            pPixel[2] = (BYTE)(GetRValue(color) * fAlpha);
            pPixel[3] = (BYTE)(255 * fAlpha);
        }
    }
}

void Renderer::Rectangle(int left, int top, int right, int bottom,
                         COLORREF color, unsigned int depth,
                         float fAlpha /*= 1.0f*/)
{
    if (left > right)
    {
        int temp = left;
        left = right;
        right = temp;
    }

    if (top > bottom)
    {
        int temp = top;
        top = bottom;
        bottom = temp;
    }

    for (int x = left; x <= right; x++)
    {
        for (int y = top; y <= bottom; y++)
        {
            SetPixel(x, y, color, depth, fAlpha);
        }
    }
}

void Renderer::HorizontalLine(int left, int right, int y, COLORREF color,
                              unsigned int depth, float fAlpha /*= 1.0f*/)
{
    if (left > right)
    {
        int temp = left;
        left = right;
        right = temp;
    }

    for (int x = left; x <= right; x++)
    {
        SetPixel(x, y, color, depth, fAlpha);
    }
}

void Renderer::VerticalLine(int top, int bottom, int x, COLORREF color,
                            unsigned int depth, float fAlpha /*= 1.0f*/)
{
    if (top > bottom)
    {
        int temp = top;
        top = bottom;
        bottom = temp;
    }

    for (int y = top; y <= bottom; y++)
    {
        SetPixel(x, y, color, depth, fAlpha);
    }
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

bool Renderer::EnumerateMonitors(MonitorLayout &outLayout)
{
    std::vector<MonitorInfo> monitors;
    if (EnumDisplayMonitors(NULL, NULL, MonitorEnumProc,
                            (LPARAM)&monitors) &&
        !monitors.empty())
    {
        outLayout.SetMonitors(monitors);
        return true;
    }

    // Fallback: one monitor spanning the whole virtual screen.
    MonitorInfo fallback;
    fallback.bounds.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    fallback.bounds.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    fallback.bounds.right =
        fallback.bounds.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    fallback.bounds.bottom =
        fallback.bounds.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    fallback.work = fallback.bounds;

    RECT workArea;
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0))
    {
        fallback.work.left = workArea.left;
        fallback.work.top = workArea.top;
        fallback.work.right = workArea.right;
        fallback.work.bottom = workArea.bottom;
    }
    fallback.primary = true;
    fallback.dpiX = 96;
    fallback.dpiY = 96;

    monitors.push_back(fallback);
    outLayout.SetMonitors(monitors);
    return true;
}

void Renderer::CreateMonitorSurfaces(const MonitorLayout &layout,
                                     HINSTANCE hInstance)
{
    // Windows left over from a previous layout must be gone first.
    DestroyMonitorSurfaces();

    m_layout = layout;
    m_Width = layout.VirtualWidth();
    m_Height = layout.VirtualHeight();
    hWnd = NULL;
    m_HDC = NULL;

    const wchar_t *strAppName = L"Blokaroka";
    int primaryIndex = layout.PrimaryIndex();

    for (int i = 0; i < layout.MonitorCount(); i++)
    {
        const MonitorInfo &monitor = layout.Monitor(i);
        int width = monitor.bounds.Width();
        int height = monitor.bounds.Height();
        if (width <= 0 || height <= 0)
        {
            continue;
        }

        MonitorSurface surface;
        surface.bounds = monitor.bounds;
        surface.work = monitor.work;
        surface.dpiX = monitor.dpiX;
        surface.dpiY = monitor.dpiY;
        MonitorRect virtualRect = layout.VirtualRect(i);
        surface.virtualLeft = virtualRect.left;
        surface.virtualTop = virtualRect.top;

        DWORD exWinType = WS_EX_LAYERED | WS_EX_TOPMOST;
        if (i == primaryIndex)
        {
            // Only the primary monitor window gets a taskbar button.
            exWinType |= WS_EX_APPWINDOW;
        }

        surface.hWnd =
            CreateWindowExW(exWinType,       // Advanced style settings
                            strAppName,      // The name of the class
                            strAppName,      // The window caption
                            WS_POPUP | WS_VISIBLE, // The window style
                            monitor.bounds.left,   // The initial x position
                            monitor.bounds.top,    // The initial y position
                            width,                 // The initial width
                            height,                // The initial height
                            NULL,      // Handle to parent window
                            NULL,      // Handle to the menu
                            hInstance, // Handle to the apps instance
                            NULL);     // Advanced context

        if (!surface.hWnd)
        {
            MessageBoxW(NULL, L"Failed to create monitor window", L"Error",
                        MB_OK);
            continue;
        }

        ShowWindow(surface.hWnd, SW_SHOW);
        surface.hdc = GetDC(surface.hWnd);

        if (!ImageCreate(&surface.image, width, height))
        {
            MessageBoxW(NULL, L"Failed CreateCompatibleBitmap", L"Error",
                        MB_OK);
            ReleaseDC(surface.hWnd, surface.hdc);
            DestroyWindow(surface.hWnd);
            continue;
        }

        surface.zBuffer = new unsigned int[width * height]();

        if (i == primaryIndex)
        {
            hWnd = surface.hWnd;
            m_HDC = surface.hdc;
        }

        m_surfaces.push_back(surface);
    }

    if (hWnd == NULL && !m_surfaces.empty())
    {
        hWnd = m_surfaces[0].hWnd;
        m_HDC = m_surfaces[0].hdc;
    }
}

void Renderer::DestroyMonitorSurfaces()
{
    m_pCurrentSurface = NULL;

    for (size_t i = 0; i < m_surfaces.size(); i++)
    {
        MonitorSurface &surface = m_surfaces[i];

        if (surface.zBuffer)
        {
            delete[] surface.zBuffer;
            surface.zBuffer = NULL;
        }

        ImageDestroy(&surface.image);

        if (surface.hdc && surface.hWnd)
        {
            ReleaseDC(surface.hWnd, surface.hdc);
            surface.hdc = NULL;
        }

        if (surface.hWnd)
        {
            DestroyWindow(surface.hWnd);
            surface.hWnd = NULL;
        }
    }

    m_surfaces.clear();
}

void Renderer::RebuildMonitorWindows(const MonitorLayout &newLayout)
{
    // Bloks stay on the same physical pixels when only the virtual
    // origin moved (for example a monitor was added on the left).
    int deltaX = m_layout.VirtualLeft() - newLayout.VirtualLeft();
    int deltaY = m_layout.VirtualTop() - newLayout.VirtualTop();

    // Cancel any active drag that would be left in the old coordinate frame.
    if (GAMESTATE.GetMovingMate() != NULL)
    {
        PHYSICS.OnMouseUp();
        GAMESTATE.SetMovingMate(NULL);
    }
    if (GAMESTATE.GetStaticMate() != NULL &&
        GAMESTATE.GetStaticMate()->GetGroup() == 0)
    {
        // reset any stale mouse joint target from the old frame
        PHYSICS.m_mouseTarget = b2Vec2_zero;
    }

    bool hadTray = m_bTrayAdded;
    if (hadTray)
    {
        Shell_NotifyIcon(NIM_DELETE, &m_tnd);
        m_bTrayAdded = false;
    }

    m_bRebuildingWindows = true;
    CreateMonitorSurfaces(newLayout, m_hInstance);
    m_bRebuildingWindows = false;

    if (m_surfaces.empty())
    {
        return;
    }

    if (hadTray)
    {
        m_tnd.hWnd = hWnd;
        if (Shell_NotifyIcon(NIM_ADD, &m_tnd))
        {
            m_bTrayAdded = true;
        }
    }

    if (pTaskbarList)
    {
        // Re-add the taskbar thumb button to the new primary window.
        HICON hIcon =
            LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_ICON2));
        THUMBBUTTON thumbButton = {};
        thumbButton.dwMask = THB_ICON | THB_TOOLTIP | THB_FLAGS;
        thumbButton.iId = SUBMENU_GRAVITY;
        thumbButton.hIcon = hIcon;
        const wchar_t *tip = L"Blokaroka";
        for (int i = 0; i < 128 && tip[i] != L'\0'; i++)
        {
            thumbButton.szTip[i] = tip[i];
        }
        thumbButton.dwFlags = THBF_ENABLED;
        pTaskbarList->ThumbBarAddButtons(hWnd, 1, &thumbButton);
    }

    GAMESTATE.TranslateAllBloks(deltaX, deltaY,
                                newLayout.PrimaryVirtualRect());

    // rebase each unique physics body using the old/new coordinate frames
    // so that render and logical positions stay synchronized after the
    // virtual height changes (e.g. a lower monitor was removed).
    {
        int oldVirtualHeight = m_layout.VirtualHeight();
        int newVirtualHeight = newLayout.VirtualHeight();
        float physicsDeltaY = (float)(newVirtualHeight - oldVirtualHeight) *
                              PIXELS_TO_PHYSICS;

        for (unsigned int i = 0; i < GAMESTATE.m_vpoBloks.size(); i++)
        {
            Blok *b = GAMESTATE.m_vpoBloks[i];
            if (b->PhysicsInited() && b->m_physicsBodyId.index1 != 0)
            {
                b2Vec2 pos = b2Body_GetPosition(b->m_physicsBodyId);
                pos.y += physicsDeltaY;
                b2Body_SetTransform(b->m_physicsBodyId, pos, b2Rot_identity);
            }
        }
    }

    PHYSICS.RebuildWalls(newLayout);

    RenderFrame();
    PresentFrame();
}

void Renderer::RefreshMonitorsIfNeeded()
{
    if (!m_bDisplayChanged)
    {
        return;
    }
    m_bDisplayChanged = false;

    if (m_surfaces.empty())
    {
        return;
    }

    MonitorLayout newLayout;
    if (!EnumerateMonitors(newLayout))
    {
        return;
    }

    if (newLayout == m_layout)
    {
        return;
    }

    RebuildMonitorWindows(newLayout);
}

void Renderer::Shutdown()
{
    if (m_bTrayAdded)
    {
        Shell_NotifyIcon(NIM_DELETE, &m_tnd);
        m_bTrayAdded = false;
    }

    DestroyMonitorSurfaces();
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