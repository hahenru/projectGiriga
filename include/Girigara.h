// include/Girigara.h
#ifndef GIRIGARA_ENGINE_GIRIGARA_H
#define GIRIGARA_ENGINE_GIRIGARA_H

#include <memory>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <type_traits>
#include <cstdint>

#include <Core/Export.h>
#include <Core/CoreContext.h>
#include <Core/InputKillSwitch.h>
#include <Scene/SceneManager.h>
#include <Network/ENetContext.h>
#include <Network/ENetNode.h>
#include <Network/NetworkSystem.h>
#ifndef GIRIGARA_PURE_CLIENT
#include <Server/ServerResourceManager.h>
#endif

#ifndef GIRIGARA_SERVER
#include <Window/IPlatformWindow.h>
#ifdef __ANDROID__
#include <Window/AndroidWindow.h>
#else
#include <Window/GlfwContext.h>
#include <Window/WindowManager.h>
#endif
#include <Renderer/VulkanContext.h>
#include <System/KeyboardSystem.h>
#include <Client/ClientResourceManager.h>
#include <Audio/AudioSystem.h>
#include <UI/UIManager.h>
#include <UI/UIConsole.h>
#include <UI/UISettingsMenu.h>
#endif

struct GirigaraConfig {
    bool headless = false;              // true = 無頭伺服器模式
    int width = 1280;
    int height = 720;
    std::string title = "Project Girigara";
    int tickRate = 20;                  // 固定邏輯更新頻率 (Hz，無頭伺服器用)
    int targetFps = 120;                // 圖形模式目標渲染幀率 (Hz，開發時可設 30 省電)
    bool enableOvertimeWatchdog = true; // true = 累計 10,000 次單幀超時直接 std::abort() 閃退
    bool enableAudio = true;
    bool enableNetwork = true;
    bool enableDevTools = true;         // 內建開發者 Console 與系統設定視窗
    bool rebuildWindowOnResume = true;  // Android 切背景/鎖屏回來是否重建視窗（false = 保持無頭執行不恢復渲染）
    SceneBackStackPolicy backStackPolicy = SceneBackStackPolicy::RebuildOnPop; // 返回堆疊策略（無頭模式自動強制 Disabled）
    SceneTransitionConfig defaultTransition{}; // 場景轉場全域預設設定（預設關閉保持向下相容）
    InputKillSwitch inputKillSwitch{};  // 鍵盤/滑鼠/觸控/手把輸入源頭總開關
    void* nativeWindowHandle = nullptr; // Android ANativeWindow*（桌面端為 nullptr）
    void* androidAssetManager = nullptr; // Android AAssetManager*（桌面端為 nullptr）
    std::string serverConfigPath = "server.cfg"; // 無頭模式自動讀取的設定檔
};

class GIRIGARA_API Girigara {
public:
    // 狀態模式輕量建構標籤：讓繼承自 Girigara 的迴圈狀態物件不重複初始化硬體子系統
    struct StateTag {};

    explicit Girigara(const GirigaraConfig& config = GirigaraConfig{});
    Girigara(Girigara&& other) noexcept;
    Girigara& operator=(Girigara&& other) noexcept;
    virtual ~Girigara();

    Girigara(const Girigara&) = delete;
    Girigara& operator=(const Girigara&) = delete;

    // 狀態轉換：以移動建構直接轉移所有核心子系統至下一個狀態，並清空目前狀態
    template <typename NextStateT, typename... Args>
    NextStateT transitionTo(Args&&... args) && {
        static_assert(std::is_base_of_v<Girigara, NextStateT>, "Next state must inherit from class Girigara");
        return NextStateT(std::move(*this), std::forward<Args>(args)...);
    }

    bool isMovedFrom() const noexcept { return m_isMovedFrom; }

    // 啟動引擎主迴圈（依當前掛載的狀態或子類實作執行）
    void run();
    void stop();

    // 狀態模式：動態切換主迴圈運作狀態（所有狀態皆繼承自 class Girigara）
    void setLoopState(std::unique_ptr<Girigara> state);

    template <typename StateT, typename... Args>
    StateT* setLoopState(Args&&... args) {
        static_assert(std::is_base_of_v<Girigara, StateT>, "Loop state must inherit from class Girigara");
        auto state = std::make_unique<StateT>(StateTag{}, std::forward<Args>(args)...);
        StateT* raw = state.get();
        setLoopState(std::move(state));
        return raw;
    }

