#include "SexLabBridge.h"

namespace SimpleSexingPP {
    namespace {
        std::vector<RE::Actor*> ResolveValidActorsByIDs(const std::vector<RE::FormID>& ids) {
            std::vector<RE::Actor*> out;
            out.reserve(ids.size());
            for (const auto id : ids) {
                auto* form = RE::TESForm::LookupByID(id);
                auto* actor = form ? form->As<RE::Actor>() : nullptr;
                if (!actor || !SexLabBridge::IsActorValidForScene(actor)) {
                    continue;
                }
                if (std::find(out.begin(), out.end(), actor) == out.end()) {
                    out.push_back(actor);
                }
            }
            return out;
        }

        RE::TESObjectREFR* ResolveCenterByID(RE::FormID id) {
            if (id == 0) {
                return nullptr;
            }
            auto* form = RE::TESForm::LookupByID(id);
            return form ? form->As<RE::TESObjectREFR>() : nullptr;
        }

        class StartSceneCallback final : public RE::BSScript::IStackCallbackFunctor {
        public:
            explicit StartSceneCallback(SexLabBridge::StatusCallback cb) :
                _cb(std::move(cb)) {}

            void operator()(RE::BSScript::Variable a_result) override {
                const bool ok = a_result.IsObject() && (a_result.GetObject() != nullptr);
                spdlog::info("SexLab P+ StartScene callback returned ok={}", ok);
                if (_cb) {
                    _cb(ok, ok ? "status.started" : "status.start_failed");
                }
            }

            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

        private:
            SexLabBridge::StatusCallback _cb;
        };

        bool GetSexLabBoundObject(
            RE::BSScript::Internal::VirtualMachine*& outVM,
            RE::BSTSmartPointer<RE::BSScript::Object>& outObj) {
            outVM = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!outVM) {
                return false;
            }
            auto* quest = SexLabBridge::GetSexLabQuest();
            if (!quest) {
                return false;
            }
            auto* policy = outVM->GetObjectHandlePolicy();
            if (!policy) {
                return false;
            }
            const auto handle = policy->GetHandleForObject(quest->GetFormType(), quest);
            if (handle == policy->EmptyHandle()) {
                return false;
            }
            return outVM->FindBoundObject(handle, "SexLabFramework", outObj);
        }
    }

    RE::TESQuest* SexLabBridge::GetSexLabQuest() {
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            return nullptr;
        }
        return handler->LookupForm<RE::TESQuest>(kSexLabQuestFormID, kSexLabPlugin);
    }

    bool SexLabBridge::IsSexLabAvailable() {
        return GetSexLabQuest() != nullptr;
    }

    bool SexLabBridge::IsActorValidForScene(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        return !actor->IsDeleted() &&
               !actor->IsDead(true) &&
               !actor->IsDisabled() &&
               !actor->IsChild() &&
               actor->Is3DLoaded();
    }

    void SexLabBridge::StartScene(
        std::vector<RE::FormID> actorIDs,
        std::string tags,
        RE::FormID centerFormID,
        int furnitureMode,
        StatusCallback onDone) {
        auto* task = SKSE::GetTaskInterface();
        if (!task) {
            if (onDone) onDone(false, "status.sexlab_missing");
            return;
        }

        task->AddTask([actorIDs = std::move(actorIDs), tags = std::move(tags), centerFormID, furnitureMode, onDone = std::move(onDone)]() {
            auto positions = ResolveValidActorsByIDs(actorIDs);
            if (positions.empty()) {
                if (onDone) onDone(false, "status.invalid_actors");
                return;
            }

            RE::BSScript::Internal::VirtualMachine* vm = nullptr;
            RE::BSTSmartPointer<RE::BSScript::Object> boundObj;
            if (!GetSexLabBoundObject(vm, boundObj)) {
                spdlog::warn("StartScene: SexLabFramework quest object not bound.");
                if (onDone) onDone(false, "status.sexlab_missing");
                return;
            }

            std::vector<RE::Actor*> submissives{};
            RE::TESObjectREFR* center = ResolveCenterByID(centerFormID);
            RE::BSFixedString tagsStr(tags);
            std::int32_t furn = std::clamp(furnitureMode, 0, 2);
            RE::BSFixedString hookStr("");

            auto* args = RE::MakeFunctionArguments(
                std::move(positions),
                std::move(tagsStr),
                std::move(submissives),
                std::move(center),
                std::move(furn),
                std::move(hookStr));

            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb =
                RE::make_smart<StartSceneCallback>(onDone);

            spdlog::info("Dispatching SexLabFramework.StartSceneA (actors={}, tags='{}', furniture={}, center=0x{:08X})",
                actorIDs.size(), tags, furn, centerFormID);

            if (!vm->DispatchMethodCall1(boundObj, "StartSceneA", args, cb)) {
                spdlog::error("DispatchMethodCall1(StartSceneA) returned false.");
                if (onDone) onDone(false, "status.start_failed");
            }
        });
    }

    void SexLabBridge::SummonActorsToPlayer(
        std::vector<RE::FormID> actorIDs,
        float distance,
        std::function<void(std::size_t count)> onDone) {
        auto* task = SKSE::GetTaskInterface();
        if (!task) {
            if (onDone) onDone(0);
            return;
        }

        task->AddTask([actorIDs = std::move(actorIDs), distance, onDone = std::move(onDone)]() {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) {
                if (onDone) onDone(0);
                return;
            }

            // Collect living, non-deleted, non-disabled, non-child actors (even if unloaded in another cell).
            std::vector<RE::Actor*> targets;
            targets.reserve(actorIDs.size());
            for (const auto id : actorIDs) {
                if (id == 0 || id == player->GetFormID()) {
                    continue;
                }
                auto* form = RE::TESForm::LookupByID(id);
                auto* actor = form ? form->As<RE::Actor>() : nullptr;
                if (!actor || actor->IsDeleted() || actor->IsDead(true) || actor->IsDisabled() || actor->IsChild()) {
                    continue;
                }
                targets.push_back(actor);
            }

            if (targets.empty()) {
                if (onDone) onDone(0);
                return;
            }

            const float baseAngle = player->GetAngleZ();
            const auto playerPos = player->GetPosition();
            const float dist = std::clamp(distance, 60.0f, 300.0f);
            constexpr float kPi = 3.14159265358979323846f;
            const float spreadRad = (targets.size() > 1) ? (80.0f * kPi / 180.0f) : 0.0f;

            std::size_t moved = 0;
            for (std::size_t i = 0; i < targets.size(); ++i) {
                auto* actor = targets[i];
                const float t = (targets.size() == 1)
                    ? 0.0f
                    : (static_cast<float>(i) / static_cast<float>(targets.size() - 1)) - 0.5f;
                const float angle = baseAngle + t * spreadRad;
                const float x = playerPos.x + std::sin(angle) * dist;
                const float y = playerPos.y + std::cos(angle) * dist;
                const float z = playerPos.z;

                // Pure teleport: zero AI package override, zero follower pollution.
                actor->MoveTo(player);
                actor->SetPosition(RE::NiPoint3{ x, y, z }, true);
                actor->data.angle.z = angle + kPi;
                ++moved;
            }

            spdlog::info("Summoned {} actor(s) in front of player (dist={:.1f}).", moved, dist);
            if (onDone) onDone(moved);
        });
    }
}
