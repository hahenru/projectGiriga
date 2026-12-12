#include <Platform/AndroidBridge.h>

#ifdef __ANDROID__

#include <Girigara.h>
#include <Core/InputCode.h>
#include <Event/Event.h>
#include <UI/UIInputField.h>
#include <Window/AndroidWindow.h>
#include <android/asset_manager_jni.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <exception>
#include <utility>

namespace {
    constexpr const char* kLogTag = "GirigaraBridge";
    constexpr const char* kActivityClassPath = "com/hahenru/girigara/GirigaraActivity";

    // 全域快取的 JVM / Activity 參考與全部 jmethodID（於 JNI_OnLoad 一次完成，執行期零反射）
    struct CachedJniState {
        JavaVM* vm = nullptr;
        jobject activityGlobalRef = nullptr;

        jmethodID enterImmersiveMode = nullptr;
        jmethodID setKeepScreenOn = nullptr;
        jmethodID setPreferredRefreshRate = nullptr;
        jmethodID setPointerCapture = nullptr;
        jmethodID setRequestedOrientationMode = nullptr;
        jmethodID setSystemBackInterceptEnabled = nullptr;
        jmethodID moveTaskToBackground = nullptr;
        jmethodID finishActivity = nullptr;
        jmethodID showToast = nullptr;
        jmethodID copyToClipboard = nullptr;
        jmethodID readFromClipboard = nullptr;
        jmethodID showInputDialog = nullptr;
        jmethodID setMulticastLockEnabled = nullptr;
        jmethodID vibratePhone = nullptr;
        jmethodID vibrateGamepad = nullptr;
        jmethodID shareText = nullptr;
        jmethodID openBrowser = nullptr;
        jmethodID collectDeviceStatusReport = nullptr;
        jmethodID shareDeviceStatusReport = nullptr;
        jmethodID inspectAppSignatureInfo = nullptr;
        jmethodID dispatchExtensionCommand = nullptr;
    };

    CachedJniState g_jni{};
    std::mutex g_entryMutex;
    AndroidBridge::GameEntryFn g_gameEntry;

    // 每個非 UI 執行緒只在首次呼叫時 Attach 一次，執行緒結束時透過 thread_local RAII 自動 Detach
    class ThreadLocalJniAttachment {
    public:
        JNIEnv* getEnv() {
            if (!g_jni.vm) return nullptr;
            JNIEnv* env = nullptr;
            if (g_jni.vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) {
                return env;
            }
            if (g_jni.vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
                m_attached = true;
                return env;
            }
            return nullptr;
        }

        ~ThreadLocalJniAttachment() {
            if (m_attached && g_jni.vm) {
                g_jni.vm->DetachCurrentThread();
            }
        }

    private:
        bool m_attached = false;
    };

    JNIEnv* getThreadJniEnv() {
        thread_local ThreadLocalJniAttachment attachment;
        return attachment.getEnv();
    }

    std::string jstringToStdString(JNIEnv* env, jstring jstr) {
        if (!env || !jstr) return {};
        const char* utf = env->GetStringUTFChars(jstr, nullptr);
        if (!utf) return {};
        std::string out(utf);
        env->ReleaseStringUTFChars(jstr, utf);
        return out;
    }

