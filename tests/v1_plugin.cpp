// A plugin as released plugins are written (the Chinese translation's
// zhcn.dll does the same): it only starts when api_version is exactly 1, and
// uses version 1 fields only. mods_test.exe loads it through the real loader.
#include <windows.h>

#include "sudekifix_api.h"

extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api) {
    if (!api || api->api_version != 1 || api->struct_size < offsetof(SudekiFixApi, hook_import) + sizeof(void*)) return FALSE;
    api->log("v1 plugin: started, setting %d", api->get_int(api, "Value", -1));
    return TRUE;
}
