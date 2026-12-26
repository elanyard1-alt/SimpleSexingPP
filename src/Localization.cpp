#include "Localization.h"

namespace SimpleSexingPP {
    std::filesystem::path Localization::GetLangDir() {
        return std::filesystem::path("Data") / "SKSE" / "Plugins" / "SimpleSexingPP" / "lang";
    }

    void Localization::InitFallbackStrings() {
        if (!s_fallback.empty()) {
            return;
        }
        // Minimal English emergency fallback if lang/ files are deleted or incomplete.
        s_fallback = {
            { "plugin.section", "Simple Sexing P+" },
            { "plugin.settings_item", "Settings" },
            { "popup.title", "Simple Sexing P+" },
            { "popup.close", "Close" },
            { "target.section", "Crosshair Target" },
            { "target.none", "No NPC under crosshair" },
            { "target.start", "Start Animation" },
            { "target.start_tags", "Start with Tags" },
            { "target.masturbate", "Masturbate (Solo)" },
            { "target.masturbate_tags", "Masturbate with Tags" },
            { "target.add_queue", "Add to Queue" },
            { "target.remove_queue", "Remove from Queue" },
            { "queue.summon", "Summon to Me" },
            { "queue.clear", "Clear Queue" },
            { "settings.language", "Interface Language" },
            { "settings.lang_reload", "Reload Languages" },
            { "settings.save", "Save Settings" }
        };
    }

    bool Localization::ParseLanguageFile(
        const std::filesystem::path& path,
        LanguageInfo& outInfo,
        std::unordered_map<std::string, std::string>& outStrings) {
        try {
            std::ifstream in(path, std::ios::binary);
            if (!in.is_open()) {
                return false;
            }
            std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            // Strip UTF-8 BOM if present
            if (content.size() >= 3 &&
                static_cast<unsigned char>(content[0]) == 0xEF &&
                static_cast<unsigned char>(content[1]) == 0xBB &&
                static_cast<unsigned char>(content[2]) == 0xBF) {
                content.erase(0, 3);
            }

            nlohmann::json j = nlohmann::json::parse(content);
            if (!j.is_object()) {
                return false;
            }

            outInfo.filePath = path;
            outInfo.code = path.stem().string();
            outInfo.displayName = outInfo.code;
            outInfo.author = "Unknown";

            if (j.contains("_meta") && j["_meta"].is_object()) {
                const auto& meta = j["_meta"];
                if (meta.contains("code") && meta["code"].is_string()) {
                    const auto c = meta["code"].get<std::string>();
                    if (!c.empty()) {
                        outInfo.code = c;
                    }
                }
                if (meta.contains("name") && meta["name"].is_string()) {
                    const auto n = meta["name"].get<std::string>();
                    if (!n.empty()) {
                        outInfo.displayName = n;
                    }
                }
                if (meta.contains("author") && meta["author"].is_string()) {
                    const auto a = meta["author"].get<std::string>();
                    if (!a.empty()) {
                        outInfo.author = a;
                    }
                }
            }

            outStrings.clear();
            if (j.contains("strings") && j["strings"].is_object()) {
                for (const auto& [k, v] : j["strings"].items()) {
                    if (v.is_string()) {
                        outStrings.emplace(k, v.get<std::string>());
                    }
                }
            }
            return true;
        } catch (const std::exception& e) {
            spdlog::error("Failed to parse language file '{}': {}", path.string(), e.what());
            return false;
        }
    }

    std::size_t Localization::ReloadLanguages(const std::string& preferredCode) {
        std::scoped_lock lock(s_mutex);
        InitFallbackStrings();

        s_languages.clear();
        s_tables.clear();
        s_missingCache.clear();

        const auto dir = GetLangDir();
        if (std::filesystem::exists(dir) && std::filesystem::is_directory(dir)) {
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                if (!entry.is_regular_file()) {
                    continue;
                }
                if (entry.path().extension() != ".json") {
                    continue;
                }
                LanguageInfo info{};
                std::unordered_map<std::string, std::string> strings;
                if (ParseLanguageFile(entry.path(), info, strings)) {
                    s_tables[info.code] = std::move(strings);
                    s_languages.push_back(std::move(info));
                }
            }
        } else {
            spdlog::warn("Language directory '{}' does not exist.", dir.string());
        }

        // Stable friendly ordering: en, zh_CN, then alphabetical by code
        std::sort(s_languages.begin(), s_languages.end(), [](const LanguageInfo& a, const LanguageInfo& b) {
            auto rank = [](const std::string& c) {
                if (c == "en") return 0;
                if (c == "zh_CN") return 1;
                return 2;
            };
            const int ra = rank(a.code);
            const int rb = rank(b.code);
            if (ra != rb) return ra < rb;
            return a.code < b.code;
        });

        // If en.json exists, promote it into fallback table for missing keys in other packs.
        if (auto it = s_tables.find("en"); it != s_tables.end()) {
            for (const auto& [k, v] : it->second) {
                s_fallback[k] = v;
            }
        }

        // Pick active language
        std::string target = preferredCode;
        if (s_tables.find(target) == s_tables.end()) {
            if (s_tables.find("en") != s_tables.end()) {
                target = "en";
            } else if (!s_languages.empty()) {
                target = s_languages.front().code;
            } else {
                target = "en";
            }
        }

        s_currentCode = target;
        s_active = s_fallback;
        if (auto it = s_tables.find(s_currentCode); it != s_tables.end()) {
            for (const auto& [k, v] : it->second) {
                s_active[k] = v;
            }
        }

        spdlog::info("Loaded {} language file(s). Active language: '{}'.", s_languages.size(), s_currentCode);
        return s_languages.size();
    }

    bool Localization::SetLanguage(const std::string& code) {
        std::scoped_lock lock(s_mutex);
        auto it = s_tables.find(code);
        if (it == s_tables.end()) {
            return false;
        }
        s_currentCode = code;
        s_active = s_fallback;
        for (const auto& [k, v] : it->second) {
            s_active[k] = v;
        }
        spdlog::info("Switched active language to '{}'.", s_currentCode);
        return true;
    }

    std::string Localization::GetCurrentCode() {
        std::scoped_lock lock(s_mutex);
        return s_currentCode;
    }

    LanguageInfo Localization::GetCurrentInfo() {
        std::scoped_lock lock(s_mutex);
        for (const auto& lang : s_languages) {
            if (lang.code == s_currentCode) {
                return lang;
            }
        }
        return { s_currentCode, s_currentCode, "Unknown", {} };
    }

    std::vector<LanguageInfo> Localization::GetAvailableLanguages() {
        std::scoped_lock lock(s_mutex);
        return s_languages;
    }

    std::string Localization::GetTagDisplayName(std::string_view tag) {
        std::scoped_lock lock(s_mutex);
        std::string key = "tag.";
        key.append(tag);
        if (auto it = s_active.find(key); it != s_active.end()) {
            return it->second;
        }
        if (auto it = s_fallback.find(key); it != s_fallback.end()) {
            return it->second;
        }
        return std::string(tag);
    }

    const char* Localization::Get(std::string_view key) {
        std::scoped_lock lock(s_mutex);
        const std::string k(key);
        if (auto it = s_active.find(k); it != s_active.end()) {
            return it->second.c_str();
        }
        if (auto it = s_fallback.find(k); it != s_fallback.end()) {
            return it->second.c_str();
        }
        auto [it, inserted] = s_missingCache.emplace(k, k);
        return it->second.c_str();
    }
}
