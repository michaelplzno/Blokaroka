# Blokaroka

**[Get the official Windows release for free on the Microsoft Store](https://apps.microsoft.com/detail/9n1chd6cdjdc)** · [Community train](https://blokaroka.com/) · [Report a bug](https://github.com/michaelplzno/Blokaroka/issues)

Blokaroka is a **free, open-source** desktop toy by Silverware Games. Build a tower beside your work, scatter colorful bloks across your monitors or turn gravity off and let them float. Play offline without an account. The [GPL v2 license](LICENSE) and source are here for anyone to inspect and improve.

![A construction made with Blokaroka on Windows](Blokaroka.PNG)

## How to play

- Left-drag a blok to move it. Snap two pieces together and drag the connected build.
- Right-drag to split a construction. Use the taskbar controls for colors, gravity, saving and loading.
- Press Escape to close the current menu or dismiss a train. During ordinary play it saves your layout and exits.

## Taskbar Express in 1.3.0

This branch prepares **1.3.0**. The existing 1.2.0 Store build supports solo play. You can browse the [train](https://blokaroka.com/) in a browser even without installing the game.

**Call the train.** Click the railway signal above the taskbar. Up to five community builds pass by. Grab one directly from a moving car. The shared car stays on the train. Watching a ride leaves your layout alone. Without a connection the signal can bring the bundled examples.

**Take a practice ride.** Drag a connected build to the striped flatcar. The lamps turn green if it fits. Let go to send it around once. It comes back to your desktop unless you grab it first.

**Share deliberately.** Hold Shift at green lamps until the sign says “Release for public review”, then release the mouse. The build leaves your desktop. Only its colors, pieces and connections go to review. An approved creation gets a numbered car that anyone can see and copy. Read the [sharing rules](https://blokaroka.com/#policy).

**Keep your private ticket.** Before sending, the game saves the build and its ticket under `%LOCALAPPDATA%\Blokaroka\TrainTickets`. Ctrl-click the signal and choose the ticket to grab a local copy again, even offline. Drop the ticket on the [loading platform](https://blokaroka.com/#build) to check status, retry a lost reply, get the approved link or withdraw. Anyone with your ticket can withdraw that creation. If delivery fails, the build returns. Check the ticket before sending again.

**Export a copy.** In the taskbar controls, choose **Taskbar Express → Export train car**, then click a blok. This saves one connected build as JSON without uploading it. A car fits 16 bloks across by 12 rows. The hub can preview the JSON before you send it.

The signal fetches cars only when called. With ordinary solo play there is no background feed. Right-click the signal to hide it. **Call the train** in the taskbar controls brings it back after the visit. **Call earlier cars** and **Choose a car number or display** let you explore longer trains.

## Changes in earlier releases

- **1.2.0** improved high-DPI rendering, snapping near the taskbar, and collisions during fast drags.
- **1.1.1** fixed falling bloks at monitor corners.
- **1.1.0** added multi-monitor layouts, improved desktop input and introduced Windows packaging tests.
- **0.2.x** introduced the Box2D 3.1 build, gravity controls and attachment fixes.

## Compiling guide

These steps are for contributors. Players can [install from the Microsoft Store](https://apps.microsoft.com/detail/9n1chd6cdjdc).

Use Windows, Git, CMake 3.22 or later, Visual Studio 2022 with Desktop development with C++ and a Windows SDK. VS Code with CMake Tools is optional. The repository pins Box2D as a submodule.

```powershell
git clone --recurse-submodules https://github.com/michaelplzno/Blokaroka
cd Blokaroka
git submodule update --init --recursive
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON
cmake --build build/windows --config Release
ctest --test-dir build/windows -C Release --output-on-failure
./build/windows/Release/Blokaroka.exe
```

Use `BLOKAROKA_TRAIN=offline` for bundled samples only or `local` for the [development server](server/README.md). With the variable unset, the game uses the public train. Use the [staging guide](ops/staging/README.md) for review tests. Never send a personal layout, database or private ticket to a public issue.

## Finding your way around the code

| Feature | Start here |
| --- | --- |
| Desktop loop, standalone and Steam saves | `src/Blokaroka.cpp` |
| Dragging, snapping, splitting and layout persistence | `src/GameState.cpp` and `src/Blok.cpp` |
| Gravity, collisions and monitor boundaries | `src/Physics.cpp` and `src/MonitorLayout.cpp` |
| Blok artwork, input and overlay windows | `src/Renderer.cpp` and `Blok::DrawBlok` |
| Signal, moving flatcars, direct pickup and shipping | `src/TrainVisit.cpp` and `src/TrainArt.cpp` |
| Portable builds, HTTPS and tickets | `src/TrainCar.cpp` and `src/TrainFeed.cpp` |
| Hub, queue, moderation and statistics | [Server guide](server/README.md) |

Windows counts screen pixels downwards. Box2D counts upwards in world units. Use `Renderer::Pixel` at that boundary. Connected bloks share a body, with separate shapes for each blok. The renderer can animate their positions without moving the simulation.

## Microsoft Store package

Use PowerShell 7 with the Windows SDK packaging tools. The preview build uses a local test identity. For a Store submission, set the three identity values from Partner Center. The uploaded version must increase and end in zero.

```powershell
./packaging/Build-Msix.ps1 -Preview
./packaging/Build-Msix.ps1 -IdentityName $identityName -Publisher $publisher `
    -PublisherDisplayName $publisherDisplayName -Version 1.3.0.0
```

The script writes an x86 MSIX to `AppPackages/`. See the [1.3.0 listing and verification checklist](packaging/Store-1.3.0.md) and [production runbook](ops/production/Launch.md). Building a package does not submit it.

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

The taskbar menu shows **First Snap** for connecting two bricks, **High Five**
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
