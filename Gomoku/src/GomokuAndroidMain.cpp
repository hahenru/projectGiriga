#ifdef __ANDROID__

#include <GomokuAppContext.h>
#include <GomokuGame.h>
#include <GomokuLanLobbyScene.h>
#include <GomokuLanSession.h>
#include <GomokuMenuScene.h>
#include <Core/GirigaraLoopStates.h>
#include <Platform/AndroidBridge.h>
#include <chrono>
#include <memory>
#include <string>

namespace {

void runGomokuAndroidEntry(AndroidBridge& bridge, const AndroidLaunchContext& launch) {
    GirigaraConfig config;
    config.headless = false;
    config.width = launch.initialWidth;
    config.height = launch.initialHeight;
    config.title = "Gomoku (com.hahenru.gomoku)";
    config.targetFps = 60;
    config.enableAudio = false;
    config.enableNetwork = true;
    config.enableDevTools = false;
    config.rebuildWindowOnResume = true;
    config.nativeWindowHandle = launch.initialWindow;
    config.androidAssetManager = launch.assetManager;

    // 五子棋採用事件阻塞模式 Until_the_Echo_Response（啟用 1 秒定時線程支撐計時與網路心跳）
    auto engine = std::make_unique<Until_the_Echo_Response>(
        config, true, std::chrono::milliseconds(1000)
    );

    bridge.attachEngine(*engine);
    bridge.setBackRootPolicy(BackRootPolicy::DoubleTap2sToExit);
    bridge.setMulticastLockEnabled(true);

    auto appCtx = std::make_shared<GomokuAppContext>();
    appCtx->engine = engine.get();
    appCtx->networkNode = engine->getNetwork();
    if (!launch.internalDataPath.empty()) {
        appCtx->tokenStoragePath = launch.internalDataPath + "/gomoku_lan_token.dat";
    }
    appCtx->onExitGame = [&bridge, engPtr = engine.get()]() {
        if (engPtr) engPtr->stop();
        bridge.finishActivity();
    };
    appCtx->onSetKeepScreenOn = [&bridge](bool enabled) {
        bridge.setKeepScreenOn(enabled);
    };
    appCtx->onCopyToClipboard = [&bridge](const std::string& text) {
        bridge.copyToClipboard("GomokuRoomUrl", text);
    };

    bridge.setKeepScreenOn(appCtx->keepScreenOn);

    // 執行期收到深度連結（onNewIntent Push，無需每幀輪詢）
    bridge.setDeepLinkCallback([appCtx, engPtr = engine.get()](const std::string& url) {
        std::string addr;
        if (engPtr && GomokuLanSession::parseDeepLinkToAddress(url, addr)) {
            appCtx->pendingDeepLinkAddress = addr;
            engPtr->switchScene<GomokuLanLobbyScene>(appCtx);
            engPtr->requestWakeup();
        }
    });

    // 啟動時檢查初始深度連結
    std::string deepLinkAddr;
    if (!launch.initialDeepLink.empty() &&
        GomokuLanSession::parseDeepLinkToAddress(launch.initialDeepLink, deepLinkAddr)) {
        appCtx->pendingDeepLinkAddress = deepLinkAddr;
        engine->switchScene<GomokuLanLobbyScene>(appCtx);
    } else {
        engine->switchScene<GomokuMenuScene>(appCtx);
    }

    engine->run();

    bridge.setMulticastLockEnabled(false);
    bridge.setDeepLinkCallback(nullptr);
    bridge.detachEngine();
}

// 透過引擎統一橋接器靜態註冊進入點（純 C++23，無 android_native_app_glue / 無手寫 JNI）
const AndroidGameEntryRegistrar s_gomokuAndroidEntry(&runGomokuAndroidEntry);

} // namespace

#endif // __ANDROID__