    void clearJniException(JNIEnv* env) {
        if (env && env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
    }

    // =========================================================================
    // Java -> C++ 原生回調實作（由 JNI_OnLoad 透過 RegisterNatives 一次性綁定）
    // =========================================================================
    void JNICALL jniOnCreate(JNIEnv* env, jobject thiz, jobject jAssetMgr, jstring jInternalPath, jstring jCachePath) {
        if (g_jni.activityGlobalRef) {
            env->DeleteGlobalRef(g_jni.activityGlobalRef);
            g_jni.activityGlobalRef = nullptr;
        }
        g_jni.activityGlobalRef = env->NewGlobalRef(thiz);

        AAssetManager* assetMgr = jAssetMgr ? AAssetManager_fromJava(env, jAssetMgr) : nullptr;
        AndroidBridge::instance().notifyActivityCreated(
            assetMgr,
            jstringToStdString(env, jInternalPath),
            jstringToStdString(env, jCachePath));
    }

    void JNICALL jniOnStart(JNIEnv*, jobject) {}
    void JNICALL jniOnResume(JNIEnv*, jobject) {}
    void JNICALL jniOnPause(JNIEnv*, jobject) {}
    void JNICALL jniOnStop(JNIEnv*, jobject) {}

    void JNICALL jniOnDestroy(JNIEnv* env, jobject) {
        AndroidBridge::instance().notifyActivityDestroyed();
        if (g_jni.activityGlobalRef) {
            env->DeleteGlobalRef(g_jni.activityGlobalRef);
            g_jni.activityGlobalRef = nullptr;
        }
    }

    void JNICALL jniOnWindowFocusChanged(JNIEnv*, jobject, jboolean hasFocus) {
        AndroidBridge::instance().notifyWindowFocusChanged(hasFocus == JNI_TRUE);
    }

    void JNICALL jniOnSurfaceCreated(JNIEnv* env, jobject, jobject jSurface, jint width, jint height) {
        ANativeWindow* win = jSurface ? ANativeWindow_fromSurface(env, jSurface) : nullptr;
        AndroidBridge::instance().notifySurfaceCreated(win, static_cast<int>(width), static_cast<int>(height));
    }

    void JNICALL jniOnSurfaceChanged(JNIEnv* env, jobject, jobject jSurface, jint width, jint height) {
        ANativeWindow* win = jSurface ? ANativeWindow_fromSurface(env, jSurface) : nullptr;
        AndroidBridge::instance().notifySurfaceChanged(win, static_cast<int>(width), static_cast<int>(height));
    }

    void JNICALL jniOnSurfaceDestroyed(JNIEnv*, jobject) {
        AndroidBridge::instance().notifySurfaceDestroyed();
    }

    void JNICALL jniOnSafeAreaInsetsChanged(JNIEnv*, jobject, jint left, jint top, jint right, jint bottom) {
        AndroidBridge::instance().notifySafeAreaInsetsChanged(left, top, right, bottom);
    }

    void JNICALL jniOnTouchEvent(JNIEnv*, jobject, jint deviceId, jint pointerId, jint action,
                                 jfloat x, jfloat y, jfloat pressure) {
        AndroidBridge::instance().notifyTouchEvent(deviceId, pointerId, action, x, y, pressure);
    }

    void JNICALL jniOnMouseEvent(JNIEnv*, jobject, jint deviceId, jint action, jint buttonState,
                                 jfloat x, jfloat y, jfloat scrollX, jfloat scrollY, jboolean relative) {
        AndroidBridge::instance().notifyMouseEvent(deviceId, action, buttonState, x, y,
                                                   scrollX, scrollY, relative == JNI_TRUE);
    }

    void JNICALL jniOnKeyEvent(JNIEnv*, jobject, jint deviceId, jint keyCode, jint action,
                               jint metaState, jint repeatCount, jint unicodeChar) {
        AndroidBridge::instance().notifyKeyEvent(deviceId, keyCode, action, metaState, repeatCount, unicodeChar);
    }

    void JNICALL jniOnGamepadAxis(JNIEnv*, jobject, jint deviceId,
                                  jfloat lx, jfloat ly, jfloat rx, jfloat ry,
                                  jfloat lt, jfloat rt, jfloat hatX, jfloat hatY) {
        AndroidBridge::instance().notifyGamepadAxis(deviceId, lx, ly, rx, ry, lt, rt, hatX, hatY);
    }

    void JNICALL jniOnInputDeviceChanged(JNIEnv* env, jobject, jint deviceId, jint changeType,
                                         jint sources, jstring jName) {
        AndroidBridge::instance().notifyInputDeviceChanged(deviceId, changeType, sources,
                                                           jstringToStdString(env, jName));
    }

    void JNICALL jniOnBackGesture(JNIEnv*, jobject, jint phase, jfloat progress,
                                  jint swipeEdge, jfloat touchX, jfloat touchY) {
        AndroidBridge::instance().notifyBackGesture(phase, progress, swipeEdge, touchX, touchY);
    }

    void JNICALL jniOnDeepLink(JNIEnv* env, jobject, jstring jUrl) {
        AndroidBridge::instance().notifyDeepLink(jstringToStdString(env, jUrl));
    }

    void JNICALL jniOnTextInputResult(JNIEnv* env, jobject, jboolean committed, jstring jText) {
        AndroidBridge::instance().notifyTextInputResult(committed == JNI_TRUE, jstringToStdString(env, jText));
    }

    void JNICALL jniOnThermalStatusChanged(JNIEnv*, jobject, jint status) {
        AndroidBridge::instance().notifyThermalStatusChanged(status);
    }

    void JNICALL jniOnExtensionResult(JNIEnv* env, jobject, jint cmdId, jint requestId,
                                      jint statusCode, jstring jPayload) {
        AndroidBridge::instance().notifyExtensionResult(cmdId, requestId, statusCode,
                                                        jstringToStdString(env, jPayload));
    }

    bool cacheActivityMethods(JNIEnv* env, jclass cls) {
        g_jni.enterImmersiveMode            = env->GetMethodID(cls, "enterImmersiveMode", "()V");
        g_jni.setKeepScreenOn               = env->GetMethodID(cls, "setKeepScreenOn", "(Z)V");
        g_jni.setPreferredRefreshRate       = env->GetMethodID(cls, "setPreferredRefreshRate", "(F)V");
        g_jni.setPointerCapture             = env->GetMethodID(cls, "setPointerCapture", "(Z)V");
        g_jni.setRequestedOrientationMode   = env->GetMethodID(cls, "setRequestedOrientationMode", "(I)V");
        g_jni.setSystemBackInterceptEnabled = env->GetMethodID(cls, "setSystemBackInterceptEnabled", "(Z)V");
        g_jni.moveTaskToBackground          = env->GetMethodID(cls, "moveTaskToBackground", "()V");
        g_jni.finishActivity                = env->GetMethodID(cls, "finishActivity", "()V");
        g_jni.showToast                     = env->GetMethodID(cls, "showToast", "(Ljava/lang/String;Z)V");
        g_jni.copyToClipboard               = env->GetMethodID(cls, "copyToClipboard", "(Ljava/lang/String;Ljava/lang/String;)V");
        g_jni.readFromClipboard             = env->GetMethodID(cls, "readFromClipboard", "()Ljava/lang/String;");
        g_jni.showInputDialog               = env->GetMethodID(cls, "showInputDialog", "(Ljava/lang/String;Ljava/lang/String;Z)V");
        g_jni.setMulticastLockEnabled       = env->GetMethodID(cls, "setMulticastLockEnabled", "(Z)V");
        g_jni.vibratePhone                  = env->GetMethodID(cls, "vibratePhone", "(JI)V");
        g_jni.vibrateGamepad                = env->GetMethodID(cls, "vibrateGamepad", "(IJI)V");
        g_jni.shareText                     = env->GetMethodID(cls, "shareText", "(Ljava/lang/String;Ljava/lang/String;)V");
        g_jni.openBrowser                   = env->GetMethodID(cls, "openBrowser", "(Ljava/lang/String;)V");
        g_jni.collectDeviceStatusReport     = env->GetMethodID(cls, "collectDeviceStatusReport", "()Ljava/lang/String;");
        g_jni.shareDeviceStatusReport       = env->GetMethodID(cls, "shareDeviceStatusReport", "()V");
        g_jni.inspectAppSignatureInfo       = env->GetMethodID(cls, "inspectAppSignatureInfo", "()Ljava/lang/String;");
        g_jni.dispatchExtensionCommand      = env->GetMethodID(cls, "dispatchExtensionCommand", "(IILjava/lang/String;Ljava/lang/String;)V");
        clearJniException(env);
        return true;
    }
}

// JVM 載入引擎動態庫時唯一必要之 C ABI 入口：一次性註冊全部原生方法並快取所有 Java jmethodID
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    g_jni.vm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        return JNI_ERR;
    }

    jclass cls = env->FindClass(kActivityClassPath);
    if (!cls) {
        clearJniException(env);
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "找不到 %s，略過 RegisterNatives", kActivityClassPath);
        return JNI_VERSION_1_6;
    }

    static const JNINativeMethod kMethods[] = {
        { "nativeOnCreate",               "(Landroid/content/res/AssetManager;Ljava/lang/String;Ljava/lang/String;)V", reinterpret_cast<void*>(&jniOnCreate) },
        { "nativeOnStart",                "()V",                                                                        reinterpret_cast<void*>(&jniOnStart) },
        { "nativeOnResume",               "()V",                                                                        reinterpret_cast<void*>(&jniOnResume) },
        { "nativeOnPause",                "()V",                                                                        reinterpret_cast<void*>(&jniOnPause) },
        { "nativeOnStop",                 "()V",                                                                        reinterpret_cast<void*>(&jniOnStop) },
        { "nativeOnDestroy",              "()V",                                                                        reinterpret_cast<void*>(&jniOnDestroy) },
        { "nativeOnWindowFocusChanged",   "(Z)V",                                                                       reinterpret_cast<void*>(&jniOnWindowFocusChanged) },
        { "nativeOnSurfaceCreated",       "(Landroid/view/Surface;II)V",                                                reinterpret_cast<void*>(&jniOnSurfaceCreated) },
        { "nativeOnSurfaceChanged",       "(Landroid/view/Surface;II)V",                                                reinterpret_cast<void*>(&jniOnSurfaceChanged) },
        { "nativeOnSurfaceDestroyed",     "()V",                                                                        reinterpret_cast<void*>(&jniOnSurfaceDestroyed) },
        { "nativeOnSafeAreaInsetsChanged","(IIII)V",                                                                    reinterpret_cast<void*>(&jniOnSafeAreaInsetsChanged) },
        { "nativeOnTouchEvent",           "(IIIFFF)V",                                                                  reinterpret_cast<void*>(&jniOnTouchEvent) },
        { "nativeOnMouseEvent",           "(IIIFFFFZ)V",                                                                reinterpret_cast<void*>(&jniOnMouseEvent) },
        { "nativeOnKeyEvent",             "(IIIIII)V",                                                                  reinterpret_cast<void*>(&jniOnKeyEvent) },
        { "nativeOnGamepadAxis",          "(IFFFFFFFF)V",                                                               reinterpret_cast<void*>(&jniOnGamepadAxis) },
        { "nativeOnInputDeviceChanged",   "(IIILjava/lang/String;)V",                                                   reinterpret_cast<void*>(&jniOnInputDeviceChanged) },
        { "nativeOnBackGesture",          "(IFIFF)V",                                                                   reinterpret_cast<void*>(&jniOnBackGesture) },
        { "nativeOnDeepLink",             "(Ljava/lang/String;)V",                                                      reinterpret_cast<void*>(&jniOnDeepLink) },
        { "nativeOnTextInputResult",      "(ZLjava/lang/String;)V",                                                     reinterpret_cast<void*>(&jniOnTextInputResult) },
        { "nativeOnThermalStatusChanged", "(I)V",                                                                       reinterpret_cast<void*>(&jniOnThermalStatusChanged) },
        { "nativeOnExtensionResult",      "(IIILjava/lang/String;)V",                                                   reinterpret_cast<void*>(&jniOnExtensionResult) },
    };

    if (env->RegisterNatives(cls, kMethods, static_cast<jint>(sizeof(kMethods) / sizeof(kMethods[0]))) != JNI_OK) {
        clearJniException(env);
        env->DeleteLocalRef(cls);
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "RegisterNatives 失敗");
        return JNI_ERR;
    }

    cacheActivityMethods(env, cls);
    env->DeleteLocalRef(cls);
    return JNI_VERSION_1_6;
}

