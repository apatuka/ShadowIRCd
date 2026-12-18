@echo off
cd /d "%~dp0"
bin\ircd.exe -foreground
if errorlevel 1 pause
