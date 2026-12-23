@echo off
setlocal
title Blokaroka - STAGING tests only
echo.
echo  Blokaroka staging - Reviewer sign-in
echo  Microsoft Store builds go to the public Review.cmd in the project root.
echo  Getting a sign-in code and copying it to your clipboard...
echo.
rem Keep the code inside PowerShell, out of console output and command lines.
rem Only replace the clipboard after SSH returns one valid code.
powershell.exe -NoProfile -NonInteractive -STA -Command ^
    "$ErrorActionPreference = 'Stop';" ^
    "$code = ssh.exe -o BatchMode=yes -o ConnectTimeout=10 -o StrictHostKeyChecking=yes swg 'sudo -n curl -fsS --unix-socket /run/blokaroka-staging/dock.sock -X POST http://127.0.0.1/local/review-code';" ^
    "if ($LASTEXITCODE -ne 0 -or $code -isnot [string] -or $code -cnotmatch '^[0-9A-F]{20}$') { exit 1 };" ^
    "Set-Clipboard -Value $code"
if errorlevel 1 (
    echo.
    echo Could not copy a sign-in code. Check SSH access to swg and try again.
    pause
    exit /b 1
)
echo  Code copied. Press Ctrl+V in the browser, then Enter.
start "" "https://staging.blokaroka.com/admin"
if errorlevel 1 (
    echo Open https://staging.blokaroka.com/admin and paste within five minutes.
    pause
)
