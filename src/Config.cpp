#include "Config.h"

namespace SimpleSexingPP {
    std::vector<QuickTagEntry> PluginConfig::DefaultQuickTags() {
        return {
            { "Vaginal", "" },
            { "Anal", "" },
            { "Oral", "" },
            { "Blowjob", "" },
            { "Doggystyle", "" },
            { "Cowgirl", "" },
            { "Missionary", "" },
            { "Boobjob", "" },
            { "Standing", "" },
            { "Masturbation", "" },
            { "Aggressive", "" },
            { "Furniture", "" }
        };
    }

    std::filesystem::path Config::GetPath() {
        return std::filesystem::path("Data") / "SKSE" / "Plugins" / "SimpleSexingPP" / "config.json";
    }

    PluginConfig Config::Get() {
        std::scoped_lock lock(s_mutex);
        return s_config;
    }

    void Config::Set(const PluginConfig& cfg) {
        std::scoped_lock lock(s_mutex);
        s_config = cfg;
    }

    bool Config::Load() {
        const auto path = GetPath();
        if (!std::filesystem::exists(path)) {
            spdlog::info("Config file not found at '{}'; creating default.", path.string());
            return Save();
        }

        try {
            std::ifstream in(path);
            if (!in.is_open()) {
                spdlog::warn("Failed to open config file '{}'.", path.string());
                return false;
            }

            nlohmann::json j;
            in >> j;

            PluginConfig loaded{};
            if (j.contains("language") && j["language"].is_string()) {
                loaded.language = j["language"].get<std::string>();
            }
            if (j.contains("hotkey") && j["hotkey"].is_number_unsigned()) {
                loaded.hotkey = j["hotkey"].get<std::uint32_t>();
            } else if (j.contains("hotkey") && j["hotkey"].is_number_integer()) {
                const auto v = j["hotkey"].get<std::int64_t>();
                if (v > 0 && v < 0x100) {
                    loaded.hotkey = static_cast<std::uint32_t>(v);
                }
            }
            if (j.contains("defaultFurniture") && j["defaultFurniture"].is_number_integer()) {
                loaded.defaultFurniture = std::clamp(j["defaultFurniture"].get<int>(), 0, 2);
            }
            if (j.contains("pauseGameInPopup") && j["pauseGameInPopup"].is_boolean()) {
                loaded.pauseGameInPopup = j["pauseGameInPopup"].get<bool>();
            }
            if (j.contains("autoCloseOnStart") && j["autoCloseOnStart"].is_boolean()) {
                loaded.autoCloseOnStart = j["autoCloseOnStart"].get<bool>();
            }
            if (j.contains("summonDistance") && j["summonDistance"].is_number()) {
                loaded.summonDistance = std::clamp(j["summonDistance"].get<float>(), 60.0f, 300.0f);
            }
            if (j.contains("quickTags") && j["quickTags"].is_array()) {
                std::vector<QuickTagEntry> tags;
                for (const auto& item : j["quickTags"]) {
                    if (item.is_string()) {
                        auto s = item.get<std::string>();
                        if (!s.empty()) {
                            tags.push_back({ std::move(s), "" });
                        }
                    } else if (item.is_object() && item.contains("tag") && item["tag"].is_string()) {
                        QuickTagEntry entry{};
                        entry.tag = item["tag"].get<std::string>();
                        if (item.contains("label") && item["label"].is_string()) {
                            entry.label = item["label"].get<std::string>();
                        }
                        if (!entry.tag.empty()) {
                            tags.push_back(std::move(entry));
                        }
                    }
                }
                if (!tags.empty()) {
                    loaded.quickTags = std::move(tags);
                }
            }

            {
                std::scoped_lock lock(s_mutex);
                s_config = std::move(loaded);
            }
            spdlog::info("Loaded config from '{}'.", path.string());
            return true;
        } catch (const std::exception& e) {
            spdlog::error("Failed to parse config '{}': {}", path.string(), e.what());
            return false;
        }
    }

    bool Config::Save() {
        const auto path = GetPath();
        PluginConfig snap;
        {
            std::scoped_lock lock(s_mutex);
            snap = s_config;
        }

        try {
            if (path.has_parent_path()) {
                std::filesystem::create_directories(path.parent_path());
            }

            nlohmann::json tagsJson = nlohmann::json::array();
            for (const auto& entry : snap.quickTags) {
                if (entry.label.empty()) {
                    tagsJson.push_back(entry.tag);
                } else {
                    tagsJson.push_back({ { "tag", entry.tag }, { "label", entry.label } });
                }
            }

            nlohmann::json j = {
                { "language", snap.language },
                { "hotkey", snap.hotkey },
                { "defaultFurniture", std::clamp(snap.defaultFurniture, 0, 2) },
                { "pauseGameInPopup", snap.pauseGameInPopup },
                { "autoCloseOnStart", snap.autoCloseOnStart },
                { "summonDistance", std::clamp(snap.summonDistance, 60.0f, 300.0f) },
                { "quickTags", std::move(tagsJson) }
            };

            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                spdlog::error("Failed to write config '{}'.", path.string());
                return false;
            }
            out << j.dump(2) << '\n';
            spdlog::info("Saved config to '{}'.", path.string());
            return true;
        } catch (const std::exception& e) {
            spdlog::error("Error saving config '{}': {}", path.string(), e.what());
            return false;
        }
    }
}
