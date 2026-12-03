#include <GomokuGame.h>
#include <GomokuMenuScene.h>
#include <Girigara.h>

int GomokuGame::run() {
    GirigaraConfig config;
    config.headless = false;
    config.width = 1000;
    config.height = 720;
    config.title = "Gomoku (com.hahenru.gomoku)";
    config.targetFps = 60;
    config.enableAudio = false;
    config.enableNetwork = false;
    config.enableDevTools = false;
    config.rebuildWindowOnResume = true;

    Girigara engine(config);
    engine.switchScene<GomokuMenuScene>([&engine]() {
        engine.stop();
    });
    engine.run();
    return 0;
}
