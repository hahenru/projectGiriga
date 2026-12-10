#include <Girigara.h>
#include <Core/InputCode.h>
#ifndef GIRIGARA_PURE_CLIENT
#include <Server/ServerConfig.h>
#endif
#ifndef GIRIGARA_SERVER
#include <Scene/EngineScene.h>
#endif
#include <chrono>
#include <thread>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

Girigara::Girigara(StateTag) noexcept
    : m_isStateProxy(true) {}

Girigara::Girigara(const GirigaraConfig& config)
    : m_config(config),
      m_context(std::make_unique<CoreContext>()) {

#ifdef GIRIGARA_SERVER
    m_config.headless = true;
#elif defined(GIRIGARA_PURE_CLIENT)
    m_config.headless = false;
#endif

    if (m_context && m_context->eventBus) {
        m_context->eventBus->setEnqueueWakeupCallback([this]() {
            requestWakeup();
        });
    }

    if (m_config.headless) {
#ifndef GIRIGARA_PURE_CLIENT
        m_context->logger->info("[Girigara] 引擎啟動中（無頭模式 / Headless）...");
        initHeadlessSubsystems();
#endif
    } else {
#ifndef GIRIGARA_SERVER
        m_context->logger->info("[Girigara] 引擎啟動中（圖形視窗模式）...");
        initGraphicalSubsystems();
#endif
    }

    m_context->logger->info("[Girigara] 引擎核心就緒。");
}

Girigara::Girigara(Girigara&& other) noexcept {
    // 移動前通知舊狀態停止其專屬背景執行緒（例如 Until_the_Echo_Response 的定時線程）
    other.onBeforeMoveOut();
    other.m_isRunning.store(false, std::memory_order_release);

    m_config = std::move(other.m_config);
    m_isStateProxy = other.m_isStateProxy;
    m_isMovedFrom = other.m_isMovedFrom;

    m_context = std::move(other.m_context);
#ifndef GIRIGARA_PURE_CLIENT
    m_serverResources = std::move(other.m_serverResources);
#endif
    m_sceneManager = std::move(other.m_sceneManager);

    m_enetCtx = std::move(other.m_enetCtx);
    m_network = std::move(other.m_network);
    m_networkSystem = std::move(other.m_networkSystem);

#ifndef GIRIGARA_SERVER
#ifndef __ANDROID__
    m_glfw = std::move(other.m_glfw);
#endif
    m_vkCtx = std::move(other.m_vkCtx);
    m_windows = std::move(other.m_windows);
    m_keyboard = std::move(other.m_keyboard);
    m_audio = std::move(other.m_audio);
    m_clientResources = std::move(other.m_clientResources);
    m_uiManager = std::move(other.m_uiManager);
    m_devConsole = other.m_devConsole;
    m_devSettingsMenu = other.m_devSettingsMenu;
    other.m_devConsole = nullptr;
    other.m_devSettingsMenu = nullptr;

#ifndef GIRIGARA_PURE_CLIENT
    m_integratedServer = std::move(other.m_integratedServer);
    m_integratedServerThread = std::move(other.m_integratedServerThread);
#endif
#endif

    // 清空舊狀態，避免舊物件解構時重複釋放或觸及資源
    {
        std::lock_guard<std::mutex> lock(other.m_stateMutex);
        other.m_pendingLoopState.reset();
        other.m_loopState.reset();
    }
    other.m_isMovedFrom = true;

    if (!m_isStateProxy && !m_isMovedFrom) {
        rebindAfterMove();
    }
}

