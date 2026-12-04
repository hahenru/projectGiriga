#ifdef __ANDROID__

#include <GomokuAppContext.h>
#include <GomokuGame.h>
#include <GomokuLanLobbyScene.h>
#include <GomokuLanSession.h>
#include <GomokuMenuScene.h>
#include <Core/GirigaraLoopStates.h>
#include <UI/UIInputField.h>
#include <Window/AndroidWindow.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <string>

namespace {
    struct AndroidBridgeState {
        std::unique_ptr<Girigara> engine;
        std::shared_ptr<GomokuAppContext> appCtx;
        std::function<void(const std::string&)> pendingInputCommit;
        bool windowReady = false;
        bool destroyRequested = false;
    };

    void applyAndroidKeepScreenOn(struct android_app* app, bool enabled) {
        if (!app || !app->activity) return;
        if (enabled) {
            ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
        } else {
            ANativeActivity_setWindowFlags(app->activity, 0, AWINDOW_FLAG_KEEP_SCREEN_ON);
        }
    }

    // 輕量 JNI 輔助：自動 Attach/Detach 當前執行緒以呼叫 GomokuActivity 方法
    class ScopedJniEnv {
    public:
        explicit ScopedJniEnv(ANativeActivity* activity) : m_vm(activity ? activity->vm : nullptr) {
            if (!m_vm) return;
            if (m_vm->GetEnv(reinterpret_cast<void**>(&m_env), JNI_VERSION_1_6) != JNI_OK) {
                if (m_vm->AttachCurrentThread(&m_env, nullptr) == JNI_OK) {
                    m_attached = true;
                } else {
                    m_env = nullptr;
                }
            }
        }
        ~ScopedJniEnv() {
            if (m_attached && m_vm) {
                m_vm->DetachCurrentThread();
            }
        }
        JNIEnv* get() const noexcept { return m_env; }

    private:
        JavaVM* m_vm = nullptr;
        JNIEnv* m_env = nullptr;
        bool m_attached = false;
    };

