#ifndef GIRIGARA_PLATFORM_ANDROID_BRIDGE_H
#define GIRIGARA_PLATFORM_ANDROID_BRIDGE_H

#ifdef __ANDROID__

#include <Core/Export.h>
#include <Event/Event.h>
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

class Girigara;

struct AndroidLaunchContext {
    ANativeWindow* initialWindow = nullptr;
    AAssetManager* assetManager = nullptr;
    std::string internalDataPath;
    std::string cachePath;
    std::string initialDeepLink;
    int initialWidth = 0;
    int initialHeight = 0;
};

struct AndroidSafeAreaInsets {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

class GIRIGARA_API AndroidBridge {
public:
    using GameEntryFn = std::function<void(AndroidBridge&, const AndroidLaunchContext&)>;
    using DeepLinkCallback = std::function<void(const std::string&)>;
    using ExtensionResultCallback = std::function<void(int cmdId, int requestId, int statusCode, const std::string& payload)>;
    using ThermalCallback = std::function<void(int thermalStatus)>;

    static AndroidBridge& instance();

    // 由遊戲 .so 靜態初始化註冊唯一入口（純 C++23，無需 android_native_app_glue）
    static void registerGameEntry(GameEntryFn entry);

    // 綁定 / 解綁引擎實例（自動接管 AndroidWindow 事件泵、UIInputField 原生輸入框與返回管線）
    void attachEngine(Girigara& engine);
    void detachEngine();

    // 事件佇列泵（由 AndroidWindow 的 poll / wait / wake 回調驅動）
    void pumpEvents(int timeoutMs);
    void wake();

    // 堆疊最底層返回策略設定
    void setBackRootPolicy(BackRootPolicy policy) noexcept { m_backRootPolicy = policy; }
    BackRootPolicy getBackRootPolicy() const noexcept { return m_backRootPolicy; }
    void setDoubleTapExitOptions(std::chrono::milliseconds window,
                                 std::string toastHint,
                                 bool closeAppInsteadOfBackground = true);

    // 執行期回調註冊
    void setDeepLinkCallback(DeepLinkCallback cb);
    void setExtensionResultCallback(ExtensionResultCallback cb);
    void setThermalCallback(ThermalCallback cb);
    AndroidSafeAreaInsets getSafeAreaInsets() const noexcept;

    // 平台能力（C++ -> Java，全部使用初始化時快取好的 jmethodID，零反射查詢）
    void enterImmersiveMode();
    void setKeepScreenOn(bool enabled);
    void setPreferredRefreshRate(float fps);
    void setPointerCapture(bool capture);
    void setRequestedOrientationMode(int orientation);
    void setSystemBackInterceptEnabled(bool enabled);
    void moveTaskToBackground();
    void finishActivity();
    void showToast(const std::string& message, bool longDuration = false);
    void copyToClipboard(const std::string& label, const std::string& text);
    std::string readFromClipboard();
    void showInputDialog(const std::string& title, const std::string& initialText, bool numericOnly);
    void setMulticastLockEnabled(bool enabled);
    void vibratePhone(int64_t durationMs, int amplitude = -1);
    void vibrateGamepad(int deviceId, int64_t durationMs, int amplitude = -1);
    void shareText(const std::string& subject, const std::string& text);
    void openBrowser(const std::string& url);
    std::string collectDeviceStatusReport();
    void shareDeviceStatusReport();
    std::string inspectAppSignatureInfo();
    void dispatchExtensionCommand(int cmdId, int requestId,
                                  const std::string& arg1 = {},
                                  const std::string& arg2 = {});

    // 供 JNI 橋接實作呼叫的內部事件推入介面
    void postTask(std::function<void()> task);
    void notifyActivityCreated(AAssetManager* assetMgr, std::string internalPath, std::string cachePath);
    void notifySurfaceCreated(ANativeWindow* window, int width, int height);
    void notifySurfaceChanged(ANativeWindow* window, int width, int height);
    void notifySurfaceDestroyed();
    void notifyActivityDestroyed();
    void notifyWindowFocusChanged(bool hasFocus);
    void notifySafeAreaInsetsChanged(int left, int top, int right, int bottom);
    void notifyTouchEvent(int deviceId, int pointerId, int action, float x, float y, float pressure);
    void notifyMouseEvent(int deviceId, int action, int buttonState, float x, float y,
                          float scrollX, float scrollY, bool relative);
    void notifyKeyEvent(int deviceId, int keyCode, int action, int metaState, int repeatCount, int unicodeChar);
    void notifyGamepadAxis(int deviceId, float lx, float ly, float rx, float ry,
                           float lt, float rt, float hatX, float hatY);
    void notifyInputDeviceChanged(int deviceId, int changeType, int sources, std::string name);
    void notifyBackGesture(int phase, float progress, int swipeEdge, float touchX, float touchY);
    void notifyDeepLink(std::string url);
    void notifyTextInputResult(bool committed, std::string text);
    void notifyThermalStatusChanged(int thermalStatus);
    void notifyExtensionResult(int cmdId, int requestId, int statusCode, std::string payload);

private:
    AndroidBridge() = default;
    ~AndroidBridge();

    AndroidBridge(const AndroidBridge&) = delete;
    AndroidBridge& operator=(const AndroidBridge&) = delete;

    void startEngineThreadLocked();
    void executeBackRootPolicy();
    static int mapAndroidKeyCode(int androidKeyCode) noexcept;
    static int mapAndroidMetaState(int androidMetaState) noexcept;

    std::mutex m_queueMutex;
    std::condition_variable m_queueCv;
    std::queue<std::function<void()>> m_tasks;
    bool m_wakeSignaled = false;

    mutable std::mutex m_stateMutex;
    Girigara* m_engine = nullptr;
    AndroidLaunchContext m_launchCtx{};
    ANativeWindow* m_activeWindow = nullptr;
    AndroidSafeAreaInsets m_safeInsets{};
    bool m_engineThreadStarted = false;
    bool m_destroyRequested = false;
    bool m_exitInProgress = false;
    std::thread m_engineThread;

    std::function<void(const std::string&)> m_pendingInputCommit;
    DeepLinkCallback m_deepLinkCallback;
    ExtensionResultCallback m_extensionCallback;
    ThermalCallback m_thermalCallback;

    BackRootPolicy m_backRootPolicy = BackRootPolicy::DoubleTap2sToExit;
    std::chrono::milliseconds m_doubleTapWindow{2000};
    std::string m_doubleTapHint = "再按一次返回鍵退出";
    bool m_doubleTapClosesApp = true;
    std::chrono::steady_clock::time_point m_lastRootBackTime{};
    bool m_hasLastRootBackTime = false;
};

// RAII 靜態註冊器：讓遊戲 .so 在載入時以純 C++23 註冊進入點
struct AndroidGameEntryRegistrar {
    explicit AndroidGameEntryRegistrar(AndroidBridge::GameEntryFn fn) {
        AndroidBridge::registerGameEntry(std::move(fn));
    }
};

#endif // __ANDROID__

#endif // GIRIGARA_PLATFORM_ANDROID_BRIDGE_H
