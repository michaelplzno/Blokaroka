# Blokaroka 1.2.0

Blokaroka puts a box of virtual bricks on your Windows desktop. Drag with the
left mouse button to build, use the right button to split constructions, and
press Escape to save your layout and quit.

## Taskbar Express local preview

**Click the red railway signal** above the taskbar. The arm lifts, the lamp
turns green and a train brings up to five creations.
**Left-drag a build straight off its car** to play with it. The car
continues empty for this ride. Your copy can be moved, split, connected and
saved like any other construction. The shared original stays available.

**Send a creation** while the signal is red. Left-drag your build toward
the striped flatcar in the lower right. Release over the arrow when the
lamps turn green. The whole connected build leaves your desktop and rides
away on the car. Once the local preview assigns it a number, you can call
it back and grab it again. A red X means the build won't fit. A car holds
up to 16 bloks across and 12 rows.

If delivery fails, the build returns to your desktop. Offline, it comes
back after one unnumbered ride. Nothing is queued or posted publicly.

Right-click the signal to hide it and the loading car. Extra controls live
under **Taskbar Express** in the taskbar menu.

- **Call the train** also restores a hidden signal after the ride.
- **Choose a car number or display** starts with a particular public car
  or sends the ride to a different monitor.
- **Call earlier cars** steps back through older groups. **Call the train**
  always checks the latest group.
- **Escape** dismisses the train or cancels a pending call. Outside a
  visit, selection or menu, Escape still saves the layout and exits.

Calls use the local preview service. With the service offline, a regular
call brings the three bundled examples without public numbers. Numbered
requests never substitute another build. The moving locomotive, wheels and empty
spaces let clicks through. Only the creations can be grabbed.

Choose **Taskbar Express → Export train car** and click any blok to
save a JSON copy of its connected construction. Escape or a right-click on
a blok cancels selection. Your original bloks stay in place. This command
doesn't upload anything or change the existing `.blok` save format.

Run `./server/Preview.ps1` with the .NET 9 SDK to browse three sample builds at
[localhost](http://127.0.0.1:5274/). See the [train guide](server/README.md)
to add your own exports, inspect the blok grid or run the server tests.

## Ship a build to the shared train

Drop an exported train car JSON file on the [staging loading platform](https://staging.blokaroka.com/#build).
Check the preview and choose **Send for public review**. Approved builds
get a numbered car. Anyone can grab a copy while the shared car stays full.

To ship directly from Windows, [build the staging client](ops/staging/README.md)
and run `./ops/staging/Play.ps1 -Share`. Drag a build onto the striped flatcar,
wait for green lamps, then hold **Shift** until the sign changes and release
the mouse. The build leaves your desktop. Without Shift it takes a practice ride.

Keep your private ticket. **Ctrl-click the signal** to recover a local copy,
or open the ticket on the hub to check status, get your link or withdraw.
Ordinary launches keep using the local preview.

## What’s new in 1.2.0

- Click the Blokaroka taskbar button to open the controls. Press Escape while the menu is open to dismiss it.
- Bricks follow each monitor’s Windows display scale. At 200%, a 15 × 18 pixel face becomes 30 × 36. Drag a construction onto another monitor and all its bricks resize together.
- Align two bricks and push to connect them. With **Auto-snap on impact or when stacked** enabled in the controls menu, a fast stud-first impact or a settled tower under gravity also connects them. Turn it off for manual snapping only. The game saves your choice.
- Collisions follow the faces, sides, and studs. Dragged bricks push against piles, and a connection is skipped if it would put two bricks in the same spot.
- Gravity snaps check both constructions against the work area, including the slanted ends of bricks at a step between taskbars. New bricks also start inside the primary monitor’s work area.
- A moving brick rebounds from the outer edges of the desktop. With gravity off, loose bricks lose about half their speed each second and coast to rest.
- A drag keeps the point you grabbed under the cursor, including through quick turns. Walls and other bricks still block the path. The physics outline and artwork use the same simulation step.

## What’s new in 1.1.1

Bricks now fall past the corners of a shorter monitor and land on the taller
monitor’s own taskbar. The green physics outline follows those same edges.

## What’s new in 1.1.0

- Build across monitors, including displays with different scaling or a negative desktop origin. A saved construction stays on a connected display. If its display disappears, the game brings it back into reach.
- Move the pointer over a brick without sending hover events to the window beneath it. A drag follows the pointer across monitor boundaries.
- The renderer groups connected bricks in a single traversal and fills each row of pixels in order. The developer guide below explains how the scene, physics, and overlay fit together.
- Windows builds now include tests for display layouts, scene recovery, and mouse input, and the packaging script can build an x86 MSIX.

This is the source release. Build it with the [compiling guide](#compiling-guide).
Earlier downloadable builds are available from the [project website](https://blokaroka.com).

## About the project

One of my first projects: an attempt to make bricks appear on top of the UI in Windows. This will help you pass the time while your program compiles in the background, or if you are at work and need to keep your brain active during a dull stretch. Playing with blocks improves creativity and dynamic thinking, so having this app running might even make you more effective at work, or help you cut your stress!

If the project catches on, hopefully we can work together to make it a popular app.

![Screenshot on Windows 10](https://raw.githubusercontent.com/michaelplzno/DesktopBricks/master/Blokaroka.PNG)

Click the Blokaroka taskbar button to change brick colors, adjust gravity, save or load a layout, or exit. Escape closes the menu. During play, Escape saves your layout and quits.

When the program is working correctly it will spawn a bunch of little bricks on the desktop you can play with virtually by dragging them and connecting them. Also it will save the layout of the bricks into a gamestate so if you run it again your setup will be reloaded. 

Check the issues section for a list of current known issues, and let me know if you would like to fix them. Feel free to add issues to the list! If you would like to contribute, just let me know!

This project is now officially Open Source under GPL V2.0, It is my hope that we can build this up into something bigger, maybe even an open source engine for games played on top of the operating system UI. 

"Let this be a kiss to the whole world!"

# Overhaul 1/9/2025 v0.2.0 -
1) Build now works with version 3.1.0 of Box2D
2) Add cmake files, you may need to install cmake to build but you can now build with visual studio code.
3) Rename icons that were spelled wrong.
4) add .vscode files for launching and building.
5) add resource.rc which was missing.
6) Fix small issues with turning gravity on and off.
7) Add debug drawing of physics and option to enable it in menu.
8) Fix small bug with how bottom bloks are attached.