    Girigara* getLoopState() const noexcept { return m_loopState.get(); }
    virtual const char* getLoopStateName() const noexcept { return "Loop_even_matter_what_happens"; }

    // 跨執行緒喚醒處於事件阻塞模式（Until_the_Echo_Response）的主迴圈
    void requestWakeup();

    // 網路控制
#ifndef GIRIGARA_PURE_CLIENT
    bool startServer(uint16_t port = 25565, size_t maxClients = 32);
#endif
    bool connectToServer(const std::string& host, uint16_t port = 25565);

#if !defined(GIRIGARA_SERVER) && !defined(GIRIGARA_PURE_CLIENT)
    // 單機內建無頭伺服器分身（共用同一套 Girigara 引擎）
    void startIntegratedServer(uint16_t port = 25565, int tickRate = 20);
    void stopIntegratedServer();
#endif

    // 場景切換與掛載（支援返回堆疊與平級切換）
    template <typename T, typename... Args>
    void switchScene(Args&&... args) {
        m_sceneManager->switchScene<T>(std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    void switchSceneWithTransition(const SceneTransitionConfig& cfg, Args&&... args) {
        m_sceneManager->switchSceneWithTransition<T>(cfg, std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    void pushScene(SceneStackRetention retention, bool keepUpdatingWhenSuspended, Args&&... args) {
        m_sceneManager->pushScene<T>(retention, keepUpdatingWhenSuspended, std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    void pushScene(Args&&... args) {
        m_sceneManager->pushScene<T>(std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    void pushSceneWithTransition(const SceneTransitionConfig& cfg,
                                 SceneStackRetention retention,
                                 bool keepUpdatingWhenSuspended,
                                 Args&&... args) {
        m_sceneManager->pushSceneWithTransition<T>(cfg, retention, keepUpdatingWhenSuspended,
                                                   std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    void pushSceneWithTransition(const SceneTransitionConfig& cfg, Args&&... args) {
        m_sceneManager->pushSceneWithTransition<T>(cfg, std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    void replaceTopScene(Args&&... args) {
        m_sceneManager->replaceTopScene<T>(std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    void replaceTopSceneWithTransition(const SceneTransitionConfig& cfg, Args&&... args) {
        m_sceneManager->replaceTopSceneWithTransition<T>(cfg, std::forward<Args>(args)...);
    }

    bool popScene() {
        return m_sceneManager->popScene();
    }

    bool popScene(const SceneTransitionConfig& cfg) {
        return m_sceneManager->popScene(cfg);
    }

    template <typename T, typename... Args>
    void preloadInterstitialScene(const std::string& key, Args&&... args) {
        m_sceneManager->preloadInterstitialScene<T>(key, std::forward<Args>(args)...);
    }

    // 核心子系統存取（給各個 main 進入點或測試程式直接呼叫）
    InputKillSwitch& getInputKillSwitch() noexcept { return m_config.inputKillSwitch; }
    const InputKillSwitch& getInputKillSwitch() const noexcept { return m_config.inputKillSwitch; }
    bool shouldRebuildWindowOnResume() const noexcept { return m_config.rebuildWindowOnResume; }
    void setRebuildWindowOnResume(bool rebuild) noexcept { m_config.rebuildWindowOnResume = rebuild; }

    CoreContext& getContext() { return *m_context; }
    EventBus& getEventBus() { return *m_context->eventBus; }
    LoggerSystem& getLogger() { return *m_context->logger; }
    ConsoleSystem& getConsole() { return *m_context->console; }
    FileSystem& getFileSystem() { return *m_context->fileSystem; }
    SceneManager& getSceneManager() { return *m_sceneManager; }
    IResourceManager& getResources() { return *m_context->resources; }
    ENetNode* getNetwork() { return m_network.get(); }
    NetworkSystem* getNetworkSystem() { return m_networkSystem.get(); }

#ifndef GIRIGARA_SERVER
    SettingsRegistry& getSettings() { return *m_context->settings; }
    VulkanContext& getVulkanContext() { return *m_vkCtx; }
    IPlatformWindow* getMainWindow() { return m_windows.empty() ? nullptr : m_windows.front().get(); }
    UIManager* getUIManager() { return m_uiManager.get(); }
    AudioSystem* getAudio() { return m_audio.get(); }
    KeyboardSystem* getKeyboard() { return m_keyboard.get(); }
#endif

protected:
    // 供狀態子類（Loop_even_matter_what_happens / Until_the_Echo_Response）建構輕量狀態實體
    explicit Girigara(StateTag) noexcept;

    // 狀態模式核心入口：由子類覆寫實際主迴圈行為，操作傳入的主迴圈持有者 host
    virtual void runLoop(Girigara& host);
    // 移動建構將狀態轉移給下一個 Girigara 子類前呼叫（供子類先安全停止背景執行緒）
    virtual void onBeforeMoveOut() noexcept {}

    // 供狀態子類調用的主迴圈基礎積木
    bool isRunning() const noexcept { return m_isRunning.load(std::memory_order_acquire); }
    bool isStateSwitchPending() const noexcept { return m_stateSwitchPending.load(std::memory_order_acquire); }
    bool isHeadlessMode() const noexcept { return m_config.headless; }
    const GirigaraConfig& getConfig() const noexcept { return m_config; }

    static bool shouldContinueLoop(const Girigara& host);
    static void pollHostInputsAndNetwork(Girigara& host, int networkPollTimeoutMs = 0);
    static void waitHostForEventsOrWakeup(Girigara& host, double timeoutSeconds);
    static void stepHostLogic(Girigara& host, float dt);
    static bool renderHostWindows(Girigara& host);
    static bool syncHostWindowResize(Girigara& host, int& lastFbWidth, int& lastFbHeight);
    static bool consumeHostWakeup(Girigara& host) noexcept;
    static bool hasHostPendingUIWork(const Girigara& host) noexcept;
    static bool isHostTransitioning(const Girigara& host) noexcept;
    static void runContinuousLoop(Girigara& host);
    static void runContinuousLoopWhile(Girigara& host, const std::function<bool()>& keepRunning);

private:
#ifndef GIRIGARA_PURE_CLIENT
    void initHeadlessSubsystems();
    void runHeadlessLoop();
#endif
#ifndef GIRIGARA_SERVER
    void initGraphicalSubsystems();
    void initDevTools(float width, float height);
    void runGraphicalLoop(const std::function<bool()>& extraContinuePred = nullptr);
#endif

    void rebindAfterMove() noexcept;
    void shutdownSubsystems() noexcept;

    GirigaraConfig m_config;
    bool m_isStateProxy{false};
    bool m_isMovedFrom{false};
    std::atomic<bool> m_isRunning{false};
    std::atomic<bool> m_stateSwitchPending{false};
    std::atomic<bool> m_wakeupRequested{false};
    mutable std::mutex m_wakeupMutex;
    std::condition_variable m_wakeupCv;

    // 狀態模式：目前生效與待切換的主迴圈狀態（皆繼承自 Girigara）
    mutable std::mutex m_stateMutex;
    std::unique_ptr<Girigara> m_loopState;
    std::unique_ptr<Girigara> m_pendingLoopState;

    // 1. 全端共用核心與場景管理器
    std::unique_ptr<CoreContext> m_context;
#ifndef GIRIGARA_PURE_CLIENT
    std::unique_ptr<ServerResourceManager> m_serverResources;
#endif
    std::unique_ptr<SceneManager> m_sceneManager;

    // 2. 網路層（ENet 傳輸 + EventBus/SceneManager 路由器）
    std::unique_ptr<ENetContext> m_enetCtx;
    std::unique_ptr<ENetNode> m_network;
    std::unique_ptr<NetworkSystem> m_networkSystem;

#ifndef GIRIGARA_SERVER
    // 3. 圖形、多視窗預留、輸入、音訊與 UI 層
#ifndef __ANDROID__
    std::unique_ptr<GlfwContext> m_glfw;
#endif
    std::unique_ptr<VulkanContext> m_vkCtx;
    std::vector<std::unique_ptr<IPlatformWindow>> m_windows;
    std::unique_ptr<KeyboardSystem> m_keyboard;
    std::unique_ptr<AudioSystem> m_audio;
    std::unique_ptr<ClientResourceManager> m_clientResources;
    std::unique_ptr<UIManager> m_uiManager;

    // 內建開發者工具（非擁有指標，生命週期由 UIManager::m_overlayUI 管理）
    UIConsole* m_devConsole{nullptr};
    UISettingsMenu* m_devSettingsMenu{nullptr};

#ifndef GIRIGARA_PURE_CLIENT
    // 單機開房的內建無頭引擎分身
    std::unique_ptr<Girigara> m_integratedServer;
    std::jthread m_integratedServerThread;
#endif
#endif
};

#endif // GIRIGARA_ENGINE_GIRIGARA_H
