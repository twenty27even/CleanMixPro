<#
 CLEANMIX PRO - Windows VST3 installer
 Installs "CLEANMIX PRO.vst3" into C:\Program Files\Common Files\VST3 (the standard VST3 folder).
   * finds the plugin next to this script automatically
   * detects an older version, backs it up, replaces it safely (rolls back on failure)
   * never touches your settings/presets in %APPDATA%\CLEANMIX PRO
   * verifies the result (file hash) and prints clear messages
 Parameters other than -NoPause exist mainly for testing.
#>
[CmdletBinding()]
param(
    [string]$SourceDir   = $PSScriptRoot,
    [string]$TargetDir   = $(if ($env:CommonProgramFiles) { Join-Path $env:CommonProgramFiles 'VST3' } else { '' }),
    [string]$UserDataDir = $(if ($env:APPDATA) { Join-Path $env:APPDATA 'CLEANMIX PRO' } else { '' }),
    [string]$BackupDir   = $(if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA 'CLEANMIX PRO\Backup' } else { '' }),
    [switch]$NoPause,
    [switch]$SkipAdminCheck
)

$ErrorActionPreference = 'Stop'
$PluginName = 'CLEANMIX PRO.vst3'

function Step($m) { Write-Host "[..] $m" -ForegroundColor Cyan }
function Ok($m)   { Write-Host "[OK] $m" -ForegroundColor Green }
function Warn($m) { Write-Host "[!!] $m" -ForegroundColor Yellow }
function Fail($m) { Write-Host "[XX] $m" -ForegroundColor Red }

function Get-InnerBinary([string]$bundle) {
    # Windows VST3 bundle layout: <name>.vst3\Contents\x86_64-win\<name>.vst3
    $p = Join-Path (Join-Path (Join-Path $bundle 'Contents') 'x86_64-win') $PluginName
    if (Test-Path -LiteralPath $p -PathType Leaf) { return $p }
    return $null
}
function Get-Version([string]$bundle) {
    $bin = Get-InnerBinary $bundle
    if (-not $bin) { return 'unknown' }
    try { $v = (Get-Item -LiteralPath $bin).VersionInfo.FileVersion; if ($v) { return $v } } catch {}
    return 'unknown'
}

Write-Host ''
Write-Host '  ==============================' -ForegroundColor Magenta
Write-Host '    CLEANMIX PRO  -  Installer  ' -ForegroundColor Magenta
Write-Host '  ==============================' -ForegroundColor Magenta
Write-Host ''