# 1/18/2025 v0.2.02 - 
Small fixes to brick attaching.

---

## Finding your way around the code

Start in `src/Blokaroka.cpp`. The loop in `WinMain` reads desktop input, steps
Box2D, copies the new positions to the bricks, and presents one transparent frame over the desktop.

| If you want to change a feature | Start here |
| --- | --- |
| How dragging, snapping, and splitting work | `src/GameState.cpp` coordinates the interaction. `src/Blok.cpp` maintains the links to neighboring bricks. |
| Gravity or the borders of the desktop | `src/Physics.cpp` creates the Box2D world and its boundaries. A connected construction shares one body, with one shape per brick. |
| The look of a brick | `Blok::DrawBlok` draws the face, edges, and stud. `Renderer::SetPixel` handles transparency and overlap. |
| Mouse input, the controls menu, or the overlay window | `src/Renderer.cpp` translates Windows events into game actions and sends the finished bitmap to Windows. |
| Which parts of a layout survive a restart | `GameState::DumpGamestate` writes brick positions, colors, and neighbor indices. `ReadGamestate` reconnects the bricks when the file is opened. |

Two coordinate systems meet here. Windows counts pixels downward from the top
of the screen. Box2D counts upward in world units. Use `Renderer::Pixel` to
convert at that boundary. Bricks also have separate render positions so the
startup animation can grow an attached construction without moving its physics body.

# Compiling Guide 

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

## Microsoft Store package

On Windows with Visual Studio 2022 Desktop development with C++, CMake 3.22+
and the Windows SDK, run the following from a checkout with the pinned
`extern/box2d` submodule populated. This builds an x86 Release executable and
validates and packs it into an MSIX under `AppPackages/`.

```powershell
.\packaging\Build-Msix.ps1 -Preview
```

For a submission, use the three values from **Product identity** under **Product management** in Partner Center. Supply a version higher than the
previous Store submission, with the fourth component set to zero.

```powershell
.\packaging\Build-Msix.ps1 -IdentityName $identityName -Publisher $publisher `
    -PublisherDisplayName $publisherDisplayName -Version 1.2.0.0
