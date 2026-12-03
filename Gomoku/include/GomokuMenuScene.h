#ifndef GOMOKU_MENU_SCENE_H
#define GOMOKU_MENU_SCENE_H

#include <GomokuAppContext.h>
#include <GomokuExport.h>
#include <Scene/Scene.h>
#include <memory>

class GOMOKU_API GomokuMenuScene : public Scene {
public:
    GomokuMenuScene(CoreContext& ctx,
                    SceneManager& manager,
                    std::shared_ptr<GomokuAppContext> appCtx = nullptr);
    ~GomokuMenuScene() override = default;

    void onEnter() override;
    void onExit() override;
    std::unique_ptr<UIContainer> createUI() override;

private:
    std::shared_ptr<bool> m_alive;
    std::shared_ptr<GomokuAppContext> m_appCtx;
};

#endif // GOMOKU_MENU_SCENE_H
