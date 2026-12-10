#ifndef GOMOKU_LAN_LOBBY_SCENE_H
#define GOMOKU_LAN_LOBBY_SCENE_H

#include <GomokuAppContext.h>
#include <GomokuExport.h>
#include <GomokuLanSession.h>
#include <Scene/Scene.h>
#include <cstdint>
#include <memory>
#include <vector>

class UIButton;
class UIContainer;
class UIInputField;
class UIPanel;
class UIText;

class GOMOKU_API GomokuLanLobbyScene : public Scene {
public:
    GomokuLanLobbyScene(CoreContext& ctx,
                        SceneManager& manager,
                        std::shared_ptr<GomokuAppContext> appCtx);
    ~GomokuLanLobbyScene() override = default;

    void onEnter() override;
    void onExit() override;
    void update(const SceneClock& clock) override;
    std::unique_ptr<UIContainer> createUI() override;

private:
    void syncUIFromSession();

    std::shared_ptr<GomokuAppContext> m_appCtx;
    std::shared_ptr<GomokuLanSession> m_session;
    std::shared_ptr<bool> m_alive;
    uint64_t m_lastSyncedRevision = 0;
    bool m_switchedToMatch = false;
    bool m_inCountdownContinuousLoop = false;

    // 連線前元件
    UIContainer* m_connectGroup = nullptr;
    UIInputField* m_addrInput = nullptr;
    UIButton* m_knockBtn = nullptr;
    UIButton* m_hostBtn = nullptr;
    UIText* m_connectStatusText = nullptr;

    // 開房／連線後左右 50%/50% 元件
    UIContainer* m_roomGroup = nullptr;
    UIPanel* m_hostPanel = nullptr;
    UIPanel* m_participantPanel = nullptr;

    // 房主控制 / 房間規則面板元件
    UIText* m_leftHeadingText = nullptr;
    UIText* m_hostInfoText = nullptr;
    UIText* m_ipInfoText = nullptr;
    UIButton* m_copyUrlBtn = nullptr;
    UIButton* m_mode1v1Btn = nullptr;
    UIButton* m_mode1vNBtn = nullptr;
    UIButton* m_modeNvNBtn = nullptr;
    UIButton* m_soloBlackBtn = nullptr;
    UIButton* m_soloWhiteBtn = nullptr;
    UIButton* m_designateBlackBtn = nullptr;
    UIButton* m_designateWhiteBtn = nullptr;
    UIText* m_rulesSummaryText = nullptr;
    UIText* m_portLabelText = nullptr;
    UIInputField* m_portInput = nullptr;
    UIButton* m_setPortBtn = nullptr;
    UIText* m_roomStatusText = nullptr;
    UIButton* m_startMatchBtn = nullptr;

    // 參與者面板元件
    UIButton* m_choiceBlackBtn = nullptr;
    UIButton* m_choiceWhiteBtn = nullptr;
    UIButton* m_choiceRandomBtn = nullptr;
    UIButton* m_choiceSpecBtn = nullptr;
    std::vector<UIText*> m_memberLines;
    UIButton* m_readyBtn = nullptr;
    uint16_t m_lastSyncedHostedPort = 0;
};

#endif // GOMOKU_LAN_LOBBY_SCENE_H