    void callJavaShowInputDialog(ANativeActivity* activity, const std::string& initialText, bool numericOnly) {
        if (!activity) return;
        ScopedJniEnv jni(activity);
        JNIEnv* env = jni.get();
        if (!env) return;

        jobject obj = activity->clazz;
        jclass cls = env->GetObjectClass(obj);
        jmethodID mid = env->GetMethodID(cls, "showInputDialog", "(Ljava/lang/String;Z)V");
        if (mid) {
            jstring jText = env->NewStringUTF(initialText.c_str());
            env->CallVoidMethod(obj, mid, jText, static_cast<jboolean>(numericOnly ? JNI_TRUE : JNI_FALSE));
            env->DeleteLocalRef(jText);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(cls);
    }

    bool callJavaPollInputResult(ANativeActivity* activity, std::string& outText) {
        if (!activity) return false;
        ScopedJniEnv jni(activity);
        JNIEnv* env = jni.get();
        if (!env) return false;

        jobject obj = activity->clazz;
        jclass cls = env->GetObjectClass(obj);
        jmethodID mid = env->GetMethodID(cls, "pollInputResult", "()Ljava/lang/String;");
        bool got = false;
        if (mid) {
            auto jRes = static_cast<jstring>(env->CallObjectMethod(obj, mid));
            if (jRes) {
                const char* utf = env->GetStringUTFChars(jRes, nullptr);
                if (utf) {
                    outText = utf;
                    env->ReleaseStringUTFChars(jRes, utf);
                    got = true;
                }
                env->DeleteLocalRef(jRes);
            }
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(cls);
        return got;
    }

    void callJavaCopyToClipboard(ANativeActivity* activity, const std::string& text) {
        if (!activity) return;
        ScopedJniEnv jni(activity);
        JNIEnv* env = jni.get();
        if (!env) return;

        jobject obj = activity->clazz;
        jclass cls = env->GetObjectClass(obj);
        jmethodID mid = env->GetMethodID(cls, "copyToClipboard", "(Ljava/lang/String;)V");
        if (mid) {
            jstring jText = env->NewStringUTF(text.c_str());
            env->CallVoidMethod(obj, mid, jText);
            env->DeleteLocalRef(jText);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(cls);
    }

    std::string callJavaConsumeLaunchUrl(ANativeActivity* activity) {
        if (!activity) return {};
        ScopedJniEnv jni(activity);
        JNIEnv* env = jni.get();
        if (!env) return {};

        jobject obj = activity->clazz;
        jclass cls = env->GetObjectClass(obj);
        jmethodID mid = env->GetMethodID(cls, "consumePendingLaunchUrl", "()Ljava/lang/String;");
        std::string result;
        if (mid) {
            auto jRes = static_cast<jstring>(env->CallObjectMethod(obj, mid));
            if (jRes) {
                const char* utf = env->GetStringUTFChars(jRes, nullptr);
                if (utf) {
                    result = utf;
                    env->ReleaseStringUTFChars(jRes, utf);
                }
                env->DeleteLocalRef(jRes);
            }
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(cls);
        return result;
    }

    void flushPendingJavaCallbacks(struct android_app* app, AndroidBridgeState* state) {
        if (!app || !app->activity || !state) return;

        if (state->pendingInputCommit) {
            std::string committed;
            if (callJavaPollInputResult(app->activity, committed)) {
                auto cb = std::move(state->pendingInputCommit);
                state->pendingInputCommit = nullptr;
                cb(committed);
                if (state->engine) state->engine->requestWakeup();
            }
        }

        if (state->engine && state->appCtx) {
            std::string launchUrl = callJavaConsumeLaunchUrl(app->activity);
            if (!launchUrl.empty()) {
                std::string addr;
                if (GomokuLanSession::parseDeepLinkToAddress(launchUrl, addr)) {
                    state->appCtx->pendingDeepLinkAddress = addr;
                    state->engine->switchScene<GomokuLanLobbyScene>(state->appCtx);
                    state->engine->requestWakeup();
                }
            }
        }
    }

    void handleAppCmd(struct android_app* app, int32_t cmd) {
        auto* state = static_cast<AndroidBridgeState*>(app->userData);
        if (!state) return;

        switch (cmd) {
            case APP_CMD_INIT_WINDOW:
                if (app->window != nullptr) {
                    state->windowReady = true;
                    if (state->appCtx) {
                        applyAndroidKeepScreenOn(app, state->appCtx->keepScreenOn);
                    }
                    if (state->engine) {
                        if (auto* win = dynamic_cast<AndroidWindow*>(state->engine->getMainWindow())) {
                            win->onWindowInit(app->window);
                        }
                    }
                }
                break;

            case APP_CMD_TERM_WINDOW:
                state->windowReady = false;
                if (state->engine) {
                    if (auto* win = dynamic_cast<AndroidWindow*>(state->engine->getMainWindow())) {
                        win->onWindowTerm();
                    }
                }
                break;

            case APP_CMD_GAINED_FOCUS:
                flushPendingJavaCallbacks(app, state);
                if (state->engine) {
                    if (auto* win = dynamic_cast<AndroidWindow*>(state->engine->getMainWindow())) {
                        win->onFocusChanged(true);
                    }
                }
                break;

            case APP_CMD_LOST_FOCUS:
                if (state->engine) {
                    if (auto* win = dynamic_cast<AndroidWindow*>(state->engine->getMainWindow())) {
                        win->onFocusChanged(false);
                    }
                }
                break;

            case APP_CMD_DESTROY:
                state->destroyRequested = true;
                if (state->engine) {
                    state->engine->stop();
                    if (auto* win = dynamic_cast<AndroidWindow*>(state->engine->getMainWindow())) {
                        win->requestClose();
                    }
                }
                break;

            default:
                break;
        }
    }

    int32_t handleInputEvent(struct android_app* app, AInputEvent* event) {
        auto* state = static_cast<AndroidBridgeState*>(app->userData);
        if (!state || !state->engine) return 0;

        if (auto* win = dynamic_cast<AndroidWindow*>(state->engine->getMainWindow())) {
            return win->handleInputEvent(event);
        }
        return 0;
    }

    void pumpAndroidEvents(struct android_app* app, int timeoutMs) {
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(timeoutMs, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source) {
                source->process(app, source);
            }
            if (app->destroyRequested != 0) {
                return;
            }
            timeoutMs = 0;
        }
        if (auto* state = static_cast<AndroidBridgeState*>(app->userData)) {
            flushPendingJavaCallbacks(app, state);
        }
    }
}

void android_main(struct android_app* app) {
    AndroidBridgeState state;
    app->userData = &state;
    app->onAppCmd = handleAppCmd;
    app->onInputEvent = handleInputEvent;

    // 等待系統建立第一個 ANativeWindow
    while (!state.windowReady && app->destroyRequested == 0) {
        pumpAndroidEvents(app, 16);
    }
    if (app->destroyRequested != 0 || !app->window) {
        return;
    }

    try {
        GirigaraConfig config;
        config.headless = false;
        config.width = ANativeWindow_getWidth(app->window);
        config.height = ANativeWindow_getHeight(app->window);
        config.title = "Gomoku (com.hahenru.gomoku)";
        config.targetFps = 60;
        config.enableAudio = false;
        config.enableNetwork = true;
        config.enableDevTools = false;
        config.rebuildWindowOnResume = true;
        config.nativeWindowHandle = app->window;
        config.androidAssetManager = app->activity->assetManager;

        // 五子棋採用事件阻塞模式 Until_the_Echo_Response（啟用 1 秒定時線程支撐計時與網路心跳）
        state.engine = std::make_unique<Until_the_Echo_Response>(
            config, true, std::chrono::milliseconds(1000)
        );

        // 註冊 Android 原生「輸入框 + 虛擬鍵盤」彈窗處理器，避免鍵盤遮住畫面輸入框
        UIInputField::setPlatformInputHandler(
            [app, &state](const std::string& currentText, bool numericOnly, std::function<void(const std::string&)> onCommit) {
                state.pendingInputCommit = std::move(onCommit);
                callJavaShowInputDialog(app->activity, currentText, numericOnly);
            });

        if (auto* win = dynamic_cast<AndroidWindow*>(state.engine->getMainWindow())) {
            win->setPollCallback([app]() {
                pumpAndroidEvents(app, 0);
            });
            win->setWaitCallback([app](int timeoutMs) {
                pumpAndroidEvents(app, timeoutMs);
            });
            ALooper* mainLooper = app->looper;
            win->setWakeCallback([mainLooper]() {
                if (mainLooper) {
                    ALooper_wake(mainLooper);
                }
            });
        }

        state.appCtx = std::make_shared<GomokuAppContext>();
        state.appCtx->engine = state.engine.get();
        state.appCtx->networkNode = state.engine->getNetwork();
        if (app->activity && app->activity->internalDataPath) {
            state.appCtx->tokenStoragePath = std::string(app->activity->internalDataPath) + "/gomoku_lan_token.dat";
        }
        state.appCtx->onExitGame = [app, &state]() {
            if (state.engine) {
                state.engine->stop();
            }
            if (app && app->activity) {
                ANativeActivity_finish(app->activity);
            }
        };
        state.appCtx->onSetKeepScreenOn = [app](bool enabled) {
            applyAndroidKeepScreenOn(app, enabled);
        };
        state.appCtx->onCopyToClipboard = [app](const std::string& text) {
            callJavaCopyToClipboard(app->activity, text);
        };

        // 檢查是否由深度連結（gomaru://knockthedoor?... 或 https://gomoku.hahenru.com/join?...）啟動
        const std::string launchUrl = callJavaConsumeLaunchUrl(app->activity);
        std::string deepLinkAddr;
        if (!launchUrl.empty() && GomokuLanSession::parseDeepLinkToAddress(launchUrl, deepLinkAddr)) {
            state.appCtx->pendingDeepLinkAddress = deepLinkAddr;
            state.engine->switchScene<GomokuLanLobbyScene>(state.appCtx);
        } else {
            state.engine->switchScene<GomokuMenuScene>(state.appCtx);
        }

        state.engine->run();
    } catch (const std::exception& e) {
        __android_log_print(ANDROID_LOG_ERROR, "Gomoku", "Fatal error: %s", e.what());
    }

    UIInputField::setPlatformInputHandler(nullptr);
    state.engine.reset();

    while (app->destroyRequested == 0) {
        pumpAndroidEvents(app, 16);
    }
}

#endif // __ANDROID__
