#include <cstdlib>
#include <ctime>
#include <filesystem>
#include "Blokaroka.h"
#include "GameState.h"
#include "Physics.h"
#include "Renderer.h"
#include "TrainVisit.h"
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

    // Seed once per launch. Rapid resets continue the same sequence
    // instead of repeating a layout when two resets happen in a second.
    CONFIG.m_uiRandomSeed = static_cast<unsigned>(std::time(nullptr));
    std::srand(CONFIG.m_uiRandomSeed);

    LARGE_INTEGER li;
    QueryPerformanceFrequency(&li);

    g_dFrequency = double(li.QuadPart);

    // Steam sets this launch option in the dashboard. Running the same
    // executable directly continues to use the original Windows save.
    const bool steam = std::string(pstrCmdLine) == "--steam";
    std::wstring savePath = gGetExistingSaveFilePath();
    if (steam)
    {
        PWSTR roaming = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming)))
        {
            CloseHandle(hHandle);
            return 1;
        }
        std::filesystem::path folder = std::filesystem::path(roaming) / L"Blokaroka" / L"Steam";
        CoTaskMemFree(roaming);
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (error)
        {
            MessageBoxW(nullptr, L"Could not open the Steam save folder.", L"Blokaroka", MB_OK);
            CloseHandle(hHandle);
            return 1;
        }
        savePath = (folder / L"gamestate.blok").wstring();
    }

    if (!RENDER.InitRenderer(hInstance))
    {
        CloseHandle(hHandle);
        return 1;
    }
    PHYSICS.Init();

    // Try to read the gamestate from the best existing gamestate location.
    if (!GAMESTATE.ReadGamestate(savePath, RENDER.GetLayout()))
    {
        // Preserve a cloud file that could not be read. A new game is only
        // appropriate when this is the first launch for this save location.
        if (steam && GetFileAttributesW(savePath.c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            MessageBoxW(nullptr, L"Your Steam layout could not be loaded. The saved file has been preserved.",
                        L"Blokaroka", MB_OK);
            RENDER.Shutdown();
            CloseHandle(hHandle);
            return 1;
        }
        GAMESTATE.GenerateRandomBloks(RENDER.GetLayout());
    }

    Train::Express.arrivals.Start(Train::SignalFile());
    QueryPerformanceCounter(&g_liLastFrame);

    RENDER.m_bNeedsPop = true; // set to true to pop the bloks

    while (g_bIsAppAlive)
    {
        if (RENDER.m_bNeedsPop)
        {
            gPopBloks();
            RENDER.m_bNeedsPop = false;
        }

        gUpdateTime();

        if (!RENDER.HandleWindows())
        {
            if (!g_bIsAppAlive)
                break;
            MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT,
                                        MWMO_INPUTAVAILABLE);
            continue;
        }
        GAMESTATE.Update(RENDER.GetLayout());
        RENDER.RenderFrame();
        RENDER.PresentFrame();

        // A quiet desktop needs no continuous repaint. Wake immediately for
        // mouse and keyboard input, but keep ticking a train or download.
        const bool idle = PHYSICS.AtRest() && !GAMESTATE.AnimatingRecovery() &&
                          !Train::Express.Active() &&
                          GAMESTATE.GetState() == GameState::GS_Static;
        MsgWaitForMultipleObjectsEx(0, nullptr, idle ? 50 : 1, QS_ALLINPUT,
                                    MWMO_INPUTAVAILABLE);
    }

    RENDER.Shutdown();

    // Keep the instance lock until the next launch can read a complete save.
    // Only expose a complete autosave to the Steam client after exit.
    const std::wstring pending = savePath + L".tmp";
    const bool saved = GAMESTATE.DumpGamestate(pending) &&
                       MoveFileExW(pending.c_str(), savePath.c_str(),
                                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!saved)
        MessageBoxW(nullptr, L"Could not save the current layout.", L"Blokaroka", MB_OK);
    ReleaseMutex(hHandle);
    CloseHandle(hHandle);

    return saved ? 0 : 1;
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

// Only the artwork changes size during the pop. LayoutGroup positions the
// neighbors at this width each frame, so their edges stay joined as they grow.
static void DrawPopFrame(int width)
{
    for (Blok *brick : GAMESTATE.m_vpoBloks)
    {
        brick->SetPopWidth(width);
    }

    gUpdateTime();
    if (RENDER.HandleWindows())
    {
        RENDER.RenderFrame();
        RENDER.PresentFrame();
    }
}

void gPopBloks()
{
    constexpr int largestWidth = BrickSize::baseWidth + 5;
    DrawPopFrame(1);
    for (int width = 2; width <= largestWidth && g_bIsAppAlive; ++width)
    {
        DrawPopFrame(width);
        Sleep(1);
    }
    for (int width = largestWidth - 1;
         width >= BrickSize::baseWidth && g_bIsAppAlive; --width)
    {
        DrawPopFrame(width);
        Sleep(1);
    }
}
