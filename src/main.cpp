#include "app.h"
#include "resource.h"
#include <shellapi.h>
#include <algorithm>
#include <string>
#include <thread>

namespace {

constexpr wchar_t kMutexName[] = L"Local\\CaffeineBarWin32_Instance";
constexpr wchar_t kWindowClass[] = L"CaffeineBarWin32Window";
constexpr UINT kTrayIconId = 1;
constexpr UINT kWmTray = WM_APP + 1;
constexpr UINT kWmLidDone = WM_APP + 2;
constexpr UINT_PTR kTimerExpireId = 1;

enum MenuId : UINT {
    IDM_STATUS = 1000,
    IDM_TOGGLE_AWAKE = 1001,
    IDM_DUR_INDEFINITE = 1010,
    IDM_DUR_30M = 1011,
    IDM_DUR_60M = 1012,
    IDM_DUR_120M = 1013,
    IDM_TOGGLE_LID = 1020,
    IDM_TOGGLE_STARTUP = 1021,
    IDM_EXIT = 1099,
};

struct AppState {
    HWND hwnd = nullptr;
    UINT msg_taskbar_created = 0;
    NOTIFYICONDATAW nid{};
    HICON current_icon = nullptr;
    bool tray_added = false;

    AppSettings settings;
    bool is_active = false;
    bool lid_currently_disabled = false;
    bool lid_worker_busy = false;
    ULONGLONG expire_tick = 0;
};

AppState g_app;

int GetTrayIconSizePx(HWND hwnd) {
    UINT dpi = GetDpiForWindow(hwnd);
    if (dpi == 0) {
        dpi = 96;
    }
    int size = GetSystemMetricsForDpi(SM_CXSMICON, dpi);
    return std::max(size, 16);
}

std::wstring FormatRemaining(ULONGLONG expire_tick) {
    const ULONGLONG now = GetTickCount64();
    if (expire_tick <= now) {
        return L"<1m left";
    }
    const ULONGLONG total_sec = (expire_tick - now + 59999) / 60000;
    if (total_sec >= 60) {
        const ULONGLONG h = total_sec / 60;
        const ULONGLONG m = total_sec % 60;
        if (m == 0) {
            return std::to_wstring(h) + L"h left";
        }
        return std::to_wstring(h) + L"h " + std::to_wstring(m) + L"m left";
    }
    return std::to_wstring(total_sec) + L"m left";
}

std::wstring BuildStatusText() {
    if (!g_app.is_active) {
        return L"Caffeine Bar \u2014 Inactive";
    }
    if (g_app.settings.duration_minutes <= 0 || g_app.expire_tick == 0) {
        return L"Caffeine Bar \u2014 Active (Indefinite)";
    }
    return L"Caffeine Bar \u2014 Active (" + FormatRemaining(g_app.expire_tick) + L")";
}

void UpdateTrayIcon(bool readd = false) {
    const int size_px = GetTrayIconSizePx(g_app.hwnd);
    const bool light = TrayIconRender::IsTaskbarLightTheme();
    HICON next_icon = TrayIconRender::CreateCoffeeIcon(g_app.is_active, light, size_px);
    if (!next_icon) {
        next_icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP_ICON));
    }

    const std::wstring tip = BuildStatusText();
    g_app.nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_app.nid.hWnd = g_app.hwnd;
    g_app.nid.uID = kTrayIconId;
    g_app.nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_app.nid.uCallbackMessage = kWmTray;
    g_app.nid.hIcon = next_icon;
    wcsncpy_s(g_app.nid.szTip, tip.c_str(), _TRUNCATE);

    if (readd || !g_app.tray_added) {
        if (Shell_NotifyIconW(NIM_ADD, &g_app.nid)) {
            g_app.tray_added = true;
        }
    } else {
        if (!Shell_NotifyIconW(NIM_MODIFY, &g_app.nid)) {
            if (Shell_NotifyIconW(NIM_ADD, &g_app.nid)) {
                g_app.tray_added = true;
            }
        }
    }

    if (g_app.current_icon && g_app.current_icon != next_icon) {
        DestroyIcon(g_app.current_icon);
    }
    g_app.current_icon = next_icon;
}