// =============================================================================
// AndroidBridge 實作
// =============================================================================
AndroidBridge& AndroidBridge::instance() {
    static AndroidBridge s_instance;
    return s_instance;
}

AndroidBridge::~AndroidBridge() {
    if (m_engineThread.joinable()) {
        m_engineThread.join();
    }
    if (m_activeWindow) {
        ANativeWindow_release(m_activeWindow);
        m_activeWindow = nullptr;
    }
    m_launchCtx.initialWindow = nullptr;
}

void AndroidBridge::registerGameEntry(GameEntryFn entry) {
    std::lock_guard<std::mutex> lock(g_entryMutex);
    g_gameEntry = std::move(entry);
}

void AndroidBridge::attachEngine(Girigara& engine) {
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_engine = &engine;
    }

    UIInputField::setPlatformInputHandler(
        [this](const std::string& currentText, bool numericOnly, std::function<void(const std::string&)> onCommit) {
            {
                std::lock_guard<std::mutex> lock(m_stateMutex);
                m_pendingInputCommit = std::move(onCommit);
            }
            showInputDialog(numericOnly ? "輸入數字" : "輸入文字", currentText, numericOnly);
        });

    if (auto* win = dynamic_cast<AndroidWindow*>(engine.getMainWindow())) {
        win->setPollCallback([this]() { pumpEvents(0); });
        win->setWaitCallback([this](int timeoutMs) { pumpEvents(timeoutMs); });
        win->setWakeCallback([this]() { wake(); });
    }
}

