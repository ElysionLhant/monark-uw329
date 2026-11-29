#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dinput.h>
#include <stdio.h>

using DirectInput8CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        fwprintf(stderr, L"Usage: AutoloadTest.exe <proxy-dll-path>\n");
        return 2;
    }
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com)) {
        fwprintf(stderr, L"CoInitializeEx failed: 0x%08lX\n", com);
        return 3;
    }
    HMODULE module = LoadLibraryW(argv[1]);
    if (module == nullptr) {
        fwprintf(stderr, L"LoadLibrary failed: %lu\n", GetLastError());
        CoUninitialize();
        return 4;
    }
    DirectInput8CreateFn create = reinterpret_cast<DirectInput8CreateFn>(
        GetProcAddress(module, "DirectInput8Create"));
    if (create == nullptr) {
        fwprintf(stderr, L"DirectInput8Create export not found: %lu\n", GetLastError());
        FreeLibrary(module);
        CoUninitialize();
        return 5;
    }
    IDirectInput8W* input = nullptr;
    HRESULT result = create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                            reinterpret_cast<LPVOID*>(&input), nullptr);
    wprintf(L"DirectInput8Create returned 0x%08lX; interface=%p\n", result, input);
    if (input != nullptr) {
        input->Release();
    }
    FreeLibrary(module);
    CoUninitialize();
    return SUCCEEDED(result) && input != nullptr ? 0 : 6;
}
