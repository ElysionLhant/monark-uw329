#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string>
#include <chrono>
#include <thread>

static std::wstring DefaultDllPath() {
    wchar_t path[MAX_PATH];
    DWORD length = GetModuleFileNameW(nullptr, path, _countof(path));
    if (length == 0 || length >= _countof(path)) {
        return L"MonarkUW32.dll";
    }
    std::wstring value(path);
    size_t slash = value.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return L"MonarkUW32.dll";
    }
    return value.substr(0, slash + 1) + L"MonarkUW32.dll";
}

static DWORD FindMonark() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return 0;
    }
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    DWORD result = 0;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, L"MONARK.exe") == 0) {
                result = entry.th32ProcessID;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}

int wmain(int argc, wchar_t** argv) {
    std::wstring dll_path = argc > 1 ? argv[1] : DefaultDllPath();
    if (GetFileAttributesW(dll_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        fwprintf(stderr, L"DLL not found: %s\n", dll_path.c_str());
        return 2;
    }

    DWORD pid = 0;
    for (int attempt = 0; attempt < 600 && pid == 0; ++attempt) {
        pid = FindMonark();
        if (pid == 0) {
            if (attempt == 0) {
                wprintf(L"Waiting for MONARK.exe (up to 60 seconds)...\n");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    if (pid == 0) {
        fwprintf(stderr, L"MONARK.exe was not found.\n");
        return 3;
    }

    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                 PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE,
                                 FALSE, pid);
    if (process == nullptr) {
        fwprintf(stderr, L"OpenProcess failed: %lu\n", GetLastError());
        return 4;
    }

    size_t bytes = (dll_path.size() + 1) * sizeof(wchar_t);
    LPVOID remote = VirtualAllocEx(process, nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (remote == nullptr) {
        fwprintf(stderr, L"VirtualAllocEx failed: %lu\n", GetLastError());
        CloseHandle(process);
        return 5;
    }
    if (!WriteProcessMemory(process, remote, dll_path.c_str(), bytes, nullptr)) {
        fwprintf(stderr, L"WriteProcessMemory failed: %lu\n", GetLastError());
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        CloseHandle(process);
        return 6;
    }

    LPTHREAD_START_ROUTINE load_library = reinterpret_cast<LPTHREAD_START_ROUTINE>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
    HANDLE thread = CreateRemoteThread(process, nullptr, 0, load_library, remote, 0, nullptr);
    if (thread == nullptr) {
        fwprintf(stderr, L"CreateRemoteThread failed: %lu\n", GetLastError());
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        CloseHandle(process);
        return 7;
    }

    wprintf(L"Loading %s into PID %lu...\n", dll_path.c_str(), pid);
    WaitForSingleObject(thread, 60000);
    DWORD exit_code = 0;
    GetExitCodeThread(thread, &exit_code);
    CloseHandle(thread);
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    CloseHandle(process);
    wprintf(L"LoadLibrary returned %lu. Check %%TEMP%%\\MonarkUW32.log for patch status.\n", exit_code);
    return exit_code == 0 ? 8 : 0;
}
