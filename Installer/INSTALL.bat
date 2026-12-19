@echo off
setlocal
cd /d "%~dp0"
title CLEANMIX PRO - Installer

REM --- need administrator rights to write to C:\Program Files\Common Files\VST3 ---
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo Requesting administrator rights...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-CleanMixPro.ps1"
set RC=%errorlevel%
echo.
if %RC% neq 0 ( echo Installation FAILED. See the messages above. ) else ( echo Done. )
pause
exit /b %RC%