Girigara& Girigara::operator=(Girigara&& other) noexcept {
    if (this == &other) return *this;

    shutdownSubsystems();

    other.onBeforeMoveOut();
    other.m_isRunning.store(false, std::memory_order_release);

    m_config = std::move(other.m_config);
    m_isStateProxy = other.m_isStateProxy;
    m_isMovedFrom = other.m_isMovedFrom;

    m_context = std::move(other.m_context);
#ifndef GIRIGARA_PURE_CLIENT
    m_serverResources = std::move(other.m_serverResources);
#endif
    m_sceneManager = std::move(other.m_sceneManager);

    m_enetCtx = std::move(other.m_enetCtx);
    m_network = std::move(other.m_network);
    m_networkSystem = std::move(other.m_networkSystem);

#ifndef GIRIGARA_SERVER
#ifndef __ANDROID__
    m_glfw = std::move(other.m_glfw);
#endif
    m_vkCtx = std::move(other.m_vkCtx);
    m_windows = std::move(other.m_windows);
    m_keyboard = std::move(other.m_keyboard);
    m_audio = std::move(other.m_audio);
    m_clientResources = std::move(other.m_clientResources);
    m_uiManager = std::move(other.m_uiManager);
    m_devConsole = other.m_devConsole;
    m_devSettingsMenu = other.m_devSettingsMenu;
    other.m_devConsole = nullptr;
    other.m_devSettingsMenu = nullptr;

#ifndef GIRIGARA_PURE_CLIENT
    m_integratedServer = std::move(other.m_integratedServer);
    m_integratedServerThread = std::move(other.m_integratedServerThread);
#endif
#endif

    {
        std::lock_guard<std::mutex> lock(other.m_stateMutex);
        other.m_pendingLoopState.reset();
        other.m_loopState.reset();
    }
    other.m_isMovedFrom = true;

    if (!m_isStateProxy && !m_isMovedFrom) {
        rebindAfterMove();
    }
    return *this;
}

void Girigara::rebindAfterMove() noexcept {
    if (m_context && m_context->eventBus) {
        m_context->eventBus->setEnqueueWakeupCallback([this]() {
            requestWakeup();
        });
    }
#ifndef GIRIGARA_SERVER
    for (auto& win : m_windows) {
        if (win) {
            win->setInputKillSwitch(&m_config.inputKillSwitch);
        }
    }
#endif
}

void Girigara::shutdownSubsystems() noexcept {
    if (m_isStateProxy || m_isMovedFrom) {
        return;
    }

    stop();
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_pendingLoopState.reset();
        m_loopState.reset();
    }
    if (m_context && m_context->eventBus) {
        m_context->eventBus->setEnqueueWakeupCallback(nullptr);
    }

#if !defined(GIRIGARA_SERVER) && !defined(GIRIGARA_PURE_CLIENT)
    stopIntegratedServer();
#endif

    if (m_context && m_context->logger) {
        m_context->logger->info("[Girigara] 正在關閉引擎與釋放子系統...");
    }

    // 嚴格逆序釋放：先 UI 與網路路由、場景，再網路底層與資源，最後硬體視窗與 CoreContext
#ifndef GIRIGARA_SERVER
    m_uiManager.reset();
    m_devConsole = nullptr;
    m_devSettingsMenu = nullptr;
#endif
    m_networkSystem.reset();
    m_sceneManager.reset();

    m_network.reset();
    m_enetCtx.reset();

#ifndef GIRIGARA_SERVER
    m_clientResources.reset();
    m_audio.reset();
    m_keyboard.reset();
    m_windows.clear();
#ifndef __ANDROID__
    m_glfw.reset();
#endif
#endif

#ifndef GIRIGARA_PURE_CLIENT
    m_serverResources.reset();
#endif
    m_context.reset();
    m_isMovedFrom = true;
}

Girigara::~Girigara() {
    shutdownSubsystems();
}

#ifndef GIRIGARA_PURE_CLIENT
void Girigara::initHeadlessSubsystems() {
    m_serverResources = std::make_unique<ServerResourceManager>(*m_context->logger);
    m_context->resources = m_serverResources.get();

    if (m_config.enableNetwork) {
        m_enetCtx = std::make_unique<ENetContext>();
        m_network = std::make_unique<ENetNode>(*m_context->logger);
    }

    // 無頭伺服器強制停用返回堆疊與 BackNavigationEvent
    m_sceneManager = std::make_unique<SceneManager>(*m_context, SceneBackStackPolicy::Disabled);

    if (m_network) {
        m_networkSystem = std::make_unique<NetworkSystem>(
            *m_network, *m_context->eventBus, *m_sceneManager, *m_context->logger
        );
    }
}
#endif

