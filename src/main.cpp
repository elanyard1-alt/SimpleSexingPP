#include "PCH.h"

#include "Config.h"
#include "Localization.h"
#include "UI.h"

namespace {
    void SetupLogging() {
        auto logDir = SKSE::log::log_directory();
        if (!logDir) {
            return;
        }
        const auto logPath = *logDir / "SimpleSexingPP.log";
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logPath.string(), true);
        auto logger = std::make_shared<spdlog::logger>("global log", std::move(sink));
        logger->set_level(spdlog::level::info);
        logger->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(logger));
        spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
    }

    void OnMessage(SKSE::MessagingInterface::Message* msg) {
        if (!msg) {
            return;
        }
        switch (msg->type) {
            case SKSE::MessagingInterface::kDataLoaded: {
                SimpleSexingPP::Config::Load();
                const auto cfg = SimpleSexingPP::Config::Get();
                SimpleSexingPP::Localization::ReloadLanguages(cfg.language);
                SimpleSexingPP::UI::Initialize();
                break;
            }
            case SKSE::MessagingInterface::kPreLoadGame:
            case SKSE::MessagingInterface::kNewGame:
                SimpleSexingPP::UI::OnGameReset();
                break;
            default:
                break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse) {
    SKSE::Init(a_skse);
    SetupLogging();

    spdlog::info("{} v{} loading...", SimpleSexingPP::kPluginName, SimpleSexingPP::kPluginVersion);

    if (const auto* messaging = SKSE::GetMessagingInterface()) {
        messaging->RegisterListener(OnMessage);
    } else {
        spdlog::error("Failed to acquire SKSE messaging interface.");
        return false;
    }

    return true;
}
