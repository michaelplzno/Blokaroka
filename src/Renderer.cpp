#include "Renderer.h"
#include <algorithm>
#include <cstring>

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

        // Hovering over a blok should not count as hovering over the
        // windows below it, so their tooltips and hover states must not
        // trigger. Swallow the move, like clicks on a blok already are.
        // Moves elsewhere still fall through to the windows below.
        if (GAMESTATE.GetBlokAt(xPos, yPos) != NULL)
        {
            return 1;
        }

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

// The thumbnail button is optional. Explorer may be unavailable, for example
// when the desktop session is starting. The tray menu still handles gravity.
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
            wcscpy_s(button.szTip, L"Blokaroka");
            button.dwFlags = THBF_ENABLED;
            taskbar->ThumbBarAddButtons(window, 1, &button);
        }
        taskbar->Release();
    }
    CoUninitialize();
}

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

    case WM_PAINT: {
        // PresentFrame supplies the whole layered image. Acknowledge this
        // request so Windows can deliver the next paint when needed.
        ValidateRect(hWnd, nullptr);
        return 0;
    }

    case WM_DESTROY: // The window is about to be closed
        PostQuitMessage(0);
    case WM_CLOSE: {
        // Our main window is closing.  This means we want our app to exit.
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
    // Process queued input before the next physics step.
    MSG msg;
    while (g_bIsAppAlive && PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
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
}

void Renderer::RenderFrame(void)
{
    // A zero alpha byte makes the desktop visible between bricks. Clear the
    // depth at the same time so every frame starts with an empty scene.
    std::memset(m_Image.pPixels, 0,
                static_cast<size_t>(m_Image.pitch) * m_Image.height);
    std::fill(m_depthBuffer.begin(), m_depthBuffer.end(), 0u);

    GAMESTATE.Draw();
    PHYSICS.Draw();
}

void Renderer::PresentFrame()
{

    HGDIOBJ hPrevObj = NULL;
    POINT ptDest = {0, 0};
    POINT ptSrc = {0, 0};
    SIZE client = {m_Image.width, m_Image.height};
    BLENDFUNCTION blendFunc = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};

    hPrevObj = SelectObject(m_Image.hdc, m_Image.hBitmap);
    ClientToScreen(hWnd, &ptDest);

    if (UpdateLayeredWindow(hWnd, nullptr, &ptDest, &client, m_Image.hdc,
                            &ptSrc, 0, &blendFunc, ULW_ALPHA) == 0)
    {
        char buff[300];
        sprintf_s(buff, 300, "Failed to update window: 0x%x", GetLastError());

        wchar_t wbuff[300];
        size_t convertedChars = 0;
        mbstowcs_s(&convertedChars, wbuff, buff, 300);
        MessageBoxW(NULL, wbuff, L"Error", MB_OK);
    }

    SelectObject(m_Image.hdc, hPrevObj);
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
    hWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_APPWINDOW,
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

    if (SetWindowsHookEx(14, MouseHookWndProc, GetModuleHandle(NULL), NULL) ==
        NULL)
    {
        MessageBox(NULL, TEXT("ok"), TEXT("Unable to load function(s)."),
                   MB_OK);
        g_bIsAppAlive = false;
        return false;
    }

    AddGravityThumbnailButton(hWnd, hInstance);

    // Display the window we just created
    ShowWindow(hWnd, SW_SHOWDEFAULT);
    RECT desktop;
    GetWindowRect(GetDesktopWindow(), &desktop);
    m_Width = desktop.right;
    m_Height = desktop.bottom;
    m_depthBuffer.resize(static_cast<size_t>(m_Width) * m_Height);

    if (!ImageCreate(&m_Image, m_Width, m_Height))
    {
        MessageBoxW(NULL, L"Failed CreateCompatibleBitmap", L"Error", MB_OK);
        return false;
    }

    RenderFrame();
    PresentFrame();

    m_tnd.cbSize = sizeof(NOTIFYICONDATA);
    m_tnd.hWnd = hWnd;
    m_tnd.uID = 1;
    m_tnd.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    m_tnd.uCallbackMessage = WM_TRAY_MESSAGE;
    m_tnd.dwState = NIS_SHAREDICON;
    m_tnd.uVersion = NOTIFYICON_VERSION_4;
    lstrcpyn(m_tnd.szTip, TEXT("Blokaroka"), ARRAYSIZE(m_tnd.szTip));
    m_tnd.hIcon = wc.hIconSm;

    Shell_NotifyIcon(NIM_ADD, &m_tnd);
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

// The original desktop overlay leaves a narrow margin on the sides and top.
constexpr int edgeMargin = 10;

void Renderer::SetPixel(int x, int y, COLORREF color, unsigned int depth,
                        float alpha)
{
    if (x <= edgeMargin || x >= m_Width - edgeMargin || y <= edgeMargin ||
        y >= m_Height)
        return;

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

    left = (std::max)(left, edgeMargin + 1);
    right = (std::min)(right, m_Width - edgeMargin - 1);
    top = (std::max)(top, edgeMargin + 1);
    bottom = (std::min)(bottom, m_Height - 1);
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
    Shell_NotifyIcon(NIM_DELETE, &m_tnd);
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