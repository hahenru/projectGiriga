#ifdef __ANDROID__

#include <GomokuAppContext.h>
#include <GomokuGame.h>
#include <GomokuMenuScene.h>
#include <Girigara.h>
#include <Window/AndroidWindow.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <exception>
#include <memory>

namespace {
    struct AndroidBridgeState {
        std::unique_ptr<Girigara> engine;
        std::shared_ptr<GomokuAppContext> appCtx;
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
        config.enableNetwork = false;
        config.enableDevTools = false;
        config.rebuildWindowOnResume = true;
        config.nativeWindowHandle = app->window;
        config.androidAssetManager = app->activity->assetManager;
        // 測試期保持所有輸入總開關開啟（不攔截）

        state.engine = std::make_unique<Girigara>(config);

        if (auto* win = dynamic_cast<AndroidWindow*>(state.engine->getMainWindow())) {
            win->setPollCallback([app]() {
                pumpAndroidEvents(app, 0);
            });
        }

        state.appCtx = std::make_shared<GomokuAppContext>();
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

        state.engine->switchScene<GomokuMenuScene>(state.appCtx);

        state.engine->run();
    } catch (const std::exception& e) {
        __android_log_print(ANDROID_LOG_ERROR, "Gomoku", "Fatal error: %s", e.what());
    }

    state.engine.reset();

    // 若是由程式主動呼叫 ANativeActivity_finish，消化剩餘生命週期事件直到系統完成銷毀
    while (app->destroyRequested == 0) {
        pumpAndroidEvents(app, 16);
    }
}

#endif // __ANDROID__
