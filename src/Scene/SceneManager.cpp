#include <Scene/SceneManager.h>
#include <UI/UIContainer.h>
#include <algorithm>
#include <chrono>
#include <future>

SceneManager::SceneManager(CoreContext& ctx)
    : m_ctx(ctx) {
    bindBackNavigationEvent();
}

SceneManager::~SceneManager() {
    if (m_ctx.eventBus) {
        m_ctx.eventBus->unsubscribeByOwner(getID());
    }
    stopAndClearAllImmediate();
}

void SceneManager::bindBackNavigationEvent() {
    if (!m_ctx.eventBus) return;
    // 第二順位（排在 UIManager subscribePriority 之後）：僅派發給目前堆疊最頂層場景
    m_ctx.eventBus->subscribe<BackNavigationEvent>([this](BackNavigationEvent& e) {
        if (e.isHandled || e.isBlocked) return;

        if (Scene* topScene = getCurrentScene()) {
            if (topScene->onBackNavigation(static_cast<int>(e.phase), e.progress, e.swipeEdge)) {
                e.isHandled = true;
                return;
            }
        }

        if (e.phase == BackNavigationPhase::Invoked && canPopScene()) {
            if (popScene()) {
                e.isHandled = true;
            }
        }
    }, getID());
}

void SceneManager::unmountScene(SceneID id) {
    std::lock_guard<std::mutex> lock(m_pendingMutex);
    m_pendingOps.push_back([this, id]() {
        std::unique_ptr<SceneSlot> removedSlot;
        {
            std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
            auto it = std::find_if(m_scenes.begin(), m_scenes.end(),
                                   [id](const auto& s) { return s->id == id; });
            if (it == m_scenes.end()) return;

            removedSlot = std::move(*it);
            m_scenes.erase(it);
            if (m_primarySceneId == id) {
                m_primarySceneId = m_scenes.empty() ? 0 : m_scenes.front()->id;
            }
        }

        // 先停止專屬執行緒，再安全執行 onExit()
        if (removedSlot->dedicatedWorker.joinable()) {
            removedSlot->dedicatedWorker.request_stop();
            removedSlot->dedicatedWorker.join();
        }
        if (removedSlot->scene) {
            removedSlot->scene->onExit();
        }
    });
}

void SceneManager::unmountAllScenes() {
    std::lock_guard<std::mutex> lock(m_pendingMutex);
    m_pendingOps.push_back([this]() {
        stopAndClearAllImmediate();
    });
}

void SceneManager::stopAndClearAllImmediate() {
    std::vector<std::unique_ptr<SceneSlot>> oldScenes;
    {
        std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
        oldScenes = std::move(m_scenes);
        m_scenes.clear();
        m_primarySceneId = 0;
    }

    // 一併取出所有被 SuspendInMemory 暫存於返回堆疊的場景實體
    for (auto& entry : m_sceneStack) {
        if (entry.suspendedSlot) {
            oldScenes.push_back(std::move(entry.suspendedSlot));
        }
        entry.suspendedUI.reset();
    }
    m_sceneStack.clear();

    // 先請求所有 DedicatedThread 停止並 join，確保不會在 onExit 時發生競態
    for (auto& slot : oldScenes) {
        if (slot && slot->dedicatedWorker.joinable()) {
            slot->dedicatedWorker.request_stop();
            slot->dedicatedWorker.join();
        }
    }

    for (auto& slot : oldScenes) {
        if (slot && slot->scene) {
            slot->scene->onExit();
        }
    }
}

void SceneManager::destroyCurrentPrimaryImmediate() {
    std::unique_ptr<SceneSlot> removedSlot;
    {
        std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
        if (m_primarySceneId != 0) {
            auto it = std::find_if(m_scenes.begin(), m_scenes.end(),
                                   [this](const auto& s) { return s && s->id == m_primarySceneId; });
            if (it != m_scenes.end()) {
                removedSlot = std::move(*it);
                m_scenes.erase(it);
            }
            m_primarySceneId = 0;
        }
    }

    if (removedSlot) {
        if (removedSlot->dedicatedWorker.joinable()) {
            removedSlot->dedicatedWorker.request_stop();
            removedSlot->dedicatedWorker.join();
        }
        if (removedSlot->scene) {
            removedSlot->scene->onExit();
        }
    }
}

