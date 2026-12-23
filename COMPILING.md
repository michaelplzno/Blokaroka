# Compiling Blokaroka on Windows

[Back to the player guide](README.md) · [Report a bug](https://github.com/michaelplzno/Blokaroka/issues/new?template=bug.yml)

## Build and test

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

If CMake cannot find Box2D, run `git submodule sync` and `git submodule update --init --recursive` from the project root. Check that `extern/box2d/CMakeLists.txt` exists. To debug, replace `Release` with `Debug` in the build, test and launch commands.

In VS Code, install C/C++ and CMake Tools, open the repository folder and choose the Visual Studio 2022 Win32 kit. Run **CMake: Configure**, **CMake: Build** and **CMake: Run Without Debugging** with the Blokaroka target. Use the repository's clang-format settings when editing C++.

## Finding your way around the code

Start in `src/Blokaroka.cpp`. The loop in `WinMain` reads desktop input, steps
Box2D, copies the new positions to the bloks, and presents one transparent frame over the desktop.

| If you want to change a feature | Start here |
| --- | --- |
| How dragging, snapping, and splitting work | `src/GameState.cpp` coordinates the interaction. `src/Blok.cpp` maintains the links to neighboring bloks. |
| Gravity or the borders of the desktop | `src/Physics.cpp` creates the Box2D world and its boundaries. A connected construction shares one body, with one shape per blok. |
| The look of a blok | `Blok::DrawBlok` draws the face, edges, and connector. `Renderer::SetPixel` handles transparency and overlap. |
| Mouse input, the controls menu, or the overlay window | `src/Renderer.cpp` translates Windows events into game actions and sends the finished bitmap to Windows. |
| Which parts of a layout survive a restart | `GameState::DumpGamestate` writes blok positions, colors, and neighbor indices. `ReadGamestate` reconnects the bloks when the file is opened. |

Two coordinate systems meet here. Windows counts pixels downward from the top
of the screen. Box2D counts upward in world units. Use `Renderer::Pixel` to
convert at that boundary. Bloks also have separate render positions so the
startup animation can grow an attached construction without moving its physics body.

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
For a packaged smoke test, drag and connect bloks, exit from the controls menu, and
relaunch to verify the layout. [Microsoft Store signing guidance](https://learn.microsoft.com/en-us/windows/msix/package/sign-msix-package-guide)