#ifndef GIRIGARA_SERVER
void Girigara::initGraphicalSubsystems() {
    if (m_config.androidAssetManager) {
        FileSystem::setAndroidAssetManager(m_config.androidAssetManager);
    }

    // 1. 初始化平台視窗、全局 Vulkan 裝置與主視窗（預留 m_windows 支援多視窗）
#ifndef __ANDROID__
    m_glfw = std::make_unique<GlfwContext>();
#endif
#ifdef __ANDROID__
    constexpr bool enableVkValidation = false;
#else
    constexpr bool enableVkValidation = true;
#endif
    m_vkCtx = std::make_unique<VulkanContext>(*m_context->logger, enableVkValidation);

#ifdef __ANDROID__
    auto mainWin = std::make_unique<AndroidWindow>(
        static_cast<ANativeWindow*>(m_config.nativeWindowHandle),
        *m_vkCtx, *m_context->eventBus, *m_context->logger,
        m_config.rebuildWindowOnResume
    );
#else
    auto mainWin = std::make_unique<WindowManager>(
        m_config.width, m_config.height, m_config.title,
        *m_vkCtx, *m_context->eventBus, *m_context->logger
    );
#endif
    mainWin->setInputKillSwitch(&m_config.inputKillSwitch);

    int fbWidth = m_config.width;
    int fbHeight = m_config.height;
    mainWin->getFramebufferSize(fbWidth, fbHeight);
    m_windows.push_back(std::move(mainWin));

    // 2. 初始化輸入、音訊、網路與資源管理器
    m_keyboard = std::make_unique<KeyboardSystem>(*m_context->eventBus);
    if (m_config.enableAudio) {
        m_audio = std::make_unique<AudioSystem>(*m_context->eventBus);
    }
    if (m_config.enableNetwork) {
        m_enetCtx = std::make_unique<ENetContext>();
        m_network = std::make_unique<ENetNode>(*m_context->logger);
    }

    m_clientResources = std::make_unique<ClientResourceManager>(*m_context->logger);
    m_context->resources = m_clientResources.get();

    // 3. 載入預設字型（註：Shader 將於下一步改為載入 SPIR-V 與 VulkanPipeline）
    m_clientResources->loadFont("default", "./assets/font/NaikaiFont-Regular.ttf", 48);

    // 4. 建立場景管理器與網路路由器（依應用設定決定返回堆疊策略與預設轉場）
    m_sceneManager = std::make_unique<SceneManager>(*m_context, m_config.backStackPolicy);
    m_sceneManager->setDefaultTransition(m_config.defaultTransition);
    if (m_network) {
        m_networkSystem = std::make_unique<NetworkSystem>(
            *m_network, *m_context->eventBus, *m_sceneManager, *m_context->logger
        );
    }

    // 5. 建立純淨 UIManager，並依設定掛載內建開發者工具
    const float w = static_cast<float>(fbWidth);
    const float h = static_cast<float>(fbHeight);

    m_uiManager = std::make_unique<UIManager>(
        *m_vkCtx,
        m_windows.front()->getSwapchainImageFormat(),
        *m_context->eventBus,
        *m_clientResources,
        w, h
    );

    if (m_config.enableDevTools) {
        initDevTools(w, h);
    }
}
#endif

