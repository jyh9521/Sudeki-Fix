// SudekiFix 插件接口，第 2 版 / SudekiFix plugin API, version 2.
//
// 模组文件夹（SudekiFix\mods\<名称>\）可以在 mod.ini 里用 "Plugin=xxx.dll"
// 指定一个插件 DLL。SudekiFix 在游戏创建窗口时加载它，并调用它导出的
// SudekiFixModInit。接口是纯 C ABI，任何编译器都能用（必须是 32 位 DLL）。
// A mod folder (SudekiFix\mods\<name>\) may name a plugin DLL in its mod.ini
// ("Plugin=xxx.dll"). SudekiFix loads it when the game creates its window and
// calls its exported SudekiFixModInit. Plain C ABI, so any compiler works
// (the DLL must be 32-bit).
//
// 兼容规则：新字段只加在结构体末尾。用第 2 版字段前先检查 struct_size，
// 旧版 SudekiFix 给的结构体更短。按第 1 版编译的插件照常工作。
// Compatibility: fields are only ever added at the end. Check struct_size
// before using a version 2 field; older SudekiFix versions pass a shorter
// structure. Plugins built for version 1 keep working.
//
// api_version 只在接口不再兼容时才会变，现在一直是 1；已发布的插件会检查
// api_version == 1，所以新增功能不改它，而是递增 SUDEKIFIX_API_REVISION，
// 并靠 struct_size 判断。
// api_version only changes when the interface stops being compatible, and is
// 1. Released plugins check api_version == 1, so additions do not change it:
// they raise SUDEKIFIX_API_REVISION and are detected through struct_size.
//
//   if (SUDEKIFIX_HAS(api, find_pattern)) { ... }
#pragma once
#include <stddef.h>
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

// 二进制接口版本，保持为 1 / Binary interface version; stays 1.
#define SUDEKIFIX_API_VERSION 1
// 功能修订号：1 = 0.1.0 起，2 = 0.10.0 起 / Feature revision: 1 since 0.1.0, 2 since 0.10.0.
#define SUDEKIFIX_API_REVISION 2

// 结构体里是否有这个字段 / Whether the structure has this field.
#define SUDEKIFIX_HAS(api, field) \
    ((api)->struct_size >= offsetof(SudekiFixApi, field) + sizeof(((SudekiFixApi*)0)->field) && (api)->field != NULL)

struct IDirect3DDevice9;

// 每帧在 Present 之前调用 / Called once per frame right before Present.
typedef void(__cdecl* SudekiFixFrameCallback)(struct IDirect3DDevice9* device, void* user);

// 按键按下（down = 1）或抬起（down = 0）。key 是 Windows 虚拟键码
// （VK_F11、'A'、VK_LBUTTON 等），只在游戏窗口在前台时报告，游戏照样收到按键。
// A key went down (down = 1) or up (down = 0). key is a Windows virtual-key
// code (VK_F11, 'A', VK_LBUTTON, ...). Only reported while the game window is
// in front; the game still receives the key.
typedef void(__cdecl* SudekiFixKeyCallback)(int key, int down, void* user);

// 设置页上的选项改动并保存后调用 / Called after an option was changed and saved.
typedef void(__cdecl* SudekiFixOptionChanged)(int value, void* user);

// 屏幕文字的样式，位置和大小按屏幕的比例计。文字水平居中。
// Style of screen text; positions and sizes are parts of the screen. Centred.
typedef struct SudekiFixTextStyle {
    unsigned int struct_size;  // sizeof(SudekiFixTextStyle)
    float size;                // 字高占屏幕高度的比例 / letter height, e.g. 1/32
    float top;                 // 第一行顶端 / top of the first line, e.g. 0.12
    float bottom;              // 非 0 时改为最后一行底端 / not 0: bottom of the last line instead
    float width;               // 超过这个宽度就换行 / lines break at this part of the width, e.g. 0.8
    int alpha;                 // 0-255
} SudekiFixTextStyle;

// SudekiFix 设置页“模组选项”里的一行。值存在本模组 mod.ini 的 [Settings]。
// A row on the "Mod Options" page of SudekiFix. The value is kept in the
// [Settings] section of this mod's mod.ini.
typedef struct SudekiFixOption {
    unsigned int struct_size;     // sizeof(SudekiFixOption)
    const char* key;              // [Settings] 里的键名 / key in [Settings]
    const wchar_t* name;          // 行名 / name of the row
    const wchar_t* info;          // F3 说明，可为 NULL / help text (F3), may be NULL
    int min, max, step;           // 可选的值 / values: min, min + step, ... max
    int default_value;            // F4 恢复的值 / value restored by F4
    // NULL 时显示数字；否则每个值一个文字，共 (max - min) / step + 1 个。
    // NULL shows numbers; otherwise one label per value, (max - min) / step + 1.
    const wchar_t* const* labels;
    SudekiFixOptionChanged changed;  // 可为 NULL / may be NULL
    void* user;
} SudekiFixOption;

