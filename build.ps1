<#
.SYNOPSIS
    Builds Caffeine Bar (Native Win32 C++) for ARM64 and/or x64 using MSVC.

.EXAMPLE
    .\build.ps1
    .\build.ps1 -Arch all
    .\build.ps1 -Arch arm64 -Install
    .\build.ps1 -Arch all -Installer -Version 2.0.0
#>
[CmdletBinding()]
param(
    [ValidateSet('auto', 'arm64', 'x64', 'all')]
    [string]$Arch = 'auto',
    [string]$Version = '2.0.0',
    [switch]$Install,
    [switch]$Installer
)

$ErrorActionPreference = 'Stop'
$Root = $PSScriptRoot

function Find-VsDevCmd {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {
        throw "vswhere.exe not found. Install Visual Studio or Visual Studio Build Tools with C++ desktop workload."
    }
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) {
        $vsPath = & $vswhere -latest -products * -property installationPath
    }
    if (-not $vsPath) {
        throw "No Visual Studio installation found."
    }
    $vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvarsall.bat'
    if (-not (Test-Path $vcvars)) {
        throw "vcvarsall.bat not found at $vcvars"
    }
    return $vcvars
}

function Get-HostArch {
    switch ($env:PROCESSOR_ARCHITECTURE.ToLowerInvariant()) {
        'arm64' { return 'arm64' }
        'amd64' { return 'x64' }
        default { return 'x64' }
    }
}

function Invoke-BuildArch {
    param(
        [string]$TargetArch,
        [string]$VcvarsPath,
        [string]$OutDir
    )

    $hostArch = Get-HostArch
    $vcvarsArg = if ($hostArch -eq $TargetArch) { $TargetArch } else { "${hostArch}_${TargetArch}" }

    $parts = $Version.Split('.')
    $major = if ($parts.Length -ge 1) { $parts[0] } else { '2' }
    $minor = if ($parts.Length -ge 2) { $parts[1] } else { '0' }
    $patch = if ($parts.Length -ge 3) { $parts[2] } else { '0' }

    $objDir = Join-Path $Root "build\obj\$TargetArch"
    New-Item -ItemType Directory -Force -Path $OutDir, $objDir | Out-Null

    $sources = @(
        'src\main.cpp',
        'src\icon.cpp',
        'src\lid_sleep.cpp',
        'src\power_manager.cpp',
        'src\settings.cpp',
        'src\startup.cpp'
    ) | ForEach-Object { "`"$(Join-Path $Root $_)`"" }

    $rcFile = Join-Path $Root 'src\CaffeineBar.rc'
    $resFile = Join-Path $objDir 'CaffeineBar.res'
    $manifestFile = Join-Path $Root 'resources\app.manifest'
    $exeFile = Join-Path $OutDir 'CaffeineBar.exe'

    $batch = @"
@echo off
call "$VcvarsPath" $vcvarsArg >nul
if errorlevel 1 exit /b 1
rc.exe /nologo /d APP_VERSION_MAJOR=$major /d APP_VERSION_MINOR=$minor /d APP_VERSION_PATCH=$patch /d APP_VERSION_STR=\"$Version\" /fo "$resFile" "$rcFile"
if errorlevel 1 exit /b 1
cl.exe /nologo /utf-8 /std:c++17 /O2 /GL /MT /W4 /WX /EHsc /DUNICODE /D_UNICODE /Fo"$objDir\\" $($sources -join ' ') "$resFile" user32.lib gdi32.lib shell32.lib advapi32.lib /Fe"$exeFile" /link /LTCG /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:"$manifestFile"
exit /b %errorlevel%
"@

    $tmpBat = Join-Path $objDir 'build_step.cmd'
    Set-Content -Path $tmpBat -Value $batch -Encoding Ascii
    Write-Host "Building CaffeineBar ($TargetArch) via $vcvarsArg..."
    & cmd.exe /c "`"$tmpBat`""
    if ($LASTEXITCODE -ne 0) {
        throw "Build failed for $TargetArch (exit code $LASTEXITCODE)"
    }
    $sizeKb = [math]::Round((Get-Item $exeFile).Length / 1KB, 1)
    Write-Host "Built $exeFile ($sizeKb KB)"
}

$vcvars = Find-VsDevCmd
$targets = if ($Arch -eq 'auto') { @(Get-HostArch) } elseif ($Arch -eq 'all' -or $Installer) { @('x64', 'arm64') } else { @($Arch) }

foreach ($t in $targets) {
    $out = Join-Path $Root "build\out\win-$t"
    Invoke-BuildArch -TargetArch $t -VcvarsPath $vcvars -OutDir $out
}

if ($Install) {
    $hostArch = Get-HostArch
    $builtExe = Join-Path $Root "build\out\win-$hostArch\CaffeineBar.exe"
    if (-not (Test-Path $builtExe)) {
        throw "No build found for host architecture ($hostArch) at $builtExe"
    }

    Get-Process -Name 'CaffeineBar' -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 300

    $installDir = Join-Path $env:LOCALAPPDATA 'Programs\Caffeine Bar'
    New-Item -ItemType Directory -Force -Path $installDir | Out-Null
    $destExe = Join-Path $installDir 'CaffeineBar.exe'
    Copy-Item -Path $builtExe -Destination $destExe -Force
    Write-Host "Installed to $destExe"

    $startMenuDir = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'
    $shortcutPath = Join-Path $startMenuDir 'Caffeine Bar.lnk'
    $shell = New-Object -ComObject WScript.Shell
    $shortcut = $shell.CreateShortcut($shortcutPath)
    $shortcut.TargetPath = $destExe
    $shortcut.WorkingDirectory = $installDir
    $shortcut.IconLocation = "$destExe,0"
    $shortcut.Description = 'Keep Windows awake from the system tray'
    $shortcut.Save()
    Write-Host "Created Start Menu shortcut at $shortcutPath"

    Start-Process -FilePath $destExe
}

if ($Installer) {
    $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
    if (-not (Test-Path $iscc)) {
        throw "Inno Setup 6 not found at $iscc"
    }
    foreach ($t in $targets) {
        $payloadDir = Join-Path $Root "installer\payload\win-$t"
        New-Item -ItemType Directory -Force -Path $payloadDir | Out-Null
        Copy-Item -Path (Join-Path $Root "build\out\win-$t\CaffeineBar.exe") -Destination (Join-Path $payloadDir 'CaffeineBar.exe') -Force
        & $iscc "/DAppVersion=$Version" "/DTargetArch=$t" (Join-Path $Root 'installer\CaffeineBar.iss')
        if ($LASTEXITCODE -ne 0) {
            throw "ISCC.exe failed for $t with exit code $LASTEXITCODE"
        }
    }
}
