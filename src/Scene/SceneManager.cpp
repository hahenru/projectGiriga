#include <Scene/SceneManager.h>
#ifndef GIRIGARA_SERVER
#include <UI/UIContainer.h>
#endif
#include <algorithm>
#include <chrono>
#include <future>

SceneManager::SceneManager(CoreContext& ctx, SceneBackStackPolicy backStackPolicy)
    : m_ctx(ctx),
      m_backStackPolicy(backStackPolicy) {
    if (m_backStackPolicy != SceneBackStackPolicy::Disabled) {
        bindBackNavigationEvent();
    }
}

SceneManager::~SceneManager() {
    unbindBackNavigationEvent();
    m_queuedTransition.reset();
    deactivateActiveInterstitialScene();
    clearAllInterstitialScenesImmediate();
    m_activeTransition = ActiveTransition{};
    m_isTransitioningAtomic.store(false, std::memory_order_release);
    stopAndClearAllImmediate();
}

void SceneManager::setBackStackPolicy(SceneBackStackPolicy policy) {
    if (m_backStackPolicy == policy) return;
    m_backStackPolicy = policy;

    if (policy == SceneBackStackPolicy::Disabled) {
        unbindBackNavigationEvent();
        // 僅清理返回堆疊中的暫存條目，保留當前運作中的主場景
        for (auto& entry : m_sceneStack) {
            destroySuspendedEntryImmediate(entry);
        }
        m_sceneStack.clear();
    } else {
        bindBackNavigationEvent();
    }
}

