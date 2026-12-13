#include "Blokaroka.h"
#include "GameState.h"
#include "Physics.h"
#include "Renderer.h"
#include <intrin.h> // Include for __debugbreak()
#include <iostream> // Include for logging

// -- EXTERN DECLARATIONS ----------------------------------------------- //
volatile bool g_bIsAppAlive = true;
Config CONFIG;

double g_dFrequency;         // ticks per second
LARGE_INTEGER g_liLastFrame; // counter tick of the last frame
float g_fDeltaT;             // elapsed time between frames
float g_fElapsedTime = 0.0f; // total elapsed time since start

// -- MAIN -------------------------------------------------------------- //
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   PSTR pstrCmdLine, int iCmdShow)
{
    const wchar_t UniqueMutex[] = L"one_instance_only_some_num_1982756";
    HANDLE hHandle = CreateMutexW(NULL, TRUE, UniqueMutex);

    if (!hHandle)
        return 1;
    if (ERROR_ALREADY_EXISTS == GetLastError())
    {
        CloseHandle(hHandle);
        return 1;
    }

    LARGE_INTEGER li;
    QueryPerformanceFrequency(&li);

    g_dFrequency = double(li.QuadPart);

    // - - - Command Line- - - - - - - //
    if (!gHandleCommandLineArgs(pstrCmdLine))
    {
        CloseHandle(hHandle);
        return 0;
    }

    if (!RENDER.InitRenderer(hInstance))
    {
        CloseHandle(hHandle);
        return 1;
    }
    PHYSICS.Init();

    // Try to read the gamestate from the best existing gamestate location.
    if (!GAMESTATE.ReadGamestate(gGetExistingSaveFilePath(),
                                 RENDER.GetLayout()))
    {
        // Gamestate was not found or it could not be read correctly, generate a
        // new randomized gamestate.
        GAMESTATE.GenerateRandomBloks();
    }

    QueryPerformanceCounter(&g_liLastFrame);

    RENDER.m_bNeedsPop = true; // set to true to pop the bloks

    // Input can join or split a construction. GameState then creates any
    // missing bodies and copies the last simulated positions to the bricks.
    // Box2D advances one step while the renderer draws that snapshot.
    while (g_bIsAppAlive)
    {
        if (RENDER.m_bNeedsPop)
        {
            gPopBloks();
            RENDER.m_bNeedsPop = false;
        }

        gUpdateTime();

        RENDER.HandleWindows();
        if (!g_bIsAppAlive)
            break;
        GAMESTATE.Update();
        PHYSICS.UpdateMouse();
        PHYSICS.Update();
        RENDER.RenderFrame();
        RENDER.PresentFrame();

        Sleep(1);
    }

    RENDER.Shutdown();

    // Keep the instance lock until the next launch can read a complete save.
    GAMESTATE.DumpGamestate(gGetExistingSaveFilePath());
    ReleaseMutex(hHandle);
    CloseHandle(hHandle);

    return 0;
}

void gUpdateTime()
{
    LARGE_INTEGER nextTime;
    QueryPerformanceCounter(&nextTime);

    g_fDeltaT =
        (float)((nextTime.QuadPart - g_liLastFrame.QuadPart) / g_dFrequency);
    g_liLastFrame = nextTime;

    g_fElapsedTime += g_fDeltaT; // update elapsed time
}

// -- handleCommandLineArgs --------------------------------------------- //
/* Command Line Argument Handling (Loop and look for args that matter)    */
bool gHandleCommandLineArgs(PSTR pstrCmdLine)
{
    return true;
}

// Only the artwork changes size during the pop. LayoutGroup positions the
// neighbors at this width each frame, so their edges stay joined as they grow.
static void DrawPopFrame(int width)
{
    for (Blok *brick : GAMESTATE.m_vpoBloks)
    {
        brick->SetWidth(width);
        brick->SetHeight(width + BLOK_HEIGHT - BLOK_WIDTH);
    }

    gUpdateTime();
    RENDER.HandleWindows();
    if (g_bIsAppAlive)
    {
        RENDER.RenderFrame();
        RENDER.PresentFrame();
    }
}

void gPopBloks()
{
    constexpr int largestWidth = BLOK_WIDTH + 5;
    DrawPopFrame(1);
    for (int width = 2; width <= largestWidth && g_bIsAppAlive; ++width)
    {
        DrawPopFrame(width);
        Sleep(1);
    }
    for (int width = largestWidth - 1; width >= BLOK_WIDTH && g_bIsAppAlive;
         --width)
    {
        DrawPopFrame(width);
        Sleep(1);
    }
}
