#include "app.h"

namespace {

constexpr wchar_t kSettingsKey[] = L"Software\\CaffeineBar";

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD fallback) {
    DWORD type = 0;
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) == ERROR_SUCCESS &&
        type == REG_DWORD) {
        return value;
    }
    return fallback;
}

void WriteDword(HKEY key, const wchar_t* name, DWORD value) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

int SanitizeDuration(int minutes) {
    switch (minutes) {
        case 0:
        case 30:
        case 60:
        case 120:
            return minutes;
        default:
            return 0;
    }
}

} // namespace

namespace Settings {

AppSettings Load() {
    AppSettings settings;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, KEY_READ, &key) == ERROR_SUCCESS) {
        settings.duration_minutes = SanitizeDuration(static_cast<int>(ReadDword(key, L"DurationMinutes", 0)));
        settings.prevent_lid_sleep = ReadDword(key, L"PreventSleepOnLidClose", 0) != 0;
        settings.has_saved_lid = ReadDword(key, L"HasSavedLidAction", 0) != 0;
        settings.saved_lid_ac = static_cast<int>(ReadDword(key, L"SavedLidAc", 1));
        settings.saved_lid_dc = static_cast<int>(ReadDword(key, L"SavedLidDc", 1));
        RegCloseKey(key);
    }
    return settings;
}

void Save(const AppSettings& settings) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) ==
        ERROR_SUCCESS) {
        WriteDword(key, L"DurationMinutes", static_cast<DWORD>(SanitizeDuration(settings.duration_minutes)));
        WriteDword(key, L"PreventSleepOnLidClose", settings.prevent_lid_sleep ? 1 : 0);
        WriteDword(key, L"HasSavedLidAction", settings.has_saved_lid ? 1 : 0);
        WriteDword(key, L"SavedLidAc", static_cast<DWORD>(settings.saved_lid_ac));
        WriteDword(key, L"SavedLidDc", static_cast<DWORD>(settings.saved_lid_dc));
        RegCloseKey(key);
    }
}

} // namespace Settings
