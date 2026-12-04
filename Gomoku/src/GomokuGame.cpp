#include <GomokuAppContext.h>
#include <GomokuGame.h>
#include <GomokuLanLobbyScene.h>
#include <GomokuLanSession.h>
#include <GomokuMenuScene.h>
#include <Core/GirigaraLoopStates.h>
#include <chrono>
#include <memory>

int GomokuGame::run(const std::string& launchUrl) {
    GirigaraConfig config;
    config.headless = false;
    config.width = 1000;
    config.height = 720;
    config.title = "Gomoku (com.hahenru.gomoku)";
    config.targetFps = 60;
    config.enableAudio = false;
    config.enableNetwork = true;
    config.enableDevTools = false;
    config.rebuildWindowOnResume = true;

    // 五子棋直接採用事件阻塞模式 Until_the_Echo_Response（啟用 1 秒定時線程支撐計時器與區域網路心跳）
    Until_the_Echo_Response engine(config, true, std::chrono::milliseconds(1000));
    auto appCtx = std::make_shared<GomokuAppContext>();
    appCtx->engine = &engine;
    appCtx->networkNode = engine.getNetwork();
    appCtx->onExitGame = [&engine]() {
        engine.stop();
    };
    appCtx->onCopyToClipboard = [&engine](const std::string& text) {
        if (auto* win = engine.getMainWindow()) {
            win->setClipboardText(text);
        }
    };

    std::string deepLinkAddr;
    if (!launchUrl.empty() && GomokuLanSession::parseDeepLinkToAddress(launchUrl, deepLinkAddr)) {
        appCtx->pendingDeepLinkAddress = deepLinkAddr;
        engine.switchScene<GomokuLanLobbyScene>(appCtx);
    } else {
        engine.switchScene<GomokuMenuScene>(appCtx);
    }

    engine.run();
    return 0;
}
