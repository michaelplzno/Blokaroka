# Taskbar Express development guide

The Windows client exports one construction. The ASP.NET Core service uses SQLite to give locally imported copies stable car numbers. The browser draws the same pieces from the read-only API. All three components live in this GPLv2 repository. The desktop game has no network dependency.

## Try the train

With the .NET 9 SDK, run these commands in PowerShell from the repository root.

```powershell
./server/Preview.ps1
```

Open [the preview](http://127.0.0.1:5274/) or [the duck on car 2](http://127.0.0.1:5274/train/2).
The first run seeds a rocket, duck and overhang from [the shared fixtures](../tests/cars) in `build/train/demo.sqlite`. The numbers and counts on this site belong to this database. Links work on this PC while the service is running.

Drag a connected build onto the striped flatcar and release when the lamps turn green. The build leaves the desktop. Click **Newest car** in the browser to find the numbered shipment. The desktop keeps the build in memory until a matching receipt arrives. Failed deliveries return it to the desktop. Without the preview it returns after one unnumbered ride.

To import a saved JSON file instead, pass its path to the script in another PowerShell window.

```powershell
./server/Preview.ps1 -AddCar 'C:/path/to/train-car.json'
```

Each import adds a copy. Development accepts drops over loopback. [Staging](../ops/staging/README.md) restricts test deliveries to a private Unix socket and operator imports. Production disables both. The dock accepts up to 8 KiB of validated car JSON from the native game. It never reads a desktop save. The public API stays read-only. Outside Development set `TrainDb` to a dedicated persistent SQLite file. The service never seeds a database automatically. Keep the demo database separate from any future public train.

## Calling the train on Windows

Clicking the signal starts one background request to `127.0.0.1:5274` by default.
The optional staging launcher reads from `https://staging.blokaroka.com`.
Nothing is fetched at startup. Grabbing a build sends no data. The desktop keeps no
feed cache, so the next visit sees removals.

The default ride reads the latest five cars. Earlier rides seek by the
first number in the previous group. For a requested number, the client
asks for nine centered results, discards the preceding neighbors and
shows the requested car followed by up to four more. With 1,000 cars
on the train, a ride still needs one request. The client rejects malformed
cargo and any car with a past optional `expiresAtUnix` time in seconds.

The chassis and cargo have separate layered windows. Only the opaque
parts of the cargo window receive clicks. The cargo uses the standard
blok renderer at desktop scale. A grab transfers the linked bloks to
desktop physics and moves mouse capture to the persistent overlay.
Watching a ride leaves the desktop save untouched.

## Train car format v1

A UTF-8 JSON object up to 8 KiB contains exactly two fields. Here is the [overhang](../tests/cars/overhang.json).

```json
{"version":1,"pieces":[[0,0,4,1,0],[2,1,2,2,3],[2,2,1,4,1]]}
```

Each piece has five integers, in this order.

| Field | Meaning |
| --- | --- |
| x | Column of the leftmost blok. Increases to the right. |
| y | Row from the top. Increases downward. |
| width | 1, 2 or 4 consecutive bloks belonging to the same physical piece. |
| color | Index in the palette below. All bloks in the piece share the color. |
| above | A vertical connection mask. Bit 0 means the leftmost blok snaps to the cell immediately above, bit 1 the next blok, and so on. Bits beyond the width must be zero. |

The red top piece spans columns 0–3. The yellow piece starts in column 2 and both bloks connect upward, giving a mask of 3. The blue piece has just one connection. The two leftmost red bloks overhang empty space.

- The bounding box starts at (0, 0). Its corner can be empty. The minimum x and y are each zero. The limit is 16 bloks across by 12 rows high, with 1–192 pieces.
- List pieces top to bottom, then left to right. Keep adjacent pieces separate even if their colors match. Occupied cells cannot overlap.
- Every set bit must point to an occupied cell. All pieces must be reachable via these connections in either direction. Touching alone never creates a connection.
- Only the linked construction is exported. Monitor coordinates, DPI, animation, player data, paths, settings and unrelated bloks are absent. The server assigns public numbers separately.

| IDs | Palette | RGB hex in index order |
| --- | --- | --- |
| 0–4 | Basic | F2F3F2 C4281B F5CD2F 4B974A 0D69AB |
| 5–8 | Amethyst | FEE9F3 EEA6C9 D67297 AA5A7F |
| 9–12 | Topaz | BEE5E3 76CED7 3CBADA 2D85BD |
| 13–16 | Peridot | C7FB9B 91D955 66B231 41831C |

## Public reads

`GET /api/train` returns up to nine of the newest cars in ascending number order. An empty page returns `[]`. Use one optional positive cursor and a limit from 1 to 31.

| Request | Result |
| --- | --- |
| `GET /api/train?before=10&limit=3` | Up to three previous cars, excluding 10. |
| `GET /api/train?after=10&limit=3` | Up to three following cars, excluding 10. |
| `GET /api/train?around=3&limit=1` | Car 3 only. Larger odd limits reserve equal room on both sides. A missing center returns 404. |

```json
[{"number":3,"publishedAt":"2026-12-22T12:00:00+00:00","cargo":{"version":1,"pieces":[[0,0,4,1,0],[2,1,2,2,3],[2,2,1,4,1]]}}]
```

`GET /api/stats` counts visible cars, their total bloks (sum of widths) and those published in the last 24 hours. An example for a freshly seeded train follows.

```json
{"cars":3,"bloks":51,"carsLast24Hours":3}
```

Only published copies enter the public table. Removing a car subtracts it from all applicable counts and leaves a gap. Never interpret the highest car number as the total.

## Checks

```powershell
dotnet run --project tests/server
ctest --test-dir build/train -C Release --output-on-failure
```

For an end-to-end call with the seeded server running, use
`./build/train/Release/train_visit_test.exe --live`. With the server
stopped, `--offline` checks the sample fallback. The desktop checks
use a private Windows desktop and a disposable save file.
Run `--ship` only with a disposable development database on port 5274.
It ships a rocket and checks that the desktop save contains only the remaining blok.
With the service stopped, `--ship-offline` checks the return trip.

Build the Windows tests first with the [CMake guide](../README.md#compiling-guide), using the same build directory as the CTest command. The server tests use a temporary database and a loopback HTTP server. The desktop test compares exported JSON with the same overhang fixture the server validates.
