# Public train operations

[Blokaroka](https://blokaroka.com/) serves the public train. The official Windows build is on the [Microsoft Store](https://apps.microsoft.com/detail/9n1chd6cdjdc). Keep tests and sample shipments on [staging](../staging/README.md).

## Microsoft Store campaigns

Use [Partner Center → Acquisitions](https://partner.microsoft.com/en-us/dashboard/insights/analytics/store/acquisitions?productId=9N1CHD6CDJDC&viewSelected=1) and select **Custom campaign performance**. Compare Page views, Installs and Conversions for the same dates.

| Campaign ID | Where visitors click |
| --- | --- |
| `blokaroka` | Both Windows download buttons on the public hub and numbered car pages by default |
| `silverwaregames` | Silverware Games article downloads, plus hub downloads after following a tagged article or catalog link (`?t=swg-article`, `?t=swg-h4-v3`, etc.) |
| `github` | The project README's Store link, plus hub downloads after following its `?t=github` link |

The hub assigns the Store campaign when rendering the page, independently of analytics or cookies. A fresh visit without a recognized tag gets the default campaign. Public car links and canonical metadata remain untagged.

These are shared [Microsoft Store campaign IDs](https://learn.microsoft.com/en-us/windows/apps/publish/create-a-custom-app-promotion-campaign). They identify the link used, so a copied link carries its original tag. They do not identify players. Keep the values stable across releases and never include private tickets, user IDs or other personal data. Staging, admin pages and developer docs use ordinary untagged links.

## Public site analytics

The production homepage and visible car pages use the studio Google tag
`G-WL5FFNYJP5` and the [SWG stats service](https://silverwaregames.com/stats/).
SWG events use site `blokaroka.com` and game `blokaroka`. A landing sends
`page_view` to both services. SWG also counts `page_view_15s` after 15 visible
seconds. The two Store buttons send `outbound_click` to SWG and `store_click`
to Google, with placement `header` or `download`. Use Partner Center for installs.
Moving between cars without reloading keeps the original landing and campaign.

SWG receives random browser and tab IDs, the referring origin, public path
and recognized GitHub or SWG tag. Google runs in a separate frame with
analytics and ad storage disabled. Keep the two tag files on www, away from
the hub's ticket storage. Global Privacy Control, Do Not Track and unrecognized
query parameters or fragments skip both services. Review, staging, missing
cars and desktop train API calls have no analytics script.

Run `node --test tests/analytics_test.cjs` with Playwright and Chromium
available. Set `TEST_BROWSER=chrome` to use installed Chrome. The test
intercepts all requests. Before deployment check `http://127.0.0.1:3100/health`
on the host. The production Nginx configuration forwards only same-origin
JSON POSTs on `/swg-stats/v1/events`. Use `environment: "qa"` for a live
route check and verify the collector reports one ignored non-production event.

## Review

Bookmark the [public review station](https://blokaroka.com/admin) for Microsoft Store shipments. It reuses the sign-in in the same browser profile for up to 12 hours. The staging station has its own sign-in and test queue.

When asked for a code, run [Review.cmd](../../Review.cmd) from the project root on a Windows machine with authorized SSH access. It copies a short-lived single-use code and opens the public station. Paste with Ctrl+V and press Enter within five minutes. An empty pending queue checks for new arrivals every 15 seconds while visible. Use Refresh to update a populated queue. Sign out when done. Restarting the service ends review sessions. Keep codes, cookies and private tickets out of logs, screenshots and issues.

### Email alerts

The production installer enables `blokaroka-review.timer` when the root-owned
file `/etc/blokaroka/review.env` (mode 600) contains `REVIEW_EMAIL=you@example.org`.
This is independent of the game and staging. Each minute a separate service
reads open submission IDs and reported car numbers, then sends counts and the
review link through FormSubmit. Only the recipient and those notification
fields reach the provider. No tickets, geometry or sign-in codes go into mail.

The first delivery may require FormSubmit activation in the recipient's inbox.
Check `journalctl -u blokaroka-review.service` for acceptance or a retry.
Unconfirmed deliveries retry after an hour while items remain open. New arrivals
are batched for up to five minutes after a successful send. State lives in
`/var/lib/blokaroka-review/state.json`. The worker skips items already reviewed
when it checks. Stop alerts with `systemctl disable --now blokaroka-review.timer`
and remove the configuration file before the next deploy.

Run `python -B tests/review_mail_test.py` to test locally without sending mail.

## Build and deploy

From the repository root in PowerShell 7 with the .NET 9 SDK, choose a fresh release name.

```powershell
dotnet restore server/Train.csproj -r linux-x64
./ops/production/Build-Server.ps1 -OutputFolder build/train-130
```

Transfer the archive and the reviewed installer over SSH to a private directory on the host. Run `sudo bash install.sh train-130.tar.gz <lowercase-sha256> train-130` there using the digest from the build. Each version gets a new directory under `/opt/blokaroka/releases`. The installer backs up existing data before switching the current symlink. A fresh database starts with three reviewed examples. Never copy staging data into production.

The service runs as `blokaroka-prod`, listens on loopback port 5275 and uses `/run/blokaroka/dock.sock` for private operations. Check `systemctl status blokaroka blokaroka-backup.timer` and the backup service journal for a verified restore. The live database is `/var/lib/blokaroka/train.sqlite`. Backups in `/var/backups/blokaroka` contain private data.

## HTTPS and routing

The first install provisions just the HTTP challenge and redirect. With a certificate for both names in place, combine the release's generated `ops/http.conf` and `ops/https.conf` in `/etc/nginx/sites-available/blokaroka.com`. Back up the old file first. Run `nginx -t` before reloading. Subsequent installs leave Nginx intact, so compare both files for route changes.

GoDaddy points the apex A record to the Silverware server with a 30-minute TTL. The www CNAME targets the apex. HTTPS redirects www to the same path on the apex except for `/google-tag.html` and `/google-tag.js`. Certbot renews via HTTP with webroot `/var/www/blokaroka`. Verify with `sudo certbot renew --cert-name blokaroka.com --dry-run`. Keep staging, mail and nameserver records separate.

Check the homepage, /train/2, /share/2.png, /api/stats and /robots.txt. Verify the www redirect preserves the path, the logged-out queue rejects access and /local/review-code is unreachable from the web. Run the Windows train visit test with `--live` and no train override. Avoid public test submissions.

## Rollback

Point `/opt/blokaroka/current` back to the previous compatible release, restore its service definitions and Nginx configuration if changed, validate Nginx, reload systemd and restart the service. Verify stats and a known car. Preserve the database and take a fresh backup before any data recovery. Restoring an older database can lose shipments.

For a complete site rollback before the client ships, restore the former GoDaddy permanent forward to `https://www.silverwaregames.com/swg/16` and verify the apex and www. Cached addresses and permanent redirects may persist. Once the public client ships, preserve the API host and roll back the service in place.
