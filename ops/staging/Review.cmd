@echo off
setlocal
title Blokaroka - Review station
echo.
echo  Blokaroka staging - Reviewer sign-in
echo  Copy the code below into the browser. It expires in five minutes.
echo.
ssh -o BatchMode=yes -o ConnectTimeout=10 -o StrictHostKeyChecking=yes swg "sudo -n curl -fsS --unix-socket /run/blokaroka-staging/dock.sock -X POST http://127.0.0.1/local/review-code"
if errorlevel 1 (
    echo.
    echo Could not get a code. Check your SSH access to swg.
    pause
    exit /b 1
)
echo.
echo.
start "" "https://staging.blokaroka.com/admin"
echo  After signing in, press any key to close this window.
pause >nul
cls
