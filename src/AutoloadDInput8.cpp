#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dinput.h>
#include <stdarg.h>
#include <stdio.h>
#include <string>
#include <vector>

static HMODULE g_module = nullptr;
static HMODULE g_real_dinput = nullptr;
static INIT_ONCE g_real_once = INIT_ONCE_STATIC_INIT;
using DirectInput8CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
static DirectInput8CreateFn g_real_create = nullptr;

static void Log(const wchar_t* fmt, ...) {
    wchar_t line[1024];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(line, _countof(line), fmt, args);
    va_end(args);
    line[_countof(line) - 1] = 0;
    OutputDebugStringW(line);
    OutputDebugStringW(L"\n");

    wchar_t temp[MAX_PATH];
    DWORD length = GetTempPathW(_countof(temp), temp);
    if (length == 0 || length >= _countof(temp)) {
        return;
    }
    std::wstring path = std::wstring(temp, length) + L"MonarkUW32-autoload.log";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    SetFilePointer(file, 0, nullptr, FILE_END);
    char utf8[2048];
    int count = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), nullptr, nullptr);
    if (count > 0) {
        DWORD written;
        WriteFile(file, utf8, count - 1, &written, nullptr);
        WriteFile(file, "\r\n", 2, &written, nullptr);
    }
    CloseHandle(file);
}

static std::wstring ModuleDirectory(HMODULE module) {
    wchar_t path[MAX_PATH];
    DWORD length = GetModuleFileNameW(module, path, _countof(path));
    if (length == 0 || length >= _countof(path)) {
        return L"";
    }
    std::wstring value(path, length);
    size_t slash = value.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : value.substr(0, slash + 1);
}

static bool IsMonarkProcess() {
    wchar_t path[MAX_PATH];
    DWORD length = GetModuleFileNameW(nullptr, path, _countof(path));
    if (length == 0 || length >= _countof(path)) {
        return false;
    }
    std::wstring value(path, length);
    size_t slash = value.find_last_of(L"\\/");
    const wchar_t* name = slash == std::wstring::npos ? value.c_str() : value.c_str() + slash + 1;
    return _wcsicmp(name, L"MONARK.exe") == 0;
}

static BOOL CALLBACK LoadRealDInput(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t system_directory[MAX_PATH];
    UINT length = GetSystemDirectoryW(system_directory, _countof(system_directory));
    if (length == 0 || length >= _countof(system_directory)) {
        Log(L"GetSystemDirectoryW failed: %lu", GetLastError());
        return FALSE;
    }
    std::wstring path = std::wstring(system_directory, length) + L"\\dinput8.dll";
    HMODULE module = LoadLibraryW(path.c_str());
    if (module == nullptr) {
        Log(L"Failed to load system dinput8.dll: %lu", GetLastError());
        return FALSE;
    }
    DirectInput8CreateFn create = reinterpret_cast<DirectInput8CreateFn>(
        GetProcAddress(module, "DirectInput8Create"));
    if (create == nullptr) {
        Log(L"System DirectInput8Create was not found: %lu", GetLastError());
        FreeLibrary(module);
        return FALSE;
    }
    g_real_dinput = module;
    g_real_create = create;
    return TRUE;
}

extern "C" HRESULT WINAPI DirectInput8Create(
    HINSTANCE instance, DWORD version, REFIID iid, LPVOID* output, LPUNKNOWN outer) {
    if (!InitOnceExecuteOnce(&g_real_once, LoadRealDInput, nullptr, nullptr) || g_real_create == nullptr) {
        Log(L"DirectInput8Create forwarding is unavailable.");
        return E_FAIL;
    }
    return g_real_create(instance, version, iid, output, outer);
}

struct WindowSearch {
    DWORD pid;
    HWND window;
};

static BOOL CALLBACK FindGameWindow(HWND window, LPARAM parameter) {
    auto* search = reinterpret_cast<WindowSearch*>(parameter);
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) != nullptr || GetWindowTextLengthW(window) == 0) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == search->pid) {
        search->window = window;
        return FALSE;
    }
    return TRUE;
}

static DWORD WINAPI Autoload(void*) {
    if (!IsMonarkProcess()) {
        return 0;
    }
    const DWORD pid = GetCurrentProcessId();
    Log(L"Autoloader loaded in MONARK PID %lu.", pid);

    WindowSearch search{pid, nullptr};
    for (int attempt = 0; attempt < 1200 && search.window == nullptr; ++attempt) {
        EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&search));
        if (search.window == nullptr) {
            Sleep(100);
        }
    }
    if (search.window == nullptr) {
        Log(L"No visible MONARK window appeared within 120 seconds; nothing was applied.");
        return 0;
    }

    Sleep(1500);
    std::wstring game_directory = ModuleDirectory(g_module);
    std::wstring tool_directory = game_directory + L"MonarkUW32";
    std::wstring script = tool_directory + L"\\scripts\\Apply-MonarkUW32.ps1";
    if (GetFileAttributesW(script.c_str()) == INVALID_FILE_ATTRIBUTES) {
        Log(L"Apply script not found: %s", script.c_str());
        return 0;
    }

    wchar_t system_directory[MAX_PATH];
    UINT length = GetSystemDirectoryW(system_directory, _countof(system_directory));
    if (length == 0 || length >= _countof(system_directory)) {
        Log(L"GetSystemDirectoryW failed: %lu", GetLastError());
        return 0;
    }
    std::wstring shell = std::wstring(system_directory, length) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    std::wstring command = L"\"" + shell + L"\" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + script + L"\"";
    std::vector<wchar_t> mutable_command(command.begin(), command.end());
    mutable_command.push_back(0);

    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(shell.c_str(), mutable_command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr, tool_directory.c_str(),
                        &startup, &process)) {
        Log(L"Failed to start Apply-MonarkUW32.ps1: %lu", GetLastError());
        return 0;
    }
    Log(L"Started Apply-MonarkUW32.ps1 for PID %lu.", pid);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    Log(L"Apply-MonarkUW32.ps1 exited with code %lu.", exit_code);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, Autoload, nullptr, 0, nullptr);
        if (thread != nullptr) {
            CloseHandle(thread);
        } else {
            Log(L"Failed to create autoload thread: %lu", GetLastError());
        }
    }
    return TRUE;
}
