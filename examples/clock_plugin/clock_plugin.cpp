// 示例插件：在画面上显示时钟 / Sample plugin: a clock on the screen.
//
// 演示第 2 版插件接口：设置页选项、按键回调、屏幕文字、特征扫描。
// Shows the version 2 plugin API: options on the settings page, a key
// callback, screen text and pattern scanning.
//
// 构建 / Build (x86 Developer Command Prompt):
//   cl /nologo /LD /O2 /MT /utf-8 /I ..\..\include clock_plugin.cpp /Fe:clock_plugin.dll user32.lib
// 安装 / Install: SudekiFix\mods\Clock\clock_plugin.dll and mod.ini:
//   [Mod]
//   Plugin=clock_plugin.dll
//   [Settings]
//   Show=1
//   Size=1
#include <windows.h>

#include <cstdio>

#include "sudekifix_api.h"

namespace {

const SudekiFixApi* g_api;
int g_show = 1;
int g_size = 1;

void __cdecl OnFrame(IDirect3DDevice9* device, void*) {
    wchar_t text[16] = L"";
    if (g_show) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        swprintf_s(text, L"%02u:%02u", t.wHour, t.wMinute);
    }
    SudekiFixTextStyle style = {sizeof(style)};
    style.size = g_size == 0 ? 1.0f / 40 : g_size == 1 ? 1.0f / 30 : 1.0f / 22;
    style.top = 0.02f;
    style.width = 0.9f;
    style.alpha = 220;
    g_api->draw_text(g_api, 0, device, text, &style);  // 空文字释放 / an empty text frees it
}

// F11 开关时钟并记住 / F11 shows or hides the clock and remembers it.
void __cdecl OnKey(int key, int down, void*) {
    if (key != VK_F11 || !down) return;
    g_show = !g_show;
    g_api->set_int(g_api, "Show", g_show);
}

void __cdecl OnShowChanged(int value, void*) { g_show = value; }
void __cdecl OnSizeChanged(int value, void*) { g_size = value; }

}  // namespace

extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api) {
    if (!SUDEKIFIX_HAS(api, set_int)) {
        api->log("clock: SudekiFix is too old, version 2 of the plugin API is needed");
        return FALSE;
    }
    g_api = api;
    g_show = api->get_int(api, "Show", 1);
    g_size = api->get_int(api, "Size", 1);

    static const wchar_t* const kOnOff[] = {L"Off", L"On"};
    SudekiFixOption show = {sizeof(show)};
    show.key = "Show";
    show.name = L"Clock";
    show.info = L"Shows the time at the top of the screen. F11 also switches it.";
    show.min = 0;
    show.max = 1;
    show.step = 1;
    show.default_value = 1;
    show.labels = kOnOff;
    show.changed = &OnShowChanged;
    api->add_option(api, &show);

    static const wchar_t* const kSizes[] = {L"Small", L"Medium", L"Large"};
    SudekiFixOption size = show;
    size.key = "Size";
    size.name = L"Clock Size";
    size.info = L"Size of the clock.";
    size.max = 2;
    size.labels = kSizes;
    size.changed = &OnSizeChanged;
    api->add_option(api, &size);

    api->add_frame_callback(&OnFrame, nullptr);
    api->add_key_callback(&OnKey, nullptr);

    // 特征扫描：找到读取语言编号的指令（RVA 0x28c376 的 mov eax, 语言），只读不改。
    // 要改代码时用 api->write_memory(地址, 字节, 长度)。
    // Pattern scan: the instruction that loads the language id (mov eax, id at
    // RVA 0x28c376); only read here. To change code, use
    // api->write_memory(address, bytes, size).
    const unsigned char* at = static_cast<const unsigned char*>(api->find_pattern("FF 15 ?? ?? ?? ?? B8 ?? 00 00 00 83 C0 F9 83 F8 09", nullptr));
    if (at) {
        api->log("clock: language id %u, found at RVA %08X", at[7], static_cast<unsigned>(at + 6 - static_cast<const unsigned char*>(api->game_address(0))));
    } else {
        api->log("clock: language instruction not found");
    }
    return TRUE;
}