#ifndef GIRIGARA_SERVER
void Girigara::initDevTools(float width, float height) {
    // 掛載系統/開發者設定視窗
    m_devSettingsMenu = m_uiManager->emplaceOverlay<UISettingsMenu>(
        0.0f, 0.0f, width, height,
        *m_clientResources, *m_context->eventBus
    );
    m_devSettingsMenu->setVisible(false);

    // 掛載內建開發者 Console（確保 Z-order 在設定視窗之上）
    m_devConsole = m_uiManager->emplaceOverlay<UIConsole>(
        0.0f, 0.0f, width, height,
        *m_context->eventBus, *m_context->console, *m_context->logger, *m_clientResources
    );
    m_devConsole->setName("InGameConsole");
    m_devConsole->setVisible(false);

    // ~ 鍵：切換開發者 Console（捕獲堆積指標而非 this，確保 Girigara 移動建構切換狀態後仍完全有效）
    m_keyboard->registerShortcut(InputCode::KeyGraveAccent, 0,
        [console = m_devConsole, ui = m_uiManager.get()]() {
            if (!console || !ui) return;
            bool next = !console->isVisible();
            console->setVisible(next);
            if (next) {
                ui->bringOverlayToFront(console);
                if (auto* input = console->getInputField()) {
                    input->setFocused(true);
                }
            } else {
                ui->getRootUI().setFocusedElement(nullptr);
                if (auto* input = console->getInputField()) {
                    input->setFocused(false);
                }
            }
        });

    // ESC 鍵：若 Console 開著優先關 Console，否則切換系統/開發者設定視窗
    m_keyboard->registerShortcut(InputCode::KeyEscape, 0,
        [console = m_devConsole, settings = m_devSettingsMenu, ui = m_uiManager.get()]() {
            if (!ui) return;
            if (console && console->isVisible()) {
                console->setVisible(false);
                ui->getRootUI().setFocusedElement(nullptr);
                if (auto* input = console->getInputField()) {
                    input->setFocused(false);
                }
                return;
            }
            if (!settings) return;
            bool next = !settings->isVisible();
            settings->setVisible(next);
            if (next) {
                ui->bringOverlayToFront(settings);
            } else if (ui->getRootUI().getFocusedElement() == settings) {
                ui->getRootUI().setFocusedElement(nullptr);
            }
        });
}
#endif

#ifndef GIRIGARA_PURE_CLIENT
bool Girigara::startServer(uint16_t port, size_t maxClients) {
    if (!m_network) return false;
    return m_network->startServer(port, maxClients);
}
#endif

bool Girigara::connectToServer(const std::string& host, uint16_t port) {
    if (!m_network) return false;
    return m_network->connectClient(host, port);
}

#if !defined(GIRIGARA_SERVER) && !defined(GIRIGARA_PURE_CLIENT)
void Girigara::startIntegratedServer(uint16_t port, int tickRate) {
    if (m_integratedServer) return;

    GirigaraConfig srvCfg;
    srvCfg.headless = true;
    srvCfg.tickRate = tickRate;
    srvCfg.enableNetwork = true;

    m_integratedServer = std::make_unique<Girigara>(srvCfg);
    m_integratedServer->startServer(port, 32);

    m_integratedServerThread = std::jthread([srv = m_integratedServer.get()]() {
        if (srv) srv->run();
    });
}

void Girigara::stopIntegratedServer() {
    if (m_integratedServer) {
        m_integratedServer->stop();
        if (m_integratedServerThread.joinable()) {
            m_integratedServerThread.join();
        }
        m_integratedServer.reset();
    }
}
#endif

void Girigara::stop() {
    m_isRunning.store(false, std::memory_order_release);
    requestWakeup();
}

void Girigara::setLoopState(std::unique_ptr<Girigara> state) {
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_pendingLoopState = std::move(state);
    }
    m_stateSwitchPending.store(true, std::memory_order_release);
    requestWakeup();
}

void Girigara::requestWakeup() {
    m_wakeupRequested.store(true, std::memory_order_release);
    m_wakeupCv.notify_all();
#ifndef GIRIGARA_SERVER
    if (!m_windows.empty() && m_windows.front()) {
        m_windows.front()->postEmptyEvent();
    }
#endif
}

bool Girigara::consumeHostWakeup(Girigara& host) noexcept {
    return host.m_wakeupRequested.exchange(false, std::memory_order_acq_rel);
}