void AndroidBridge::detachEngine() {
    UIInputField::setPlatformInputHandler(nullptr);
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_engine = nullptr;
    m_pendingInputCommit = nullptr;
}

void AndroidBridge::postTask(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        m_tasks.push(std::move(task));
        m_wakeSignaled = true;
    }
    m_queueCv.notify_all();
}

void AndroidBridge::wake() {
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        m_wakeSignaled = true;
    }
    m_queueCv.notify_all();
}

void AndroidBridge::pumpEvents(int timeoutMs) {
    std::queue<std::function<void()>> localTasks;
    {
        std::unique_lock<std::mutex> lock(m_queueMutex);
        if (m_tasks.empty() && !m_wakeSignaled) {
            if (timeoutMs < 0) {
                m_queueCv.wait(lock, [this]() { return !m_tasks.empty() || m_wakeSignaled; });
            } else if (timeoutMs > 0) {
                m_queueCv.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                                   [this]() { return !m_tasks.empty() || m_wakeSignaled; });
            }
        }
        m_wakeSignaled = false;
        localTasks.swap(m_tasks);
    }

    while (!localTasks.empty()) {
        auto task = std::move(localTasks.front());
        localTasks.pop();
        if (task) {
            task();
        }
    }
}

void AndroidBridge::setDoubleTapExitOptions(std::chrono::milliseconds window,
                                            std::string toastHint,
                                            bool closeAppInsteadOfBackground) {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_doubleTapWindow = window;
    m_doubleTapHint = std::move(toastHint);
    m_doubleTapClosesApp = closeAppInsteadOfBackground;
}

void AndroidBridge::setDeepLinkCallback(DeepLinkCallback cb) {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_deepLinkCallback = std::move(cb);
}

void AndroidBridge::setExtensionResultCallback(ExtensionResultCallback cb) {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_extensionCallback = std::move(cb);
}

void AndroidBridge::setThermalCallback(ThermalCallback cb) {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_thermalCallback = std::move(cb);
}

AndroidSafeAreaInsets AndroidBridge::getSafeAreaInsets() const noexcept {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    return m_safeInsets;
}

void AndroidBridge::startEngineThreadLocked() {
    if (m_engineThreadStarted || !m_launchCtx.initialWindow) return;
    m_engineThreadStarted = true;
    AndroidLaunchContext ctxCopy = m_launchCtx;

    m_engineThread = std::thread([this, ctxCopy]() {
        GameEntryFn entry;
        {
            std::lock_guard<std::mutex> lock(g_entryMutex);
            entry = g_gameEntry;
        }
        if (!entry) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "尚未透過 AndroidGameEntryRegistrar 註冊遊戲進入點");
            return;
        }
        try {
            entry(*this, ctxCopy);
        } catch (const std::exception& e) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "引擎執行緒發生未捕獲例外: %s", e.what());
        }
    });
}

void AndroidBridge::notifyActivityCreated(AAssetManager* assetMgr, std::string internalPath, std::string cachePath) {
    // 清除前一次 Activity 生命週期可能殘留的過期任務（避免從多工列表重開時誤觸舊的 onWindowTerm / stop）
    {
        std::lock_guard<std::mutex> qLock(m_queueMutex);
        std::queue<std::function<void()>> empty;
        m_tasks.swap(empty);
        m_wakeSignaled = false;
    }

    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_destroyRequested = false;
    m_exitInProgress = false;
    m_hasLastRootBackTime = false;
    m_launchCtx.assetManager = assetMgr;
    m_launchCtx.internalDataPath = std::move(internalPath);
    m_launchCtx.cachePath = std::move(cachePath);
    m_launchCtx.initialDeepLink.clear();
}

