#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/spdlog.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace std::literals;

namespace SimpleSexingPP {
    inline constexpr std::string_view kPluginName = "SimpleSexingPP";
    inline constexpr std::string_view kPluginVersion = "1.1.0";
    inline constexpr std::uint32_t kDefaultHotkey = 0x27;  // Semicolon ';'
    inline constexpr std::size_t kMaxQueueSize = 5;
}
