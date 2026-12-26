#pragma once

#include "PCH.h"

namespace SimpleSexingPP {
    class SexLabBridge {
    public:
        static constexpr std::uint32_t kSexLabQuestFormID = 0xD62;
        static constexpr std::string_view kSexLabPlugin = "SexLab.esm";

        using StatusCallback = std::function<void(bool ok, const std::string& statusKey)>;

        // Game thread only.
        static RE::TESQuest* GetSexLabQuest();
        static bool IsSexLabAvailable();
        static bool IsActorValidForScene(RE::Actor* actor);

        // Safe to call from any thread (dispatches onto SKSE task thread).
        static void StartScene(
            std::vector<RE::FormID> actorIDs,
            std::string tags,
            RE::FormID centerFormID,
            int furnitureMode,
            StatusCallback onDone);

        static void SummonActorsToPlayer(
            std::vector<RE::FormID> actorIDs,
            float distance,
            std::function<void(std::size_t count)> onDone);
    };
}
