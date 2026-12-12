#ifndef GIRIGARA_SCENE_SCENE_MANAGER_H
#define GIRIGARA_SCENE_SCENE_MANAGER_H

#include <memory>
#include <functional>
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <thread>
#include <cstdint>
#include <tuple>
#include <typeindex>
#include <type_traits>
#include <optional>
#include <atomic>

#include <Core/Export.h>
#include <Core/Identifiable.h>
#include <Core/MoveOnlyTask.h>
#include <Core/CoreContext.h>
#include <Scene/Scene.h>
#include <Scene/SceneTransition.h>
#include <Event/EventBus.h>

using SceneID = uint64_t;

struct SceneSlot {
    SceneID id = 0;
    std::string tag;
    std::unique_ptr<Scene> scene;
    SceneExecutionMode execMode = SceneExecutionMode::MainThread;
    int fixedTickRate = 60;         // 該場景獨立的邏輯更新頻率 (Hz)，0 表示跟隨傳入 rawDt
    float accumulator = 0.0f;       // 獨立時間累加器
    bool active = true;

    // 若 execMode == DedicatedThread，則由專屬背景執行緒獨立推進時鐘
    std::jthread dedicatedWorker;
};

enum class SceneStackRetention {
    RebuildOnPop,     // 預設：切走時銷毀實體，僅保留 factory 供 popScene() 時重建
    SuspendInMemory   // 狀態敏感：切走時保留實體與 UIContainer，popScene() 時原樣喚醒
};

struct SceneStackEntry {
    std::type_index typeIndex = std::type_index(typeid(void));
    std::string tag;
    SceneStackRetention retention = SceneStackRetention::RebuildOnPop;
    bool keepUpdatingWhenSuspended = false;

    std::function<std::unique_ptr<Scene>()> factory;
    std::unique_ptr<SceneSlot> suspendedSlot;
    SceneID suspendedSceneId = 0; // 若 keepUpdatingWhenSuspended == true，保留於 m_scenes 中繼續步進
#ifndef GIRIGARA_SERVER
    std::unique_ptr<UIContainer> suspendedUI;
#endif
};

class GIRIGARA_API SceneManager : public Identifiable {
public:
    explicit SceneManager(CoreContext& ctx,
                          SceneBackStackPolicy backStackPolicy = SceneBackStackPolicy::RebuildOnPop);
    ~SceneManager() override;

    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;

    // 推進所有非 DedicatedThread 的場景（MainThread 與 ThreadPoolTask 並行計算）
    void update(float rawDt);
    void applyPendingOperations();

    // ★ 返回堆疊策略設定（無頭伺服器與純遊戲可設為 Disabled，UI 導覽類軟體可啟用）
    void setBackStackPolicy(SceneBackStackPolicy policy);
    SceneBackStackPolicy getBackStackPolicy() const noexcept { return m_backStackPolicy; }

    // ★ 轉場設定與查詢 API
    void setDefaultTransition(const SceneTransitionConfig& config) { m_defaultTransition = config; }
    const SceneTransitionConfig& getDefaultTransition() const noexcept { return m_defaultTransition; }
    void setTransitionsEnabled(bool enabled) noexcept { m_defaultTransition.enabled = enabled; }
    bool isTransitionsEnabled() const noexcept { return m_defaultTransition.enabled; }

    bool isTransitioning() const noexcept {
        return m_isTransitioningAtomic.load(std::memory_order_acquire);
    }
    TransitionPhase getTransitionPhase() const noexcept { return m_activeTransition.phase; }
    float getTransitionLoadProgress() const noexcept;

    // 多資源背景載入同步：背景任務持有此 RAII 票券，全部釋放後才允許離開過場停留階段
    TransitionLoadToken acquireTransitionLoadToken();

    // ★ 提前預載入過場場景（獨立於返回堆疊之外，絕不進入 m_sceneStack）
    template<typename T, typename... Args>
    void preloadInterstitialScene(const std::string& key, Args&&... args) {
        auto creator = makeOneShotSceneCreator<T>(std::forward<Args>(args)...);
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pendingOps.push_back([this, key, creator = std::move(creator)]() mutable {
            auto scene = creator();
            if (!scene) return;
            scene->setName(key);
            registerPreloadedInterstitialImmediate(key, std::move(scene));
        });
    }

    void unloadInterstitialScene(const std::string& key);

