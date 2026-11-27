#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <string>

#include "hooks.inc"

static wchar_t g_log_path[MAX_PATH];
static volatile bool g_stop = false;

static void Log(const wchar_t* fmt, ...) {
    wchar_t line[1024];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(line, _countof(line), fmt, args);
    va_end(args);
    line[_countof(line) - 1] = 0;
    OutputDebugStringW(line);
    OutputDebugStringW(L"\n");
    HANDLE file = CreateFileW(g_log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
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
}

static void InitLog() {
    wchar_t temp[MAX_PATH];
    DWORD len = GetTempPathW(_countof(temp), temp);
    if (len == 0 || len >= _countof(temp)) {
        wcscpy_s(g_log_path, L"MonarkUW32.log");
    } else {
        _snwprintf_s(g_log_path, _countof(g_log_path), _TRUNCATE, L"%sMonarkUW32.log", temp);
    }
}

static bool CheckBytes(uintptr_t address, const void* expected, size_t size) {
    return memcmp(reinterpret_cast<const void*>(address), expected, size) == 0;
}

static bool WriteBytes(uintptr_t address, const void* source, size_t size) {
    DWORD old_protect = 0;
    if (!VirtualProtect(reinterpret_cast<LPVOID>(address), size, PAGE_EXECUTE_READWRITE, &old_protect)) {
        Log(L"VirtualProtect failed at %p: %lu", reinterpret_cast<void*>(address), GetLastError());
        return false;
    }
    memcpy(reinterpret_cast<void*>(address), source, size);
    VirtualProtect(reinterpret_cast<LPVOID>(address), size, old_protect, &old_protect);
    return true;
}

static void WriteU32(uintptr_t address, int32_t value) {
    memcpy(reinterpret_cast<void*>(address), &value, sizeof(value));
}

static int32_t Rel32(uintptr_t source, uintptr_t target) {
    int64_t delta = static_cast<int64_t>(target) - static_cast<int64_t>(source + 5);
    if (delta < INT32_MIN || delta > INT32_MAX) {
        return 0;
    }
    return static_cast<int32_t>(delta);
}

static std::vector<BYTE> Bytes(std::initializer_list<BYTE> values) {
    return std::vector<BYTE>(values);
}

static std::vector<BYTE> Nops(size_t count) {
    return std::vector<BYTE>(count, 0x90);
}

static std::vector<BYTE> Jmp(uintptr_t source, uintptr_t target) {
    std::vector<BYTE> result = {0xE9, 0, 0, 0, 0};
    WriteU32(reinterpret_cast<uintptr_t>(result.data() + 1), Rel32(source, target));
    return result;
}

static std::vector<BYTE> Rip(uintptr_t source, uintptr_t target, std::initializer_list<BYTE> prefix) {
    std::vector<BYTE> result(prefix);
    int32_t displacement = static_cast<int32_t>(target - (source + 8));
    const BYTE* p = reinterpret_cast<const BYTE*>(&displacement);
    result.insert(result.end(), p, p + 4);
    return result;
}

struct Patch {
    uintptr_t address;
    std::vector<BYTE> before;
    std::vector<BYTE> after;
};

static uintptr_t AllocateCave(uintptr_t base) {
    for (uintptr_t address = base + 0x1000000; address < base + 0x70000000; address += 0x1000000) {
        void* memory = VirtualAlloc(reinterpret_cast<LPVOID>(address), 0x1000,
                                    MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        if (memory != nullptr) {
            return reinterpret_cast<uintptr_t>(memory);
        }
    }
    return 0;
}

static bool FindUnwind(uintptr_t base, uint32_t target_rva, uint32_t* unwind_rva) {
    const BYTE* dos = reinterpret_cast<const BYTE*>(base);
    uint32_t pe = *reinterpret_cast<const uint32_t*>(dos + 0x3C);
    const BYTE* coff = dos + pe + 4;
    uint16_t optional_size = *reinterpret_cast<const uint16_t*>(coff + 16);
    (void)optional_size;
    const BYTE* optional = coff + 20;
    uint32_t exception_rva = *reinterpret_cast<const uint32_t*>(optional + 112 + 3 * 8);
    uint32_t exception_size = *reinterpret_cast<const uint32_t*>(optional + 112 + 3 * 8 + 4);
    const BYTE* table = dos + exception_rva;
    for (uint32_t i = 0; i + 12 <= exception_size; i += 12) {
        uint32_t begin = *reinterpret_cast<const uint32_t*>(table + i);
        uint32_t end = *reinterpret_cast<const uint32_t*>(table + i + 4);
        uint32_t unwind = *reinterpret_cast<const uint32_t*>(table + i + 8);
        if (begin <= target_rva && target_rva < end) {
            *unwind_rva = unwind;
            return true;
        }
    }
    return false;
}

static DWORD WINAPI ApplyPatch(void*) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"MONARK.exe"));
    if (base == 0) {
        Log(L"MONARK.exe is not present in this process; no patch applied.");
        return 0;
    }

    std::vector<Patch> patches;
    auto add = [&](uint32_t rva, std::vector<BYTE> before, std::vector<BYTE> after) {
        patches.push_back({base + rva, std::move(before), std::move(after)});
    };

    add(0x2CF452, Bytes({0x39, 0x8e, 0xe3, 0x3f}), Bytes({0x39, 0x8e, 0x63, 0x40}));
    add(0x2A4619, Bytes({0xe8, 0x22, 0xd0, 0x00, 0x00}), Bytes({0x4c, 0x89, 0x01, 0x90, 0x90}));
    add(0x2A467F, Bytes({0xf3, 0x41, 0x0f, 0x59, 0xf0}), Nops(5));
    add(0x2A46A6, Bytes({0xf3, 0x41, 0x0f, 0x59, 0xc9}), Nops(5));
    add(0x143F11, Bytes({0x48, 0xc1, 0xfa, 0x05}), Bytes({0x48, 0xc1, 0xfa, 0x06}));
    add(0x17A431, Bytes({0xf3, 0x0f, 0x58, 0x05, 0x9f, 0x1d, 0x4e, 0x00}), Rip(base + 0x17A431, base + 0x8B3024, {0xf3, 0x0f, 0x58, 0x05}));
    add(0x24B3BC, Bytes({0xf3, 0x0f, 0x10, 0x05, 0x14, 0x0e, 0x41, 0x00}), Rip(base + 0x24B3BC, base + 0x8B3024, {0xf3, 0x0f, 0x10, 0x05}));
    add(0x062D80, Bytes({0xf3, 0x0f, 0x59, 0x35, 0x74, 0xb5, 0x5c, 0x00}), Rip(base + 0x062D80, base + 0x62E300, {0xf3, 0x0f, 0x59, 0x35}));
    add(0x2350C2, Bytes({0xf3, 0x0f, 0x59, 0x05, 0x32, 0x92, 0x3f, 0x00}), Rip(base + 0x2350C2, base + 0x62E300, {0xf3, 0x0f, 0x59, 0x05}));
    add(0x2F90AC, Bytes({0xf3, 0x0f, 0x59, 0x0d, 0x24, 0x31, 0x36, 0x00}), Rip(base + 0x2F90AC, base + 0x8B3024, {0xf3, 0x0f, 0x59, 0x0d}));
    add(0x2E4D06, Bytes({0xc7, 0x05, 0xd0, 0xeb, 0xee, 0x00, 0x1e, 0x00, 0x00, 0x00}), Bytes({0xc7, 0x05, 0xd0, 0xeb, 0xee, 0x00, 0x3c, 0x00, 0x00, 0x00}));
    add(0x3C7757, Bytes({0xf3, 0x0f, 0x5f, 0x0d, 0x45, 0xd3, 0x23, 0x00}), Rip(base + 0x3C7757, base + 0x62E300, {0xf3, 0x0f, 0x10, 0x0d}));
    add(0x3C776D, Bytes({0xf3, 0x0f, 0x5f, 0x15, 0x2f, 0xd3, 0x23, 0x00}), Rip(base + 0x3C776D, base + 0x62E300, {0xf3, 0x0f, 0x10, 0x15}));
    add(0x2CD0F2, Bytes({0x0f, 0x11, 0x4b, 0x30, 0x48, 0x85, 0xf6}), Nops(2));
    add(0x2CB690, Bytes({0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08}), Nops(2));
    add(0x2F8751, Bytes({0xf3, 0x0f, 0x5e, 0xae, 0x50, 0x05, 0x00, 0x00}), Nops(3));
    add(0x2E4D22, Bytes({0xf3, 0x0f, 0x10, 0x05, 0xda, 0x86, 0x34, 0x00}), Nops(8));
    add(0x36D15C, Bytes({0xf2, 0x0f, 0x10, 0x3d, 0xd4, 0x17, 0x36, 0x00}), Nops(8));

    uintptr_t cave = AllocateCave(base);
    if (cave == 0) {
        Log(L"Failed to allocate a nearby code cave.");
        return 0;
    }

    memcpy(reinterpret_cast<void*>(cave), kUiHook, sizeof(kUiHook));
    memcpy(reinterpret_cast<void*>(cave + 0x99), kRectHook, sizeof(kRectHook));
    memcpy(reinterpret_cast<void*>(cave + 0x1E0), kChainHook, sizeof(kChainHook));
    WriteU32(cave + sizeof(kUiHook) - 4, Rel32(cave + sizeof(kUiHook) - 5, base + 0x2CD0F9));
    WriteU32(cave + 0x99 + sizeof(kRectHook) - 4, Rel32(cave + 0x99 + sizeof(kRectHook) - 5, base + 0x2CB697));
    WriteU32(cave + 0x1E0 + sizeof(kChainHook) - 4, Rel32(cave + 0x1E0 + sizeof(kChainHook) - 5, base + 0x2F8759));
    const unsigned char leaf_info[4] = {0x01, 0x00, 0x00, 0x00};
    memcpy(reinterpret_cast<void*>(cave + 0x1C0), leaf_info, sizeof(leaf_info));
    const float four = 4.0f;
    const double one_120 = 1.0 / 120.0;
    memcpy(reinterpret_cast<void*>(cave + 0x1D0), &four, sizeof(four));
    memcpy(reinterpret_cast<void*>(cave + 0x1D8), &one_120, sizeof(one_120));

    patches[13].after = Jmp(base + 0x2CD0F2, cave);
    patches[13].after.insert(patches[13].after.end(), {0x90, 0x90});
    patches[14].after = Jmp(base + 0x2CB690, cave + 0x99);
    patches[14].after.insert(patches[14].after.end(), {0x90, 0x90});
    patches[15].after = Jmp(base + 0x2F8751, cave + 0x1E0);
    patches[15].after.insert(patches[15].after.end(), {0x90, 0x90, 0x90});
    patches[16].after = Rip(base + 0x2E4D22, cave + 0x1D0, {0xf3, 0x0f, 0x10, 0x05});
    patches[17].after = Rip(base + 0x36D15C, cave + 0x1D8, {0xf2, 0x0f, 0x10, 0x3d});

    for (const Patch& patch : patches) {
        if (patch.before.size() != patch.after.size() || !CheckBytes(patch.address, patch.before.data(), patch.before.size())) {
            Log(L"Build check failed at %p; no patch was applied.", reinterpret_cast<void*>(patch.address));
            VirtualFree(reinterpret_cast<LPVOID>(cave), 0, MEM_RELEASE);
            return 0;
        }
    }

    uint32_t ui_unwind = 0;
    uint32_t chain_unwind = 0;
    if (!FindUnwind(base, 0x2CCE30, &ui_unwind) || !FindUnwind(base, 0x2F8751, &chain_unwind)) {
        Log(L"Failed to locate original unwind records.");
        VirtualFree(reinterpret_cast<LPVOID>(cave), 0, MEM_RELEASE);
        return 0;
    }
    auto rva = [&](uintptr_t address) { return static_cast<DWORD>(address - base); };
    RUNTIME_FUNCTION entries[3] = {};
    entries[0].BeginAddress = rva(cave);
    entries[0].EndAddress = rva(cave + 0x99);
    entries[0].UnwindInfoAddress = ui_unwind;
    entries[1].BeginAddress = rva(cave + 0x99);
    entries[1].EndAddress = rva(cave + 0x1AB);
    entries[1].UnwindInfoAddress = rva(cave + 0x1C0);
    entries[2].BeginAddress = rva(cave + 0x1E0);
    entries[2].EndAddress = rva(cave + 0x1E0 + sizeof(kChainHook));
    entries[2].UnwindInfoAddress = chain_unwind;
    if (!RtlAddFunctionTable(entries, 3, base)) {
        Log(L"RtlAddFunctionTable failed; no patch was applied.");
        VirtualFree(reinterpret_cast<LPVOID>(cave), 0, MEM_RELEASE);
        return 0;
    }

    for (const Patch& patch : patches) {
        if (!WriteBytes(patch.address, patch.after.data(), patch.after.size())) {
            Log(L"Failed to write a patch at %p.", reinterpret_cast<void*>(patch.address));
            return 0;
        }
    }

    const float aspect = 32.0f / 9.0f;
    const float fps120 = 120.0f;
    auto maintain_aspect = [&]() {
        uintptr_t manager = base + 0xB00B10;
        uintptr_t active = *reinterpret_cast<uintptr_t*>(manager + 0x08);
        if (active != 0) {
            uintptr_t data = *reinterpret_cast<uintptr_t*>(active + 0x18);
            if (data != 0 && !CheckBytes(data + 0x170, &aspect, sizeof(aspect))) {
                WriteBytes(data + 0x170, &aspect, sizeof(aspect));
                const unsigned char dirty = 1;
                WriteBytes(active + 0x14, &dirty, sizeof(dirty));
            }
        }
        uintptr_t global_aspect = base + 0x11D3510 + 0x170;
        if (!CheckBytes(global_aspect, &aspect, sizeof(aspect))) {
            WriteBytes(global_aspect, &aspect, sizeof(aspect));
        }
    };
    maintain_aspect();
    uintptr_t tick = *reinterpret_cast<uintptr_t*>(base + 0x11DDA90);
    if (tick != 0) {
        WriteBytes(tick + 0x16C, &fps120, sizeof(fps120));
        uintptr_t clock = *reinterpret_cast<uintptr_t*>(tick + 0x80);
        if (clock != 0) {
            WriteBytes(clock + 0xC8, &fps120, sizeof(fps120));
        }
    }

    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    Log(L"MONARK UW32 + 120 FPS compensated patch applied at %p; aspect maintenance every 250 ms.", reinterpret_cast<void*>(base));
    while (!g_stop) {
        Sleep(250);
        maintain_aspect();
    }
    return 1;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_stop = false;
        InitLog();
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, ApplyPatch, nullptr, 0, nullptr);
        if (thread != nullptr) {
            CloseHandle(thread);
        } else {
            Log(L"CreateThread failed: %lu", GetLastError());
        }
    }
    else if (reason == DLL_PROCESS_DETACH) {
        g_stop = true;
    }
    return TRUE;
}
