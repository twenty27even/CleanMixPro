@echo off
setlocal
cd /d "%~dp0"
title CLEANMIX PRO - Uninstaller

net session >nul 2>&1
if %errorlevel% neq 0 (
    echo Requesting administrator rights...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

set EXTRA=
echo Your own settings and presets (in %APPDATA%\CLEANMIX PRO) are KEPT by default.
set /p ANSWER=Also delete them? [y/N]: 
if /i "%ANSWER%"=="y" set EXTRA=-RemoveUserData

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Uninstall-CleanMixPro.ps1" %EXTRA%
set RC=%errorlevel%
echo.
pause
exit /b %RC%