    // ★ 多場景並行掛載 API（MMORPG 多地圖 / 客戶端多視角同構核心）
    template<typename T, typename... Args>
    SceneID mountScene(const std::string& tag,
                       SceneExecutionMode mode = SceneExecutionMode::ThreadPoolTask,
                       int fixedTickRate = 60,
                       Args&&... args) {
        auto scenePtr = std::make_unique<T>(m_ctx, *this, std::forward<Args>(args)...);
        if (!tag.empty()) {
            scenePtr->setName(tag);
        }
        SceneID newId = scenePtr->getID().get();

        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pendingOps.push_back([this, newId, tag, mode, fixedTickRate, s = std::move(scenePtr)]() mutable {
            auto slot = std::make_unique<SceneSlot>();
            slot->id = newId;
            slot->tag = std::move(tag);
            slot->scene = std::move(s);
            slot->execMode = mode;
            slot->fixedTickRate = fixedTickRate;

            slot->scene->onEnter();

            if (mode == SceneExecutionMode::DedicatedThread) {
                startDedicatedLoop(*slot);
            }

            std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
            m_scenes.push_back(std::move(slot));
        });

        return newId;
    }

    void unmountScene(SceneID id);
    void unmountAllScenes();

    // 查詢特定場景（供多視口 Viewport 渲染或 GM 監控綁定）
    Scene* getScene(SceneID id) const;
    Scene* findSceneByTag(const std::string& tag) const;
    std::vector<SceneID> getMountedSceneIDs() const;

    // 執行緒安全網路路由：將封包投遞至目標場景的收件匣
    bool routeNetMessage(SceneID targetSceneId, SceneNetMessage msg) const;

    // ★ 向下相容單一主場景切換（自動清空舊場景與返回堆疊，並設為新的根場景）
    template<typename T, typename... Args>
    void switchScene(Args&&... args) {
        switchSceneWithTransition<T>(m_defaultTransition, std::forward<Args>(args)...);
    }

    template<typename T, typename... Args>
    void switchSceneWithTransition(const SceneTransitionConfig& transitionCfg, Args&&... args) {
        auto factory = makeSceneFactory<T>(args...);
        auto creator = makeOneShotSceneCreator<T>(std::forward<Args>(args)...);
        const auto typeIdx = std::type_index(typeid(T));

        MoveOnlyTask commitAction = [this, typeIdx,
                                     factory = std::move(factory),
                                     creator = std::move(creator)]() mutable {
            auto scenePtr = creator();
            if (!scenePtr) return;
            const SceneID newId = scenePtr->getID().get();

            stopAndClearAllImmediate();

            if (m_backStackPolicy != SceneBackStackPolicy::Disabled) {
                SceneStackEntry entry;
                entry.typeIndex = typeIdx;
                entry.tag = "PrimaryScene";
                entry.retention = (m_backStackPolicy == SceneBackStackPolicy::SuspendInMemory)
                                      ? SceneStackRetention::SuspendInMemory
                                      : SceneStackRetention::RebuildOnPop;
                entry.factory = std::move(factory);
                m_sceneStack.push_back(std::move(entry));
            }

            activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(scenePtr), nullptr);
        };

        enqueueTransitionOrCommit(transitionCfg, std::move(commitAction));
    }

    // ★ 壓入下一級場景至返回堆疊（支援 RebuildOnPop / SuspendInMemory 混合模式與 ClearTop 防循環溢出）
    template<typename T, typename... Args>
    void pushScene(SceneStackRetention retention, bool keepUpdatingWhenSuspended, Args&&... args) {
        pushSceneWithTransition<T>(m_defaultTransition, retention, keepUpdatingWhenSuspended,
                                   std::forward<Args>(args)...);
    }

    template<typename T, typename... Args>
    void pushScene(Args&&... args) {
        const SceneStackRetention defaultRetention =
            (m_backStackPolicy == SceneBackStackPolicy::SuspendInMemory)
                ? SceneStackRetention::SuspendInMemory
                : SceneStackRetention::RebuildOnPop;
        pushSceneWithTransition<T>(m_defaultTransition, defaultRetention, false,
                                   std::forward<Args>(args)...);
    }

    template<typename T, typename... Args>
    void pushSceneWithTransition(const SceneTransitionConfig& transitionCfg,
                                 SceneStackRetention retention,
                                 bool keepUpdatingWhenSuspended,
                                 Args&&... args) {
        auto factory = makeSceneFactory<T>(args...);
        auto creator = makeOneShotSceneCreator<T>(std::forward<Args>(args)...);
        const auto typeIdx = std::type_index(typeid(T));

        MoveOnlyTask commitAction = [this, typeIdx, retention, keepUpdatingWhenSuspended,
                                     factory = std::move(factory),
                                     creator = std::move(creator)]() mutable {
            // 若返回堆疊已停用（例如無頭伺服器或純遊戲直切模式），退化為原地替換主場景
            if (m_backStackPolicy == SceneBackStackPolicy::Disabled) {
                auto scenePtr = creator();
                if (!scenePtr) return;
                const SceneID newId = scenePtr->getID().get();
                destroyCurrentPrimaryImmediate();
                activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(scenePtr), nullptr);
                return;
            }

            // ClearTop 防循環溢出：若堆疊下層已存在同型別場景，直接回捲至該層
            for (std::size_t i = 0; i + 1 < m_sceneStack.size(); ++i) {
                if (m_sceneStack[i].typeIndex == typeIdx) {
                    unwindStackToIndexImmediate(i);
                    return;
                }
            }

            auto scenePtr = creator();
            if (!scenePtr) return;
            const SceneID newId = scenePtr->getID().get();

            // 將本次 push 指定的保留策略套用於即將被壓入下層的目前頂端場景
            if (!m_sceneStack.empty()) {
                m_sceneStack.back().retention = retention;
                m_sceneStack.back().keepUpdatingWhenSuspended = keepUpdatingWhenSuspended;
            }

            const bool shouldSuspendUI = suspendOrDestroyCurrentTopImmediate();

            SceneStackEntry entry;
            entry.typeIndex = typeIdx;
            entry.tag = "PrimaryScene";
            entry.retention = (m_backStackPolicy == SceneBackStackPolicy::SuspendInMemory)
                                  ? SceneStackRetention::SuspendInMemory
                                  : SceneStackRetention::RebuildOnPop;
            entry.keepUpdatingWhenSuspended = false;
            entry.factory = std::move(factory);
            m_sceneStack.push_back(std::move(entry));

            enforceMaxStackDepthImmediate();
#ifndef GIRIGARA_SERVER
            // 必須在 push_back 與 enforceMaxStackDepthImmediate 之後才取得指標，避免 vector 擴容/搬移造成懸空指標
            std::unique_ptr<UIContainer>* suspendUiTarget =
                (shouldSuspendUI && m_sceneStack.size() >= 2)
                    ? &m_sceneStack[m_sceneStack.size() - 2].suspendedUI
                    : nullptr;
            activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(scenePtr), suspendUiTarget);