void SceneManager::bindBackNavigationEvent() {
    if (!m_ctx.eventBus || m_backNavBound) return;
    // 第二順位（排在 UIManager subscribePriority 之後）：僅派發給目前堆疊最頂層場景
    m_ctx.eventBus->subscribe<BackNavigationEvent>([this](BackNavigationEvent& e) {
        if (e.isHandled || e.isBlocked) return;
        if (m_backStackPolicy == SceneBackStackPolicy::Disabled) return;
        if (isTransitioning()) {
            e.isHandled = true;
            e.isBlocked = true;
            return;
        }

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
    m_backNavBound = true;
}

void SceneManager::unbindBackNavigationEvent() {
    if (m_ctx.eventBus && m_backNavBound) {
        m_ctx.eventBus->unsubscribeByOwner(getID());
    }
    m_backNavBound = false;
}

float SceneManager::getTransitionLoadProgress() const noexcept {
    if (!m_activeTransition.loadTracker) return 1.0f;
    return m_activeTransition.loadTracker->getProgress();
}

TransitionLoadToken SceneManager::acquireTransitionLoadToken() {
    if (!m_activeTransition.loadTracker) {
        m_activeTransition.loadTracker = std::make_shared<TransitionLoadTracker>();
    }
    auto tracker = m_activeTransition.loadTracker;
    tracker->pending.fetch_add(1, std::memory_order_acq_rel);
    tracker->total.fetch_add(1, std::memory_order_acq_rel);
    return TransitionLoadToken(std::move(tracker));
}

void SceneManager::unloadInterstitialScene(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_pendingMutex);
    m_pendingOps.push_back([this, key]() {
        auto it = m_interstitialScenes.find(key);
        if (it == m_interstitialScenes.end()) return;
        if (m_activeTransition.activeInterstitialSceneKey == key) {
            deactivateActiveInterstitialScene();
        }
        if (it->second.scene) {
            it->second.scene->onExit();
        }
#ifndef GIRIGARA_SERVER
        it->second.cachedUI.reset();
#endif
        m_interstitialScenes.erase(it);
    });
}

void SceneManager::registerPreloadedInterstitialImmediate(const std::string& key, std::unique_ptr<Scene> scene) {
    if (!scene) return;
    auto it = m_interstitialScenes.find(key);
    if (it != m_interstitialScenes.end()) {
        if (m_activeTransition.activeInterstitialSceneKey == key) {
            deactivateActiveInterstitialScene();
        }
        if (it->second.scene) {
            it->second.scene->onExit();
        }
#ifndef GIRIGARA_SERVER
        it->second.cachedUI.reset();
#endif
    }

    InterstitialSceneSlot slot;
    slot.scene = std::move(scene);
    slot.scene->onEnter();
#ifndef GIRIGARA_SERVER
    slot.cachedUI = slot.scene->createUI();
#endif
    slot.scene->onSuspend();
    slot.active = false;
    m_interstitialScenes[key] = std::move(slot);
}

void SceneManager::activateInterstitialSceneIfPresent(const std::string& key) {
    if (key.empty()) return;
    auto it = m_interstitialScenes.find(key);
    if (it == m_interstitialScenes.end() || !it->second.scene) return;

    it->second.active = true;
    it->second.scene->onResume();
    m_activeTransition.activeInterstitialSceneKey = key;

#ifndef GIRIGARA_SERVER
    if (m_ctx.eventBus) {
        m_ctx.eventBus->publish(InterstitialUIChangedEvent{std::move(it->second.cachedUI), nullptr});
    }
#endif
}

void SceneManager::deactivateActiveInterstitialScene() {
    if (m_activeTransition.activeInterstitialSceneKey.empty()) return;
    const std::string key = std::move(m_activeTransition.activeInterstitialSceneKey);
    m_activeTransition.activeInterstitialSceneKey.clear();

    auto it = m_interstitialScenes.find(key);
    if (it == m_interstitialScenes.end()) return;

#ifndef GIRIGARA_SERVER
    if (m_ctx.eventBus) {
        m_ctx.eventBus->publish(InterstitialUIChangedEvent{nullptr, &it->second.cachedUI});
    }
#endif
    if (it->second.scene) {
        it->second.scene->onSuspend();
    }
    it->second.active = false;
}

void SceneManager::clearAllInterstitialScenesImmediate() {
    for (auto& [key, slot] : m_interstitialScenes) {
        if (slot.scene) {
            slot.scene->onExit();
        }
#ifndef GIRIGARA_SERVER
        slot.cachedUI.reset();
#endif
    }
    m_interstitialScenes.clear();
}

void SceneManager::enqueueTransitionOrCommit(const SceneTransitionConfig& cfg, MoveOnlyTask commitAction) {
    std::lock_guard<std::mutex> lock(m_pendingMutex);
    m_pendingOps.push_back([this, cfg, commit = std::move(commitAction)]() mutable {
        // 無頭伺服器（無 UI）、未啟用轉場、即時模式、或啟動首個場景（尚無舊場景）時直接執行
        if (!cfg.enabled || cfg.mode == TransitionMode::Instant || m_primarySceneId == 0) {
            if (commit) commit();
            return;
        }

        if (m_activeTransition.phase != TransitionPhase::None) {
            m_queuedTransition = PendingTransitionRequest{cfg, std::move(commit)};
            return;
        }

        beginTransitionImmediate(cfg, std::move(commit));
    });
}

void SceneManager::beginTransitionImmediate(SceneTransitionConfig cfg, MoveOnlyTask commitAction) {
    m_activeTransition = ActiveTransition{};
    m_activeTransition.config = std::move(cfg);
    m_activeTransition.commitAction = std::move(commitAction);
    m_activeTransition.phase = TransitionPhase::OutToCover;
    m_activeTransition.phaseElapsed = 0.0f;
    m_activeTransition.committed = false;
    m_activeTransition.interstitialActive = false;
    m_activeTransition.loadTracker = std::make_shared<TransitionLoadTracker>();

    m_isTransitioningAtomic.store(true, std::memory_order_release);

    if (Scene* current = getCurrentScene()) {
        current->onTransitionOutStart();
    }

    publishTransitionState(0.0f);
}

void SceneManager::executeCommitForActiveTransition() {
    if (m_activeTransition.committed) return;
    m_activeTransition.committed = true;

    m_silentDisposeOldUI = true;
    if (m_activeTransition.commitAction) {
        auto action = std::move(m_activeTransition.commitAction);
        action();
    }
    m_silentDisposeOldUI = false;
}

void SceneManager::publishTransitionState(float progress) {
    if (!m_ctx.eventBus) return;
    const bool active = (m_activeTransition.phase != TransitionPhase::None);
    const float loadProg = getTransitionLoadProgress();
    m_ctx.eventBus->publish(SceneTransitionStateEvent{
        active,
        m_activeTransition.phase,
        progress,
        loadProg,
        active ? m_activeTransition.config.rendererKey : std::string{},
        active ? m_activeTransition.config.interstitialKey : std::string{},
        m_activeTransition.interstitialActive
    });
}

void SceneManager::stepTransition(float rawDt) {
    if (m_activeTransition.phase == TransitionPhase::None) return;

    const auto& cfg = m_activeTransition.config;
    float progress = 0.0f;

    switch (m_activeTransition.phase) {
        case TransitionPhase::OutToCover: {
            m_activeTransition.phaseElapsed += rawDt;
            const float dur = std::max(0.0f, cfg.outDuration);
            progress = (dur <= 0.0f) ? 1.0f : std::clamp(m_activeTransition.phaseElapsed / dur, 0.0f, 1.0f);

            if (progress >= 1.0f) {
                if (cfg.mode == TransitionMode::SinglePass) {
                    executeCommitForActiveTransition();
                    m_activeTransition.phase = TransitionPhase::InToReveal;
                    m_activeTransition.phaseElapsed = 0.0f;
                    progress = 0.0f;
                } else {
                    activateInterstitialSceneIfPresent(cfg.interstitialKey);
                    m_activeTransition.interstitialActive = true;
                    m_activeTransition.phase = TransitionPhase::InterstitialIn;
                    m_activeTransition.phaseElapsed = 0.0f;
                    progress = 0.0f;
                }
            }
            break;
        }

        case TransitionPhase::InterstitialIn: {
            m_activeTransition.phaseElapsed += rawDt;
            const float dur = std::max(0.0f, cfg.interstitialInDuration);
            progress = (dur <= 0.0f) ? 1.0f : std::clamp(m_activeTransition.phaseElapsed / dur, 0.0f, 1.0f);

            if (progress >= 1.0f) {
                m_activeTransition.phase = TransitionPhase::InterstitialHold;
                m_activeTransition.phaseElapsed = 0.0f;
                // 過場畫面已完整覆蓋，在此建構並進入目標場景（允許目標場景 onEnter 領取背景載入票券）
                executeCommitForActiveTransition();
                progress = getTransitionLoadProgress();
            }
            break;
        }

        case TransitionPhase::InterstitialHold: {
            m_activeTransition.phaseElapsed += rawDt;
            const float minHold = std::max(0.0f, cfg.minInterstitialDuration);
            const bool allLoaded = (!m_activeTransition.loadTracker || m_activeTransition.loadTracker->isAllLoaded());
            progress = getTransitionLoadProgress();

            if (m_activeTransition.phaseElapsed >= minHold && allLoaded) {
                m_activeTransition.phase = TransitionPhase::InterstitialOut;
                m_activeTransition.phaseElapsed = 0.0f;
                progress = 0.0f;
            }
            break;
        }

        case TransitionPhase::InterstitialOut: {
            m_activeTransition.phaseElapsed += rawDt;
            const float dur = std::max(0.0f, cfg.interstitialOutDuration);
            progress = (dur <= 0.0f) ? 1.0f : std::clamp(m_activeTransition.phaseElapsed / dur, 0.0f, 1.0f);

            if (progress >= 1.0f) {
                deactivateActiveInterstitialScene();
                m_activeTransition.interstitialActive = false;
                m_activeTransition.phase = TransitionPhase::InToReveal;
                m_activeTransition.phaseElapsed = 0.0f;
                progress = 0.0f;
            }
            break;
        }

        case TransitionPhase::InToReveal: {
            m_activeTransition.phaseElapsed += rawDt;
            const float dur = std::max(0.0f, cfg.inDuration);
            progress = (dur <= 0.0f) ? 1.0f : std::clamp(m_activeTransition.phaseElapsed / dur, 0.0f, 1.0f);

            if (progress >= 1.0f) {
                m_activeTransition.phase = TransitionPhase::None;
                m_activeTransition.interstitialActive = false;
                m_activeTransition.loadTracker.reset();
                m_isTransitioningAtomic.store(false, std::memory_order_release);
                publishTransitionState(1.0f);

                if (Scene* current = getCurrentScene()) {
                    current->onTransitionInComplete();
                }

                if (m_queuedTransition.has_value()) {
                    auto nextReq = std::move(*m_queuedTransition);
                    m_queuedTransition.reset();
                    beginTransitionImmediate(std::move(nextReq.config), std::move(nextReq.commitAction));
                }
                return;
            }
            break;
        }

        case TransitionPhase::None:
            return;
    }

    publishTransitionState(progress);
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
#ifndef GIRIGARA_SERVER
        entry.suspendedUI.reset();
#endif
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
#ifndef GIRIGARA_SERVER
    entry.suspendedUI.reset();
#endif
}

bool SceneManager::suspendOrDestroyCurrentTopImmediate() {
    if (m_sceneStack.empty()) {
        destroyCurrentPrimaryImmediate();
        return false;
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
        return true;
    }

    destroyCurrentPrimaryImmediate();
    return false;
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

#ifndef GIRIGARA_SERVER
    if (m_ctx.eventBus) {
        auto ui = slot->scene->createUI();
        if (ui || outSuspendedUI != nullptr) {
            m_ctx.eventBus->publish(SceneUIChangedEvent{std::move(ui), outSuspendedUI, m_silentDisposeOldUI});
        }
    }
#else
    (void)outSuspendedUI;
#endif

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
#ifndef GIRIGARA_SERVER
        if (m_ctx.eventBus) {
            auto restoredUI = std::move(top.suspendedUI);
            if (!restoredUI && rawScene) {
                restoredUI = rawScene->createUI();
            }
            m_ctx.eventBus->publish(SceneUIChangedEvent{std::move(restoredUI), nullptr, m_silentDisposeOldUI});
        }
#endif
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
#ifndef GIRIGARA_SERVER
        if (m_ctx.eventBus) {
            auto restoredUI = std::move(top.suspendedUI);
            if (!restoredUI && rawScene) {
                restoredUI = rawScene->createUI();
            }
            m_ctx.eventBus->publish(SceneUIChangedEvent{std::move(restoredUI), nullptr, m_silentDisposeOldUI});
        }
#endif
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
    return popScene(m_defaultTransition);
}

bool SceneManager::popScene(const SceneTransitionConfig& transitionCfg) {
    if (!canPopScene()) {
        return false;
    }
    MoveOnlyTask commitAction = [this]() {
        if (!canPopScene()) return;
        destroyCurrentPrimaryImmediate();
        destroySuspendedEntryImmediate(m_sceneStack.back());
        m_sceneStack.pop_back();
        restoreTopStackEntryImmediate();
    };
    enqueueTransitionOrCommit(transitionCfg, std::move(commitAction));
    return true;
}

bool SceneManager::canPopScene() const noexcept {
    return m_backStackPolicy != SceneBackStackPolicy::Disabled && m_sceneStack.size() > 1;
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

    // 2. 推進轉場狀態機（若啟用轉場）
    stepTransition(rawDt);

    // 2b. 若有預載過場場景正在顯示，獨立推進其邏輯（不碰 m_sceneStack）
    if (m_activeTransition.interstitialActive && !m_activeTransition.activeInterstitialSceneKey.empty()) {
        auto it = m_interstitialScenes.find(m_activeTransition.activeInterstitialSceneKey);
        if (it != m_interstitialScenes.end() && it->second.active && it->second.scene) {
            it->second.scene->drainNetMessages();
            it->second.scene->getClock().advance(rawDt);
            it->second.scene->update(it->second.scene->getClock());
        }
    }

    const bool freezePrimaryDuringFadeOut =
        (m_activeTransition.phase == TransitionPhase::OutToCover &&
         m_activeTransition.config.oldSceneUpdatePolicy == TransitionUpdatePolicy::FreezeOld);

    // 3. 收集本幀需要更新的 MainThread 與 ThreadPoolTask 場景
    std::vector<SceneSlot*> mainThreadSlots;
    std::vector<SceneSlot*> poolSlots;

    {
        std::lock_guard<std::mutex> scenesLock(m_scenesMutex);
        for (auto& slot : m_scenes) {
            if (!slot || !slot->active) continue;
            if (freezePrimaryDuringFadeOut && slot->id == m_primarySceneId) {
                continue;
            }
            if (slot->execMode == SceneExecutionMode::MainThread) {
                mainThreadSlots.push_back(slot.get());
            } else if (slot->execMode == SceneExecutionMode::ThreadPoolTask) {
                poolSlots.push_back(slot.get());
            }
            // DedicatedThread 場景由各自獨立執行緒自主前進，不在此干預
        }
    }

    // 4. 將 ThreadPoolTask 場景派發給執行緒池並行運算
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

    // 5. 同時在主執行緒推進 MainThread 場景（如主選單 / UI 互動場景）
    for (SceneSlot* slot : mainThreadSlots) {
        stepSlot(*slot, rawDt);
    }

    // 6. 等待本幀所有 ThreadPool 場景步進完成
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