void SceneManager::destroySuspendedEntryImmediate(SceneStackEntry& entry) {
    if (entry.suspendedSlot) {
        if (entry.suspendedSlot->dedicatedWorker.joinable()) {
            entry.suspendedSlot->dedicatedWorker.request_stop();
            entry.suspendedSlot->dedicatedWorker.join();
        }
        if (entry.suspendedSlot->scene) {
            entry.suspendedSlot->scene->onExit();
        }
        entry.suspendedSlot.reset();
    }
    if (entry.suspendedSceneId != 0) {
        const SceneID targetId = entry.suspendedSceneId;
        entry.suspendedSceneId = 0;
        std::unique_ptr<SceneSlot> removedSlot;
        {
            std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
            auto it = std::find_if(m_scenes.begin(), m_scenes.end(),
                                   [targetId](const auto& s) { return s && s->id == targetId; });
            if (it != m_scenes.end()) {
                removedSlot = std::move(*it);
                m_scenes.erase(it);
            }
        }
        if (removedSlot) {
            if (removedSlot->dedicatedWorker.joinable()) {
                removedSlot->dedicatedWorker.request_stop();
                removedSlot->dedicatedWorker.join();
            }
            if (removedSlot->scene) {
                removedSlot->scene->onExit();
            }
        }
    }
    entry.suspendedUI.reset();
}

std::unique_ptr<UIContainer>* SceneManager::suspendOrDestroyCurrentTopImmediate() {
    if (m_sceneStack.empty()) {
        destroyCurrentPrimaryImmediate();
        return nullptr;
    }

    SceneStackEntry& top = m_sceneStack.back();
    if (top.retention == SceneStackRetention::SuspendInMemory) {
        SceneSlot* targetSlot = nullptr;
        std::unique_ptr<SceneSlot> extractedSlot;
        {
            std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
            auto it = std::find_if(m_scenes.begin(), m_scenes.end(),
                                   [this](const auto& s) { return s && s->id == m_primarySceneId; });
            if (it != m_scenes.end()) {
                if (top.keepUpdatingWhenSuspended) {
                    targetSlot = it->get();
                    top.suspendedSceneId = m_primarySceneId;
                } else {
                    extractedSlot = std::move(*it);
                    m_scenes.erase(it);
                    extractedSlot->active = false;
                    targetSlot = extractedSlot.get();
                }
            }
            m_primarySceneId = 0;
        }
        if (targetSlot && targetSlot->scene) {
            targetSlot->scene->onSuspend();
        }
        if (extractedSlot) {
            top.suspendedSlot = std::move(extractedSlot);
        }
        return &top.suspendedUI;
    }

    destroyCurrentPrimaryImmediate();
    return nullptr;
}

void SceneManager::activateNewPrimaryImmediate(SceneID newId, std::string tag,
                                               std::unique_ptr<Scene> scene,
                                               std::unique_ptr<UIContainer>* outSuspendedUI) {
    auto slot = std::make_unique<SceneSlot>();
    slot->id = newId;
    slot->tag = std::move(tag);
    slot->scene = std::move(scene);
    slot->execMode = SceneExecutionMode::MainThread;
    slot->fixedTickRate = 0;

    slot->scene->onEnter();

    if (m_ctx.eventBus) {
        auto ui = slot->scene->createUI();
        if (ui || outSuspendedUI != nullptr) {
            m_ctx.eventBus->publish(SceneUIChangedEvent{std::move(ui), outSuspendedUI});
        }
    }

    std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
    m_primarySceneId = newId;
    m_scenes.push_back(std::move(slot));
}