#else
            (void)shouldSuspendUI;
            activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(scenePtr), nullptr);
#endif
        };

        enqueueTransitionOrCommit(transitionCfg, std::move(commitAction));
    }

    template<typename T, typename... Args>
    void pushSceneWithTransition(const SceneTransitionConfig& transitionCfg, Args&&... args) {
        const SceneStackRetention defaultRetention =
            (m_backStackPolicy == SceneBackStackPolicy::SuspendInMemory)
                ? SceneStackRetention::SuspendInMemory
                : SceneStackRetention::RebuildOnPop;
        pushSceneWithTransition<T>(transitionCfg, defaultRetention, false,
                                   std::forward<Args>(args)...);
    }

    // ★ 平級切換：原地替換堆疊頂端場景，不驚動上一級場景
    template<typename T, typename... Args>
    void replaceTopScene(Args&&... args) {
        replaceTopSceneWithTransition<T>(m_defaultTransition, std::forward<Args>(args)...);
    }

    template<typename T, typename... Args>
    void replaceTopSceneWithTransition(const SceneTransitionConfig& transitionCfg, Args&&... args) {
        auto factory = makeSceneFactory<T>(args...);
        auto creator = makeOneShotSceneCreator<T>(std::forward<Args>(args)...);
        const auto typeIdx = std::type_index(typeid(T));

        MoveOnlyTask commitAction = [this, typeIdx,
                                     factory = std::move(factory),
                                     creator = std::move(creator)]() mutable {
            auto scenePtr = creator();
            if (!scenePtr) return;
            const SceneID newId = scenePtr->getID().get();

            destroyCurrentPrimaryImmediate();
            if (m_backStackPolicy != SceneBackStackPolicy::Disabled) {
                if (!m_sceneStack.empty()) {
                    destroySuspendedEntryImmediate(m_sceneStack.back());
                    m_sceneStack.pop_back();
                }

                SceneStackEntry entry;
                entry.typeIndex = typeIdx;
                entry.tag = "PrimaryScene";
                entry.retention = (m_backStackPolicy == SceneBackStackPolicy::SuspendInMemory)
                                      ? SceneStackRetention::SuspendInMemory
                                      : SceneStackRetention::RebuildOnPop;
                entry.factory = std::move(factory);
                m_sceneStack.push_back(std::move(entry));
            }

            activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(scenePtr), nullptr);
        };

        enqueueTransitionOrCommit(transitionCfg, std::move(commitAction));
    }

    // ★ 退回返回堆疊上一級場景
    bool popScene();
    bool popScene(const SceneTransitionConfig& transitionCfg);
    bool canPopScene() const noexcept;
    std::size_t getBackStackDepth() const noexcept;
    void setMaxStackDepth(std::size_t maxDepth) noexcept { m_maxStackDepth = maxDepth < 2 ? 2 : maxDepth; }

    Scene* getCurrentScene() const;