void ApplyLidSleepState(bool synchronous) {
    const bool should_disable = g_app.is_active && g_app.settings.prevent_lid_sleep;
    if (should_disable == g_app.lid_currently_disabled) {
        return;
    }

    if (synchronous) {
        if (LidSleep::SetDisabled(should_disable, g_app.settings)) {
            g_app.lid_currently_disabled = should_disable;
        }
        return;
    }

    if (g_app.lid_worker_busy) {
        return;
    }
    g_app.lid_worker_busy = true;

    const HWND hwnd = g_app.hwnd;
    AppSettings snapshot = g_app.settings;
    std::thread([hwnd, should_disable, snapshot]() mutable {
        const bool ok = LidSleep::SetDisabled(should_disable, snapshot);
        auto* result = new AppSettings(snapshot);
        PostMessageW(
            hwnd,
            kWmLidDone,
            MAKEWPARAM(ok ? 1 : 0, should_disable ? 1 : 0),
            reinterpret_cast<LPARAM>(result));
    }).detach();
}

void ScheduleDurationTimer() {
    KillTimer(g_app.hwnd, kTimerExpireId);
    g_app.expire_tick = 0;

    if (!g_app.is_active || g_app.settings.duration_minutes <= 0) {
        return;
    }

    const UINT ms = static_cast<UINT>(g_app.settings.duration_minutes) * 60u * 1000u;
    if (SetTimer(g_app.hwnd, kTimerExpireId, ms, nullptr) != 0) {
        g_app.expire_tick = GetTickCount64() + static_cast<ULONGLONG>(ms);
    }
}

void SetAwakeActive(bool active, bool synchronous_lid = false) {
    if (active) {
        if (!Power::SetAwake(true)) {
            return;
        }
        g_app.is_active = true;
        ScheduleDurationTimer();
    } else {
        KillTimer(g_app.hwnd, kTimerExpireId);
        g_app.expire_tick = 0;
        Power::SetAwake(false);
        g_app.is_active = false;
    }

    ApplyLidSleepState(synchronous_lid);
    UpdateTrayIcon();
}

void SelectDuration(int minutes) {
    g_app.settings.duration_minutes = minutes;
    Settings::Save(g_app.settings);
    SetAwakeActive(true);
}

void ShowContextMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }

    const std::wstring status = BuildStatusText();
    AppendMenuW(menu, MF_STRING | MF_GRAYED, IDM_STATUS, status.c_str());
    AppendMenuW(
        menu,
        MF_STRING | (g_app.is_active ? MF_CHECKED : MF_UNCHECKED),
        IDM_TOGGLE_AWAKE,
        g_app.is_active ? L"Keep Awake (On)" : L"Keep Awake");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    auto add_duration = [&](UINT id, const wchar_t* label, int minutes) {
        MENUITEMINFOW mii{};
        mii.cbSize = sizeof(mii);
        mii.fMask = MIIM_ID | MIIM_STATE | MIIM_FTYPE | MIIM_STRING;
        mii.fType = MFT_STRING | MFT_RADIOCHECK;
        mii.fState = (g_app.settings.duration_minutes == minutes) ? MFS_CHECKED : MFS_UNCHECKED;
        mii.wID = id;
        mii.dwTypeData = const_cast<wchar_t*>(label);
        InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &mii);
    };

    add_duration(IDM_DUR_INDEFINITE, L"Indefinite", 0);
    add_duration(IDM_DUR_30M, L"30 Minutes", 30);
    add_duration(IDM_DUR_60M, L"1 Hour", 60);
    add_duration(IDM_DUR_120M, L"2 Hours", 120);

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(
        menu,
        MF_STRING | (g_app.settings.prevent_lid_sleep ? MF_CHECKED : MF_UNCHECKED),
        IDM_TOGGLE_LID,
        L"Prevent Sleep on Lid Close");
    AppendMenuW(
        menu,
        MF_STRING | (Startup::IsEnabled() ? MF_CHECKED : MF_UNCHECKED),
        IDM_TOGGLE_STARTUP,
        L"Launch at Login");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Exit");

    POINT pt{};
    GetCursorPos(&pt);

    SetForegroundWindow(g_app.hwnd);
    TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, g_app.hwnd, nullptr);
    PostMessageW(g_app.hwnd, WM_NULL, 0, 0);

    DestroyMenu(menu);
}