typedef struct SudekiFixApi {
    // ------------------------------------------------------------ 第 1 版 / version 1
    unsigned int api_version;   // SUDEKIFIX_API_VERSION（恒为 1 / always 1）
    unsigned int struct_size;   // sizeof(SudekiFixApi)
    const wchar_t* game_dir;    // 游戏目录，带结尾反斜杠 / game folder, with trailing backslash
    const wchar_t* mod_dir;     // 本模组目录，带结尾反斜杠 / this mod's folder, with trailing backslash
    void(__cdecl* log)(const char* fmt, ...);  // 写入 SudekiFix.log / writes to SudekiFix.log
    // 读本模组 mod.ini [Settings] 的整数 / 字符串；self 传插件收到的 api 指针。
    // Read an integer / string from this mod's mod.ini [Settings] section;
    // pass the api pointer the plugin received.
    int(__cdecl* get_int)(const struct SudekiFixApi* self, const char* key, int fallback);
    // 最多复制 size-1 字节（UTF-8），返回复制的长度。
    // Copies at most size-1 bytes (UTF-8); returns the length copied.
    unsigned int(__cdecl* get_string)(const struct SudekiFixApi* self, const char* key, const char* fallback,
                                      char* out, unsigned int size);
    // 每帧在 Present 之前调用 / Called once per frame right before Present.
    void(__cdecl* add_frame_callback)(SudekiFixFrameCallback cb, void* user);
    // 替换游戏 exe 导入表里 dll 的 function，返回原指针；没有该导入时返回 NULL。
    // Replace the import `function` of `dll` in the game executable;
    // returns the previous pointer or NULL when the import is absent.
    void*(__cdecl* hook_import)(const char* dll, const char* function, void* replacement);

    // ------------------------------------------------------------ 第 2 版 / version 2
    // SUDEKI.exe 实际加载的基址（ASLR 下每次不同）。
    // Where SUDEKI.exe is loaded (changes every run because of ASLR).
    UINT_PTR game_base;
    // 相对虚拟地址转为实际地址：game_address(0x28b777)。静态分析工具里看到的
    // 地址按 0x400000 为基址，减去 0x400000 就是 RVA。
    // Address of an RVA: game_address(0x28b777). Addresses in a disassembler
    // assume the base 0x400000; subtract it to get the RVA.
    void*(__cdecl* game_address)(unsigned int rva);
    // 在 SUDEKI.exe 映像里找字节特征，如 "8B 0D ?? ?? ?? ?? 85 C9"（? 或 ?? 匹配任意字节）。
    // 从 after 之后开始找（NULL 从头），返回第一个匹配，找不到返回 NULL。
    // Finds a byte pattern in the SUDEKI.exe image, such as
    // "8B 0D ?? ?? ?? ?? 85 C9" (? or ?? matches any byte). Starts after
    // `after` (NULL: from the start); returns the first match or NULL.
    void*(__cdecl* find_pattern)(const char* pattern, const void* after);
    // 写入内存（代码也可以）：临时解除写保护，写完刷新指令缓存。失败返回 FALSE。
    // Writes memory, code included: lifts write protection for the moment and
    // flushes the instruction cache. Returns FALSE on failure.
    BOOL(__cdecl* write_memory)(void* address, const void* bytes, unsigned int size);
    // 注册按键回调 / Adds a key callback.
    void(__cdecl* add_key_callback)(SudekiFixKeyCallback cb, void* user);
    // 在帧回调里画文字（任意语言，用 Windows 字体，见 sudekifix_lang.ini 的 Font）。
    // slot 区分同一插件的多段文字；text 为空或 NULL 时释放该段。
    // Draws text from a frame callback (any language, Windows font; see Font
    // in sudekifix_lang.ini). `slot` tells apart several texts of one plugin;
    // an empty or NULL text frees that slot.
    void(__cdecl* draw_text)(const struct SudekiFixApi* self, int slot, struct IDirect3DDevice9* device, const wchar_t* text,
                             const SudekiFixTextStyle* style);
    // 在 SudekiFix 设置页加一行选项（在 SudekiFixModInit 里调用）。字符串会被复制。
    // Adds a row to the SudekiFix settings (call it in SudekiFixModInit).
    // The strings are copied.
    BOOL(__cdecl* add_option)(const struct SudekiFixApi* self, const SudekiFixOption* option);
    // 写入本模组 mod.ini [Settings] 的整数 / Writes an integer to [Settings] of this mod's mod.ini.
    BOOL(__cdecl* set_int)(const struct SudekiFixApi* self, const char* key, int value);
} SudekiFixApi;

// 插件导出它（extern "C" __declspec(dllexport)）。返回 FALSE 则被卸载。
// Exported by a plugin (extern "C" __declspec(dllexport)). Return FALSE to be
// unloaded again.
typedef BOOL(__cdecl* SudekiFixModInitFn)(const SudekiFixApi* api);

#ifdef __cplusplus
}
#endif
