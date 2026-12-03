#ifndef GOMOKU_MENU_SCENE_H
#define GOMOKU_MENU_SCENE_H

#include <GomokuExport.h>
#include <Scene/Scene.h>
#include <functional>
#include <memory>

class GOMOKU_API GomokuMenuScene : public Scene {
public:
    GomokuMenuScene(CoreContext& ctx, SceneManager& manager, std::function<void()> onExitGame = nullptr);
    ~GomokuMenuScene() override = default;

    void onEnter() override;
    void onExit() override;
    std::unique_ptr<UIContainer> createUI() override;

private:
    std::shared_ptr<bool> m_alive;
    std::function<void()> m_onExitGame;
};

#endif // GOMOKU_MENU_SCENE_H