try {
    $onWindows = ([System.Environment]::OSVersion.Platform -eq 'Win32NT')

    # 1. administrator rights ------------------------------------------------------------------
    if ($onWindows -and -not $SkipAdminCheck) {
        $admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
        if (-not $admin) { throw 'Administrator rights are required. Please start the installer with INSTALL.bat (it asks for permission automatically).' }
    }
    if (-not $TargetDir) { throw 'Could not determine the VST3 folder (CommonProgramFiles is not set).' }

    # 2. locate the plugin -----------------------------------------------------------------------
    Step "Looking for $PluginName next to the installer..."
    $src = Get-ChildItem -LiteralPath $SourceDir -Recurse -Directory -Filter $PluginName -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $src) { throw "$PluginName was not found in '$SourceDir'. Extract the WHOLE ZIP first (do not run the installer from inside the ZIP) and keep the .vst3 folder next to INSTALL.bat." }
    $srcBin = Get-InnerBinary $src.FullName
    if (-not $srcBin) { throw "Found '$($src.FullName)' but the plugin binary Contents\x86_64-win\$PluginName is missing. The download looks incomplete - download the ZIP again." }
    $srcSize = (Get-Item -LiteralPath $srcBin).Length
    if ($srcSize -lt 100KB) { throw "The plugin binary is only $srcSize bytes - the download is damaged. Download the ZIP again." }
    $newVersion = Get-Version $src.FullName
    Ok "Found plugin (version $newVersion, $([math]::Round($srcSize/1MB,2)) MB)"

    # 3. target folder -----------------------------------------------------------------------------
    Step "Target folder: $TargetDir"
    if (-not (Test-Path -LiteralPath $TargetDir)) { New-Item -ItemType Directory -Force -Path $TargetDir | Out-Null; Ok 'Created the VST3 folder.' } else { Ok 'VST3 folder exists.' }

    # 4. FL Studio running? (it locks loaded plugin files) ------------------------------------------
    $fl = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(FL64|FL|FL Studio|FL32)' })
    if ($fl.Count -gt 0) {
        Warn 'FL Studio is running. Windows may lock the old plugin file while it is open.'
        if ($NoPause) { throw 'Please close FL Studio and run the installer again.' }
        Read-Host 'Close FL Studio now, then press Enter to continue' | Out-Null
    }

    # 5. existing installation -------------------------------------------------------------------------
    $dest  = Join-Path $TargetDir $PluginName
    $stage = "$dest.new"
    $old   = "$dest.old"
    foreach ($leftover in @($stage, $old)) { if (Test-Path -LiteralPath $leftover) { Remove-Item -LiteralPath $leftover -Recurse -Force } }

    $hadOld = Test-Path -LiteralPath $dest
    if ($hadOld) {
        $oldVersion = Get-Version $dest
        Warn "An existing installation was found (version $oldVersion). It will be replaced by version $newVersion."
        if ($BackupDir) {
            $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
            $bk = Join-Path $BackupDir $stamp
            New-Item -ItemType Directory -Force -Path $bk | Out-Null
            Copy-Item -LiteralPath $dest -Destination $bk -Recurse -Force
            Ok "Backed up the old version to: $bk"
            Get-ChildItem -LiteralPath $BackupDir -Directory | Sort-Object Name -Descending | Select-Object -Skip 5 | ForEach-Object { Remove-Item -LiteralPath $_.FullName -Recurse -Force }
        }
    } else { Step 'No previous version found - fresh install.' }

    # 6. user data (never touched) ------------------------------------------------------------------------
    if ($UserDataDir) {
        if (-not (Test-Path -LiteralPath $UserDataDir)) { New-Item -ItemType Directory -Force -Path $UserDataDir | Out-Null }
        Ok "Your presets and settings folder is preserved: $UserDataDir"
    }

    # 7. copy + swap (with rollback) -----------------------------------------------------------------------
    Step 'Installing...'
    try {
        Copy-Item -LiteralPath $src.FullName -Destination $stage -Recurse -Force
        if ($hadOld) { Move-Item -LiteralPath $dest -Destination $old -Force }
        Move-Item -LiteralPath $stage -Destination $dest -Force
        if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Recurse -Force }
    } catch {
        Fail "Install step failed: $($_.Exception.Message)"
        if ((Test-Path -LiteralPath $old) -and -not (Test-Path -LiteralPath $dest)) { Move-Item -LiteralPath $old -Destination $dest -Force; Warn 'The previous version was restored.' }
        if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue }
        throw 'Could not write to the VST3 folder. Close FL Studio (and any other DAW) and try again.'
    }

    # 8. verify -------------------------------------------------------------------------------------------
    Step 'Verifying the installation...'
    $dstBin = Get-InnerBinary $dest
    if (-not $dstBin) { throw 'Verification failed: the installed plugin binary is missing.' }
    $h1 = (Get-FileHash -LiteralPath $srcBin -Algorithm SHA256).Hash
    $h2 = (Get-FileHash -LiteralPath $dstBin -Algorithm SHA256).Hash
    if ($h1 -ne $h2) { throw 'Verification failed: the installed file does not match the original (checksum differs).' }
    $nSrc = @(Get-ChildItem -LiteralPath $src.FullName -Recurse -File).Count
    $nDst = @(Get-ChildItem -LiteralPath $dest -Recurse -File).Count
    if ($nSrc -ne $nDst) { throw "Verification failed: file count differs ($nSrc vs $nDst)." }
    Ok "Installed and verified: $dest"

    Write-Host ''
    Write-Host '  SUCCESS - CLEANMIX PRO is installed.' -ForegroundColor Green
    Write-Host ''
    Write-Host '  Next steps in FL Studio:' -ForegroundColor White
    Write-Host '   1. Open FL Studio.'
    Write-Host '   2. Options > Manage plugins > click "Find installed plugins" (rescan).'
    Write-Host '      (check that C:\Program Files\Common Files\VST3 is in the plugin search paths)'
    Write-Host '   3. In a Mixer insert slot: click a slot > choose "CLEANMIX PRO" (it is an effect).'
    Write-Host '      Or: Plugin database > Installed > Effects > VST3 > CLEANMIX PRO.'
    Write-Host ''
    exit 0
}
catch {
    Write-Host ''
    Fail $_.Exception.Message
    Write-Host ''
    exit 1
}
