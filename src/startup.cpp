#include "app.h"
#include <string>
#include <vector>

namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValueName[] = L"CaffeineBar";

std::wstring GetExePath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        DWORD len = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (len == 0) {
            return {};
        }
        if (len < buffer.size() - 1) {
            return std::wstring(buffer.data(), len);
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring TrimQuotes(std::wstring s) {
    if (s.size() >= 2 && s.front() == L'"' && s.back() == L'"') {
        s = s.substr(1, s.size() - 2);
    }
    return s;
}

} // namespace

namespace Startup {

bool IsEnabled() {
    std::wstring exe = GetExePath();
    if (exe.empty()) {
        return false;
    }

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }

    DWORD type = 0;
    DWORD size_bytes = 0;
    bool enabled = false;
    if (RegQueryValueExW(key, kValueName, nullptr, &type, nullptr, &size_bytes) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && size_bytes > sizeof(wchar_t)) {
        std::wstring value(size_bytes / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(key, kValueName, nullptr, &type, reinterpret_cast<BYTE*>(value.data()), &size_bytes) ==
            ERROR_SUCCESS) {
            while (!value.empty() && value.back() == L'\0') {
                value.pop_back();
            }
            value = TrimQuotes(std::move(value));
            enabled = _wcsicmp(value.c_str(), exe.c_str()) == 0;
        }
    }

    RegCloseKey(key);
    return enabled;
}

bool SetEnabled(bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_WRITE, &key) != ERROR_SUCCESS) {
        return false;
    }

    bool ok = false;
    if (!enable) {
        LSTATUS status = RegDeleteValueW(key, kValueName);
        ok = (status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND);
    } else {
        std::wstring exe = GetExePath();
        if (!exe.empty()) {
            std::wstring quoted = L"\"" + exe + L"\"";
            DWORD bytes = static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t));
            ok = RegSetValueExW(
                     key,
                     kValueName,
                     0,
                     REG_SZ,
                     reinterpret_cast<const BYTE*>(quoted.c_str()),
                     bytes) == ERROR_SUCCESS;
        }
    }

    RegCloseKey(key);
    return ok;
}

bool Toggle() {
    return SetEnabled(!IsEnabled());
}

} // namespace Startup
