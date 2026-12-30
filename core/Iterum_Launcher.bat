@echo off
cd /d "%~dp0"
where py >nul 2>nul
if %errorlevel% equ 0 (
 py -3 tools\iterum_launcher.py
) else (
 python tools\iterum_launcher.py
)
