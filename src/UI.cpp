#include "UI.h"

#include "ActorQueue.h"
#include "Config.h"
#include "KeyNames.h"
#include "Localization.h"
#include "SexLabBridge.h"

#include <SKSEMenuFramework.h>

namespace SimpleSexingPP::UI {
    namespace {
        MENU_WINDOW g_popupWindow = nullptr;
        SKSEMenuFramework::Model::InputEvent* g_inputEvent = nullptr;

        struct CrosshairSnapshot {
            RE::FormID actorID = 0;
            std::string actorName;
            bool actorValid = false;

            RE::FormID objectID = 0;
            std::string objectName;
        };

        enum class StatusKind {
            Neutral,
            Ok,
            Warn,
            Error
        };

        // Thread-safe shared state
        std::mutex g_stateMutex;
        CrosshairSnapshot g_crosshair{};
        std::vector<QueuedActorInfo> g_queueSnapshot{};
        bool g_sexlabAvailable = false;

        std::function<std::string()> g_statusBuilder;
        StatusKind g_statusKind = StatusKind::Neutral;

        // UI-thread local state
        std::atomic<bool> g_waitingForHotkey{ false };
        int g_popupFurnitureMode = 1;
        bool g_useCenterObject = false;
        bool g_editQuickTagsMode = false;
        std::array<char, 256> g_customTagsBuf{};
        std::array<char, 128> g_pinLabelBuf{};
        std::array<char, 512> g_quickTagsEditBuf{};
        bool g_settingsBufInitialized = false;
        std::unordered_map<std::string, int> g_chipStates;  // keyed by entry.tag: 0=off, 1=include, -1=exclude

