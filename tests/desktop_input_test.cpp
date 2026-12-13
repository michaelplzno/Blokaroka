#include "../src/Blokaroka.h"

#include <cstdio>

volatile bool g_bIsAppAlive = true;
float g_fDeltaT = 1.0f / 60.0f;
float g_fElapsedTime = 0.0f;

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
    GAMESTATE.Update();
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
    SendMessageW(RENDER.hWnd, WM_MOUSEMOVE, MK_LBUTTON,
                 MAKELPARAM(face.x + 25, face.y + 5));
    SendMessageW(RENDER.hWnd, WM_LBUTTONUP, 0, click);
    bool released =
        !GetCapture() && GAMESTATE.GetState() == GameState::GS_Static;

    GAMESTATE.ClearBloks();
    RENDER.Shutdown();
    DestroyWindow(background);
    if (brickReceivesHover && desktopReceivesHover && dragging && released)
        return 0;
    std::fprintf(
        stderr, "Brick hover %d, background hover %d, capture %d, release %d\n",
        brickReceivesHover, desktopReceivesHover, dragging, released);
    return 1;
}
