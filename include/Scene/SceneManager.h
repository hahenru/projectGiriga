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

#include <Core/Export.h>
#include <Core/Identifiable.h>
#include <Core/MoveOnlyTask.h>
#include <Core/CoreContext.h>
#include <Scene/Scene.h>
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
    std::unique_ptr<UIContainer> suspendedUI;
};

class GIRIGARA_API SceneManager : public Identifiable {
public:
    explicit SceneManager(CoreContext& ctx);
    ~SceneManager() override;

    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;

    // 推進所有非 DedicatedThread 的場景（MainThread 與 ThreadPoolTask 並行計算）
    void update(float rawDt);
    void applyPendingOperations();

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
        auto factory = makeSceneFactory<T>(args...);
        auto scenePtr = std::make_unique<T>(m_ctx, *this, std::forward<Args>(args)...);
        SceneID newId = scenePtr->getID().get();

        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pendingOps.push_back([this, newId, typeIdx = std::type_index(typeid(T)),
                                factory = std::move(factory), s = std::move(scenePtr)]() mutable {
            stopAndClearAllImmediate();

            SceneStackEntry entry;
            entry.typeIndex = typeIdx;
            entry.tag = "PrimaryScene";
            entry.retention = SceneStackRetention::RebuildOnPop;
            entry.factory = std::move(factory);
            m_sceneStack.push_back(std::move(entry));

            activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(s), nullptr);
        });
    }

    // ★ 壓入下一級場景至返回堆疊（支援 RebuildOnPop / SuspendInMemory 混合模式與 ClearTop 防循環溢出）
    template<typename T, typename... Args>
    void pushScene(SceneStackRetention retention, bool keepUpdatingWhenSuspended, Args&&... args) {
        auto factory = makeSceneFactory<T>(args...);
        auto scenePtr = std::make_unique<T>(m_ctx, *this, std::forward<Args>(args)...);
        SceneID newId = scenePtr->getID().get();

        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pendingOps.push_back([this, newId, typeIdx = std::type_index(typeid(T)),
                                retention, keepUpdatingWhenSuspended,
                                factory = std::move(factory), s = std::move(scenePtr)]() mutable {
            // ClearTop 防循環溢出：若堆疊下層已存在同型別場景，直接回捲至該層
            for (std::size_t i = 0; i + 1 < m_sceneStack.size(); ++i) {
                if (m_sceneStack[i].typeIndex == typeIdx) {
                    unwindStackToIndexImmediate(i);
                    return;
                }
            }

            std::unique_ptr<UIContainer>* suspendUiTarget = suspendOrDestroyCurrentTopImmediate();

            SceneStackEntry entry;
            entry.typeIndex = typeIdx;
            entry.tag = "PrimaryScene";
            entry.retention = retention;
            entry.keepUpdatingWhenSuspended = keepUpdatingWhenSuspended;
            entry.factory = std::move(factory);
            m_sceneStack.push_back(std::move(entry));

            enforceMaxStackDepthImmediate();
            activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(s), suspendUiTarget);
        });
    }

    template<typename T, typename... Args>
    void pushScene(Args&&... args) {
        pushScene<T>(SceneStackRetention::RebuildOnPop, false, std::forward<Args>(args)...);
    }

    // ★ 平級切換：原地替換堆疊頂端場景，不驚動上一級場景
    template<typename T, typename... Args>
    void replaceTopScene(Args&&... args) {
        auto factory = makeSceneFactory<T>(args...);
        auto scenePtr = std::make_unique<T>(m_ctx, *this, std::forward<Args>(args)...);
        SceneID newId = scenePtr->getID().get();

        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pendingOps.push_back([this, newId, typeIdx = std::type_index(typeid(T)),
                                factory = std::move(factory), s = std::move(scenePtr)]() mutable {
            destroyCurrentPrimaryImmediate();
            if (!m_sceneStack.empty()) {
                destroySuspendedEntryImmediate(m_sceneStack.back());
                m_sceneStack.pop_back();
            }

            SceneStackEntry entry;
            entry.typeIndex = typeIdx;
            entry.tag = "PrimaryScene";
            entry.retention = SceneStackRetention::RebuildOnPop;
            entry.factory = std::move(factory);
            m_sceneStack.push_back(std::move(entry));

            activateNewPrimaryImmediate(newId, "PrimaryScene", std::move(s), nullptr);
        });
    }

    // ★ 退回返回堆疊上一級場景
    bool popScene();
    bool canPopScene() const noexcept;
    std::size_t getBackStackDepth() const noexcept;
    void setMaxStackDepth(std::size_t maxDepth) noexcept { m_maxStackDepth = maxDepth < 2 ? 2 : maxDepth; }

    Scene* getCurrentScene() const;

private:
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

    void bindBackNavigationEvent();
    void stepSlot(SceneSlot& slot, float rawDt);
    void startDedicatedLoop(SceneSlot& slot);
    void stopAndClearAllImmediate();
    void destroyCurrentPrimaryImmediate();
    void destroySuspendedEntryImmediate(SceneStackEntry& entry);
    std::unique_ptr<UIContainer>* suspendOrDestroyCurrentTopImmediate();
    void activateNewPrimaryImmediate(SceneID newId, std::string tag, std::unique_ptr<Scene> scene,
                                     std::unique_ptr<UIContainer>* outSuspendedUI);
    void restoreTopStackEntryImmediate();
    void unwindStackToIndexImmediate(std::size_t targetIndex);
    void enforceMaxStackDepthImmediate();

    CoreContext& m_ctx;

    mutable std::mutex m_scenesMutex;
    std::vector<std::unique_ptr<SceneSlot>> m_scenes;
    SceneID m_primarySceneId = 0;

    // 混合式場景返回堆疊（僅於主執行緒安全點 applyPendingOperations 修改）
    std::vector<SceneStackEntry> m_sceneStack;
    std::size_t m_maxStackDepth = 16;

    std::mutex m_pendingMutex;
    std::vector<MoveOnlyTask> m_pendingOps;
};

#endif // GIRIGARA_SCENE_SCENE_MANAGER_H