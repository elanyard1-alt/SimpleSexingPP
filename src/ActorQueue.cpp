#include "ActorQueue.h"

namespace SimpleSexingPP {
    QueueAddResult ActorQueue::Add(RE::FormID id) {
        if (id == 0 || id == 0x14) {  // Ignore empty or player ref (0x14)
            return QueueAddResult::Invalid;
        }
        std::scoped_lock lock(s_mutex);
        if (std::find(s_ids.begin(), s_ids.end(), id) != s_ids.end()) {
            return QueueAddResult::AlreadyInQueue;
        }
        if (s_ids.size() >= kMaxQueueSize) {
            return QueueAddResult::QueueFull;
        }
        s_ids.push_back(id);
        return QueueAddResult::Added;
    }

    bool ActorQueue::Remove(RE::FormID id) {
        std::scoped_lock lock(s_mutex);
        const auto it = std::find(s_ids.begin(), s_ids.end(), id);
        if (it == s_ids.end()) {
            return false;
        }
        s_ids.erase(it);
        return true;
    }

    bool ActorQueue::Contains(RE::FormID id) {
        std::scoped_lock lock(s_mutex);
        return std::find(s_ids.begin(), s_ids.end(), id) != s_ids.end();
    }

    void ActorQueue::Clear() {
        std::scoped_lock lock(s_mutex);
        s_ids.clear();
    }

    std::size_t ActorQueue::Size() {
        std::scoped_lock lock(s_mutex);
        return s_ids.size();
    }

    std::vector<RE::FormID> ActorQueue::GetIDs() {
        std::scoped_lock lock(s_mutex);
        return s_ids;
    }

    std::string ActorQueue::GetActorDisplayName(RE::Actor* actor) {
        if (!actor) {
            return {};
        }
        if (const char* display = actor->GetDisplayFullName(); display && display[0] != '\0') {
            return std::string(display);
        }
        if (const auto* base = actor->GetBaseObject()) {
            if (const char* name = base->GetName(); name && name[0] != '\0') {
                return std::string(name);
            }
        }
        return fmt::format("0x{:08X}", actor->GetFormID());
    }

    std::vector<QueuedActorInfo> ActorQueue::BuildSnapshot() {
        const auto ids = GetIDs();
        std::vector<QueuedActorInfo> result;
        result.reserve(ids.size());

        for (const auto id : ids) {
            QueuedActorInfo info{};
            info.formID = id;
            auto* form = RE::TESForm::LookupByID(id);
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            if (!actor || actor->IsDeleted()) {
                info.name = fmt::format("0x{:08X}", id);
                info.isValid = false;
                result.push_back(std::move(info));
                continue;
            }
            info.name = GetActorDisplayName(actor);
            info.isDead = actor->IsDead(true);
            info.isDisabled = actor->IsDisabled();
            info.isLoaded = actor->Is3DLoaded();
            info.isValid = !info.isDead && !info.isDisabled && !actor->IsChild() && info.isLoaded;
            result.push_back(std::move(info));
        }

        return result;
    }

    std::vector<RE::Actor*> ActorQueue::ResolveValidActors() {
        const auto ids = GetIDs();
        std::vector<RE::Actor*> actors;
        actors.reserve(ids.size());

        for (const auto id : ids) {
            auto* form = RE::TESForm::LookupByID(id);
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            if (!actor || actor->IsDeleted() || actor->IsDead(true) || actor->IsDisabled() || actor->IsChild() || !actor->Is3DLoaded()) {
                continue;
            }
            actors.push_back(actor);
        }

        return actors;
    }
}
