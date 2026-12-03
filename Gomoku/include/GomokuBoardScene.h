#ifndef GOMOKU_BOARD_SCENE_H
#define GOMOKU_BOARD_SCENE_H

#include <GomokuExport.h>
#include <GomokuRules.h>
#include <Scene/Scene.h>
#include <functional>
#include <memory>

class UIText;

class GOMOKU_API GomokuBoardScene : public Scene {
public:
    GomokuBoardScene(CoreContext& ctx, SceneManager& manager, std::function<void()> onExitGame = nullptr);
    ~GomokuBoardScene() override = default;

    void onEnter() override;
    void onExit() override;
    std::unique_ptr<UIContainer> createUI() override;

private:
    void refreshStatusText();

    std::shared_ptr<GomokuRules> m_rules;
    std::shared_ptr<bool> m_alive;
    std::function<void()> m_onExitGame;
    UIText* m_statusText = nullptr;
    UIText* m_moveCountText = nullptr;
};

#endif // GOMOKU_BOARD_SCENE_H