void AndroidBridge::notifySurfaceCreated(ANativeWindow* window, int width, int height) {
    if (!window) return;
    bool alreadyStarted = false;
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        alreadyStarted = m_engineThreadStarted;
        if (!alreadyStarted) {
            if (m_activeWindow) {
                ANativeWindow_release(m_activeWindow);
            }
            m_activeWindow = window; // 接管 ANativeWindow_fromSurface 參考，直到 surfaceDestroyed 才釋放
            m_launchCtx.initialWindow = window;
            m_launchCtx.initialWidth = width > 0 ? width : ANativeWindow_getWidth(window);
            m_launchCtx.initialHeight = height > 0 ? height : ANativeWindow_getHeight(window);
            startEngineThreadLocked();
            return;
        }
    }

    postTask([this, window]() {
        Girigara* eng = nullptr;
        ANativeWindow* oldWindow = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
            oldWindow = m_activeWindow;
            m_activeWindow = window;
        }
        if (eng) {
            if (auto* win = dynamic_cast<AndroidWindow*>(eng->getMainWindow())) {
                win->onWindowInit(window);
            }
            eng->requestWakeup();
        }
        if (oldWindow && oldWindow != window) {
            ANativeWindow_release(oldWindow);
        }
    });
}

void AndroidBridge::notifySurfaceChanged(ANativeWindow* window, int width, int height) {
    postTask([this, window, width, height]() {
        Girigara* eng = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
        }
        if (eng && width > 0 && height > 0) {
            eng->getEventBus().publish(WindowResizeEvent(width, height));
            eng->requestWakeup();
        }
        if (window) {
            ANativeWindow_release(window);
        }
    });
}

void AndroidBridge::notifySurfaceDestroyed() {
    postTask([this]() {
        Girigara* eng = nullptr;
        ANativeWindow* oldWindow = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
            oldWindow = m_activeWindow;
            m_activeWindow = nullptr;
            m_launchCtx.initialWindow = nullptr;
        }
        if (eng) {
            if (auto* win = dynamic_cast<AndroidWindow*>(eng->getMainWindow())) {
                win->onWindowTerm();
            }
        }
        if (oldWindow) {
            ANativeWindow_release(oldWindow);
        }
    });
}

void AndroidBridge::notifyActivityDestroyed() {
    bool shouldSignalStop = false;
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_destroyRequested = true;
        m_exitInProgress = true;
        shouldSignalStop = (m_engine != nullptr);
    }
    if (shouldSignalStop) {
        postTask([this]() {
            Girigara* eng = nullptr;
            {
                std::lock_guard<std::mutex> lock(m_stateMutex);
                eng = m_engine;
            }
            if (eng) {
                eng->stop();
                if (auto* win = dynamic_cast<AndroidWindow*>(eng->getMainWindow())) {
                    win->requestClose();
                }
            }
        });
    }

    if (m_engineThread.joinable()) {
        m_engineThread.join();
    }

    // 引擎執行緒已完全結束：清空所有未消化的舊任務（如 onWindowTerm / stop），
    // 確保 App 行程存活下從多工列表重開時，新引擎不會誤執行舊生命週期的銷毀指令。
    {
        std::lock_guard<std::mutex> qLock(m_queueMutex);
        std::queue<std::function<void()>> empty;
        m_tasks.swap(empty);
        m_wakeSignaled = false;
    }

    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_engineThreadStarted = false;
    m_hasLastRootBackTime = false;
    if (m_activeWindow) {
        ANativeWindow_release(m_activeWindow);
        m_activeWindow = nullptr;
    }
    m_launchCtx.initialWindow = nullptr;
}

void AndroidBridge::notifyWindowFocusChanged(bool hasFocus) {
    postTask([this, hasFocus]() {
        Girigara* eng = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
        }
        if (eng) {
            if (auto* win = dynamic_cast<AndroidWindow*>(eng->getMainWindow())) {
                win->onFocusChanged(hasFocus);
            }
        }
    });
}

void AndroidBridge::notifySafeAreaInsetsChanged(int left, int top, int right, int bottom) {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_safeInsets = { left, top, right, bottom };
}

void AndroidBridge::notifyTouchEvent(int /*deviceId*/, int pointerId, int action,
                                     float x, float y, float /*pressure*/) {
    postTask([this, pointerId, action, x, y]() {
        Girigara* eng = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
        }
        if (!eng) return;
        if (eng->getInputKillSwitch().disableTouch) return;

        // 僅主手指 (pointerId == 0) 映射至單點滑鼠 UI 事件，多指擴充留待 Multi-Seat 事件升級
        if (pointerId != 0) return;

        // Android MotionEvent: ACTION_DOWN=0, ACTION_UP=1, ACTION_MOVE=2, ACTION_CANCEL=3,
        // ACTION_POINTER_DOWN=5, ACTION_POINTER_UP=6
        eng->getEventBus().publish(MouseMovedEvent(static_cast<double>(x), static_cast<double>(y)));
        if (action == 0 || action == 5) {
            eng->getEventBus().publish(MouseButtonEvent(InputCode::MouseLeft, InputCode::ActionPress, 0, x, y));
        } else if (action == 1 || action == 3 || action == 6) {
            eng->getEventBus().publish(MouseButtonEvent(InputCode::MouseLeft, InputCode::ActionRelease, 0, x, y));
        }
    });
}

