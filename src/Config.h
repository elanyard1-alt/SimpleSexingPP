#pragma once

#include "PCH.h"

namespace SimpleSexingPP {
    struct QuickTagEntry {
        std::string tag;    // Actual SexLab P+ English tag (e.g. "shota")
        std::string label;  // Optional custom display label (e.g. "小马"); empty = localized default or raw tag
    };

    struct PluginConfig {
        std::string language = "zh_CN";
        std::uint32_t hotkey = kDefaultHotkey;
        int defaultFurniture = 1;  // 0 = Disabled, 1 = Allowed, 2 = Preferred
        bool pauseGameInPopup = true;
        bool autoCloseOnStart = true;
        float summonDistance = 120.0f;
        std::vector<QuickTagEntry> quickTags = DefaultQuickTags();

        static std::vector<QuickTagEntry> DefaultQuickTags();
    };

    class Config {
    public:
        static std::filesystem::path GetPath();
        static PluginConfig Get();
        static void Set(const PluginConfig& cfg);
        static bool Load();
        static bool Save();

    private:
        static inline std::mutex s_mutex;
        static inline PluginConfig s_config{};
    };
}
