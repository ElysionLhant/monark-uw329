#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dinput.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <string>
#include <vector>

static void Log(const wchar_t* fmt, ...) {
    wchar_t line[1024];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(line, _countof(line), fmt, args);
    va_end(args);
    line[_countof(line) - 1] = 0;
    CreateDirectoryW(L"output", nullptr);
    HANDLE file = CreateFileW(L"output\\highspeed-directinput.log", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        SetFilePointer(file, 0, nullptr, FILE_END);
        char utf8[2048];
        int len = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), nullptr, nullptr);
        if (len > 0) {
            DWORD written;
            WriteFile(file, utf8, len - 1, &written, nullptr);
            WriteFile(file, "\r\n", 2, &written, nullptr);
        }
        CloseHandle(file);
    }
    wprintf(L"%s\n", line);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        fwprintf(stderr, L"Usage: HighspeedDI.exe <pid> <cave_hex> [config_path] [--probe]\n");
        return 2;
    }
    bool probe = argc > 3 && wcscmp(argv[3], L"--probe") == 0;
    DWORD pid = wcstoul(argv[1], nullptr, 0);
    uintptr_t factor = wcstoull(argv[2], nullptr, 0) + 0x41;
    const wchar_t* config = argc > 3 && !probe ? argv[3] : L"MonarkUW32.ini";
    HANDLE process = probe ? nullptr : OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_QUERY_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!probe && process == nullptr) {
        DWORD error = GetLastError();
        Log(L"OpenProcess failed for PID %lu: %lu", pid, error);
        fwprintf(stderr, L"OpenProcess failed: %lu\n", error);
        return 3;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    LPDIRECTINPUT8 input = nullptr;
    HRESULT hr = DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(&input), nullptr);
    if (FAILED(hr)) {
        Log(L"DirectInput8Create failed: 0x%08X", hr);
        fwprintf(stderr, L"DirectInput8Create failed: 0x%08X\n", hr);
        if (process) CloseHandle(process);
        CoUninitialize();
        return 4;
    }

    struct Devices {
        std::vector<LPDIRECTINPUTDEVICE8> list;
        std::vector<std::string> names;
        LPDIRECTINPUT8 input;
    } ctx;
    ctx.input = input;
    auto callback = [](const DIDEVICEINSTANCE* instance, void* user) -> BOOL {
        auto* ctx = static_cast<Devices*>(user);
        LPDIRECTINPUTDEVICE8 device = nullptr;
        if (SUCCEEDED(ctx->input->CreateDevice(instance->guidInstance, &device, nullptr)) && device != nullptr) {
            if (SUCCEEDED(device->SetDataFormat(&c_dfDIJoystick)) && SUCCEEDED(device->SetCooperativeLevel(nullptr, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND))) {
                device->Acquire();
                ctx->list.push_back(device);
                ctx->names.push_back(instance->tszInstanceName);
                Log(L"Controller: %hs", instance->tszInstanceName);
            } else {
                device->Release();
            }
        }
        return DIENUM_CONTINUE;
    };
    for (int attempt = 0; ctx.list.empty(); ++attempt) {
        input->EnumDevices(DI8DEVCLASS_GAMECTRL, callback, &ctx, DIEDFL_ATTACHEDONLY);
        if (!ctx.list.empty()) {
            break;
        }
        if (!probe && WaitForSingleObject(process, 0) == WAIT_OBJECT_0) {
            Log(L"MONARK_EXITED_BEFORE_CONTROLLER_READY");
            input->Release();
            CloseHandle(process);
            CoUninitialize();
            return 0;
        }
        if (attempt == 0) {
            Log(L"Waiting for a DirectInput controller; retrying while MONARK is running.");
        }
        if (!probe && attempt >= 59) {
            Log(L"Reinitializing DirectInput after 30 seconds without a controller.");
            input->Release();
            CoUninitialize();
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            input = nullptr;
            hr = DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(&input), nullptr);
            if (FAILED(hr)) {
                Log(L"DirectInput reinitialization failed: 0x%08X", hr);
                if (process) CloseHandle(process);
                CoUninitialize();
                return 4;
            }
            ctx = Devices{};
            ctx.input = input;
            attempt = -1;
        }
        if (probe && attempt >= 59) {
            Log(L"No DirectInput controller appeared within 30 seconds.");
            fwprintf(stderr, L"No DirectInput controllers found.\n");
            input->Release();
            CoUninitialize();
            return 5;
        }
        Sleep(500);
    }

    float scale = 0.5f;
    HANDLE configFile = CreateFileW(config, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (configFile != INVALID_HANDLE_VALUE) {
        char buffer[64] = {};
        DWORD read = 0;
        if (ReadFile(configFile, buffer, sizeof(buffer) - 1, &read, nullptr)) {
            float value = 0.0f;
            if (sscanf(buffer, "MovementScale=%f", &value) == 1 && (value == 0.5f || value == 1.0f)) scale = value;
        }
        CloseHandle(configFile);
    }

    auto writeScale = [&](float value) {
        if (!probe) {
            DWORD oldProtect = 0;
            if (!VirtualProtectEx(process, reinterpret_cast<void*>(factor), sizeof(float), PAGE_EXECUTE_READWRITE, &oldProtect)) {
                Log(L"VirtualProtectEx failed: %lu", GetLastError());
                return;
            }
            SIZE_T written = 0;
            BOOL ok = WriteProcessMemory(process, reinterpret_cast<void*>(factor), &value, sizeof(value), &written);
            VirtualProtectEx(process, reinterpret_cast<void*>(factor), sizeof(float), oldProtect, &oldProtect);
            if (!ok || written != sizeof(value)) {
                Log(L"WriteProcessMemory failed: %lu", GetLastError());
                return;
            }
            float actual = 0.0f;
            SIZE_T read = 0;
            ReadProcessMemory(process, reinterpret_cast<void*>(factor), &actual, sizeof(actual), &read);
            if (actual != value) {
                Log(L"Scale verification failed");
                return;
            }
            HANDLE file = CreateFileW(config, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file != INVALID_HANDLE_VALUE) {
                char text[64];
                int len = sprintf_s(text, "MovementScale=%.1f\n", value);
                DWORD writtenFile = 0;
                WriteFile(file, text, len, &writtenFile, nullptr);
                CloseHandle(file);
            }
        }
        Log(value == 1.0f ? L"HIGHSPEED_2X" : L"NORMAL_1X");
    };
    writeScale(scale);

    bool previous = false;
    while (true) {
        if (!probe && WaitForSingleObject(process, 0) == WAIT_OBJECT_0) {
            Log(L"MONARK_EXITED_CONTROLLER_STOPPED");
            break;
        }
        bool chord = false;
        for (auto* device : ctx.list) {
            DIJOYSTATE state = {};
            if (SUCCEEDED(device->GetDeviceState(sizeof(state), &state))) {
                if ((state.rgbButtons[4] & 0x80) && (state.rgbButtons[5] & 0x80)) chord = true;
            }
        }
        if (chord && !previous) {
            scale = scale < 0.75f ? 1.0f : 0.5f;
            writeScale(scale);
        }
        previous = chord;
        Sleep(50);
    }

    for (auto* device : ctx.list) {
        device->Unacquire();
        device->Release();
    }
    input->Release();
    if (process) CloseHandle(process);
    CoUninitialize();
    return 0;
}
