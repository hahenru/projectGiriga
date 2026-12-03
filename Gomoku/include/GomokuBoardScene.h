#ifndef GOMOKU_BOARD_SCENE_H
#define GOMOKU_BOARD_SCENE_H

#include <GomokuAppContext.h>
#include <GomokuExport.h>
#include <GomokuRules.h>
#include <Scene/Scene.h>
#include <memory>

class UIText;

class GOMOKU_API GomokuBoardScene : public Scene {
public:
    GomokuBoardScene(CoreContext& ctx,
                     SceneManager& manager,
                     std::shared_ptr<GomokuAppContext> appCtx = nullptr,
                     std::shared_ptr<GomokuRules> existingRules = nullptr);
    ~GomokuBoardScene() override = default;

    void onEnter() override;
    void onExit() override;
    std::unique_ptr<UIContainer> createUI() override;

private:
    void refreshStatusText();

    std::shared_ptr<GomokuRules> m_rules;
    bool m_shouldResetOnEnter = true;
    std::shared_ptr<bool> m_alive;
    std::shared_ptr<GomokuAppContext> m_appCtx;
    UIText* m_statusText = nullptr;
    UIText* m_moveCountText = nullptr;
};

#endif // GOMOKU_BOARD_SCENE_H