bool Girigara::hasHostPendingUIWork(const Girigara& host) noexcept {
    if (host.m_sceneManager && host.m_sceneManager->isTransitioning()) {
        return true;
    }
#ifndef GIRIGARA_SERVER
    return host.m_uiManager && (host.m_uiManager->hasDyingSceneUI() || host.m_uiManager->isTransitioning());
#else
    return false;
#endif
}

bool Girigara::isHostTransitioning(const Girigara& host) noexcept {
    if (host.m_sceneManager && host.m_sceneManager->isTransitioning()) {
        return true;
    }
#ifndef GIRIGARA_SERVER
    if (host.m_uiManager && host.m_uiManager->isTransitioning()) {
        return true;
    }
#endif
    return false;
}

bool Girigara::shouldContinueLoop(const Girigara& host) {
    if (!host.isRunning() || host.isStateSwitchPending()) {
        return false;
    }
#ifndef GIRIGARA_SERVER
    if (!host.m_config.headless) {
        if (host.m_windows.empty() || !host.m_windows.front()) {
            return false;
        }
        if (host.m_windows.front()->shouldClose()) {
            return false;
        }
    }
#endif
    return true;
}

void Girigara::pollHostInputsAndNetwork(Girigara& host, int networkPollTimeoutMs) {
#ifndef GIRIGARA_SERVER
    if (!host.m_config.headless) {
        for (auto& win : host.m_windows) {
            if (win) win->pollEvents();
        }
    }
#endif
    if (host.m_network) {
        host.m_network->poll(networkPollTimeoutMs);
    }
    if (host.m_context && host.m_context->eventBus) {
        host.m_context->eventBus->dispatchQueued();
    }
}

void Girigara::waitHostForEventsOrWakeup(Girigara& host, double timeoutSeconds) {
#ifndef GIRIGARA_SERVER
    if (!host.m_config.headless && !host.m_windows.empty() && host.m_windows.front()) {
        host.m_windows.front()->waitEvents(timeoutSeconds);
        return;
    }
#endif
    std::unique_lock<std::mutex> lock(host.m_wakeupMutex);
    auto pred = [&host]() {
        return host.m_wakeupRequested.load(std::memory_order_acquire) ||
               !host.m_isRunning.load(std::memory_order_acquire) ||
               host.m_stateSwitchPending.load(std::memory_order_acquire);
    };
    if (timeoutSeconds < 0.0) {
        host.m_wakeupCv.wait(lock, pred);
    } else {
        auto dur = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::duration<double>(timeoutSeconds)
        );
        host.m_wakeupCv.wait_for(lock, dur, pred);
    }
}

void Girigara::stepHostLogic(Girigara& host, float dt) {
    if (host.m_sceneManager) {
        host.m_sceneManager->update(dt);
    }
#ifndef GIRIGARA_SERVER
    if (!host.m_config.headless && host.m_uiManager) {
        host.m_uiManager->update(dt);
    }
#endif
    if (host.m_context && host.m_context->eventBus) {
        host.m_context->eventBus->dispatchQueued();
    }
}

bool Girigara::renderHostWindows(Girigara& host) {
#ifndef GIRIGARA_SERVER
    if (host.m_config.headless) return true;
    bool allRendered = true;
    for (size_t i = 0; i < host.m_windows.size(); ++i) {
        auto& win = host.m_windows[i];
        if (!win || !win->hasRenderSurface()) continue;
        int fbW = 0, fbH = 0;
        win->getFramebufferSize(fbW, fbH);
        if (fbW <= 0 || fbH <= 0) continue;

        uint32_t imageIndex = 0;
        VkCommandBuffer cmd = win->beginCommandBuffer(imageIndex);
        if (cmd == VK_NULL_HANDLE) {
            // Swapchain 剛因 OUT_OF_DATE 重建而略過本幀，需通知阻塞迴圈補畫下一幀
            allRendered = false;
            continue;
        }

        if (i == 0 && host.m_sceneManager) {
            if (auto* engineScene = dynamic_cast<EngineScene*>(host.m_sceneManager->getCurrentScene())) {
                engineScene->renderViewportsOffscreen(cmd);
            }
        }

        win->beginSwapchainRendering(cmd, imageIndex);
        if (i == 0 && host.m_uiManager) {
            host.m_uiManager->render(cmd);
        }
        win->endFrame(imageIndex);
    }
    return allRendered;
#else
    (void)host;
    return true;
#endif
}

