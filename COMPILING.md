# Compiling Blokaroka on Windows

[Back to the player guide](README.md) · [Report a bug](https://github.com/michaelplzno/Blokaroka/issues/new?template=bug.yml)

## Build and test

Use Windows, Git, CMake 3.22 or later, Visual Studio 2022 with Desktop development with C++ and a Windows SDK. VS Code with CMake Tools is optional. The repository pins Box2D as a submodule.

```powershell
git clone --branch v1.3.3 --recurse-submodules https://github.com/michaelplzno/Blokaroka
cd Blokaroka
git submodule update --init --recursive
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON
cmake --build build/windows --config Release
ctest --test-dir build/windows -C Release --output-on-failure
./build/windows/Release/Blokaroka.exe
```

If CMake cannot find Box2D, run `git submodule sync` and `git submodule update --init --recursive` from the project root. Check that `extern/box2d/CMakeLists.txt` exists. To debug, replace `Release` with `Debug` in the build, test and launch commands.

In VS Code, install C/C++ and CMake Tools, open the repository folder and choose the Visual Studio 2022 Win32 kit. Run **CMake: Configure**, **CMake: Build** and **CMake: Run Without Debugging** with the Blokaroka target. Use the repository's clang-format settings when editing C++.

Use `BLOKAROKA_TRAIN=offline` for bundled samples only or `local` for the [development server](server/README.md). With the variable unset, the game uses the public train. Use the [staging guide](ops/staging/README.md) for review tests. Never send a personal layout, database or private ticket to a public issue.

For a repeatable performance check, see [Rendering and physics measurements](RENDERING.md).

## Finding your way around the code

| Feature | Start here |
| --- | --- |
| Desktop loop, standalone and Steam saves | `src/Blokaroka.cpp` |
| Dragging, snapping, splitting and layout persistence | `src/GameState.cpp` and `src/Blok.cpp` |
| Gravity, collisions and monitor boundaries | `src/Physics.cpp` and `src/MonitorLayout.cpp` |
| Blok artwork, input and overlay windows | `src/Renderer.cpp` and `Blok::DrawBlok` |
| Signal, moving flatcars, direct pickup and shipping | `src/TrainVisit.cpp` and `src/TrainArt.cpp` |
| New car checks, station bell and local arrival history | `src/TrainSignal.cpp` and `src/TrainFeed.cpp` |
| Portable builds, HTTPS and tickets | `src/TrainCar.cpp` and `src/TrainFeed.cpp` |
| Hub, queue, moderation and statistics | [Server guide](server/README.md) |

Windows counts screen pixels downwards. Box2D counts upwards in world units. Use `Renderer::Pixel` at that boundary. Connected bloks share a body, with separate shapes for each blok. The renderer can animate their positions without moving the simulation.

## Microsoft Store package

Use PowerShell 7 with the Windows SDK packaging tools. The preview build uses a local test identity. For a Store submission, set the three identity values from Partner Center. The uploaded version must increase and end in zero.

```powershell
./packaging/Build-Msix.ps1 -Preview
./packaging/Build-Msix.ps1 -IdentityName $identityName -Publisher $publisher `
    -PublisherDisplayName $publisherDisplayName -Version 1.3.3.0
```

The script writes an x86 MSIX to `AppPackages/`. See the [1.3.3 listing and verification checklist](packaging/Store-1.3.3.md) and [production runbook](ops/production/Launch.md). Building a package does not submit it.

## Steam build for Windows

Run `./packaging/Build-Steam.ps1` in PowerShell. The resulting ZIP contains
the x86 Windows executable, its buildable source, and the Blokaroka and Box2D
licenses. Run the executable directly to use the usual standalone layout.

For the Steam launch option, select **Windows**, executable `Blokaroka.exe`,
and arguments `--steam`. This selects a dedicated Steam save. Players can
bring an existing construction across using **Save** and **Load** in the taskbar
menu. The Steam save contains the layout, gravity setting, and earned milestones.

In Steamworks, enable Steam Auto-Cloud and configure the following rule.

| Setting | Value |
| --- | --- |
| Root | `WinAppDataRoaming` |
| Subdirectory | `Blokaroka/Steam` |
| Pattern | `gamestate.blok` |
| Recursive | No |
| Per-user quota | 10 MiB and 1 file |

Use developer-only Cloud support during QA. Close the game on the first PC,
wait for Steam to finish syncing, then launch on another PC with the same
Steam account and verify the layout and milestones. The local slot belongs
to the Windows profile, so Steam users sharing one Windows login also share
its local slot. Manual exports are outside this sync rule.

The taskbar menu shows **First Snap** for connecting two bloks, **High Five**
for building a vertical column of five, and **Color Theory** for connecting
three colors in one construction. These are in-game achievements. Publishing
Steam profile achievements also needs Steamworks definitions and a client
integration. This depot uses Steam Auto-Cloud without linking the Steamworks SDK.

Once Valve assigns the product and Windows depot IDs, pass both to
`./packaging/Build-Steam.ps1 -AppId <app-id> -DepotId <depot-id>`. The output
directory includes `app_build.vdf`. In an authenticated SteamCMD session run
`run_app_build "<absolute path to app_build.vdf>"`, then assign the resulting
build ID to the private test branch in Steamworks.

[Steam Cloud](https://partner.steamgames.com/doc/features/cloud) ·
[SteamPipe uploads](https://partner.steamgames.com/doc/sdk/uploading)