void AndroidBridge::notifyMouseEvent(int /*deviceId*/, int action, int /*buttonState*/,
                                     float x, float y, float scrollX, float scrollY, bool /*relative*/) {
    postTask([this, action, x, y, scrollX, scrollY]() {
        Girigara* eng = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
        }
        if (!eng) return;
        const auto& ks = eng->getInputKillSwitch();

        // ACTION_SCROLL = 8
        if (action == 8) {
            if (!ks.disableMouseScroll) {
                eng->getEventBus().publish(MouseScrolledEvent(scrollX, scrollY, 0));
            }
            return;
        }

        if (!ks.disableMouseMove) {
            eng->getEventBus().publish(MouseMovedEvent(x, y));
        }
        if (!ks.disableMouseButtons) {
            if (action == 0 || action == 11) { // DOWN / BUTTON_PRESS
                eng->getEventBus().publish(MouseButtonEvent(InputCode::MouseLeft, InputCode::ActionPress, 0, x, y));
            } else if (action == 1 || action == 12) { // UP / BUTTON_RELEASE
                eng->getEventBus().publish(MouseButtonEvent(InputCode::MouseLeft, InputCode::ActionRelease, 0, x, y));
            }
        }
    });
}

void AndroidBridge::notifyKeyEvent(int /*deviceId*/, int keyCode, int action,
                                   int metaState, int repeatCount, int unicodeChar) {
    postTask([this, keyCode, action, metaState, repeatCount, unicodeChar]() {
        Girigara* eng = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
        }
        if (!eng || eng->getInputKillSwitch().disableKeyboard) return;

        const int mappedKey = mapAndroidKeyCode(keyCode);
        const int mappedMods = mapAndroidMetaState(metaState);
        int mappedAction = InputCode::ActionRelease;
        if (action == 0) { // AKEY_EVENT_ACTION_DOWN
            mappedAction = (repeatCount > 0) ? InputCode::ActionRepeat : InputCode::ActionPress;
        }

        KeyEvent keyEvent(mappedKey, keyCode, mappedAction, mappedMods);
        eng->getEventBus().publish(keyEvent);
        if (!keyEvent.isHandled) {
            if (mappedAction == InputCode::ActionPress || mappedAction == InputCode::ActionRepeat) {
                eng->getEventBus().publish(KeyPressedEvent(mappedKey, keyCode, mappedMods));
            } else {
                eng->getEventBus().publish(KeyReleasedEvent(mappedKey, keyCode, mappedMods));
            }
        }

        if (mappedAction != InputCode::ActionRelease && unicodeChar > 0 && !eng->getInputKillSwitch().disableTextInput) {
            eng->getEventBus().publish(CharInputEvent(static_cast<unsigned int>(unicodeChar)));
        }
    });
}

void AndroidBridge::notifyGamepadAxis(int /*deviceId*/, float /*lx*/, float /*ly*/,
                                      float /*rx*/, float /*ry*/, float /*lt*/, float /*rt*/,
                                      float /*hatX*/, float /*hatY*/) {
    // 預留對接未來 Multi-Seat GamepadAxisEvent
}

void AndroidBridge::notifyInputDeviceChanged(int deviceId, int changeType, int sources, std::string name) {
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
                        "InputDevice changed: id=%d type=%d sources=0x%x name=%s",
                        deviceId, changeType, sources, name.c_str());
}

void AndroidBridge::notifyBackGesture(int phase, float progress, int swipeEdge, float touchX, float touchY) {
    postTask([this, phase, progress, swipeEdge, touchX, touchY]() {
        Girigara* eng = nullptr;
        bool exiting = false;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            eng = m_engine;
            exiting = m_exitInProgress || m_destroyRequested;
        }
        if (!eng || exiting) return;

        const auto backPhase = static_cast<BackNavigationPhase>(phase);
        BackNavigationEvent ev(backPhase, progress, swipeEdge, touchX, touchY);
        eng->getEventBus().publish(ev);

        // 第三關：UI 層與場景堆疊均未攔截也未封鎖 -> 執行堆疊最底層策略
        if (!ev.isHandled && !ev.isBlocked && backPhase == BackNavigationPhase::Invoked) {
            executeBackRootPolicy();
        }
    });
}

void AndroidBridge::executeBackRootPolicy() {
    BackRootPolicy policy;
    std::chrono::milliseconds window;
    std::string hint;
    bool doubleTapCloses = true;
    Girigara* eng = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        if (m_exitInProgress || m_destroyRequested) return;
        policy = m_backRootPolicy;
        window = m_doubleTapWindow;
        hint = m_doubleTapHint;
        doubleTapCloses = m_doubleTapClosesApp;
        eng = m_engine;
    }

    switch (policy) {
        case BackRootPolicy::Ignore:
            break;

        case BackRootPolicy::DoubleTap2sToExit: {
            const auto now = std::chrono::steady_clock::now();
            bool shouldExit = false;
            {
                std::lock_guard<std::mutex> lock(m_stateMutex);
                if (m_hasLastRootBackTime && (now - m_lastRootBackTime) <= window) {
                    m_hasLastRootBackTime = false;
                    shouldExit = true;
                    if (doubleTapCloses) {
                        m_exitInProgress = true;
                    }
                } else {
                    m_lastRootBackTime = now;
                    m_hasLastRootBackTime = true;
                }
            }
            if (shouldExit) {
                if (doubleTapCloses) {
                    if (eng) eng->stop();
                    finishActivity();
                } else {
                    moveTaskToBackground();
                }
            } else {
                showToast(hint, false);
            }
            break;
        }

        case BackRootPolicy::MoveToBackground:
            moveTaskToBackground();
            break;

        case BackRootPolicy::CloseApp:
            {
                std::lock_guard<std::mutex> lock(m_stateMutex);
                m_exitInProgress = true;
            }
            if (eng) eng->stop();
            finishActivity();
            break;
    }
}