bool Girigara::syncHostWindowResize(Girigara& host, int& lastFbWidth, int& lastFbHeight) {
#ifndef GIRIGARA_SERVER
    if (host.m_config.headless || host.m_windows.empty() || !host.m_windows.front()) {
        return false;
    }
    int curW = 0, curH = 0;
    host.m_windows.front()->getFramebufferSize(curW, curH);
    if (curW <= 0 || curH <= 0) {
        return false;
    }
    if (curW != lastFbWidth || curH != lastFbHeight) {
        lastFbWidth = curW;
        lastFbHeight = curH;
        if (host.m_uiManager) {
            host.m_uiManager->onWindowResize(static_cast<float>(curW), static_cast<float>(curH));
        }
        return true;
    }
    return false;
#else
    (void)host;
    (void)lastFbWidth;
    (void)lastFbHeight;
    return false;
#endif
}

void Girigara::runContinuousLoop(Girigara& host) {
    if (host.m_config.headless) {
#ifndef GIRIGARA_PURE_CLIENT
        host.runHeadlessLoop();
#endif
    } else {
#ifndef GIRIGARA_SERVER
        host.runGraphicalLoop();
#endif
    }
}

void Girigara::runContinuousLoopWhile(Girigara& host, const std::function<bool()>& keepRunning) {
    if (host.m_config.headless) {
        return;
    }
#ifndef GIRIGARA_SERVER
    host.runGraphicalLoop(keepRunning);
#else
    (void)keepRunning;
#endif
}

void Girigara::runLoop(Girigara& host) {
    runContinuousLoop(host);
}

void Girigara::run() {
    if (m_isStateProxy || m_isMovedFrom) return;

    m_isRunning.store(true, std::memory_order_release);

    while (m_isRunning.load(std::memory_order_acquire)) {
        m_stateSwitchPending.store(false, std::memory_order_release);

        Girigara* activeState = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            if (m_pendingLoopState) {
                m_loopState = std::move(m_pendingLoopState);
            }
            activeState = m_loopState ? m_loopState.get() : this;
        }

        if (!shouldContinueLoop(*this)) {
            break;
        }

        activeState->runLoop(*this);

        // 若不是因為動態切換狀態而跳出 runLoop（例如視窗關閉或 stop()），結束整個引擎迴圈
        if (!m_stateSwitchPending.load(std::memory_order_acquire)) {
            break;
        }
    }

    m_isRunning.store(false, std::memory_order_release);
}

#ifndef GIRIGARA_PURE_CLIENT
void Girigara::runHeadlessLoop() {
    const int rate = (m_config.tickRate > 0) ? m_config.tickRate : 20;
    const auto tickDuration = std::chrono::duration<double>(1.0 / static_cast<double>(rate));
    auto lastTime = std::chrono::steady_clock::now();

    while (shouldContinueLoop(*this)) {
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        if (m_network) {
            m_network->poll(0);
        }
        m_context->eventBus->dispatchQueued();
        m_sceneManager->update(dt);
        // 立即派發本幀場景 enqueue 的出站網路封包，降低 1 幀延遲
        m_context->eventBus->dispatchQueued();

        auto elapsed = std::chrono::steady_clock::now() - now;
        if (elapsed < tickDuration) {
            std::this_thread::sleep_for(tickDuration - elapsed);
        }
    }
}
#endif

