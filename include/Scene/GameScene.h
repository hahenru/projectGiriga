#ifndef GIRIGARA_SCENE_GAME_SCENE_H
#define GIRIGARA_SCENE_GAME_SCENE_H

#include <Scene/Scene.h>
#include <UI/UIWindow.h>
#include <World/Camera3D.h>
#include <memory>

class GameScene : public Scene {
public:
    using Scene::Scene;
    ~GameScene() override = default;

    void onEnter() override;
    void onExit() override;
    void renderWorld(void* cmdHandle, WorldRenderer& renderer, float aspectRatio) override;

    std::unique_ptr<UIContainer> createUI() override;

private:
    UIWindow* m_consoleWindow = nullptr;
    Camera3D* m_mainCamera = nullptr;
    EchoSpirit* m_demoCube = nullptr;
    EchoSpirit* m_orbitCube = nullptr;
};

#endif // GIRIGARA_SCENE_GAME_SCENE_H