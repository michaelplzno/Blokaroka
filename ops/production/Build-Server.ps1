# Produce an isolated Linux release from the same binaries as staging.
# Never include a developer database, player ticket or staging credential.
param([Parameter(Mandatory)][string]$OutputFolder)
$ErrorActionPreference = 'Stop'
$stage = Join-Path $PSScriptRoot '../staging'
$root = Join-Path $PSScriptRoot '../..'
if (Test-Path $OutputFolder) { throw 'Choose a new release directory.' }
dotnet publish "$root/server/Train.csproj" -c Release -r linux-x64 --self-contained true -p:DebugType=None -p:DebugSymbols=false --no-restore -o $OutputFolder
if ($LASTEXITCODE) { throw 'Server publish failed.' }
$ops = New-Item -ItemType Directory "$OutputFolder/ops"
$null = New-Item -ItemType Directory "$OutputFolder/samples"
foreach ($fixture in 'rocket','duck','overhang') {
    Copy-Item "$root/tests/cars/$fixture.json" "$OutputFolder/samples/"
}
Copy-Item "$stage/backup.py","$PSScriptRoot/http.conf","$PSScriptRoot/install.sh" $ops
Copy-Item "$PSScriptRoot/review_mail.py","$PSScriptRoot/blokaroka-review.service","$PSScriptRoot/blokaroka-review.timer" $ops
# Reuse the route allowlist and hardening. Production has its own service
# account, port, sockets, deployment tree, database and backup schedule.
foreach ($file in 'blokaroka-staging.service','blokaroka-staging-backup.service',
          'blokaroka-staging-backup.timer','https.conf') {
    $text = (Get-Content "$stage/$file" -Raw).ReplaceLineEndings([string][char]10)
    $text = $text.Replace('blokaroka-staging','blokaroka').Replace('blokaroka-stg','blokaroka-prod')
    $text = $text.Replace('staging.blokaroka.com','blokaroka.com').Replace('5274','5275')
    $text = $text.Replace('ENVIRONMENT=Staging','ENVIRONMENT=Production').Replace('staging train','production train')
    $text = $text.Replace('04:20:00','04:35:00').Replace('staging','production')
    if ($file.EndsWith('backup.service')) {
        $text = $text.Replace('[Service]',"[Service]`nEnvironment=TRAIN_SERVICE=blokaroka")
    }
    if ($file -eq 'https.conf') {
        # Keep the collector and the isolated Google frame off staging.
        $analytics = (Get-Content "$PSScriptRoot/analytics.conf" -Raw).ReplaceLineEndings("`n")
        $text = $text.Replace('    add_header X-Robots-Tag "noindex, nofollow" always;', $analytics)
        if (!$text.Contains('location = /swg-stats/v1/events')) { throw 'Missing analytics routes.' }
        $text = $text.Replace("default-src 'self';", "default-src 'self'; frame-src https://www.blokaroka.com/google-tag.html;")
        $text += @'

server {
    listen 443 ssl http2;
    listen [::]:443 ssl http2;
    server_name www.blokaroka.com;
    ssl_certificate /etc/letsencrypt/live/blokaroka.com/fullchain.pem;
    ssl_certificate_key /etc/letsencrypt/live/blokaroka.com/privkey.pem;
    include /etc/letsencrypt/options-ssl-nginx.conf;
    # The hub's localStorage contains withdrawal tickets. Keep third-party
    # JavaScript on a separate origin with no access to that storage.
    location ~ ^/google-tag\.(html|js)$ {
        limit_except GET { deny all; }
        add_header Cache-Control "no-store" always;
        add_header X-Content-Type-Options nosniff always;
        add_header Referrer-Policy "no-referrer" always;
        add_header Content-Security-Policy "sandbox allow-scripts allow-same-origin; default-src 'none'; script-src 'self' https://www.googletagmanager.com; connect-src https://www.google.com/g/collect https://*.google-analytics.com https://*.analytics.google.com https://www.googletagmanager.com; img-src https://*.google-analytics.com https://www.googletagmanager.com; frame-ancestors https://blokaroka.com; base-uri 'none'" always;
        proxy_pass http://127.0.0.1:5275;
        proxy_pass_request_headers off;
        # Kestrel accepts only the apex host on its internal listener.
        proxy_set_header Host blokaroka.com;
    }
    location / { return 301 https://blokaroka.com$request_uri; }
}
'@
    }
    [IO.File]::WriteAllText((Join-Path $ops $file.Replace('blokaroka-staging','blokaroka')), $text.ReplaceLineEndings([string][char]10))
}
tar -czf "$OutputFolder.tar.gz" -C $OutputFolder .
if ($LASTEXITCODE) { throw 'Release archive failed.' }
Get-FileHash "$OutputFolder.tar.gz"