private:
    struct InterstitialSceneSlot {
        std::unique_ptr<Scene> scene;
#ifndef GIRIGARA_SERVER
        std::unique_ptr<UIContainer> cachedUI;
#endif
        bool active = false;
    };

    struct PendingTransitionRequest {
        SceneTransitionConfig config;
        MoveOnlyTask commitAction;
    };

    struct ActiveTransition {
        SceneTransitionConfig config;
        MoveOnlyTask commitAction;
        TransitionPhase phase = TransitionPhase::None;
        float phaseElapsed = 0.0f;
        bool committed = false;
        bool interstitialActive = false;
        std::string activeInterstitialSceneKey;
        std::shared_ptr<TransitionLoadTracker> loadTracker;
    };

    template<typename T, typename... Args>
    std::function<std::unique_ptr<Scene>()> makeSceneFactory(const Args&... args) {
        if constexpr ((std::is_copy_constructible_v<std::decay_t<Args>> && ...)) {
            auto argTuple = std::make_tuple(args...);
            return [this, argTuple = std::move(argTuple)]() -> std::unique_ptr<Scene> {
                return std::apply([this](const auto&... captured) {
                    return std::make_unique<T>(m_ctx, *this, captured...);
                }, argTuple);
            };
        } else {
            return {};
        }
    }

    template<typename T, typename... Args>
    std::function<std::unique_ptr<Scene>()> makeOneShotSceneCreator(Args&&... args) {
        using TupleType = std::tuple<
            std::conditional_t<
                std::is_lvalue_reference_v<Args> && !std::is_copy_constructible_v<std::decay_t<Args>>,
                Args,
                std::decay_t<Args>
            >...
        >;
        auto argTuple = std::make_shared<TupleType>(std::forward<Args>(args)...);
        return [this, argTuple = std::move(argTuple)]() -> std::unique_ptr<Scene> {
            return [&]<std::size_t... Is>(std::index_sequence<Is...>) {
                return std::make_unique<T>(
                    m_ctx, *this,
                    std::forward<std::tuple_element_t<Is, TupleType>>(std::get<Is>(*argTuple))...
                );
            }(std::index_sequence_for<Args...>{});
        };
    }

    void bindBackNavigationEvent();
    void unbindBackNavigationEvent();
    void enqueueTransitionOrCommit(const SceneTransitionConfig& cfg, MoveOnlyTask commitAction);
    void beginTransitionImmediate(SceneTransitionConfig cfg, MoveOnlyTask commitAction);
    void stepTransition(float rawDt);
    void executeCommitForActiveTransition();
    void publishTransitionState(float progress);
    void registerPreloadedInterstitialImmediate(const std::string& key, std::unique_ptr<Scene> scene);
    void activateInterstitialSceneIfPresent(const std::string& key);
    void deactivateActiveInterstitialScene();
    void clearAllInterstitialScenesImmediate();

    void stepSlot(SceneSlot& slot, float rawDt);
    void startDedicatedLoop(SceneSlot& slot);
    void stopAndClearAllImmediate();
    void destroyCurrentPrimaryImmediate();
    void destroySuspendedEntryImmediate(SceneStackEntry& entry);
    bool suspendOrDestroyCurrentTopImmediate();
    void activateNewPrimaryImmediate(SceneID newId, std::string tag, std::unique_ptr<Scene> scene,
                                     std::unique_ptr<UIContainer>* outSuspendedUI);
    void restoreTopStackEntryImmediate();
    void unwindStackToIndexImmediate(std::size_t targetIndex);
    void enforceMaxStackDepthImmediate();

    CoreContext& m_ctx;
    SceneBackStackPolicy m_backStackPolicy = SceneBackStackPolicy::RebuildOnPop;
    bool m_backNavBound = false;

    mutable std::mutex m_scenesMutex;
    std::vector<std::unique_ptr<SceneSlot>> m_scenes;
    SceneID m_primarySceneId = 0;

    // 混合式場景返回堆疊（僅在 m_backStackPolicy != Disabled 時使用）
    std::vector<SceneStackEntry> m_sceneStack;
    std::size_t m_maxStackDepth = 16;

    // 轉場狀態機與預載過場場景（獨立於返回堆疊）
    SceneTransitionConfig m_defaultTransition{};
    ActiveTransition m_activeTransition{};
    std::optional<PendingTransitionRequest> m_queuedTransition;
    std::atomic<bool> m_isTransitioningAtomic{false};
    bool m_silentDisposeOldUI = false;
    std::unordered_map<std::string, InterstitialSceneSlot> m_interstitialScenes;

    std::mutex m_pendingMutex;
    std::vector<MoveOnlyTask> m_pendingOps;
};

#endif // GIRIGARA_SCENE_SCENE_MANAGER_H