void SceneManager::restoreTopStackEntryImmediate() {
    if (m_sceneStack.empty()) return;

    SceneStackEntry& top = m_sceneStack.back();
    if (top.suspendedSlot) {
        auto slot = std::move(top.suspendedSlot);
        slot->active = true;
        const SceneID restoredId = slot->id;
        Scene* rawScene = slot->scene.get();

        {
            std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
            m_primarySceneId = restoredId;
            m_scenes.push_back(std::move(slot));
        }

        if (rawScene) {
            rawScene->onResume();
        }
        if (m_ctx.eventBus) {
            m_ctx.eventBus->publish(SceneUIChangedEvent{std::move(top.suspendedUI)});
        }
        return;
    }

    if (top.suspendedSceneId != 0) {
        const SceneID restoredId = top.suspendedSceneId;
        top.suspendedSceneId = 0;
        Scene* rawScene = nullptr;
        {
            std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
            m_primarySceneId = restoredId;
            for (const auto& s : m_scenes) {
                if (s && s->id == restoredId) {
                    rawScene = s->scene.get();
                    break;
                }
            }
        }
        if (rawScene) {
            rawScene->onResume();
        }
        if (m_ctx.eventBus) {
            m_ctx.eventBus->publish(SceneUIChangedEvent{std::move(top.suspendedUI)});
        }
        return;
    }

    if (top.factory) {
        auto rebuilt = top.factory();
        if (rebuilt) {
            const SceneID newId = rebuilt->getID().get();
            activateNewPrimaryImmediate(newId, top.tag.empty() ? "PrimaryScene" : top.tag,
                                        std::move(rebuilt), nullptr);
        }
    }
}

void SceneManager::unwindStackToIndexImmediate(std::size_t targetIndex) {
    if (targetIndex >= m_sceneStack.size()) return;
    destroyCurrentPrimaryImmediate();

    while (m_sceneStack.size() > targetIndex + 1) {
        destroySuspendedEntryImmediate(m_sceneStack.back());
        m_sceneStack.pop_back();
    }

    restoreTopStackEntryImmediate();
}

void SceneManager::enforceMaxStackDepthImmediate() {
    while (m_sceneStack.size() > m_maxStackDepth && m_sceneStack.size() > 2) {
        // 保留索引 0（根場景），淘汰最舊的中間層
        destroySuspendedEntryImmediate(m_sceneStack[1]);
        m_sceneStack.erase(m_sceneStack.begin() + 1);
    }
}

bool SceneManager::popScene() {
    if (m_sceneStack.size() <= 1) {
        return false;
    }
    std::lock_guard<std::mutex> lock(m_pendingMutex);
    m_pendingOps.push_back([this]() {
        if (m_sceneStack.size() <= 1) return;
        destroyCurrentPrimaryImmediate();
        destroySuspendedEntryImmediate(m_sceneStack.back());
        m_sceneStack.pop_back();
        restoreTopStackEntryImmediate();
    });
    return true;
}

bool SceneManager::canPopScene() const noexcept {
    return m_sceneStack.size() > 1;
}

std::size_t SceneManager::getBackStackDepth() const noexcept {
    return m_sceneStack.size();
}

void SceneManager::applyPendingOperations() {
    std::vector<MoveOnlyTask> ops;
    {
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        if (m_pendingOps.empty()) return;
        ops = std::move(m_pendingOps);
        m_pendingOps.clear();
    }

    for (auto& op : ops) {
        if (op) op();
    }
}

void SceneManager::stepSlot(SceneSlot& slot, float rawDt) {
    if (!slot.active || !slot.scene) return;

    // 先在該場景自己的執行緒上安全消化所有已投遞的網路封包
    slot.scene->drainNetMessages();

    if (slot.fixedTickRate <= 0) {
        // 變動步長模式（跟隨傳入的幀時間）
        slot.scene->getClock().advance(rawDt);
        slot.scene->update(slot.scene->getClock());
    } else {
        // 固定步長累加器模式（確保不同執行緒速率下物理與技能判定一致）
        const float fixedStep = 1.0f / static_cast<float>(slot.fixedTickRate);
        // 防止單幀卡頓引發螺旋死亡（最高單幀補償 0.25 秒）
        slot.accumulator += std::min(rawDt, 0.25f);

        while (slot.accumulator >= fixedStep) {
            slot.scene->getClock().advance(fixedStep);
            slot.scene->update(slot.scene->getClock());
            slot.accumulator -= fixedStep;
        }
    }
}

