# Caffeine Bar for Windows (Native Win32)

An ultra-lightweight, zero-dependency **native Win32 C++** system tray utility for Windows 10/11 (**ARM64** and **x64**) that keeps your PC and display awake.

Forked from [eli-manning/caffeine-bar](https://github.com/eli-manning/caffeine-bar) (originally by Ryan Stoffel), stripped down to a pure Win32 Windows-only application with no .NET runtime, no polling timers, no third-party store/map links, and a native Win32 context menu.

## Features

- **Ultra-lightweight native Win32 C++:** Single ~230–250 KB executable with static CRT (no .NET or VC++ Redistributable required), ~1.8 MB private RAM, and 0% idle CPU.
- **Native ARM64 & x64 builds:** Runs natively on Snapdragon / Windows on ARM PCs as well as Intel/AMD x64.
- **One-click tray toggle:** Left-click the coffee cup icon in the system tray to toggle Keep Awake (`SetThreadExecutionState`).
- **Quick duration timers:** Right-click to choose **Indefinite**, **30 Minutes**, **1 Hour**, or **2 Hours** (auto-deactivates via a kernel `SetTimer` when done).
- **Prevent Sleep on Lid Close (opt-in):** Uses `powercfg.exe` and two fixed, hardened Scheduled Tasks (`Caffeine Bar\Disable Lid Sleep` and `Caffeine Bar\Restore Lid Sleep`) so you only see one UAC prompt on initial setup. Saves your original AC/DC lid action and restores it synchronously on disable, exit, or Windows shutdown/logoff.
- **Launch at Login:** Per-user registry toggle (`HKCU\Software\Microsoft\Windows\CurrentVersion\Run`).
- **Adaptive crisp tray icon:** Anti-aliased coffee cup icon (empty when inactive, warm amber filled with steam when active) that adapts automatically to light/dark taskbars and Per-Monitor V2 DPI.

## Usage

- **Left-click** the tray icon: toggle Keep Awake on/off (using your last selected duration).
- **Right-click** the tray icon:
  - View current status and remaining timer duration
  - Switch duration (**Indefinite**, **30 Minutes**, **1 Hour**, **2 Hours**)
  - Toggle **Prevent Sleep on Lid Close**
  - Toggle **Launch at Login**
  - **Exit** (automatically restores sleep and lid-close settings)

> **Tip:** Windows hides new tray icons behind the `^` overflow arrow next to the clock. Drag the Caffeine Bar icon onto the taskbar or enable it in **Settings > Personalization > Taskbar > Other system tray icons**.

## Build from Source

Requires Visual Studio 2022+ (or Visual Studio Build Tools) with the **Desktop development with C++** workload (and ARM64 build tools if targeting ARM64).

```powershell
# Build for your current machine architecture
.\build.ps1

# Build both ARM64 and x64 binaries
.\build.ps1 -Arch all

# Build, install to %LOCALAPPDATA%\Programs\Caffeine Bar (with Start Menu shortcut), and launch
.\build.ps1 -Install

# Build both architectures and package independent installers (requires Inno Setup 6)
.\build.ps1 -Arch all -Installer -Version 2.0.0
```

Outputs are written to `build\out\win-arm64\CaffeineBar.exe` and `build\out\win-x64\CaffeineBar.exe`.

## Uninstall & Lid-Close Tasks

If you installed via `Caffeine-Bar-Setup-arm64.exe` or `Caffeine-Bar-Setup-x64.exe`, uninstall from **Settings > Apps**. For a portable build, exit from the tray menu and delete `CaffeineBar.exe` (settings live under `HKCU\Software\CaffeineBar`).

If you ever enabled **Prevent Sleep on Lid Close**, remove the two elevated scheduled tasks from an administrator terminal:

```powershell
schtasks /delete /tn "Caffeine Bar\Disable Lid Sleep" /f
schtasks /delete /tn "Caffeine Bar\Restore Lid Sleep" /f
```

## SmartScreen Notice

Prebuilt GitHub Releases are not signed with a paid Authenticode certificate, so Windows SmartScreen may show *"Windows protected your PC"* on first launch (click **More info > Run anyway**), or you can compile directly from source with `.\build.ps1`.

## License

[MIT](LICENSE) — Copyright (c) 2026 Ryan Stoffel & Contributors.
