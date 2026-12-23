@echo off
setlocal
title Blokaroka - Review station
echo.
echo  Blokaroka public train - Reviewer sign-in
echo  Getting a sign-in code and copying it to your clipboard...
echo.
rem Keep the code inside PowerShell, out of console output and command lines.
rem Only replace the clipboard after SSH returns one valid code.
powershell.exe -NoProfile -NonInteractive -STA -Command ^
    "$ErrorActionPreference = 'Stop';" ^
    "$code = ssh.exe -o BatchMode=yes -o ConnectTimeout=10 -o StrictHostKeyChecking=yes swg 'sudo -n curl -fsS --unix-socket /run/blokaroka/dock.sock -X POST http://127.0.0.1/local/review-code';" ^
    "if ($LASTEXITCODE -ne 0 -or $code -isnot [string] -or $code -cnotmatch '^[0-9A-F]{20}$') { exit 1 };" ^
    "Set-Clipboard -Value $code"
if errorlevel 1 (
    echo.
    echo Could not copy a sign-in code. Check SSH access to swg and try again.
    pause
    exit /b 1
)
echo  Opening the public queue. If asked for a code, press Ctrl+V then Enter.
start "" "https://blokaroka.com/admin"
if errorlevel 1 (
    echo Open https://blokaroka.com/admin and paste within five minutes.
    pause
)
