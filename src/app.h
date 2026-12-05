#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

struct AppSettings {
    int duration_minutes = 0; // 0 = Indefinite, 30, 60, 120
    bool prevent_lid_sleep = false;
    bool has_saved_lid = false;
    int saved_lid_ac = 1; // 1 = Sleep
    int saved_lid_dc = 1;
};

namespace Settings {
    AppSettings Load();
    void Save(const AppSettings& settings);
}

namespace Power {
    bool SetAwake(bool enable);
}

namespace LidSleep {
    bool SetDisabled(bool disable, AppSettings& settings);
}

namespace Startup {
    bool IsEnabled();
    bool SetEnabled(bool enable);
    bool Toggle();
}

namespace TrayIconRender {
    bool IsTaskbarLightTheme();
    HICON CreateCoffeeIcon(bool active, bool light_taskbar, int size_px);
}