```

Upload the resulting Store-identity MSIX in the submission's **Packages**
section. Microsoft signs it during submission. For certification notes,
Blokaroka uses `runFullTrust` for its native Win32 desktop overlay, mouse
interaction, Escape-to-exit keyboard hook, and notification-area menu.
For a packaged smoke test, drag and connect bricks, exit from the controls menu, and
relaunch to verify the layout. [Microsoft Store signing guidance](https://learn.microsoft.com/en-us/windows/msix/package/sign-msix-package-guide)
# -1- Install Required Tools
1. **Install VSCode**  
   Download and install Visual Studio Code from [VSCode](https://code.visualstudio.com/).

2. **Install CMake**  
   - Download and install CMake from [CMake Download](https://cmake.org/download/).  
   - Add CMake to your system's PATH during installation.

3. **Install a C++ Compiler**  
   - Install MSVC (Microsoft Visual C++) by downloading and installing Visual Studio Build Tools from [Visual Studio Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/).  
   - During installation, select the *Desktop development with C++* workload.

4. **Install Git**  
   Download and install Git from [Git Download](https://git-scm.com/).  
   Add Git to your system's PATH during installation.

5. **Install Ninja (Optional)**  
   If you prefer using Ninja as the build system, download it from [Ninja Build](https://ninja-build.org/) and add it to your PATH.

# -2- Set Up VSCode Extensions
Install the following extensions in VSCode:

- **CMake Tools:**  
  Provides CMake integration for VSCode.  
  Install it from the Extensions Marketplace or [here](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cmake-tools).

- **C/C++:**  
  Provides IntelliSense, debugging, and code formatting for C++.  
  Install it from the Extensions Marketplace or [here](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cpptools).

- **Clang-Format:**  
  Enables code formatting using `.clang-format`.  
  Install it from the Extensions Marketplace or [here](https://marketplace.visualstudio.com/items?itemName=xaver.clang-format).

# -3- Clone the Project
If you haven't already cloned the project, use Git to clone it.

```
git clone --recurse-submodules https://github.com/michaelplzno/Blokaroka Blokaroka
cd Blokaroka
```

You may need to configure git to work on your machine if this is the first github project you've used, search online for extra instructions.


# -4- Set up Box2D
The clone command above includes the revision of Box2D used by this project.
For an existing checkout with an empty `extern/box2d` directory, run this
from the project root.

```powershell
git submodule sync
git submodule update --init --recursive
```

# -5- Configure the C++ Formatter (The line width for the project is 80 characters!)
1. **Configure VSCode to Use clang-format:**  
   - Open your VSCode settings (`Ctrl+,` or `Cmd+,` on macOS).  
   - Add the following settings to your `settings.json` file.
```
{
  "editor.formatOnSave": true,
  "C_Cpp.clang_format_style": "file",
  "C_Cpp.clang_format_fallbackStyle": "Microsoft"
}
```
2. **Format Your Code:**  
   To format your code manually, press `Shift+Alt+F` (or `Shift+Option+F` on macOS) while editing a `.cpp` or `.h` file.

# -6- Configure the Project in VSCode
1. **Open the Project in VSCode:**  
   Open the *Blokaroka* folder in VSCode.

2. **Configure CMake Tools:**  
   - Open the Command Palette (`Ctrl+Shift+P` or `Cmd+Shift+P` on macOS).  
   - Search for `CMake: Configure` and select it.  
   - Choose the generator (e.g., *Ninja* or *Visual Studio 17 2022*).  
   - Select the build variant (e.g., *Debug* or *Release*).

3. **Set the Build Directory:**  
   By default, CMake Tools will create a build directory in the project root.

# -7- Build the Project
1. **Build Using CMake Tools:**  
   - Open the Command Palette (`Ctrl+Shift+P` or `Cmd+Shift+P`).  
   - Search for `CMake: Build` and select it.  
   - This will build the project using the selected configuration.

2. **Build from the Terminal:**  
   Alternatively, you can build the project manually from the terminal.
```
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

# -8- Run the Application
1. **Run from VSCode:**  
   - Open the Command Palette (`Ctrl+Shift+P` or `Cmd+Shift+P`).  
   - Search for `CMake: Run Without Debugging` and select it.

2. **Run from the Terminal:**  
   Navigate to the build directory and run the executable.


# -9- Troubleshooting
1. **Missing Dependencies:**  
   Check that `extern/box2d/CMakeLists.txt` exists. Step 4 installs the pinned dependency.

2. **Common Errors:**  
   - `wcscpy_s` errors: Ensure you are using the correct arguments for `wcscpy_s` (destination buffer, buffer size, source string).  
   - Linker errors: Ensure all source files are listed in the `CMakeLists.txt` file in the `add_executable(Blokaroka ...)` source list.


# Summary of Tools and Extensions

| Tool/Extension          | Purpose                            | Download Link                                            |
|--------------------------|------------------------------------|---------------------------------------------------------|
| VSCode                  | IDE for development               | [VSCode](https://code.visualstudio.com/)                |
| CMake                   | Build system generator            | [CMake Download](https://cmake.org/download/)           |
| MSVC                    | Compiler for building the project | [Visual Studio Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) |
| Git                     | Version control                   | [Git Download](https://git-scm.com/)                    |
| Clang-Format            | Code formatting                   | [Clang-Format Extension](https://marketplace.visualstudio.com/items?itemName=xaver.clang-format) |
| CMake Tools Extension   | CMake integration for VSCode      | [CMake Tools](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cmake-tools) |
| C/C++ Extension         | IntelliSense and debugging for C++| [C/C++ Extension](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cpptools) |

By following these steps, you should be able to successfully set up, build, and run the *Blokaroka* project in VSCode. Let me know if you encounter any issues!