        std::string Trim(std::string_view sv) {
            std::size_t start = 0;
            while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) {
                ++start;
            }
            std::size_t end = sv.size();
            while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
                --end;
            }
            return std::string(sv.substr(start, end - start));
        }

        std::string ToLower(std::string_view sv) {
            std::string out(sv);
            std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return out;
        }

        std::string JoinStrings(const std::vector<std::string>& items) {
            std::string out;
            for (std::size_t i = 0; i < items.size(); ++i) {
                if (i > 0) out += ", ";
                out += items[i];
            }
            return out;
        }

        std::string JoinQuickTagsForEdit(const std::vector<QuickTagEntry>& entries) {
            std::string out;
            for (std::size_t i = 0; i < entries.size(); ++i) {
                if (i > 0) out += ", ";
                out += entries[i].tag;
                if (!entries[i].label.empty()) {
                    out += "=";
                    out += entries[i].label;
                }
            }
            return out;
        }

        std::vector<std::string> SplitCsv(std::string_view csv) {
            std::vector<std::string> out;
            std::size_t pos = 0;
            while (pos <= csv.size()) {
                const auto comma = csv.find(',', pos);
                const auto token = (comma == std::string_view::npos)
                    ? csv.substr(pos)
                    : csv.substr(pos, comma - pos);
                auto cleaned = Trim(token);
                if (!cleaned.empty()) {
                    out.push_back(std::move(cleaned));
                }
                if (comma == std::string_view::npos) {
                    break;
                }
                pos = comma + 1;
            }
            return out;
        }

        std::string StripTagPrefix(std::string_view sv) {
            std::size_t i = 0;
            while (i < sv.size() && (sv[i] == '+' || sv[i] == '-' || sv[i] == '~')) {
                ++i;
            }
            return Trim(sv.substr(i));
        }

        // Parses "tag" or "tag=Display Label" (also strips leading +/-/~ from tag)
        QuickTagEntry ParseQuickTagSpec(std::string_view raw) {
            QuickTagEntry entry{};
            const auto eq = raw.find('=');
            if (eq == std::string_view::npos) {
                entry.tag = StripTagPrefix(raw);
            } else {
                entry.tag = StripTagPrefix(raw.substr(0, eq));
                entry.label = Trim(raw.substr(eq + 1));
            }
            return entry;
        }

        std::vector<QuickTagEntry> ParseQuickTagSpecs(std::string_view csv) {
            std::vector<QuickTagEntry> out;
            for (const auto& token : SplitCsv(csv)) {
                auto entry = ParseQuickTagSpec(token);
                if (!entry.tag.empty()) {
                    out.push_back(std::move(entry));
                }
            }
            return out;
        }

        QuickTagEntry* FindTagCaseInsensitive(std::vector<QuickTagEntry>& tags, std::string_view candidate) {
            const auto low = ToLower(candidate);
            for (auto& t : tags) {
                if (ToLower(t.tag) == low) {
                    return &t;
                }
            }
            return nullptr;
        }

        std::string FormatQuickTagLabel(const QuickTagEntry& entry, int chipState, bool editMode) {
            const std::string disp = !entry.label.empty()
                ? entry.label
                : Localization::GetTagDisplayName(entry.tag);
            if (editMode) {
                return "× " + disp;
            }
            if (chipState > 0) {
                return "+" + disp;
            }
            if (chipState < 0) {
                return "-" + disp;
            }
            return disp;
        }

        void SetStatusBuilder(std::function<std::string()> builder, StatusKind kind) {
            std::scoped_lock lock(g_stateMutex);
            g_statusBuilder = std::move(builder);
            g_statusKind = kind;
        }

        void SetStatusKey(std::string key, StatusKind kind) {
            SetStatusBuilder([key = std::move(key)]() {
                return std::string(Localization::Get(key));
            }, kind);
        }

        std::string BuildEffectiveTags(const PluginConfig& cfg, bool forceMasturbation = false) {
            std::vector<std::string> parts;
            if (forceMasturbation) {
                parts.push_back("Masturbation");
            }
            for (const auto& entry : cfg.quickTags) {
                auto it = g_chipStates.find(entry.tag);
                if (it == g_chipStates.end() || it->second == 0) {
                    continue;
                }
                if (it->second > 0) {
                    parts.push_back(entry.tag);
                } else {
                    parts.push_back("-" + entry.tag);
                }
            }
            for (const auto& token : SplitCsv(g_customTagsBuf.data())) {
                const auto eq = token.find('=');
                const auto actual = (eq == std::string::npos) ? token : Trim(std::string_view(token).substr(0, eq));
                if (!actual.empty()) {
                    parts.push_back(actual);
                }
            }
            return JoinStrings(parts);
        }

        void RefreshGameSnapshotAsync() {
            if (auto* task = SKSE::GetTaskInterface()) {
                task->AddTask([]() {
                    CrosshairSnapshot snap{};
                    if (auto* pick = RE::CrosshairPickData::GetSingleton()) {
                        if (auto actorPtr = pick->targetActor.get()) {
                            if (auto* actor = actorPtr->As<RE::Actor>()) {
                                auto* player = RE::PlayerCharacter::GetSingleton();
                                if (!player || actor->GetFormID() != player->GetFormID()) {
                                    snap.actorID = actor->GetFormID();
                                    snap.actorName = ActorQueue::GetActorDisplayName(actor);
                                    snap.actorValid = SexLabBridge::IsActorValidForScene(actor);
                                }
                            }
                        }
                        if (snap.actorID == 0) {
                            if (auto refPtr = pick->target.get()) {
                                if (auto* ref = refPtr.get()) {
                                    if (!ref->As<RE::Actor>()) {
                                        snap.objectID = ref->GetFormID();
                                        if (const char* name = ref->GetDisplayFullName(); name && name[0] != '\0') {
                                            snap.objectName = name;
                                        } else if (const auto* base = ref->GetBaseObject(); base && base->GetName()[0] != '\0') {
                                            snap.objectName = base->GetName();
                                        } else {
                                            snap.objectName = fmt::format("0x{:08X}", ref->GetFormID());
                                        }
                                    }
                                }
                            }
                        }
                    }

                    auto queueSnap = ActorQueue::BuildSnapshot();
                    const bool slAvailable = SexLabBridge::IsSexLabAvailable();

                    {
                        std::scoped_lock lock(g_stateMutex);
                        g_crosshair = std::move(snap);
                        g_queueSnapshot = std::move(queueSnap);
                        g_sexlabAvailable = slAvailable;
                    }
                });
            }
        }

        void OpenPopup() {
            if (!g_popupWindow) {
                return;
            }
            const auto cfg = Config::Get();
            g_popupWindow->BlockUserInput = cfg.pauseGameInPopup;
            g_popupFurnitureMode = std::clamp(cfg.defaultFurniture, 0, 2);
            g_useCenterObject = false;
            g_editQuickTagsMode = false;
            RefreshGameSnapshotAsync();
            g_popupWindow->IsOpen = true;
        }

        bool IsBlockedGameplayMenuOpen() {
            auto* ui = RE::UI::GetSingleton();
            if (!ui) {
                return true;
            }
            if (ui->GameIsPaused()) {
                return true;
            }
            static constexpr std::array<std::string_view, 11> kBlockingMenus = {
                RE::MainMenu::MENU_NAME,
                RE::LoadingMenu::MENU_NAME,
                RE::Console::MENU_NAME,
                RE::DialogueMenu::MENU_NAME,
                RE::InventoryMenu::MENU_NAME,
                RE::TweenMenu::MENU_NAME,
                RE::MapMenu::MENU_NAME,
                RE::MagicMenu::MENU_NAME,
                RE::FavoritesMenu::MENU_NAME,
                RE::JournalMenu::MENU_NAME,
                RE::RaceSexMenu::MENU_NAME
            };
            for (auto menuName : kBlockingMenus) {
                if (ui->IsMenuOpen(menuName)) {
                    return true;
                }
            }
            return false;
        }

        bool __stdcall OnInput(RE::InputEvent* event) {
            if (!event) {
                return false;
            }

            const bool listening = g_waitingForHotkey.load();
            const std::uint32_t boundKey = Config::Get().hotkey;

            for (auto* e = event; e != nullptr; e = e->next) {
                auto* btn = e->AsButtonEvent();
                if (!btn || !btn->IsDown()) {
                    continue;
                }
                if (btn->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
                    continue;
                }
                const auto scanCode = btn->GetIDCode();

                if (listening) {
                    g_waitingForHotkey.store(false);
                    if (scanCode == 0x01) {  // ESC cancels
                        SetStatusKey("status.hotkey_canceled", StatusKind::Neutral);
                    } else {
                        auto cfg = Config::Get();
                        cfg.hotkey = scanCode;
                        Config::Set(cfg);
                        Config::Save();
                        SetStatusBuilder(
                            [scanCode]() {
                                return Localization::Format("status.hotkey_bound", KeyNames::GetDXScanCodeName(scanCode));
                            },
                            StatusKind::Ok);
                    }
                    return true;
                }

                // ESC closes popup when open
                if (g_popupWindow && g_popupWindow->IsOpen && scanCode == 0x01) {
                    g_popupWindow->IsOpen = false;
                    return true;
                }

                if (scanCode == boundKey) {
                    if (g_popupWindow && g_popupWindow->IsOpen) {
                        g_popupWindow->IsOpen = false;
                        return true;
                    }
                    if (!IsBlockedGameplayMenuOpen() && !SKSEMenuFramework::IsAnyBlockingWindowOpened()) {
                        OpenPopup();
                        return true;
                    }
                }
            }

            return false;
        }

        void LaunchScene(
            std::vector<RE::FormID> actorIDs,
            const std::string& tags,
            RE::FormID centerID,
            bool autoCloseAllowed) {
            SetStatusKey("status.starting", StatusKind::Neutral);
            const int furn = g_popupFurnitureMode;
            const bool shouldClose = autoCloseAllowed && Config::Get().autoCloseOnStart;

            SexLabBridge::StartScene(
                std::move(actorIDs),
                tags,
                centerID,
                furn,
                [shouldClose](bool ok, const std::string& statusKey) {
                    SetStatusKey(statusKey, ok ? StatusKind::Ok : StatusKind::Error);
                    if (ok && shouldClose && g_popupWindow) {
                        g_popupWindow->IsOpen = false;
                    }
                });
        }

        void RenderStatusFooter() {
            std::function<std::string()> builder;
            StatusKind kind;
            {
                std::scoped_lock lock(g_stateMutex);
                builder = g_statusBuilder;
                kind = g_statusKind;
            }
            if (!builder) {
                return;
            }
            const std::string text = builder();
            if (text.empty()) {
                return;
            }
            ImGuiMCP::Separator();
            ImGuiMCP::ImVec4 color{ 0.85f, 0.85f, 0.85f, 1.0f };
            switch (kind) {
                case StatusKind::Ok:    color = { 0.45f, 0.92f, 0.55f, 1.0f }; break;
                case StatusKind::Warn:  color = { 0.98f, 0.82f, 0.35f, 1.0f }; break;
                case StatusKind::Error: color = { 0.98f, 0.42f, 0.42f, 1.0f }; break;
                default: break;
            }
            ImGuiMCP::TextColored(color, "%s", text.c_str());
        }

        void RenderFurnitureCombo(const char* label, int* mode) {
            const char* items[3] = {
                TR("tags.furniture_disabled"),
                TR("tags.furniture_allowed"),
                TR("tags.furniture_preferred")
            };
            const int cur = std::clamp(*mode, 0, 2);
            if (ImGuiMCP::BeginCombo(label, items[cur])) {
                for (int i = 0; i < 3; ++i) {
                    const bool selected = (i == cur);
                    if (ImGuiMCP::Selectable(items[i], selected)) {
                        *mode = i;
                    }
                    if (selected) {
                        ImGuiMCP::SetItemDefaultFocus();
                    }
                }
                ImGuiMCP::EndCombo();
            }
        }

        void __stdcall RenderPopup() {
            if (!g_popupWindow || !g_popupWindow->IsOpen) {
                return;
            }

            CrosshairSnapshot cross;
            std::vector<QueuedActorInfo> queueSnap;
            bool slOk = false;
            {
                std::scoped_lock lock(g_stateMutex);
                cross = g_crosshair;
                queueSnap = g_queueSnapshot;
                slOk = g_sexlabAvailable;
            }

            const auto cfg = Config::Get();
            const RE::FormID centerID = (g_useCenterObject && cross.objectID != 0) ? cross.objectID : 0;

            auto* vp = ImGuiMCP::GetMainViewport();
            if (vp) {
                const auto center = ImGuiMCP::ImGuiViewportManager::GetCenter(vp);
                ImGuiMCP::SetNextWindowPos(center, ImGuiMCP::ImGuiCond_Appearing, ImGuiMCP::ImVec2{ 0.5f, 0.5f });
            }
            ImGuiMCP::SetNextWindowSize(ImGuiMCP::ImVec2{ 560.0f, 500.0f }, ImGuiMCP::ImGuiCond_FirstUseEver);
            ImGuiMCP::SetNextWindowSizeConstraints(ImGuiMCP::ImVec2{ 440.0f, 340.0f }, ImGuiMCP::ImVec2{ 960.0f, 860.0f });

            bool isOpen = g_popupWindow->IsOpen.load();
            const std::string title = std::string(TR("popup.title")) + "##SimpleSexingPP_Popup";
            if (!ImGuiMCP::Begin(title.c_str(), &isOpen, ImGuiMCP::ImGuiWindowFlags_None)) {
                ImGuiMCP::End();
                g_popupWindow->IsOpen = isOpen;
                return;
            }
            g_popupWindow->IsOpen = isOpen;

            if (!slOk) {
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.42f, 0.42f, 1.0f }, "%s", TR("status.sexlab_missing"));
                ImGuiMCP::Separator();
            }

            // === 1. Crosshair Target ===
            ImGuiMCP::SeparatorText(TR("target.section"));
            if (cross.actorID != 0) {
                const auto nameLine = Localization::Format("target.name", cross.actorName);
                ImGuiMCP::TextUnformatted(nameLine.c_str());
                if (!cross.actorValid) {
                    ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.78f, 0.30f, 1.0f }, "%s", TR("target.invalid_warn"));
                }

                ImGuiMCP::BeginDisabled(!cross.actorValid);
                if (ImGuiMCP::Button(TR("target.start"))) {
                    LaunchScene({ 0x14, cross.actorID }, "", centerID, true);
                }
                ImGuiMCP::SameLine();
                if (ImGuiMCP::Button(TR("target.start_tags"))) {
                    LaunchScene({ 0x14, cross.actorID }, BuildEffectiveTags(cfg), centerID, true);
                }
                ImGuiMCP::EndDisabled();

                ImGuiMCP::SameLine();
                const bool inQueue = ActorQueue::Contains(cross.actorID);
                if (!inQueue) {
                    if (ImGuiMCP::Button(TR("target.add_queue"))) {
                        const auto res = ActorQueue::Add(cross.actorID);
                        switch (res) {
                            case QueueAddResult::Added:
                                SetStatusBuilder([n = cross.actorName]() { return Localization::Format("status.queue_added", n); }, StatusKind::Ok);
                                RefreshGameSnapshotAsync();
                                break;
                            case QueueAddResult::AlreadyInQueue:
                                SetStatusBuilder([n = cross.actorName]() { return Localization::Format("status.queue_already", n); }, StatusKind::Warn);
                                break;
                            case QueueAddResult::QueueFull:
                                SetStatusKey("status.queue_full", StatusKind::Warn);
                                break;
                            default:
                                SetStatusKey("status.invalid_actors", StatusKind::Error);
                                break;
                        }
                    }
                } else {
                    if (ImGuiMCP::Button(TR("target.remove_queue"))) {
                        if (ActorQueue::Remove(cross.actorID)) {
                            SetStatusBuilder([n = cross.actorName]() { return Localization::Format("status.queue_removed", n); }, StatusKind::Neutral);
                            RefreshGameSnapshotAsync();
                        }
                    }
                }
                ImGuiMCP::TextDisabled("%s", TR("target.self_hint"));
            } else {
                ImGuiMCP::TextDisabled("%s", TR("target.none"));
                if (ImGuiMCP::Button(TR("target.masturbate"))) {
                    LaunchScene({ 0x14 }, "Masturbation", centerID, true);
                }
                ImGuiMCP::SameLine();
                if (ImGuiMCP::Button(TR("target.masturbate_tags"))) {
                    LaunchScene({ 0x14 }, BuildEffectiveTags(cfg, true), centerID, true);
                }
            }

            ImGuiMCP::Spacing();

            // === 2. Actor Queue ===
            const auto queueHeader = Localization::Format("queue.section", queueSnap.size(), kMaxQueueSize);
            ImGuiMCP::SeparatorText(queueHeader.c_str());

            if (queueSnap.empty()) {
                ImGuiMCP::TextDisabled("%s", TR("queue.empty"));
            } else {
                for (std::size_t i = 0; i < queueSnap.size(); ++i) {
                    const auto& q = queueSnap[i];
                    ImGuiMCP::PushID(static_cast<int>(i));
                    if (ImGuiMCP::SmallButton(TR("common.remove"))) {
                        ActorQueue::Remove(q.formID);
                        SetStatusBuilder([n = q.name]() { return Localization::Format("status.queue_removed", n); }, StatusKind::Neutral);
                        RefreshGameSnapshotAsync();
                    }
                    ImGuiMCP::SameLine();
                    ImGuiMCP::Text("%zu. %s", i + 1, q.name.c_str());
                    if (q.isDead) {
                        ImGuiMCP::SameLine();
                        ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.42f, 0.42f, 1.0f }, "%s", TR("queue.status_dead"));
                    } else if (q.isDisabled) {
                        ImGuiMCP::SameLine();
                        ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.78f, 0.30f, 1.0f }, "%s", TR("queue.status_disabled"));
                    } else if (!q.isLoaded) {
                        ImGuiMCP::SameLine();
                        ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.78f, 0.30f, 1.0f }, "%s", TR("queue.status_unloaded"));
                    }
                    ImGuiMCP::PopID();
                }
            }

            ImGuiMCP::BeginDisabled(queueSnap.empty());
            if (ImGuiMCP::Button(TR("queue.summon"))) {
                SexLabBridge::SummonActorsToPlayer(
                    ActorQueue::GetIDs(),
                    cfg.summonDistance,
                    [](std::size_t count) {
                        if (count > 0) {
                            SetStatusBuilder([count]() { return Localization::Format("status.summoned", count); }, StatusKind::Ok);
                            RefreshGameSnapshotAsync();
                        } else {
                            SetStatusKey("status.summon_empty", StatusKind::Warn);
                        }
                    });
            }
            if (ImGuiMCP::IsItemHovered()) {
                ImGuiMCP::SetTooltip("%s", TR("queue.summon_tooltip"));
            }
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button(TR("queue.clear"))) {
                ActorQueue::Clear();
                SetStatusKey("status.queue_cleared", StatusKind::Neutral);
                RefreshGameSnapshotAsync();
            }
            ImGuiMCP::EndDisabled();

            ImGuiMCP::Spacing();
            const bool canWithPlayer = !queueSnap.empty() && queueSnap.size() <= 4;
            ImGuiMCP::TextDisabled("%s", TR("queue.with_player_label"));
            ImGuiMCP::BeginDisabled(!canWithPlayer);
            if (ImGuiMCP::Button(TR("queue.with_player_start"))) {
                std::vector<RE::FormID> ids;
                ids.push_back(0x14);
                const auto q = ActorQueue::GetIDs();
                ids.insert(ids.end(), q.begin(), q.end());
                LaunchScene(std::move(ids), "", centerID, true);
            }
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button(TR("queue.with_player_tags"))) {
                std::vector<RE::FormID> ids;
                ids.push_back(0x14);
                const auto q = ActorQueue::GetIDs();
                ids.insert(ids.end(), q.begin(), q.end());
                LaunchScene(std::move(ids), BuildEffectiveTags(cfg), centerID, true);
            }
            ImGuiMCP::EndDisabled();
            if (queueSnap.size() > 4) {
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.78f, 0.30f, 1.0f }, "%s", TR("queue.with_player_max_tip"));
            }

            ImGuiMCP::TextDisabled("%s", TR("queue.npc_only_label"));
            ImGuiMCP::BeginDisabled(queueSnap.empty());
            if (ImGuiMCP::Button(TR("queue.npc_only_start"))) {
                LaunchScene(ActorQueue::GetIDs(), "", centerID, true);
            }
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button(TR("queue.npc_only_tags"))) {
                LaunchScene(ActorQueue::GetIDs(), BuildEffectiveTags(cfg), centerID, true);
            }
            ImGuiMCP::EndDisabled();

            ImGuiMCP::Spacing();

            // === 3. Tags & Furniture ===
            ImGuiMCP::SeparatorText(TR("tags.section"));
            RenderFurnitureCombo(TR("tags.furniture"), &g_popupFurnitureMode);

            if (cross.objectID != 0) {
                const auto centerLabel = Localization::Format("tags.use_center", cross.objectName);
                ImGuiMCP::Checkbox(centerLabel.c_str(), &g_useCenterObject);
            }

            ImGuiMCP::TextDisabled("%s", TR("tags.chips_hint"));
            ImGuiMCP::SameLine();
            if (ImGuiMCP::SmallButton(g_editQuickTagsMode ? TR("tags.edit_done") : TR("tags.edit_buttons"))) {
                g_editQuickTagsMode = !g_editQuickTagsMode;
            }

            const float windowVisibleX2 = ImGuiMCP::GetWindowPos().x + ImGuiMCP::GetWindowContentRegionMax().x;
            const auto* style = ImGuiMCP::GetStyle();
            const float itemSpacingX = style ? style->ItemSpacing.x : 8.0f;
            auto nextCfg = cfg;
            bool quickTagsModified = false;

            for (std::size_t i = 0; i < cfg.quickTags.size(); ++i) {
                const auto& entry = cfg.quickTags[i];
                const int state = g_chipStates[entry.tag];
                const std::string label = FormatQuickTagLabel(entry, state, g_editQuickTagsMode);

                int pushedColors = 0;
                if (g_editQuickTagsMode) {
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, ImGuiMCP::ImVec4{ 0.48f, 0.22f, 0.18f, 1.0f });
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, ImGuiMCP::ImVec4{ 0.68f, 0.26f, 0.22f, 1.0f });
                    pushedColors = 2;
                } else if (state > 0) {
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, ImGuiMCP::ImVec4{ 0.16f, 0.52f, 0.28f, 1.0f });
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, ImGuiMCP::ImVec4{ 0.22f, 0.64f, 0.36f, 1.0f });
                    pushedColors = 2;
                } else if (state < 0) {
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, ImGuiMCP::ImVec4{ 0.62f, 0.20f, 0.20f, 1.0f });
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, ImGuiMCP::ImVec4{ 0.74f, 0.26f, 0.26f, 1.0f });
                    pushedColors = 2;
                }

                ImGuiMCP::PushID(static_cast<int>(i));
                if (ImGuiMCP::SmallButton(label.c_str())) {
                    if (g_editQuickTagsMode) {
                        auto it = std::find_if(nextCfg.quickTags.begin(), nextCfg.quickTags.end(),
                            [&](const QuickTagEntry& e) { return e.tag == entry.tag; });
                        if (it != nextCfg.quickTags.end()) {
                            const std::string removedName = !it->label.empty()
                                ? fmt::format("{} ({})", it->label, it->tag)
                                : it->tag;
                            nextCfg.quickTags.erase(it);
                            g_chipStates.erase(entry.tag);
                            quickTagsModified = true;
                            SetStatusBuilder([removedName]() {
                                return Localization::Format("status.tag_removed", removedName);
                            }, StatusKind::Neutral);
                        }
                    } else {
                        if (state == 0) g_chipStates[entry.tag] = 1;
                        else if (state > 0) g_chipStates[entry.tag] = -1;
                        else g_chipStates[entry.tag] = 0;
                    }
                }
                if (ImGuiMCP::IsItemHovered()) {
                    const auto tip = Localization::Format(
                        g_editQuickTagsMode ? "tags.tag_remove_tooltip" : "tags.tag_tooltip",
                        entry.tag);
                    ImGuiMCP::SetTooltip("%s", tip.c_str());
                }
                ImGuiMCP::PopID();

                if (pushedColors > 0) {
                    ImGuiMCP::PopStyleColor(pushedColors);
                }

                if (i + 1 < cfg.quickTags.size()) {
                    const auto& nextEntry = cfg.quickTags[i + 1];
                    const int nextState = g_chipStates[nextEntry.tag];
                    const std::string nextLabel = FormatQuickTagLabel(nextEntry, nextState, g_editQuickTagsMode);
                    const float nextWidth = ImGuiMCP::CalcTextSize(nextLabel.c_str()).x + (style ? style->FramePadding.x * 2.0f : 12.0f);
                    const float lastButtonX2 = ImGuiMCP::GetItemRectMax().x;
                    if (lastButtonX2 + itemSpacingX + nextWidth < windowVisibleX2) {
                        ImGuiMCP::SameLine();
                    }
                }
            }

            if (quickTagsModified) {
                Config::Set(nextCfg);
                Config::Save();
                g_settingsBufInitialized = false;
            }

            ImGuiMCP::Spacing();
            ImGuiMCP::InputTextWithHint(
                TR("tags.custom_label"),
                TR("tags.custom_hint"),
                g_customTagsBuf.data(),
                g_customTagsBuf.size());
            ImGuiMCP::InputTextWithHint(
                TR("tags.pin_label"),
                TR("tags.pin_label_hint"),
                g_pinLabelBuf.data(),
                g_pinLabelBuf.size());

            if (ImGuiMCP::Button(TR("tags.pin_button"))) {
                auto specs = ParseQuickTagSpecs(g_customTagsBuf.data());
                const std::string customLabelInput = Trim(g_pinLabelBuf.data());
                if (specs.size() == 1 && specs[0].label.empty() && !customLabelInput.empty()) {
                    specs[0].label = customLabelInput;
                }

                std::size_t added = 0;
                std::size_t renamed = 0;
                auto updatedCfg = Config::Get();
                for (const auto& spec : specs) {
                    if (spec.tag.empty()) {
                        continue;
                    }
                    if (auto* existing = FindTagCaseInsensitive(updatedCfg.quickTags, spec.tag)) {
                        if (!spec.label.empty() && existing->label != spec.label) {
                            existing->label = spec.label;
                            ++renamed;
                        }
                        continue;
                    }
                    updatedCfg.quickTags.push_back(spec);
                    g_chipStates[spec.tag] = 1;  // Auto-select newly pinned tag
                    ++added;
                }

                if (added > 0 || renamed > 0) {
                    Config::Set(updatedCfg);
                    Config::Save();
                    g_settingsBufInitialized = false;
                    g_pinLabelBuf[0] = '\0';
                    if (added > 0) {
                        SetStatusBuilder([added]() {
                            return Localization::Format("status.tag_pinned", added);
                        }, StatusKind::Ok);
                    } else {
                        SetStatusBuilder([renamed]() {
                            return Localization::Format("status.tag_renamed", renamed);
                        }, StatusKind::Ok);
                    }
                } else {
                    SetStatusKey("status.tag_pin_empty", StatusKind::Warn);
                }
            }
            if (ImGuiMCP::IsItemHovered()) {
                ImGuiMCP::SetTooltip("%s", TR("tags.pin_tooltip"));
            }
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button(TR("tags.clear"))) {
                g_chipStates.clear();
                g_customTagsBuf[0] = '\0';
                g_pinLabelBuf[0] = '\0';
            }

            const std::string effective = BuildEffectiveTags(cfg);
            if (effective.empty()) {
                ImGuiMCP::TextDisabled("%s", TR("tags.effective_none"));
            } else {
                const auto effLine = Localization::Format("tags.effective", effective);
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.60f, 0.85f, 1.0f, 1.0f }, "%s", effLine.c_str());
            }

            RenderStatusFooter();
            ImGuiMCP::End();
        }

        void __stdcall RenderSettings() {
            auto cfg = Config::Get();
            if (!g_settingsBufInitialized) {
                const auto joined = JoinQuickTagsForEdit(cfg.quickTags);
                std::strncpy(g_quickTagsEditBuf.data(), joined.c_str(), g_quickTagsEditBuf.size() - 1);
                g_quickTagsEditBuf[g_quickTagsEditBuf.size() - 1] = '\0';
                g_settingsBufInitialized = true;
            }

            bool dirty = false;

            // === Language ===
            ImGuiMCP::SeparatorText(TR("settings.header_lang"));
            const auto langs = Localization::GetAvailableLanguages();
            const auto curInfo = Localization::GetCurrentInfo();
            if (ImGuiMCP::BeginCombo(TR("settings.language"), curInfo.displayName.c_str())) {
                for (const auto& lang : langs) {
                    const bool selected = (lang.code == curInfo.code);
                    const std::string itemLabel = fmt::format("{} ({})", lang.displayName, lang.code);
                    if (ImGuiMCP::Selectable(itemLabel.c_str(), selected)) {
                        if (Localization::SetLanguage(lang.code)) {
                            cfg.language = lang.code;
                            dirty = true;
                        }
                    }
                    if (selected) {
                        ImGuiMCP::SetItemDefaultFocus();
                    }
                }
                ImGuiMCP::EndCombo();
            }
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button(TR("settings.lang_reload"))) {
                const auto count = Localization::ReloadLanguages(cfg.language);
                SetStatusBuilder([count]() { return Localization::Format("status.lang_reloaded", count); }, StatusKind::Ok);
            }
            const auto authorLine = Localization::Format("settings.lang_author", curInfo.author);
            ImGuiMCP::TextDisabled("%s", authorLine.c_str());
            ImGuiMCP::TextWrapped("%s", TR("settings.lang_hint"));
            ImGuiMCP::TextDisabled("%s", TR("settings.lang_restart_note"));

            ImGuiMCP::Spacing();

            // === Controls ===
            ImGuiMCP::SeparatorText(TR("settings.header_controls"));
            const auto hkLine = Localization::Format("settings.hotkey", KeyNames::GetDXScanCodeName(cfg.hotkey));
            ImGuiMCP::TextUnformatted(hkLine.c_str());
            if (g_waitingForHotkey.load()) {
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.85f, 0.35f, 1.0f }, "%s", TR("settings.hotkey_listening"));
            } else {
                if (ImGuiMCP::Button(TR("settings.hotkey_change"))) {
                    g_waitingForHotkey.store(true);
                }
                ImGuiMCP::SameLine();
                if (ImGuiMCP::Button(TR("settings.hotkey_reset"))) {
                    cfg.hotkey = kDefaultHotkey;
                    dirty = true;
                    SetStatusBuilder(
                        []() {
                            return Localization::Format("status.hotkey_bound", KeyNames::GetDXScanCodeName(kDefaultHotkey));
                        },
                        StatusKind::Ok);
                }
            }

            int furnMode = cfg.defaultFurniture;
            RenderFurnitureCombo(TR("settings.default_furniture"), &furnMode);
            if (furnMode != cfg.defaultFurniture) {
                cfg.defaultFurniture = furnMode;
                dirty = true;
            }

            if (ImGuiMCP::Checkbox(TR("settings.pause_game"), &cfg.pauseGameInPopup)) {
                if (g_popupWindow) {
                    g_popupWindow->BlockUserInput = cfg.pauseGameInPopup;
                }
                dirty = true;
            }
            if (ImGuiMCP::Checkbox(TR("settings.auto_close"), &cfg.autoCloseOnStart)) {
                dirty = true;
            }
            if (ImGuiMCP::SliderFloat(TR("settings.summon_distance"), &cfg.summonDistance, 60.0f, 300.0f, "%.0f")) {
                dirty = true;
            }

            ImGuiMCP::Spacing();

            // === Quick Tag Presets ===
            ImGuiMCP::SeparatorText(TR("settings.header_tags"));
            if (ImGuiMCP::InputText(TR("settings.quick_tags"), g_quickTagsEditBuf.data(), g_quickTagsEditBuf.size())) {
                auto parsed = ParseQuickTagSpecs(g_quickTagsEditBuf.data());
                if (!parsed.empty()) {
                    cfg.quickTags = std::move(parsed);
                    dirty = true;
                }
            }
            ImGuiMCP::TextDisabled("%s", TR("settings.quick_tags_hint"));
            if (ImGuiMCP::Button(TR("settings.quick_tags_reset"))) {
                cfg.quickTags = PluginConfig::DefaultQuickTags();
                const auto joined = JoinQuickTagsForEdit(cfg.quickTags);
                std::strncpy(g_quickTagsEditBuf.data(), joined.c_str(), g_quickTagsEditBuf.size() - 1);
                g_quickTagsEditBuf[g_quickTagsEditBuf.size() - 1] = '\0';
                dirty = true;
            }

            ImGuiMCP::Spacing();
            if (ImGuiMCP::Button(TR("settings.save"))) {
                Config::Set(cfg);
                if (Config::Save()) {
                    SetStatusKey("settings.saved", StatusKind::Ok);
                }
            }
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button(TR("settings.open_popup"))) {
                OpenPopup();
            }

            if (dirty) {
                Config::Set(cfg);
                Config::Save();
            }

            ImGuiMCP::Spacing();
            ImGuiMCP::SeparatorText(TR("settings.header_status"));
            bool slOk = false;
            {
                std::scoped_lock lock(g_stateMutex);
                slOk = g_sexlabAvailable;
            }
            if (slOk) {
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.45f, 0.92f, 0.55f, 1.0f }, "%s", TR("settings.sexlab_ok"));
            } else {
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 0.98f, 0.78f, 0.30f, 1.0f }, "%s", TR("settings.sexlab_missing"));
            }

            RenderStatusFooter();
        }
    }

    bool Initialize() {
        if (!SKSEMenuFramework::IsInstalled()) {
            spdlog::error("SKSE Menu Framework (SKSEMenuFramework.dll) is not installed. UI disabled.");
            return false;
        }

        const auto cfg = Config::Get();
        g_popupFurnitureMode = std::clamp(cfg.defaultFurniture, 0, 2);

        SKSEMenuFramework::SetSection(TR("plugin.section"));
        SKSEMenuFramework::AddSectionItem(TR("plugin.settings_item"), RenderSettings);

        g_popupWindow = SKSEMenuFramework::AddWindow(RenderPopup, cfg.pauseGameInPopup);
        if (!g_popupWindow) {
            spdlog::error("Failed to register SKSEMenuFramework popup window.");
            return false;
        }
        g_popupWindow->IsOpen = false;

        g_inputEvent = SKSEMenuFramework::AddInputEvent(OnInput);
        SetStatusKey("status.ready", StatusKind::Neutral);

        {
            std::scoped_lock lock(g_stateMutex);
            g_sexlabAvailable = SexLabBridge::IsSexLabAvailable();
        }

        spdlog::info("SimpleSexingPP UI initialized via SKSE Menu Framework.");
        return true;
    }

    void OnGameReset() {
        g_waitingForHotkey.store(false);
        g_editQuickTagsMode = false;
        if (g_popupWindow) {
            g_popupWindow->IsOpen = false;
        }
        g_useCenterObject = false;
        ActorQueue::Clear();
        std::scoped_lock lock(g_stateMutex);
        g_crosshair = {};
        g_queueSnapshot.clear();
        g_sexlabAvailable = SexLabBridge::IsSexLabAvailable();
    }
}