void ShutdownCleanly() {
    if (g_app.is_active || g_app.lid_currently_disabled) {
        SetAwakeActive(false, true);
    }
    if (g_app.tray_added) {
        Shell_NotifyIconW(NIM_DELETE, &g_app.nid);
        g_app.tray_added = false;
    }
    if (g_app.current_icon) {
        DestroyIcon(g_app.current_icon);
        g_app.current_icon = nullptr;
    }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == g_app.msg_taskbar_created && g_app.msg_taskbar_created != 0) {
        UpdateTrayIcon(true);
        return 0;
    }

    switch (msg) {
        case kWmTray: {
            const UINT event_id = static_cast<UINT>(lparam);
            if (event_id == WM_LBUTTONUP) {
                SetAwakeActive(!g_app.is_active);
            } else if (event_id == WM_RBUTTONUP || event_id == WM_CONTEXTMENU) {
                ShowContextMenu();
            }
            return 0;
        }

        case kWmLidDone: {
            g_app.lid_worker_busy = false;
            const bool ok = LOWORD(wparam) != 0;
            const bool tried_disable = HIWORD(wparam) != 0;
            auto* updated = reinterpret_cast<AppSettings*>(lparam);
            if (updated) {
                if (!g_app.settings.has_saved_lid && updated->has_saved_lid) {
                    g_app.settings.has_saved_lid = true;
                    g_app.settings.saved_lid_ac = updated->saved_lid_ac;
                    g_app.settings.saved_lid_dc = updated->saved_lid_dc;
                }
                delete updated;
            }
            if (ok) {
                g_app.lid_currently_disabled = tried_disable;
            } else if (tried_disable) {
                // User declined UAC or task failed: revert toggle so state matches reality.
                g_app.settings.prevent_lid_sleep = false;
                Settings::Save(g_app.settings);
            }
            // Reconcile if state changed while the UAC dialog was open.
            ApplyLidSleepState(false);
            return 0;
        }

        case WM_COMMAND: {
            switch (LOWORD(wparam)) {
                case IDM_TOGGLE_AWAKE:
                    SetAwakeActive(!g_app.is_active);
                    break;
                case IDM_DUR_INDEFINITE:
                    SelectDuration(0);
                    break;
                case IDM_DUR_30M:
                    SelectDuration(30);
                    break;
                case IDM_DUR_60M:
                    SelectDuration(60);
                    break;
                case IDM_DUR_120M:
                    SelectDuration(120);
                    break;
                case IDM_TOGGLE_LID:
                    g_app.settings.prevent_lid_sleep = !g_app.settings.prevent_lid_sleep;
                    Settings::Save(g_app.settings);
                    ApplyLidSleepState(false);
                    break;
                case IDM_TOGGLE_STARTUP:
                    Startup::Toggle();
                    break;
                case IDM_EXIT:
                    DestroyWindow(hwnd);
                    break;
                default:
                    break;
            }
            return 0;
        }

        case WM_TIMER:
            if (wparam == kTimerExpireId) {
                SetAwakeActive(false);
            }
            return 0;

        case WM_SETTINGCHANGE:
            if (lparam && wcscmp(reinterpret_cast<const wchar_t*>(lparam), L"ImmersiveColorSet") == 0) {
                UpdateTrayIcon();
            }
            return 0;

        case WM_DPICHANGED:
            UpdateTrayIcon();
            return 0;

        case WM_QUERYENDSESSION:
            return TRUE;

        case WM_ENDSESSION:
            if (wparam) {
                ShutdownCleanly();
            }
            return 0;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            ShutdownCleanly();
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = kWindowClass;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP_ICON));

    if (!RegisterClassExW(&wc)) {
        if (mutex) {
            CloseHandle(mutex);
        }
        return 1;
    }

    g_app.settings = Settings::Load();
    g_app.msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    g_app.hwnd = CreateWindowExW(
        0,
        kWindowClass,
        L"Caffeine Bar",
        0,
        0,
        0,
        0,
        0,
        nullptr,
        nullptr,
        instance,
        nullptr);

    if (!g_app.hwnd) {
        if (mutex) {
            CloseHandle(mutex);
        }
        return 1;
    }

    UpdateTrayIcon(true);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return static_cast<int>(msg.wParam);
}
