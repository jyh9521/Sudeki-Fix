// Offline check: the proxy loads in a non-Sudeki process, stays passive and
// forwards DirectInput8Create to the system dinput8.dll.
//   build\host.exe build\dinput8.dll
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <unknwn.h>

#include <cstdio>

static const GUID kIID_IDirectInput8A = {0xBF798030, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    HMODULE m = LoadLibraryA(argv[1]);
    if (!m) {
        printf("FAIL load %lu\n", GetLastError());
        return 1;
    }
    using Fn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    auto create = reinterpret_cast<Fn>(GetProcAddress(m, "DirectInput8Create"));
    if (!create) {
        printf("FAIL export\n");
        return 1;
    }
    void* di = nullptr;
    HRESULT hr = create(GetModuleHandleA(nullptr), 0x0800, kIID_IDirectInput8A, &di, nullptr);
    if (FAILED(hr) || !di) {
        printf("FAIL DirectInput8Create %08lX\n", static_cast<unsigned long>(hr));
        return 1;
    }
    reinterpret_cast<IUnknown*>(di)->Release();
    printf("PASS proxy forwards DirectInput8Create\n");
    return 0;
}
