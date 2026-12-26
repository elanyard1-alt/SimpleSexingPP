#pragma once

#include "PCH.h"

namespace SimpleSexingPP {
    struct LanguageInfo {
        std::string code;
        std::string displayName;
        std::string author;
        std::filesystem::path filePath;
    };

    class Localization {
    public:
        static std::filesystem::path GetLangDir();
        static std::size_t ReloadLanguages(const std::string& preferredCode);
        static bool SetLanguage(const std::string& code);
        static std::string GetCurrentCode();
        static LanguageInfo GetCurrentInfo();
        static std::vector<LanguageInfo> GetAvailableLanguages();

        static std::string GetTagDisplayName(std::string_view tag);

        // Returns a stable pointer to a null-terminated UTF-8 string valid until next reload/switch.
        static const char* Get(std::string_view key);

        template <typename... Args>
        static std::string Format(std::string_view key, const Args&... args) {
            const char* pattern = Get(key);
            try {
                return fmt::vformat(pattern, fmt::make_format_args(args...));
            } catch (const std::exception&) {
                return std::string(pattern);
            }
        }

    private:
        static bool ParseLanguageFile(
            const std::filesystem::path& path,
            LanguageInfo& outInfo,
            std::unordered_map<std::string, std::string>& outStrings);
        static void InitFallbackStrings();

        static inline std::mutex s_mutex;
        static inline std::string s_currentCode = "en";
        static inline std::vector<LanguageInfo> s_languages;
        static inline std::unordered_map<std::string, std::unordered_map<std::string, std::string>> s_tables;
        static inline std::unordered_map<std::string, std::string> s_fallback;
        static inline std::unordered_map<std::string, std::string> s_active;
        static inline std::unordered_map<std::string, std::string> s_missingCache;
    };

    inline const char* TR(std::string_view key) {
        return Localization::Get(key);
    }
}
