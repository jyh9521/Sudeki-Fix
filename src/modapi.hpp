// Options that plugins add to the SudekiFix settings (stored in menu.cpp,
// added by mods.cpp through the plugin API).
#pragma once
#include "core.hpp"

namespace sfx {

struct PluginOption {
    std::wstring ini;   // mod.ini of the plugin's mod
    std::wstring key;   // in its [Settings]
    std::wstring name, info;
    int min = 0, max = 1, step = 1, default_value = 0;
    std::vector<std::wstring> labels;  // empty: numbers
    SudekiFixOptionChanged changed = nullptr;
    void* user = nullptr;
};

std::vector<PluginOption>& PluginOptions();
int ReadPluginOption(const PluginOption& o);   // current value from the ini, clamped to a step
bool WritePluginOption(const PluginOption& o, int value);

}  // namespace sfx
