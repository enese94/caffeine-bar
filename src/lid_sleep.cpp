#include "app.h"
#include <shellapi.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kTaskFolder[] = L"Caffeine Bar";
constexpr wchar_t kDisableTask[] = L"Caffeine Bar\\Disable Lid Sleep";
constexpr wchar_t kRestoreTask[] = L"Caffeine Bar\\Restore Lid Sleep";
constexpr int kLidActionDoNothing = 0;

std::wstring SystemToolPath(const wchar_t* exe_name) {
    wchar_t sys_dir[MAX_PATH] = {};
    UINT len = GetSystemDirectoryW(sys_dir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return exe_name;
    }
    std::wstring path(sys_dir, len);
    if (path.back() != L'\\') {
        path.push_back(L'\\');
    }
    path += exe_name;
    return path;
}

bool RunCapture(const std::wstring& exe, const std::wstring& args, std::string& stdout_out) {
    stdout_out.clear();

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        return false;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;

    std::wstring cmd = L"\"" + exe + L"\" " + args;
    std::vector<wchar_t> cmd_buf(cmd.begin(), cmd.end());
    cmd_buf.push_back(L'\0');

    PROCESS_INFORMATION pi{};
    BOOL created = CreateProcessW(
        exe.c_str(),
        cmd_buf.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);

    CloseHandle(write_pipe);

    if (!created) {
        CloseHandle(read_pipe);
        return false;
    }

    char buffer[2048];
    DWORD bytes_read = 0;
    while (ReadFile(read_pipe, buffer, sizeof(buffer), &bytes_read, nullptr) && bytes_read > 0) {
        stdout_out.append(buffer, bytes_read);
    }
    CloseHandle(read_pipe);

    WaitForSingleObject(pi.hProcess, 15000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    return exit_code == 0;
}

bool ParseHexSettingIndex(const std::string& output, const char* label, int& out_value) {
    size_t pos = output.find(label);
    if (pos == std::string::npos) {
        return false;
    }
    size_t hex_pos = output.find("0x", pos);
    if (hex_pos == std::string::npos) {
        hex_pos = output.find("0X", pos);
    }
    if (hex_pos == std::string::npos) {
        return false;
    }
    char* end_ptr = nullptr;
    unsigned long parsed = std::strtoul(output.c_str() + hex_pos, &end_ptr, 16);
    if (end_ptr == output.c_str() + hex_pos) {
        return false;
    }
    out_value = static_cast<int>(parsed);
    return true;
}

bool QueryCurrentLidAction(int& ac_out, int& dc_out) {
    std::string output;
    if (!RunCapture(SystemToolPath(L"powercfg.exe"), L"/query SCHEME_CURRENT SUB_BUTTONS LIDACTION", output)) {
        return false;
    }
    int ac = 0;
    int dc = 0;
    if (!ParseHexSettingIndex(output, "Current AC", ac) || !ParseHexSettingIndex(output, "Current DC", dc)) {
        return false;
    }
    ac_out = ac;
    dc_out = dc;
    return true;
}

bool WaitForTask(const wchar_t* task_name, int expected_ac, int expected_dc) {
    const std::wstring schtasks = SystemToolPath(L"schtasks.exe");
    const std::wstring query_args = std::wstring(L"/query /tn \"") + task_name + L"\" /fo LIST /v";
    const ULONGLONG deadline = GetTickCount64() + 10000;

    while (GetTickCount64() < deadline) {
        int cur_ac = -1;
        int cur_dc = -1;
        if (QueryCurrentLidAction(cur_ac, cur_dc) && cur_ac == expected_ac && cur_dc == expected_dc) {
            return true;
        }

        std::string query_out;
        if (!RunCapture(schtasks, query_args, query_out)) {
            return false;
        }
        if (query_out.find("Running") == std::string::npos) {
            size_t pos = query_out.find("Last Result:");
            if (pos != std::string::npos) {
                const char* p = query_out.c_str() + pos + std::strlen("Last Result:");
                while (*p == ' ' || *p == '\t') {
                    ++p;
                }
                char* end_ptr = nullptr;
                long code = std::strtol(p, &end_ptr, 10);
                if (end_ptr != p) {
                    return code == 0;
                }
            }
        }
        Sleep(150);
    }

    int cur_ac = -1;
    int cur_dc = -1;
    return QueryCurrentLidAction(cur_ac, cur_dc) && cur_ac == expected_ac && cur_dc == expected_dc;
}

bool TryRunTask(const wchar_t* task_name, int expected_ac, int expected_dc) {
    std::string out;
    const std::wstring args = std::wstring(L"/run /tn \"") + task_name + L"\"";
    if (!RunCapture(SystemToolPath(L"schtasks.exe"), args, out)) {
        return false;
    }
    return WaitForTask(task_name, expected_ac, expected_dc);
}

std::wstring XmlEscape(const std::wstring& in) {
    std::wstring out;
    out.reserve(in.size());
    for (wchar_t ch : in) {
        switch (ch) {
            case L'&': out += L"&amp;"; break;
            case L'<': out += L"&lt;"; break;
            case L'>': out += L"&gt;"; break;
            case L'"': out += L"&quot;"; break;
            case L'\'': out += L"&apos;"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

std::wstring GetCurrentDomainAndUser() {
    wchar_t domain[256] = {};
    DWORD domain_len = 256;
    GetEnvironmentVariableW(L"USERDOMAIN", domain, domain_len);

    wchar_t user[256] = {};
    DWORD user_len = 256;
    GetUserNameW(user, &user_len);

    if (domain[0] != L'\0') {
        return std::wstring(domain) + L"\\" + user;
    }
    return user;
}

std::wstring BuildTaskXml(const wchar_t* description, int ac_value, int dc_value) {
    const std::wstring user = XmlEscape(GetCurrentDomainAndUser());
    const std::wstring powercfg = XmlEscape(SystemToolPath(L"powercfg.exe"));
    const std::wstring ac_str = std::to_wstring(ac_value);
    const std::wstring dc_str = std::to_wstring(dc_value);

    return L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
           L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
           L"  <RegistrationInfo>\r\n"
           L"    <Description>" + std::wstring(description) + L"</Description>\r\n"
           L"    <URI>\\" + std::wstring(kTaskFolder) + L"\\CaffeineBar</URI>\r\n"
           L"  </RegistrationInfo>\r\n"
           L"  <Principals>\r\n"
           L"    <Principal id=\"Author\">\r\n"
           L"      <UserId>" + user + L"</UserId>\r\n"
           L"      <LogonType>InteractiveToken</LogonType>\r\n"
           L"      <RunLevel>HighestAvailable</RunLevel>\r\n"
           L"    </Principal>\r\n"
           L"  </Principals>\r\n"
           L"  <Settings>\r\n"
           L"    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\r\n"
           L"    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\r\n"
           L"    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\r\n"
           L"    <AllowHardTerminate>true</AllowHardTerminate>\r\n"
           L"    <StartWhenAvailable>false</StartWhenAvailable>\r\n"
           L"    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>\r\n"
           L"    <IdleSettings>\r\n"
           L"      <StopOnIdleEnd>false</StopOnIdleEnd>\r\n"
           L"      <RestartOnIdle>false</RestartOnIdle>\r\n"
           L"    </IdleSettings>\r\n"
           L"    <AllowStartOnDemand>true</AllowStartOnDemand>\r\n"
           L"    <Enabled>true</Enabled>\r\n"
           L"    <Hidden>false</Hidden>\r\n"
           L"    <RunOnlyIfIdle>false</RunOnlyIfIdle>\r\n"
           L"    <WakeToRun>false</WakeToRun>\r\n"
           L"    <ExecutionTimeLimit>PT1M</ExecutionTimeLimit>\r\n"
           L"    <Priority>7</Priority>\r\n"
           L"  </Settings>\r\n"
           L"  <Actions Context=\"Author\">\r\n"
           L"    <Exec>\r\n"
           L"      <Command>" + powercfg + L"</Command>\r\n"
           L"      <Arguments>/setacvalueindex SCHEME_CURRENT SUB_BUTTONS LIDACTION " + ac_str + L"</Arguments>\r\n"
           L"    </Exec>\r\n"
           L"    <Exec>\r\n"
           L"      <Command>" + powercfg + L"</Command>\r\n"
           L"      <Arguments>/setdcvalueindex SCHEME_CURRENT SUB_BUTTONS LIDACTION " + dc_str + L"</Arguments>\r\n"
           L"    </Exec>\r\n"
           L"    <Exec>\r\n"
           L"      <Command>" + powercfg + L"</Command>\r\n"
           L"      <Arguments>/setactive SCHEME_CURRENT</Arguments>\r\n"
           L"    </Exec>\r\n"
           L"  </Actions>\r\n"
           L"</Task>\r\n";
}

bool WriteUtf16File(const std::wstring& path, const std::wstring& content) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    const WORD bom = 0xFEFF;
    DWORD written = 0;
    bool ok = WriteFile(file, &bom, sizeof(bom), &written, nullptr) != FALSE;
    if (ok && !content.empty()) {
        ok = WriteFile(
                 file,
                 content.data(),
                 static_cast<DWORD>(content.size() * sizeof(wchar_t)),
                 &written,
                 nullptr) != FALSE;
    }
    CloseHandle(file);
    return ok;
}

bool WriteAnsiFile(const std::wstring& path, const std::wstring& content) {
    int len = WideCharToMultiByte(CP_OEMCP, 0, content.c_str(), static_cast<int>(content.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return false;
    }
    std::string ansi(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_OEMCP, 0, content.c_str(), static_cast<int>(content.size()), ansi.data(), len, nullptr, nullptr);

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    bool ok = WriteFile(file, ansi.data(), static_cast<DWORD>(ansi.size()), &written, nullptr) != FALSE;
    CloseHandle(file);
    return ok;
}

bool RunElevatedScript(const std::wstring& script_path) {
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"runas";
    sei.lpFile = script_path.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei) || !sei.hProcess) {
        return false;
    }

    WaitForSingleObject(sei.hProcess, 30000);
    DWORD exit_code = 1;
    GetExitCodeProcess(sei.hProcess, &exit_code);
    CloseHandle(sei.hProcess);
    return exit_code == 0;
}

std::wstring MakeTempScratchDir() {
    wchar_t temp_root[MAX_PATH] = {};
    DWORD len = GetTempPathW(MAX_PATH, temp_root);
    if (len == 0 || len >= MAX_PATH) {
        return {};
    }
    std::wstring dir = std::wstring(temp_root) + L"CaffeineBar-lid-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                       std::to_wstring(GetTickCount64());
    if (!CreateDirectoryW(dir.c_str(), nullptr)) {
        return {};
    }
    return dir;
}

void DeleteScratchDir(const std::wstring& dir) {
    if (dir.empty()) {
        return;
    }
    DeleteFileW((dir + L"\\disable.xml").c_str());
    DeleteFileW((dir + L"\\restore.xml").c_str());
    DeleteFileW((dir + L"\\install.cmd").c_str());
    DeleteFileW((dir + L"\\apply.cmd").c_str());
    RemoveDirectoryW(dir.c_str());
}

bool InstallTasks(int saved_ac, int saved_dc) {
    const std::wstring dir = MakeTempScratchDir();
    if (dir.empty()) {
        return false;
    }

    const std::wstring disable_xml = dir + L"\\disable.xml";
    const std::wstring restore_xml = dir + L"\\restore.xml";
    const std::wstring script = dir + L"\\install.cmd";
    const std::wstring schtasks = SystemToolPath(L"schtasks.exe");

    bool ok = WriteUtf16File(
                  disable_xml,
                  BuildTaskXml(L"Caffeine Bar: keep the machine awake when the lid closes", kLidActionDoNothing, kLidActionDoNothing)) &&
              WriteUtf16File(
                  restore_xml,
                  BuildTaskXml(L"Caffeine Bar: restore the previous lid close action", saved_ac, saved_dc)) &&
              WriteAnsiFile(
                  script,
                  L"@echo off\r\n\"" + schtasks + L"\" /create /tn \"" + kDisableTask + L"\" /xml \"" + disable_xml +
                      L"\" /f || exit /b 1\r\n\"" + schtasks + L"\" /create /tn \"" + kRestoreTask + L"\" /xml \"" +
                      restore_xml + L"\" /f || exit /b 1\r\nexit /b 0\r\n");

    if (ok) {
        ok = RunElevatedScript(script);
    }
    DeleteScratchDir(dir);
    return ok;
}

bool RunElevatedDirectly(int ac_value, int dc_value) {
    const std::wstring dir = MakeTempScratchDir();
    if (dir.empty()) {
        return false;
    }

    const std::wstring script = dir + L"\\apply.cmd";
    const std::wstring powercfg = SystemToolPath(L"powercfg.exe");
    const std::wstring body =
        L"@echo off\r\n\"" + powercfg + L"\" /setacvalueindex SCHEME_CURRENT SUB_BUTTONS LIDACTION " +
        std::to_wstring(ac_value) + L" || exit /b 1\r\n\"" + powercfg +
        L"\" /setdcvalueindex SCHEME_CURRENT SUB_BUTTONS LIDACTION " + std::to_wstring(dc_value) +
        L" || exit /b 1\r\n\"" + powercfg + L"\" /setactive SCHEME_CURRENT || exit /b 1\r\nexit /b 0\r\n";

    bool ok = WriteAnsiFile(script, body) && RunElevatedScript(script);
    DeleteScratchDir(dir);
    return ok;
}

bool RunPrivileged(const wchar_t* task_name, int target_ac, int target_dc, int saved_ac, int saved_dc) {
    if (TryRunTask(task_name, target_ac, target_dc)) {
        return true;
    }
    if (InstallTasks(saved_ac, saved_dc) && TryRunTask(task_name, target_ac, target_dc)) {
        return true;
    }
    return RunElevatedDirectly(target_ac, target_dc);
}

} // namespace

namespace LidSleep {

bool SetDisabled(bool disable, AppSettings& settings) {
    if (disable) {
        if (!settings.has_saved_lid) {
            int ac = 1;
            int dc = 1;
            if (QueryCurrentLidAction(ac, dc)) {
                settings.saved_lid_ac = ac;
                settings.saved_lid_dc = dc;
                settings.has_saved_lid = true;
                Settings::Save(settings);
            }
        }
        return RunPrivileged(
            kDisableTask,
            kLidActionDoNothing,
            kLidActionDoNothing,
            settings.saved_lid_ac,
            settings.saved_lid_dc);
    }

    const int restore_ac = settings.has_saved_lid ? settings.saved_lid_ac : 1;
    const int restore_dc = settings.has_saved_lid ? settings.saved_lid_dc : 1;
    return RunPrivileged(kRestoreTask, restore_ac, restore_dc, restore_ac, restore_dc);
}

} // namespace LidSleep
