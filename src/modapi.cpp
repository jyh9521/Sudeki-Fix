// Options that plugins add to the SudekiFix settings.
#include <algorithm>

#include "modapi.hpp"

namespace sfx {

std::vector<PluginOption>& PluginOptions() {
    static std::vector<PluginOption> options;
    return options;
}

int ReadPluginOption(const PluginOption& opt) {
    int v = static_cast<int>(GetPrivateProfileIntW(L"Settings", opt.key.c_str(), opt.default_value, opt.ini.c_str()));
    v = std::clamp(v, opt.min, opt.max);
    return opt.min + (v - opt.min) / opt.step * opt.step;
}

bool WritePluginOption(const PluginOption& opt, int value) {
    return WritePrivateProfileStringW(L"Settings", opt.key.c_str(), std::to_wstring(value).c_str(), opt.ini.c_str()) != FALSE;
}

}  // namespace sfx