void SceneManager::startDedicatedLoop(SceneSlot& slot) {
    SceneSlot* rawSlot = &slot;
    slot.dedicatedWorker = std::jthread([this, rawSlot](std::stop_token st) {
        const int rate = (rawSlot->fixedTickRate > 0) ? rawSlot->fixedTickRate : 60;
        const auto tickDuration = std::chrono::duration<double>(1.0 / static_cast<double>(rate));
        auto lastTime = std::chrono::steady_clock::now();

        while (!st.stop_requested()) {
            auto now = std::chrono::steady_clock::now();
            float rawDt = std::chrono::duration<float>(now - lastTime).count();
            lastTime = now;

            stepSlot(*rawSlot, rawDt);

            auto elapsed = std::chrono::steady_clock::now() - now;
            if (elapsed < tickDuration) {
                std::this_thread::sleep_for(tickDuration - elapsed);
            }
        }
    });
}

void SceneManager::update(float rawDt) {
    // 1. 先在安全點套用掛載/卸載/切換操作
    applyPendingOperations();

    // 2. 收集本幀需要更新的 MainThread 與 ThreadPoolTask 場景
    std::vector<SceneSlot*> mainThreadSlots;
    std::vector<SceneSlot*> poolSlots;

    {
        std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
        for (auto& slot : m_scenes) {
            if (!slot || !slot->active) continue;
            if (slot->execMode == SceneExecutionMode::MainThread) {
                mainThreadSlots.push_back(slot.get());
            } else if (slot->execMode == SceneExecutionMode::ThreadPoolTask) {
                poolSlots.push_back(slot.get());
            }
            // DedicatedThread 場景由各自獨立執行緒自主前進，不在此干預
        }
    }

    // 3. 將 ThreadPoolTask 場景派發給執行緒池並行運算
    std::vector<std::future<void>> futures;
    if (!poolSlots.empty() && m_ctx.threadPool) {
        futures.reserve(poolSlots.size());
        for (SceneSlot* slot : poolSlots) {
            futures.push_back(m_ctx.threadPool->submit([this, slot, rawDt]() {
                stepSlot(*slot, rawDt);
            }));
        }
    } else {
        for (SceneSlot* slot : poolSlots) {
            stepSlot(*slot, rawDt);
        }
    }

    // 4. 同時在主執行緒推進 MainThread 場景（如主選單 / UI 互動場景）
    for (SceneSlot* slot : mainThreadSlots) {
        stepSlot(*slot, rawDt);
    }

    // 5. 等待本幀所有 ThreadPool 場景步進完成
    for (auto& fut : futures) {
        fut.get();
    }
}

Scene* SceneManager::getScene(SceneID id) const {
    std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
    for (const auto& slot : m_scenes) {
        if (slot && slot->id == id) return slot->scene.get();
    }
    return nullptr;
}

Scene* SceneManager::findSceneByTag(const std::string& tag) const {
    std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
    for (const auto& slot : m_scenes) {
        if (slot && slot->tag == tag) return slot->scene.get();
    }
    return nullptr;
}

std::vector<SceneID> SceneManager::getMountedSceneIDs() const {
    std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
    std::vector<SceneID> ids;
    ids.reserve(m_scenes.size());
    for (const auto& slot : m_scenes) {
        if (slot) ids.push_back(slot->id);
    }
    return ids;
}

bool SceneManager::routeNetMessage(SceneID targetSceneId, SceneNetMessage msg) const {
    std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
    for (const auto& slot : m_scenes) {
        if (slot && slot->id == targetSceneId && slot->scene) {
            slot->scene->enqueueNetMessage(std::move(msg));
            return true;
        }
    }
    return false;
}

Scene* SceneManager::getCurrentScene() const {
    std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
    if (m_primarySceneId != 0) {
        for (const auto& slot : m_scenes) {
            if (slot && slot->id == m_primarySceneId) return slot->scene.get();
        }
    }
    return m_scenes.empty() ? nullptr : m_scenes.front()->scene.get();
}