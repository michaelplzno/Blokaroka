# Rendering and physics on a large desktop

Moving one blok should cost roughly the same on one display and on three.
The expensive part of the original frame was touching the entire virtual
desktop and submitting every layered window to Windows on every tick.

## What the measurements cover

These are measurements from a Win32 Release build. Repeat them with the
[build instructions](COMPILING.md) and the following commands.

```powershell
cmake --build build/windows --config Release --target render_benchmark
./build/windows/Release/render_benchmark.exe
./build/windows/Release/render_benchmark.exe --windows
```

The Windows test creates a private desktop on the connected displays. It
alternates one blok between two positions 100 pixels apart and checks that the
new face receives clicks and its previous location lets clicks pass through.
It times drawing, layered-window updates and GdiFlush. The full control forces
the current engine to redraw the entire desktop. Both paths use the same art.

| Screen in virtual coordinates | Full draw + present | Partial draw + present |
| --- | ---: | ---: |
| 2160 × 3840 at (0, 163) | 57.46 ms | 1.10 ms |
| 2160 × 3840 at (6000, 0) | 44.79 ms | 0.60 ms |
| 3840 × 2160 at (2160, 1048) | 44.62 ms | 0.94 ms |

Each cell is the mean of 20 samples after four warmups. Hit testing passed
on all three monitors. Timing varies with load. These numbers exclude the
input loop, simulation, the compositor's final scanout and display latency.

The default test isolates CPU drawing in a synthetic 11520 × 2160 bitmap
with 300 individual bloks at 200% scale. Each moving blok advances one pixel
per sample. This table compares the original renderer at `ae23efc` using the
same offscreen workload with the incremental renderer. Each result is the
median of 60 samples after five warmups.

| Moving bloks | Original | Incremental |
| ---: | ---: | ---: |
| 0 | 16.25 ms | 0.006 ms |
| 1 | 15.40 ms | 0.014 ms |
| 30 | 16.91 ms | 1.22 ms |
| 300 | 16.77 ms | 8.38 ms |

## How a frame works

The physical monitors above occupy an 8160 × 4003 bounding rectangle. The
BGRA bitmap and the depth buffer each use four bytes per pixel, including
the gaps above and below the landscape display. Clearing both writes 249 MiB
per frame, or 14.6 GiB/s at 60 Hz. The three visible windows together cover
another 95 MiB of source pixels. Actual compositor traffic depends on Windows.

1. The game processes input and steps Box2D. Each connected construction has
   a shared body. The draw list positions its bloks in order, including
   temporary size changes during startup and previews while snapping.
2. The renderer compares each entry with the previous frame's position,
   artwork dimensions, color, render state and exposed faces. Keeping these
   values in draw order also catches changes in equal-depth overlap.
3. It erases the old footprints from both buffers, records both ends of each
   move and redraws intersecting bloks in the original order. A stationary
   blok behind a moving one must become visible again. Clipping prevents
   those redraws from changing neighboring pixels outside the affected area.
4. Each affected monitor receives its own [dirty rectangle](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-updatelayeredwindowinfo).
   Idle frames skip presentation. A layout change, direct drawing or physics
   debug view forces a full refresh. Failure of a partial update falls back
   to the original full-window API.
5. The train has separate surfaces. It keeps its existing animation cadence
   and uses the same blok artwork. When the simulation sleeps and the train
   is inactive, the main loop waits up to 50 ms and wakes on input.

The scene tests compare every pixel and depth value against a forced full
frame across moves, overlap, reordering, resizing, palette changes, seam
crossings, clipping, attachment and removal.

## Physics fidelity

[Box2D substeps](https://box2d.org/documentation/md_simulation.html) improve
solver resolution within a world step. The game now targets roughly 480
solver substeps per simulated second, bounded to 4–16 per frame. At 30, 60
and 120 Hz this gives 16, 8 and 4 substeps respectively. The same mouse
sample still targets the full frame displacement. Continuous collision
detection, fixed rotations and the 1/30-second cap on long frames remain.

At each of those rates the measured one-second fall at 10 m/s² differed
from the analytic five metres by 0.0104 m, about 0.69 pixels. This tests
integration accuracy. The drag, wall, pile and snapping tests cover contact
behavior separately. Collision discovery and snap decisions still run once
per frame. Large stalls still slow simulated time, and more substeps cost CPU.

## When a GPU path is worth testing

The current design still allocates both full-size buffers. Widely separated
moves can span a large redraw region or an entire monitor. A useful next
measurement is a long gravity-on session with moving piles on every display.
Record frame times for physics, drawing and presentation separately. If the
redraw region dominates, try smaller regions or tiles. If memory dominates,
consider allocating buffers per monitor to avoid the gaps.

[DirectComposition](https://learn.microsoft.com/en-us/windows/win32/directcomp/directcomposition-portal)
can animate hardware-backed visuals. A prototype could cache each connected
construction as a texture, move it as a unit, and rebuild it on a join,
split, palette change or DPI transition. It would have to preserve the
current depth order, preview opacity, seam alignment and [transparent-pixel
hit testing](https://learn.microsoft.com/en-us/windows/win32/winmsg/window-features#layered-windows).
Copying a full GPU frame back into the existing CPU bitmap would leave the
large transfer in the hot path. The measured single-drag results favor
keeping partial presentation as the baseline for that comparison.