#ifndef GIRIGARA_SERVER
void Girigara::runGraphicalLoop(const std::function<bool()>& extraContinuePred) {
    if (m_windows.empty()) return;

    using clock = std::chrono::steady_clock;

    // 物理與場景邏輯固定以 120Hz (8.333ms) 步進，確保 30Hz 開發與 120Hz 正式版行為一致
    constexpr float fixedLogicDt = 1.0f / 120.0f;
    constexpr auto logicStepDuration = std::chrono::microseconds(8333);

    // 依據設定決定渲染節流間隔（預設 120Hz = 8333us；開發設 30Hz = 33333us）
    const int targetFps = (m_config.targetFps > 0) ? m_config.targetFps : 120;
    const auto renderFrameDuration = std::chrono::microseconds(1000000 / targetFps);

    constexpr auto suspendThreshold = std::chrono::milliseconds(250);
    constexpr uint32_t maxOvertimeCount = 10000;
    uint32_t overtimeCount = 0;

    auto lastTime = clock::now();
    auto nextFrame = lastTime;
    std::chrono::nanoseconds accumulator{0};

    while (shouldContinueLoop(*this) && (!extraContinuePred || extraContinuePred())) {
        auto currentTime = clock::now();
        auto frameTime = currentTime - lastTime;
        lastTime = currentTime;

        // 排除系統休眠或視窗拖曳造成的時間跳躍
        if (frameTime > suspendThreshold) {
            frameTime = logicStepDuration;
        }
        accumulator += frameTime;

        // 1. 輪詢所有視窗事件、網路入站封包與非同步事件佇列
        for (auto& win : m_windows) {
            win->pollEvents();
        }
        if (m_network) {
            m_network->poll(0);
        }
        m_context->eventBus->dispatchQueued();

        // 2. 固定步長邏輯更新（30Hz 開發模式下每幀會連續步進 4 次，物理速度不變）
        while (accumulator >= logicStepDuration) {
            m_sceneManager->update(fixedLogicDt);
            m_uiManager->update(fixedLogicDt);
            accumulator -= logicStepDuration;
        }
        // 立即派發本幀剛產生的出站網路封包
        m_context->eventBus->dispatchQueued();

        // 4. 畫面渲染（多視窗 Vulkan 雙階段 Dynamic Rendering 管線；無表面時自動略過以維持無頭運行）
        for (size_t i = 0; i < m_windows.size(); ++i) {
            auto& win = m_windows[i];
            if (!win->hasRenderSurface()) continue;
            uint32_t imageIndex = 0;
            VkCommandBuffer cmd = win->beginCommandBuffer(imageIndex);
            if (cmd == VK_NULL_HANDLE) continue;

            // Pass 1（主視窗專屬）：若當前為 EngineScene，先將所有內嵌 UIViewport 離屏渲染完畢
            if (i == 0) {
                if (auto* engineScene = dynamic_cast<EngineScene*>(m_sceneManager->getCurrentScene())) {
                    engineScene->renderViewportsOffscreen(cmd);
                }
            }

            // Pass 2：開啟主視窗 Swapchain Dynamic Rendering，繪製場景 UI、UIWindow 視口與開發者 Console
            win->beginSwapchainRendering(cmd, imageIndex);
            if (i == 0 && m_uiManager) {
                m_uiManager->render(cmd);
            }
            win->endFrame(imageIndex);
        }

        // 5. sleep_until 節流休眠與硬體超時看門狗
        nextFrame += renderFrameDuration;
        auto afterRender = clock::now();

        if (afterRender > nextFrame) {
            auto lag = afterRender - nextFrame;
            if (m_config.enableOvertimeWatchdog && lag < suspendThreshold) {
                ++overtimeCount;
                if (overtimeCount >= maxOvertimeCount) {
                    m_context->logger->error("[Watchdog] 硬體算力或供電持續超時達 10,000 次，強制終止執行。");
                    std::abort();
                }
            }
            nextFrame = afterRender;
        }

        std::this_thread::sleep_until(nextFrame);
    }
}
#endif
