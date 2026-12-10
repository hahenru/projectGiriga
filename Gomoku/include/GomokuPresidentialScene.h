#ifndef GOMOKU_PRESIDENTIAL_SCENE_H
#define GOMOKU_PRESIDENTIAL_SCENE_H

#include <GomokuAppContext.h>
#include <GomokuExport.h>
#include <GomokuLanSession.h>
#include <Scene/Scene.h>
#include <cstdint>
#include <memory>

class UIButton;
class UIPanel;
class UIText;

class GOMOKU_API GomokuPresidentialScene : public Scene {
public:
    GomokuPresidentialScene(CoreContext& ctx,
                            SceneManager& manager,
                            std::shared_ptr<GomokuAppContext> appCtx);
    ~GomokuPresidentialScene() override = default;

    void onEnter() override;
    void onExit() override;
    void onResume() override;
    void update(const SceneClock& clock) override;
    std::unique_ptr<UIContainer> createUI() override;

private:
    void syncUIFromMatch();
    void updateTurnBreathingBackground();
    void updateStartCountdownBanner();

    std::shared_ptr<GomokuAppContext> m_appCtx;
    std::shared_ptr<GomokuLanSession> m_session;
    std::shared_ptr<bool> m_alive;
    uint64_t m_lastSyncedRevision = 0;
    float m_endReturnDelaySec = 0.0f;
    int m_lastDisplayedExitSec = -1;
    bool m_returningToLobby = false;

    UIPanel* m_bgPanel = nullptr;
    UIPanel* m_sidePanel = nullptr;
    UIText* m_roleText = nullptr;
    UIText* m_turnText = nullptr;
    UIText* m_voteTimerText = nullptr;
    UIText* m_blackInfoText = nullptr;
    UIText* m_whiteInfoText = nullptr;
    UIText* m_extraInfoText = nullptr;
    UIButton* m_lockInBtn = nullptr;
    UIButton* m_undoBtn = nullptr;
    UIButton* m_surrenderBtn = nullptr;
    UIElement* m_countdownBanner = nullptr;
};

#endif // GOMOKU_PRESIDENTIAL_SCENE_H
