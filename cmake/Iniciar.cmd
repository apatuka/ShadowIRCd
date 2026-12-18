@echo off
cd /d "%~dp0"
if exist "etc\anope.conf" if exist "anope\bin\anope.exe" (
    powershell.exe -NoProfile -File "%~dp0bin\Start-ShadowServices.ps1"
    if errorlevel 1 pause
    exit /b
)
bin\ircd.exe -foreground
if errorlevel 1 pause
