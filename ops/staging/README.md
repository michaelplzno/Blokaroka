# Taskbar Express staging

**[Get the official free, open-source Windows release on Microsoft Store](https://apps.microsoft.com/detail/9n1chd6cdjdc)** · [Public train](https://blokaroka.com/) · [Source and issues](https://github.com/michaelplzno/Blokaroka)

This page is for 1.3.0 testers and operators. The [staging train](https://staging.blokaroka.com/) uses its own queue, database, tickets and sign-in codes. Never copy a player’s local database here. For public operations use the [production runbook](../production/Launch.md).

## Windows playtest

From the repository root in PowerShell, with Box2D checked out, build the client once and launch a staging session.

```powershell
cmake -S . -B build/staging/windows -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON
cmake --build build/staging/windows --config Release
./ops/staging/Play.ps1
```

Click the railway signal. Compare the passing builds to [car 2](https://staging.blokaroka.com/train/2). Grab one, then call the train again. The shared car should still be there. The launcher sets `BLOKAROKA_TRAIN=staging` for just that process. Shipments take a temporary local ride. A regular 1.3.0 launch uses the public train.

For an automated read check in a fresh PowerShell session, set `$env:BLOKAROKA_TRAIN='staging'` and run `build/staging/windows/Release/train_visit_test.exe --live`. The test runs on a private Windows desktop and fails if the train falls back to offline samples.

## Share a creation

Run `./ops/staging/Play.ps1 -Share` to opt into shipping for one session (`BLOKAROKA_TRAIN=staging-share`). Drag a connected build onto the flatcar. When the lamps turn green, hold Shift until the sign changes and release the mouse. A normal drop is still a practice ride. A matching pending receipt lets the train take the original off the desktop. The build returns if the request fails. Check your ticket before retrying in case the response was lost.

Windows saves a private `.blokticket` under `%LOCALAPPDATA%\Blokaroka\TrainTickets` before sending. Ctrl-click the signal in sharing mode and choose the file to bring back a local copy on a passing train, including after a decline or restart. Grab it like any other build. Recovery works offline and leaves the shared car alone.

Drop a ticket on the [loading platform](https://staging.blokaroka.com/#build) to check status, retry with the same ticket, get a public link or withdraw. Players can also preview and send an exported train car JSON file there. Sending an exported copy cannot change a running desktop. Save a private copy of browser tickets before clearing browser storage. See [ownership and retention](../../server/README.md#shared-shipments).

## Review in the browser

1. On the Windows computer with operator access, double-click [Review.cmd](Review.cmd). It copies a one-time code to your clipboard and opens the [review station](https://staging.blokaroka.com/admin). Press **Ctrl+V** in the code field, then **Enter**. The terminal can close immediately. Keep the code private.
2. In **Pending builds**, compare the oldest creations with the [sharing rules](https://staging.blokaroka.com/#policy). **Approve** publishes one numbered car and shows its public link. **Decline** closes the submission. Both ask for confirmation.
3. In **Reported cars**, check the preview and report reasons. **Dismiss reports** leaves the car in place. **Remove car** retires the public link after confirmation. You can also preview a public car by number at the bottom of the page.
4. Use **Refresh** for new submissions. **Sign out** revokes the current browser session.

The launcher uses the same `swg` SSH configuration and authorized `sudo` access as the server console. No shared password is distributed. A code works once for five minutes. A browser session lasts up to 12 hours. Restarting the staging service revokes all codes and sign-ins. A signed-out visitor can see the sign-in form. Only the private Unix socket can issue codes. To get a code from another authorized SSH client, run the following on the server.

```sh
sudo -n curl -fsS --unix-socket /run/blokaroka-staging/dock.sock -X POST http://127.0.0.1/local/review-code
```

## Review on the server

The original console commands remain available as a fallback. Sign in with an authorized SSH account and run from the current release.

```sh
cd /opt/blokaroka-staging/current
review_train() {
    sudo -n -u blokaroka-stg ./Train --environment Staging \
        --TrainDb /var/lib/blokaroka-staging/train.sqlite --Review "$@"
}
review_train queue
review_train reports
```

Inspect the colored preview against the [sharing rules](https://staging.blokaroka.com/#policy). Use `review_train approve --Number N` or `review_train decline --Number N` with the **submission ID** in the queue. Approval prints the new public link. Use `review_train remove --Number N` or `review_train dismiss --Number N` with a **public car number** to remove the build or clear its reports. Report reasons are grouped by car. Reports alone never remove a car.

## Private fixture imports

Treat all staging cars as publicly visible. Use reviewed fixtures only. The staging process listens on loopback TCP port 5274 for Nginx and on a private Unix socket for test deliveries. Even a loopback POST with the desktop header must be rejected on TCP. The operator can send one fixture through SSH from the repository root. Each successful submission adds a new car, so check the newest car before retrying.

```powershell
Get-Content tests/cars/evergreen.json -Raw | ssh swg 'sudo -n curl --unix-socket /run/blokaroka-staging/dock.sock -fsS -H "Content-Type: application/json" -H "X-Blokaroka-Dock: 1" --data-binary @- http://127.0.0.1/local/dock'
```

Never expose the socket on a network interface. Player submissions must go through review.

## Release

The server uses a dedicated systemd account, self-contained Linux x64 builds and Nginx. Prepare a fresh output folder for each release. Copy only the public fixtures. Keep production and development databases out of the archive.

```powershell
$release = Join-Path $PWD "build/staging/release-$(Get-Date -Format yyyyMMddHHmmss)"
dotnet publish server/Train.csproj -c Release -r linux-x64 --self-contained true -p:DebugType=None -p:DebugSymbols=false -o $release
Copy-Item ops/staging "$release/ops" -Recurse
New-Item -ItemType Directory "$release/samples"
Copy-Item tests/cars/*.json "$release/samples"
tar -czf "$release.tar.gz" -C $release .
Get-FileHash "$release.tar.gz"
```

Upload the archive and reviewed `install.sh` to a new private directory on the host. Run `sudo bash install.sh ARCHIVE LOWERCASE_SHA256 RELEASE_NAME` there. This verifies the archive, backs up the existing database, switches the current symlink and checks the service. Only the initial installation seeds rocket, duck and overhang. The HTTP site handles ACME challenges. Once the staging A record resolves to the host, run `sudo bash /opt/blokaroka-staging/current/ops/enable-https.sh`. Check Nginx configuration changes separately on later releases.

Check `/api/stats`, `/train/2`, `/api/train?around=2&limit=1`, the CSS and JS over HTTPS. Verify HTTP redirects preserve paths and queries. A POST to `/local/dock` must fail. Check that counters and links survive a restart and the next release.

## Recovery

To roll back the application, select the previous verified directory under `/opt/blokaroka-staging/releases`, create a temporary symlink to it and atomically rename that link over `/opt/blokaroka-staging/current`. Restart only `blokaroka-staging` and check the feed. If units changed, restore the matching units and reload systemd first. To take the staging site offline, disable only its Nginx site, test with `nginx -t` and reload Nginx.

The timer takes nightly snapshots under `/var/backups/blokaroka-staging`. It also runs after a release. Each backup is restored into a separate database and compared against the snapshot before retention runs. The latest 30 verified snapshots stay on this host. For database recovery, stop the staging service, preserve the current file and its WAL and SHM sidecars together, then install the chosen verified snapshot as `/var/lib/blokaroka-staging/train.sqlite` owned by `blokaroka-stg` with mode 0600. Restart and verify numbered links and totals. Plan off-host backups before production.
