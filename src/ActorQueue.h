#pragma once

#include "PCH.h"

namespace SimpleSexingPP {
    enum class QueueAddResult {
        Added,
        AlreadyInQueue,
        QueueFull,
        Invalid
    };

    struct QueuedActorInfo {
        RE::FormID formID = 0;
        std::string name;
        bool isValid = false;
        bool isDead = false;
        bool isDisabled = false;
        bool isLoaded = false;
    };

    class ActorQueue {
    public:
        static QueueAddResult Add(RE::FormID id);
        static bool Remove(RE::FormID id);
        static bool Contains(RE::FormID id);
        static void Clear();
        static std::size_t Size();
        static std::vector<RE::FormID> GetIDs();

        // Must be called on game thread.
        static std::vector<QueuedActorInfo> BuildSnapshot();
        static std::vector<RE::Actor*> ResolveValidActors();
        static std::string GetActorDisplayName(RE::Actor* actor);

    private:
        static inline std::mutex s_mutex;
        static inline std::vector<RE::FormID> s_ids;
    };
}