void AndroidBridge::notifyDeepLink(std::string url) {
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        if (!m_engineThreadStarted) {
            m_launchCtx.initialDeepLink = std::move(url);
            return;
        }
    }
    postTask([this, url = std::move(url)]() {
        DeepLinkCallback cb;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            cb = m_deepLinkCallback;
        }
        if (cb) {
            cb(url);
        }
    });
}

void AndroidBridge::notifyTextInputResult(bool committed, std::string text) {
    postTask([this, committed, text = std::move(text)]() {
        std::function<void(const std::string&)> cb;
        Girigara* eng = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            cb = std::move(m_pendingInputCommit);
            m_pendingInputCommit = nullptr;
            eng = m_engine;
        }
        if (committed && cb) {
            cb(text);
            if (eng) eng->requestWakeup();
        }
    });
}

void AndroidBridge::notifyThermalStatusChanged(int thermalStatus) {
    postTask([this, thermalStatus]() {
        ThermalCallback cb;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            cb = m_thermalCallback;
        }
        if (cb) {
            cb(thermalStatus);
        }
    });
}

void AndroidBridge::notifyExtensionResult(int cmdId, int requestId, int statusCode, std::string payload) {
    postTask([this, cmdId, requestId, statusCode, payload = std::move(payload)]() {
        ExtensionResultCallback cb;
        {
            std::lock_guard<std::mutex> lock(m_stateMutex);
            cb = m_extensionCallback;
        }
        if (cb) {
            cb(cmdId, requestId, statusCode, payload);
        }
    });
}

// =============================================================================
// Android KeyCode -> 引擎自有 InputCode 單一真相映射
// =============================================================================
int AndroidBridge::mapAndroidKeyCode(int androidKeyCode) noexcept {
    switch (androidKeyCode) {
        case AKEYCODE_SPACE:        return InputCode::KeySpace;
        case AKEYCODE_GRAVE:        return InputCode::KeyGraveAccent;
        case AKEYCODE_ESCAPE:
        case AKEYCODE_BACK:         return InputCode::KeyEscape;
        case AKEYCODE_ENTER:
        case AKEYCODE_NUMPAD_ENTER: return InputCode::KeyEnter;
        case AKEYCODE_TAB:          return InputCode::KeyTab;
        case AKEYCODE_DEL:          return InputCode::KeyBackspace;
        case AKEYCODE_INSERT:       return InputCode::KeyInsert;
        case AKEYCODE_FORWARD_DEL:  return InputCode::KeyDelete;
        case AKEYCODE_DPAD_RIGHT:   return InputCode::KeyRight;
        case AKEYCODE_DPAD_LEFT:    return InputCode::KeyLeft;
        case AKEYCODE_DPAD_DOWN:    return InputCode::KeyDown;
        case AKEYCODE_DPAD_UP:      return InputCode::KeyUp;
        case AKEYCODE_PAGE_UP:      return InputCode::KeyPageUp;
        case AKEYCODE_PAGE_DOWN:    return InputCode::KeyPageDown;
        case AKEYCODE_MOVE_HOME:    return InputCode::KeyHome;
        case AKEYCODE_MOVE_END:     return InputCode::KeyEnd;
        case AKEYCODE_A:            return InputCode::KeyA;
        case AKEYCODE_C:            return InputCode::KeyC;
        case AKEYCODE_V:            return InputCode::KeyV;
        case AKEYCODE_X:            return InputCode::KeyX;
        case AKEYCODE_Z:            return InputCode::KeyZ;
        default:                    return androidKeyCode;
    }
}

int AndroidBridge::mapAndroidMetaState(int androidMetaState) noexcept {
    int mods = 0;
    if (androidMetaState & 0x00000001) mods |= InputCode::ModShift;   // AMETA_SHIFT_ON
    if (androidMetaState & 0x00001000) mods |= InputCode::ModControl; // AMETA_CTRL_ON
    if (androidMetaState & 0x00000002) mods |= InputCode::ModAlt;     // AMETA_ALT_ON
    if (androidMetaState & 0x00010000) mods |= InputCode::ModSuper;   // AMETA_META_ON
    return mods;
}

// =============================================================================
// C++ -> Java 平台能力呼叫（全部使用快取 jmethodID，零反射查詢）
// =============================================================================
void AndroidBridge::enterImmersiveMode() {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.enterImmersiveMode) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.enterImmersiveMode);
    clearJniException(env);
}

void AndroidBridge::setKeepScreenOn(bool enabled) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.setKeepScreenOn) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.setKeepScreenOn, static_cast<jboolean>(enabled ? JNI_TRUE : JNI_FALSE));
    clearJniException(env);
}

void AndroidBridge::setPreferredRefreshRate(float fps) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.setPreferredRefreshRate) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.setPreferredRefreshRate, static_cast<jfloat>(fps));
    clearJniException(env);
}

void AndroidBridge::setPointerCapture(bool capture) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.setPointerCapture) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.setPointerCapture, static_cast<jboolean>(capture ? JNI_TRUE : JNI_FALSE));
    clearJniException(env);
}

void AndroidBridge::setRequestedOrientationMode(int orientation) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.setRequestedOrientationMode) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.setRequestedOrientationMode, static_cast<jint>(orientation));
    clearJniException(env);
}

