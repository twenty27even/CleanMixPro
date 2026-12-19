<# CLEANMIX PRO - uninstaller. Removes the VST3; keeps your settings unless -RemoveUserData is given. #>
[CmdletBinding()]
param(
    [string]$TargetDir   = $(if ($env:CommonProgramFiles) { Join-Path $env:CommonProgramFiles 'VST3' } else { '' }),
    [string]$UserDataDir = $(if ($env:APPDATA) { Join-Path $env:APPDATA 'CLEANMIX PRO' } else { '' }),
    [switch]$RemoveUserData,
    [switch]$NoPause,
    [switch]$SkipAdminCheck
)
$ErrorActionPreference = 'Stop'
$PluginName = 'CLEANMIX PRO.vst3'
function Step($m) { Write-Host "[..] $m" -ForegroundColor Cyan }
function Ok($m)   { Write-Host "[OK] $m" -ForegroundColor Green }
function Warn($m) { Write-Host "[!!] $m" -ForegroundColor Yellow }
function Fail($m) { Write-Host "[XX] $m" -ForegroundColor Red }

Write-Host ''
Write-Host '  CLEANMIX PRO  -  Uninstaller' -ForegroundColor Magenta
Write-Host ''
try {
    if (([System.Environment]::OSVersion.Platform -eq 'Win32NT') -and -not $SkipAdminCheck) {
        $admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
        if (-not $admin) { throw 'Administrator rights are required. Please start the uninstaller with UNINSTALL.bat.' }
    }
    if (-not $TargetDir) { throw 'Could not determine the VST3 folder.' }
    $dest = Join-Path $TargetDir $PluginName

    $fl = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(FL64|FL|FL Studio|FL32)' })
    if ($fl.Count -gt 0) {
        Warn 'FL Studio is running and may lock the plugin file.'
        if ($NoPause) { throw 'Please close FL Studio and run the uninstaller again.' }
        Read-Host 'Close FL Studio now, then press Enter to continue' | Out-Null
    }

    if (Test-Path -LiteralPath $dest) {
        Step "Removing $dest"
        try { Remove-Item -LiteralPath $dest -Recurse -Force } catch { throw "Could not delete the plugin (is FL Studio still open?): $($_.Exception.Message)" }
        if (Test-Path -LiteralPath $dest) { throw 'The plugin folder is still there after deletion.' }
        Ok 'CLEANMIX PRO was removed.'
    } else { Warn "CLEANMIX PRO is not installed in $TargetDir - nothing to remove." }

    if ($RemoveUserData -and $UserDataDir -and (Test-Path -LiteralPath $UserDataDir)) { Remove-Item -LiteralPath $UserDataDir -Recurse -Force; Ok "Deleted your settings folder: $UserDataDir" }
    elseif ($UserDataDir -and (Test-Path -LiteralPath $UserDataDir)) { Ok "Your settings were kept: $UserDataDir" }

    Write-Host ''
    Write-Host '  In FL Studio: Options > Manage plugins > "Find installed plugins" to refresh the list.'
    Write-Host ''
    exit 0
}
catch { Write-Host ''; Fail $_.Exception.Message; Write-Host ''; exit 1 }