void AndroidBridge::setSystemBackInterceptEnabled(bool enabled) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.setSystemBackInterceptEnabled) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.setSystemBackInterceptEnabled, static_cast<jboolean>(enabled ? JNI_TRUE : JNI_FALSE));
    clearJniException(env);
}

void AndroidBridge::moveTaskToBackground() {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.moveTaskToBackground) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.moveTaskToBackground);
    clearJniException(env);
}

void AndroidBridge::finishActivity() {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.finishActivity) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.finishActivity);
    clearJniException(env);
}

void AndroidBridge::showToast(const std::string& message, bool longDuration) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.showToast) return;
    jstring jMsg = env->NewStringUTF(message.c_str());
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.showToast, jMsg, static_cast<jboolean>(longDuration ? JNI_TRUE : JNI_FALSE));
    env->DeleteLocalRef(jMsg);
    clearJniException(env);
}

void AndroidBridge::copyToClipboard(const std::string& label, const std::string& text) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.copyToClipboard) return;
    jstring jLabel = env->NewStringUTF(label.c_str());
    jstring jText = env->NewStringUTF(text.c_str());
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.copyToClipboard, jLabel, jText);
    env->DeleteLocalRef(jLabel);
    env->DeleteLocalRef(jText);
    clearJniException(env);
}

std::string AndroidBridge::readFromClipboard() {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.readFromClipboard) return {};
    auto jRes = static_cast<jstring>(env->CallObjectMethod(g_jni.activityGlobalRef, g_jni.readFromClipboard));
    std::string out = jstringToStdString(env, jRes);
    if (jRes) env->DeleteLocalRef(jRes);
    clearJniException(env);
    return out;
}

void AndroidBridge::showInputDialog(const std::string& title, const std::string& initialText, bool numericOnly) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.showInputDialog) return;
    jstring jTitle = env->NewStringUTF(title.c_str());
    jstring jText = env->NewStringUTF(initialText.c_str());
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.showInputDialog, jTitle, jText,
                        static_cast<jboolean>(numericOnly ? JNI_TRUE : JNI_FALSE));
    env->DeleteLocalRef(jTitle);
    env->DeleteLocalRef(jText);
    clearJniException(env);
}

void AndroidBridge::setMulticastLockEnabled(bool enabled) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.setMulticastLockEnabled) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.setMulticastLockEnabled, static_cast<jboolean>(enabled ? JNI_TRUE : JNI_FALSE));
    clearJniException(env);
}

void AndroidBridge::vibratePhone(int64_t durationMs, int amplitude) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.vibratePhone) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.vibratePhone,
                        static_cast<jlong>(durationMs), static_cast<jint>(amplitude));
    clearJniException(env);
}

void AndroidBridge::vibrateGamepad(int deviceId, int64_t durationMs, int amplitude) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.vibrateGamepad) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.vibrateGamepad,
                        static_cast<jint>(deviceId), static_cast<jlong>(durationMs), static_cast<jint>(amplitude));
    clearJniException(env);
}

void AndroidBridge::shareText(const std::string& subject, const std::string& text) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.shareText) return;
    jstring jSubject = env->NewStringUTF(subject.c_str());
    jstring jText = env->NewStringUTF(text.c_str());
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.shareText, jSubject, jText);
    env->DeleteLocalRef(jSubject);
    env->DeleteLocalRef(jText);
    clearJniException(env);
}

void AndroidBridge::openBrowser(const std::string& url) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.openBrowser) return;
    jstring jUrl = env->NewStringUTF(url.c_str());
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.openBrowser, jUrl);
    env->DeleteLocalRef(jUrl);
    clearJniException(env);
}

std::string AndroidBridge::collectDeviceStatusReport() {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.collectDeviceStatusReport) return {};
    auto jRes = static_cast<jstring>(env->CallObjectMethod(g_jni.activityGlobalRef, g_jni.collectDeviceStatusReport));
    std::string out = jstringToStdString(env, jRes);
    if (jRes) env->DeleteLocalRef(jRes);
    clearJniException(env);
    return out;
}

void AndroidBridge::shareDeviceStatusReport() {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.shareDeviceStatusReport) return;
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.shareDeviceStatusReport);
    clearJniException(env);
}

std::string AndroidBridge::inspectAppSignatureInfo() {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.inspectAppSignatureInfo) return {};
    auto jRes = static_cast<jstring>(env->CallObjectMethod(g_jni.activityGlobalRef, g_jni.inspectAppSignatureInfo));
    std::string out = jstringToStdString(env, jRes);
    if (jRes) env->DeleteLocalRef(jRes);
    clearJniException(env);
    return out;
}

void AndroidBridge::dispatchExtensionCommand(int cmdId, int requestId,
                                             const std::string& arg1, const std::string& arg2) {
    JNIEnv* env = getThreadJniEnv();
    if (!env || !g_jni.activityGlobalRef || !g_jni.dispatchExtensionCommand) return;
    jstring jArg1 = env->NewStringUTF(arg1.c_str());
    jstring jArg2 = env->NewStringUTF(arg2.c_str());
    env->CallVoidMethod(g_jni.activityGlobalRef, g_jni.dispatchExtensionCommand,
                        static_cast<jint>(cmdId), static_cast<jint>(requestId), jArg1, jArg2);
    env->DeleteLocalRef(jArg1);
    env->DeleteLocalRef(jArg2);
    clearJniException(env);
}

#endif // __ANDROID__
