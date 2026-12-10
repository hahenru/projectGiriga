#include <GomokuLanLobbyScene.h>
#include <GomokuMenuScene.h>
#include <GomokuPresidentialScene.h>
#include <Core/CoreContext.h>
#include <Core/GirigaraLoopStates.h>
#include <Inline/EncodingUtils.h>
#include <Scene/SceneManager.h>
#include <UI/UIButton.h>
#include <UI/UIInputField.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>
#include <cmath>
#include <string>

using namespace GomokuLan;

namespace {
    ButtonColors activeTabColors() {
        return {
            .normal   = {0.72f, 0.54f, 0.24f, 1.0f},
            .hovered  = {0.82f, 0.64f, 0.34f, 1.0f},
            .pressed  = {0.58f, 0.42f, 0.18f, 1.0f},
            .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
        };
    }

    ButtonColors inactiveTabColors() {
        return {
            .normal   = {0.26f, 0.29f, 0.38f, 1.0f},
            .hovered  = {0.36f, 0.40f, 0.50f, 1.0f},
            .pressed  = {0.20f, 0.22f, 0.30f, 1.0f},
            .disabled = {0.22f, 0.22f, 0.25f, 0.55f}
        };
    }

    std::u32string toU32(const std::string& utf8) {
        return EncodingUtils::utf8ToUtf32(utf8);
    }

    std::string choiceLabel(TeamChoice ch) {
        switch (ch) {
            case TeamChoice::Black:     return "黑子";
            case TeamChoice::White:     return "白子";
            case TeamChoice::Random:    return "隨機";
            case TeamChoice::Spectator: return "觀戰";
        }
        return "觀戰";
    }
}

GomokuLanLobbyScene::GomokuLanLobbyScene(CoreContext& ctx,
                                         SceneManager& manager,
                                         std::shared_ptr<GomokuAppContext> appCtx)
    : Scene(ctx, manager),
      m_appCtx(appCtx ? std::move(appCtx) : std::make_shared<GomokuAppContext>()),
      m_alive(std::make_shared<bool>(true)) {
    setName("GomokuLanLobbyScene");
    if (!m_appCtx->lanSession) {
        m_appCtx->lanSession = std::make_shared<GomokuLanSession>(
            *m_ctx.eventBus, m_appCtx->networkNode, m_appCtx->tokenStoragePath
        );
    }
    m_session = m_appCtx->lanSession;
}

void GomokuLanLobbyScene::onEnter() {
    *m_alive = true;
    m_switchedToMatch = false;
    m_inCountdownContinuousLoop = false;
    m_lastSyncedRevision = 0;
    // 回到區域網路大廳：若已處於倒數中則維持完整迴圈，否則切回事件阻塞模式
    if (m_appCtx && m_appCtx->engine) {
        if (m_session && m_session->getPhase() == SessionPhase::EnteringCountdown) {
            m_inCountdownContinuousLoop = true;
            m_appCtx->engine->setLoopState<Loop_even_matter_what_happens>();
        } else {
            m_appCtx->engine->setLoopState<Until_the_Echo_Response>(true, std::chrono::milliseconds(1000));
        }
    }
    if (m_session && m_session->getPhase() == SessionPhase::MatchEnded) {
        m_session->returnToRoomFromMatch();
    }
    if (m_ctx.logger) {
        m_ctx.logger->info("[Gomoku] 進入區域網路對戰設定場景");
    }
}

void GomokuLanLobbyScene::onExit() {
    *m_alive = false;
    m_connectGroup = nullptr;
    m_addrInput = nullptr;
    m_knockBtn = nullptr;
    m_hostBtn = nullptr;
    m_connectStatusText = nullptr;
    m_roomGroup = nullptr;
    m_hostPanel = nullptr;
    m_participantPanel = nullptr;
    m_leftHeadingText = nullptr;
    m_hostInfoText = nullptr;
    m_ipInfoText = nullptr;
    m_copyUrlBtn = nullptr;
    m_mode1v1Btn = nullptr;
    m_mode1vNBtn = nullptr;
    m_modeNvNBtn = nullptr;
    m_soloBlackBtn = nullptr;
    m_soloWhiteBtn = nullptr;
    m_designateBlackBtn = nullptr;
    m_designateWhiteBtn = nullptr;
    m_rulesSummaryText = nullptr;
    m_portLabelText = nullptr;
    m_portInput = nullptr;
    m_setPortBtn = nullptr;
    m_roomStatusText = nullptr;
    m_startMatchBtn = nullptr;
    m_choiceBlackBtn = nullptr;
    m_choiceWhiteBtn = nullptr;
    m_choiceRandomBtn = nullptr;
    m_choiceSpecBtn = nullptr;
    m_memberLines.clear();
    m_readyBtn = nullptr;
}

void GomokuLanLobbyScene::update(const SceneClock& clock) {
    Scene::update(clock);
    if (!m_session) return;
    m_session->update(clock.rawDt);

    if (!m_switchedToMatch && m_session->getPhase() == SessionPhase::InMatch) {
        m_switchedToMatch = true;
        m_manager.switchScene<GomokuPresidentialScene>(m_appCtx);
        return;
    }

    if (m_session->getRevision() != m_lastSyncedRevision) {
        syncUIFromSession();
    }

    // 準備倒數計時啟動瞬間立即切入完整迴圈模式，避免阻塞模式導致倒數 UI 卡頓；若倒數中斷則切回阻塞模式
    if (m_appCtx && m_appCtx->engine) {
        const bool isCountdown = (m_session->getPhase() == SessionPhase::EnteringCountdown);
        if (isCountdown && !m_inCountdownContinuousLoop) {
            m_inCountdownContinuousLoop = true;
            m_appCtx->engine->setLoopState<Loop_even_matter_what_happens>();
        } else if (!isCountdown && m_inCountdownContinuousLoop) {
            m_inCountdownContinuousLoop = false;
            m_appCtx->engine->setLoopState<Until_the_Echo_Response>(true, std::chrono::milliseconds(1000));
        }
    }
}

std::unique_ptr<UIContainer> GomokuLanLobbyScene::createUI() {
    auto root = std::make_unique<UIContainer>();
    auto alive = m_alive;

    // 滿版底板
    auto* bg = root->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 100.0f);
    bg->setSizePercent(100.0f, 100.0f);
    bg->setBackgroundColor(0.10f, 0.11f, 0.15f, 1.0f);
    bg->setBorderWidth(0.0f);

    // =====================================================
    // 1. 連線前畫面（輸入框 43%x10% + 間距 0.5% + 嘗試敲門 10%x10%，底下 開個總統套房 53.5%x10%）
    // =====================================================
    m_connectGroup = bg->emplaceChild<UIContainer>(0.0f, 0.0f, 100.0f, 100.0f);
    m_connectGroup->setSizePercent(100.0f, 100.0f);
    m_connectGroup->setPassThrough(true);

    auto* lobbyTitle = m_connectGroup->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"區域網路對戰設定", 56);
    lobbyTitle->setPositionPercent(6.0f, 8.0f);
    lobbyTitle->setColor(0.96f, 0.87f, 0.64f, 1.0f);

    auto* addrHint = m_connectGroup->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"目標位址（ip:port 或 網址:port）", 26);
    addrHint->setPositionPercent(23.25f, 33.5f);
    addrHint->setColor(0.76f, 0.80f, 0.88f, 1.0f);

    // 輸入方塊：正中間，寬 43%、高 10%
    m_addrInput = m_connectGroup->emplaceChild<UIInputField>(0.0f, 0.0f, 430.0f, 72.0f, *m_ctx.resources, *m_ctx.eventBus, 30);
    m_addrInput->setPositionPercent(23.25f, 40.0f);
    m_addrInput->setSizePercent(43.0f, 10.0f);
    m_addrInput->setClearOnSubmit(false);
    std::string initialAddr = "127.0.0.1:" + std::to_string(GomokuLanSession::kDefaultPortMin);
    if (m_session) {
        const std::string lastAddr = m_session->loadLastConnectedAddress();
        if (!lastAddr.empty()) {
            initialAddr = lastAddr;
        }
    }
    m_addrInput->setText(initialAddr);
    m_addrInput->setOnSubmit([this, alive](const std::string& addr) {
        if (!*alive || !m_session) return;
        m_session->startKnocking(addr);
        syncUIFromSession();
    });

    // 嘗試敲門按鈕：距離輸入框 0.5% 螢幕寬度，寬 10%、高 10%
    m_knockBtn = m_connectGroup->emplaceChild<UIButton>(0.0f, 0.0f, 100.0f, 72.0f);
    m_knockBtn->setPositionPercent(66.75f, 40.0f);
    m_knockBtn->setSizePercent(10.0f, 10.0f);
    m_knockBtn->setColors({
        .normal   = {0.26f, 0.54f, 0.72f, 1.0f},
        .hovered  = {0.34f, 0.64f, 0.84f, 1.0f},
        .pressed  = {0.20f, 0.42f, 0.58f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = m_knockBtn->setLabel(*m_ctx.resources, U"嘗試敲門", 1.0f, 1.0f, 1.0f, 1.0f)) {
        lbl->setFontSize(26);
    }
    m_knockBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session || !m_addrInput) return;
        if (m_session->getPhase() == SessionPhase::Knocking) {
            m_session->cancelKnocking();
        } else {
            m_session->startKnocking(m_addrInput->getText());
        }
        syncUIFromSession();
    });

    // 開個總統套房按鈕：寬度等於上面兩個元素相加（43% + 0.5% + 10% = 53.5%），高 10%
    m_hostBtn = m_connectGroup->emplaceChild<UIButton>(0.0f, 0.0f, 535.0f, 72.0f);
    m_hostBtn->setPositionPercent(23.25f, 53.0f);
    m_hostBtn->setSizePercent(53.5f, 10.0f);
    m_hostBtn->setColors({
        .normal   = {0.72f, 0.54f, 0.26f, 1.0f},
        .hovered  = {0.82f, 0.64f, 0.34f, 1.0f},
        .pressed  = {0.58f, 0.42f, 0.18f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = m_hostBtn->setLabel(*m_ctx.resources, U"開個總統套房", 1.0f, 1.0f, 1.0f, 1.0f)) {
        lbl->setFontSize(34);
    }
    m_hostBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->hostRoom(0);
        syncUIFromSession();
    });

    m_connectStatusText = m_connectGroup->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"輸入房主 ip:port 後點擊「嘗試敲門」，或直接開房", 26);
    m_connectStatusText->setPositionPercent(23.25f, 67.0f);
    m_connectStatusText->setColor(0.86f, 0.88f, 0.94f, 1.0f);

    // =====================================================
    // 2. 開房／連線後畫面：左右各 50% UIPanel
    // =====================================================
    m_roomGroup = bg->emplaceChild<UIContainer>(0.0f, 0.0f, 100.0f, 100.0f);
    m_roomGroup->setSizePercent(100.0f, 100.0f);
    m_roomGroup->setPassThrough(true);
    m_roomGroup->setVisible(false);

    // 左半邊（50%）：房主控制面板（參與者視角則顯示房間規則）
    m_hostPanel = m_roomGroup->emplaceChild<UIPanel>(0.0f, 0.0f, 500.0f, 720.0f);
    m_hostPanel->setPositionPercent(0.0f, 0.0f);
    m_hostPanel->setSizePercent(50.0f, 100.0f);
    m_hostPanel->setBackgroundColor(0.13f, 0.15f, 0.20f, 0.98f);
    m_hostPanel->setBorderColor(0.72f, 0.58f, 0.34f, 0.85f);
    m_hostPanel->setBorderWidth(2.0f);

    m_leftHeadingText = m_hostPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"房主控制", 46);
    m_leftHeadingText->setPositionPercent(6.0f, 3.5f);
    m_leftHeadingText->setColor(0.96f, 0.86f, 0.62f, 1.0f);

    // 第一行：身分 | 監聽端口 + 同行右側「複製網址」按鈕
    m_hostInfoText = m_hostPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"身分：房主 | 監聽端口：13390", 24);
    m_hostInfoText->setPositionPercent(5.0f, 12.0f);
    m_hostInfoText->setColor(0.78f, 0.86f, 0.96f, 1.0f);

    m_copyUrlBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 120.0f, 44.0f);
    m_copyUrlBtn->setPositionPercent(73.0f, 10.5f);
    m_copyUrlBtn->setSizePercent(22.0f, 6.8f);
    m_copyUrlBtn->setColors({
        .normal   = {0.22f, 0.50f, 0.68f, 1.0f},
        .hovered  = {0.30f, 0.60f, 0.80f, 1.0f},
        .pressed  = {0.16f, 0.38f, 0.52f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* l = m_copyUrlBtn->setLabel(*m_ctx.resources, U"複製網址", 1.0f, 1.0f, 1.0f, 1.0f)) {
        l->setFontSize(22);
    }
    m_copyUrlBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        const std::string url = m_session->buildShareUrl();
        if (m_appCtx && m_appCtx->onCopyToClipboard) {
            m_appCtx->onCopyToClipboard(url);
        }
        if (m_roomStatusText) {
            m_roomStatusText->setText(toU32("已複製房間網址：" + url));
        }
    });

    // 第二行：套房IP（本機真實區網IP） | 摩鐵IP（路由器外網IP + NAT鑿洞狀態）
    m_ipInfoText = m_hostPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"套房IP：127.0.0.1 | 摩鐵IP：偵測中...", 21);
    m_ipInfoText->setPositionPercent(5.0f, 18.2f);
    m_ipInfoText->setColor(0.62f, 0.92f, 0.78f, 1.0f);

    auto* modeLbl = m_hostPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"對戰模式：", 24);
    modeLbl->setPositionPercent(6.0f, 23.0f);
    modeLbl->setColor(0.92f, 0.92f, 0.96f, 1.0f);

    m_mode1v1Btn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 120.0f, 52.0f);
    m_mode1v1Btn->setPositionPercent(6.0f, 27.5f);
    m_mode1v1Btn->setSizePercent(27.0f, 8.5f);
    if (auto* l = m_mode1v1Btn->setLabel(*m_ctx.resources, U"1對1", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(28);
    m_mode1v1Btn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setMatchMode(MatchMode::OneVsOne);
        syncUIFromSession();
    });

    m_mode1vNBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 120.0f, 52.0f);
    m_mode1vNBtn->setPositionPercent(36.0f, 27.5f);
    m_mode1vNBtn->setSizePercent(27.0f, 8.5f);
    if (auto* l = m_mode1vNBtn->setLabel(*m_ctx.resources, U"1對多", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(28);
    m_mode1vNBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setMatchMode(MatchMode::OneVsMany);
        syncUIFromSession();
    });

    m_modeNvNBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 120.0f, 52.0f);
    m_modeNvNBtn->setPositionPercent(66.0f, 27.5f);
    m_modeNvNBtn->setSizePercent(27.0f, 8.5f);
    if (auto* l = m_modeNvNBtn->setLabel(*m_ctx.resources, U"多對多", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(28);
    m_modeNvNBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setMatchMode(MatchMode::ManyVsMany);
        syncUIFromSession();
    });

    // 1對多專用：選擇黑子還是白子是 1
    m_soloBlackBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 180.0f, 48.0f);
    m_soloBlackBtn->setPositionPercent(6.0f, 38.5f);
    m_soloBlackBtn->setSizePercent(42.0f, 8.0f);
    if (auto* l = m_soloBlackBtn->setLabel(*m_ctx.resources, U"黑子為 1（單人）", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(24);
    m_soloBlackBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setSoloSide(StoneColor::Black);
        syncUIFromSession();
    });

    m_soloWhiteBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 180.0f, 48.0f);
    m_soloWhiteBtn->setPositionPercent(51.0f, 38.5f);
    m_soloWhiteBtn->setSizePercent(42.0f, 8.0f);
    if (auto* l = m_soloWhiteBtn->setLabel(*m_ctx.resources, U"白子為 1（單人）", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(24);
    m_soloWhiteBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setSoloSide(StoneColor::White);
        syncUIFromSession();
    });

    // 1對1 / 1對多房主指定席位按鈕
    m_designateBlackBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 200.0f, 46.0f);
    m_designateBlackBtn->setPositionPercent(6.0f, 49.0f);
    m_designateBlackBtn->setSizePercent(42.0f, 7.5f);
    m_designateBlackBtn->setColors(inactiveTabColors());
    if (auto* l = m_designateBlackBtn->setLabel(*m_ctx.resources, U"指定黑子：自動", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(22);
    m_designateBlackBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->cycleDesignatedBlack();
        syncUIFromSession();
    });

    m_designateWhiteBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 200.0f, 46.0f);
    m_designateWhiteBtn->setPositionPercent(51.0f, 49.0f);
    m_designateWhiteBtn->setSizePercent(42.0f, 7.5f);
    m_designateWhiteBtn->setColors(inactiveTabColors());
    if (auto* l = m_designateWhiteBtn->setLabel(*m_ctx.resources, U"指定白子：自動", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(22);
    m_designateWhiteBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->cycleDesignatedWhite();
        syncUIFromSession();
    });

    // 參與者視角顯示的房間規則摘要
    m_rulesSummaryText = m_hostPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"規則：10秒投票(>=70%) | 雙方5分 | 悔棋60% | 投降80%", 22);
    m_rulesSummaryText->setPositionPercent(6.0f, 59.0f);
    m_rulesSummaryText->setColor(0.78f, 0.86f, 0.80f, 1.0f);

    // 房主專用：「指定端口：」+ 純數字輸入框（1024~65535）+「設定端口」按鈕
    m_portLabelText = m_hostPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"指定端口：", 26);
    m_portLabelText->setPositionPercent(6.0f, 67.5f);
    m_portLabelText->setColor(0.95f, 0.88f, 0.68f, 1.0f);

    m_portInput = m_hostPanel->emplaceChild<UIInputField>(0.0f, 0.0f, 160.0f, 52.0f, *m_ctx.resources, *m_ctx.eventBus, 26);
    m_portInput->setPositionPercent(30.0f, 65.5f);
    m_portInput->setSizePercent(32.0f, 8.0f);
    m_portInput->setClearOnSubmit(false);
    m_portInput->setNumericOnly(true);
    m_portInput->setMaxLength(5);
    m_portInput->setText("13390");

    m_setPortBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 120.0f, 52.0f);
    m_setPortBtn->setPositionPercent(65.0f, 65.5f);
    m_setPortBtn->setSizePercent(28.0f, 8.0f);
    m_setPortBtn->setColors({
        .normal   = {0.58f, 0.44f, 0.24f, 1.0f},
        .hovered  = {0.70f, 0.54f, 0.30f, 1.0f},
        .pressed  = {0.46f, 0.34f, 0.18f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* l = m_setPortBtn->setLabel(*m_ctx.resources, U"設定端口", 1.0f, 1.0f, 1.0f, 1.0f)) {
        l->setFontSize(26);
    }
    m_setPortBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session || !m_portInput) return;
        const std::string& txt = m_portInput->getText();
        int portVal = 0;
        try {
            if (!txt.empty()) portVal = std::stoi(txt);
        } catch (...) {
            portVal = 0;
        }
        if (portVal < 1024 || portVal > 65535) {
            if (m_roomStatusText) {
                m_roomStatusText->setText(U"端口必須為 1024 到 65535 的純數字");
            }
            return;
        }
        m_session->changeHostPort(static_cast<uint16_t>(portVal));
        syncUIFromSession();
    });

    m_roomStatusText = m_hostPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"", 22);
    m_roomStatusText->setPositionPercent(6.0f, 75.5f);
    m_roomStatusText->setColor(0.95f, 0.86f, 0.56f, 1.0f);

    // 房主控制最下面：進入對戰按鈕，文字右邊括號顯示 (準備完成人數/參與者人數)
    m_startMatchBtn = m_hostPanel->emplaceChild<UIButton>(0.0f, 0.0f, 400.0f, 76.0f);
    m_startMatchBtn->setPositionPercent(6.0f, 83.0f);
    m_startMatchBtn->setSizePercent(88.0f, 12.5f);
    m_startMatchBtn->setColors({
        .normal   = {0.24f, 0.62f, 0.42f, 1.0f},
        .hovered  = {0.30f, 0.72f, 0.50f, 1.0f},
        .pressed  = {0.18f, 0.48f, 0.32f, 1.0f},
        .disabled = {0.24f, 0.25f, 0.28f, 0.70f}
    });
    if (auto* l = m_startMatchBtn->setLabel(*m_ctx.resources, U"進入對戰 (0/1)", 1.0f, 1.0f, 1.0f, 1.0f)) {
        l->setFontSize(34);
    }
    m_startMatchBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->startMatchCountdown();
        syncUIFromSession();
    });

    // 右半邊（50%）：參與者選項面板
    m_participantPanel = m_roomGroup->emplaceChild<UIPanel>(0.0f, 0.0f, 500.0f, 720.0f);
    m_participantPanel->setPositionPercent(50.0f, 0.0f);
    m_participantPanel->setSizePercent(50.0f, 100.0f);
    m_participantPanel->setBackgroundColor(0.11f, 0.13f, 0.18f, 0.98f);
    m_participantPanel->setBorderColor(0.45f, 0.56f, 0.74f, 0.85f);
    m_participantPanel->setBorderWidth(2.0f);

    auto* partHeading = m_participantPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"參與者選項", 48);
    partHeading->setPositionPercent(6.0f, 4.0f);
    partHeading->setColor(0.84f, 0.92f, 1.0f, 1.0f);

    auto* chooseLbl = m_participantPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"選擇參與陣營：", 28);
    chooseLbl->setPositionPercent(6.0f, 15.0f);
    chooseLbl->setColor(0.90f, 0.92f, 0.96f, 1.0f);

    m_choiceBlackBtn = m_participantPanel->emplaceChild<UIButton>(0.0f, 0.0f, 100.0f, 56.0f);
    m_choiceBlackBtn->setPositionPercent(6.0f, 22.0f);
    m_choiceBlackBtn->setSizePercent(20.5f, 9.5f);
    if (auto* l = m_choiceBlackBtn->setLabel(*m_ctx.resources, U"黑子", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(28);
    m_choiceBlackBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setMyTeamChoice(TeamChoice::Black);
        syncUIFromSession();
    });

    m_choiceWhiteBtn = m_participantPanel->emplaceChild<UIButton>(0.0f, 0.0f, 100.0f, 56.0f);
    m_choiceWhiteBtn->setPositionPercent(28.5f, 22.0f);
    m_choiceWhiteBtn->setSizePercent(20.5f, 9.5f);
    if (auto* l = m_choiceWhiteBtn->setLabel(*m_ctx.resources, U"白子", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(28);
    m_choiceWhiteBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setMyTeamChoice(TeamChoice::White);
        syncUIFromSession();
    });

    m_choiceRandomBtn = m_participantPanel->emplaceChild<UIButton>(0.0f, 0.0f, 100.0f, 56.0f);
    m_choiceRandomBtn->setPositionPercent(51.0f, 22.0f);
    m_choiceRandomBtn->setSizePercent(20.5f, 9.5f);
    if (auto* l = m_choiceRandomBtn->setLabel(*m_ctx.resources, U"隨機", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(28);
    m_choiceRandomBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setMyTeamChoice(TeamChoice::Random);
        syncUIFromSession();
    });

    m_choiceSpecBtn = m_participantPanel->emplaceChild<UIButton>(0.0f, 0.0f, 100.0f, 56.0f);
    m_choiceSpecBtn->setPositionPercent(73.5f, 22.0f);
    m_choiceSpecBtn->setSizePercent(20.5f, 9.5f);
    if (auto* l = m_choiceSpecBtn->setLabel(*m_ctx.resources, U"觀戰", 1.0f, 1.0f, 1.0f, 1.0f)) l->setFontSize(28);
    m_choiceSpecBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->setMyTeamChoice(TeamChoice::Spectator);
        syncUIFromSession();
    });

    auto* listLbl = m_participantPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"房間參與者列表：", 26);
    listLbl->setPositionPercent(6.0f, 35.0f);
    listLbl->setColor(0.76f, 0.82f, 0.92f, 1.0f);

    m_memberLines.clear();
    for (int i = 0; i < 6; ++i) {
        auto* line = m_participantPanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"", 24);
        line->setPositionPercent(6.0f, 42.0f + static_cast<float>(i) * 6.0f);
        line->setColor(0.88f, 0.90f, 0.95f, 1.0f);
        m_memberLines.push_back(line);
    }

    // 參與者選項最下面：準備完成按鈕（再點一次取消）
    m_readyBtn = m_participantPanel->emplaceChild<UIButton>(0.0f, 0.0f, 400.0f, 80.0f);
    m_readyBtn->setPositionPercent(6.0f, 82.0f);
    m_readyBtn->setSizePercent(88.0f, 13.0f);
    m_readyBtn->setColors(activeTabColors());
    if (auto* l = m_readyBtn->setLabel(*m_ctx.resources, U"準備完成", 1.0f, 1.0f, 1.0f, 1.0f)) {
        l->setFontSize(34);
    }
    m_readyBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->toggleMyReady();
        syncUIFromSession();
    });

    // 右上角 ← 返回按鈕（退出區域網路設定場景時清除主機 Token 表並回到標題）
    auto* backBtn = bg->emplaceChild<UIButton>(0.0f, 0.0f, 84.0f, 64.0f);
    backBtn->setPositionPercent(89.5f, 3.0f);
    backBtn->setSizePercent(8.0f, 10.0f);
    backBtn->setColors({
        .normal   = {0.32f, 0.24f, 0.28f, 1.0f},
        .hovered  = {0.44f, 0.32f, 0.36f, 1.0f},
        .pressed  = {0.24f, 0.18f, 0.22f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* l = backBtn->setLabel(*m_ctx.resources, U"←", 0.98f, 0.94f, 0.84f, 1.0f)) {
        l->setFontSize(42);
    }
    backBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        if (m_session) {
            m_session->leaveAndReset();
        }
        m_manager.switchScene<GomokuMenuScene>(m_appCtx);
    });

    // 若由深度連結網址啟動，自動填入目標位址並立刻開始敲門
    if (m_appCtx && !m_appCtx->pendingDeepLinkAddress.empty() && m_addrInput && m_session) {
        const std::string deepAddr = m_appCtx->pendingDeepLinkAddress;
        m_appCtx->pendingDeepLinkAddress.clear();
        m_addrInput->setText(deepAddr);
        m_session->startKnocking(deepAddr);
    }

    syncUIFromSession();
    return root;
}

void GomokuLanLobbyScene::syncUIFromSession() {
    if (!m_session) return;
    m_lastSyncedRevision = m_session->getRevision();

    const SessionPhase phase = m_session->getPhase();
    const bool inRoom = (phase == SessionPhase::InRoom || phase == SessionPhase::EnteringCountdown);
    const bool countdownLocked = (phase == SessionPhase::EnteringCountdown);

    if (m_connectGroup) m_connectGroup->setVisible(!inRoom);
    if (m_roomGroup) m_roomGroup->setVisible(inRoom);

    if (!inRoom) {
        if (m_knockBtn) {
            const std::u32string label = (phase == SessionPhase::Knocking || phase == SessionPhase::Authenticating)
                ? U"取消敲門" : U"嘗試敲門";
            if (auto* l = m_knockBtn->setLabel(*m_ctx.resources, label, 1.0f, 1.0f, 1.0f, 1.0f)) {
                l->setFontSize(26);
                m_knockBtn->markTransformDirty();
            }
        }
        if (m_connectStatusText) {
            const std::string& msg = m_session->getStatusMessage();
            m_connectStatusText->setText(toU32(msg.empty()
                ? "輸入房主 ip:port 後點擊「嘗試敲門」，或直接開房"
                : msg));
        }
        return;
    }

    // 房間內同步
    const bool host = m_session->isHost();
    const MatchMode mode = m_session->getMatchMode();
    const StoneColor solo = m_session->getSoloSide();

    if (m_leftHeadingText) {
        m_leftHeadingText->setText(host ? U"房主控制" : U"房間規則");
    }

    if (m_hostInfoText) {
        const std::string roleName = host ? "房主" : "參與者";
        const std::string info = "身分：" + roleName +
                                 " | 監聽端口：" + std::to_string(m_session->getHostedPort());
        m_hostInfoText->setText(toU32(info));
    }

    if (m_ipInfoText) {
        std::string ipLine = "套房IP：" + m_session->getSuiteIp() +
                             " | 摩鐵IP：" + m_session->getMotelIp();
        if (m_session->isNatPortMapped()) {
            ipLine += " [NAT已鑿洞]";
        }
        m_ipInfoText->setText(toU32(ipLine));
    }

    // 房主專用「指定端口」輸入列僅對房主顯示
    if (m_portLabelText) m_portLabelText->setVisible(host);
    if (m_portInput) {
        m_portInput->setVisible(host);
        const uint16_t curPort = m_session->getHostedPort();
        if (host && (m_portInput->getText().empty() || m_lastSyncedHostedPort != curPort)) {
            m_portInput->setText(std::to_string(curPort));
            m_lastSyncedHostedPort = curPort;
        }
    }
    if (m_setPortBtn) {
        m_setPortBtn->setVisible(host);
        m_setPortBtn->setLocked(!host || countdownLocked);
    }

    auto setModeBtn = [&](UIButton* btn, bool active) {
        if (!btn) return;
        btn->setColors(active ? activeTabColors() : inactiveTabColors());
        if (active) {
            btn->setBorder(4.5f, 0.20f, 0.96f, 0.45f, 1.0f);
        } else {
            btn->clearBorder();
        }
        btn->setLocked(!host || countdownLocked);
    };
    setModeBtn(m_mode1v1Btn, mode == MatchMode::OneVsOne);
    setModeBtn(m_mode1vNBtn, mode == MatchMode::OneVsMany);
    setModeBtn(m_modeNvNBtn, mode == MatchMode::ManyVsMany);

    const bool showSolo = (mode == MatchMode::OneVsMany);
    if (m_soloBlackBtn) {
        m_soloBlackBtn->setVisible(showSolo);
        const bool active = (solo == StoneColor::Black);
        m_soloBlackBtn->setColors(active ? activeTabColors() : inactiveTabColors());
        if (active) m_soloBlackBtn->setBorder(4.5f, 0.20f, 0.96f, 0.45f, 1.0f);
        else m_soloBlackBtn->clearBorder();
        m_soloBlackBtn->setLocked(!host || countdownLocked);
    }
    if (m_soloWhiteBtn) {
        m_soloWhiteBtn->setVisible(showSolo);
        const bool active = (solo == StoneColor::White);
        m_soloWhiteBtn->setColors(active ? activeTabColors() : inactiveTabColors());
        if (active) m_soloWhiteBtn->setBorder(4.5f, 0.20f, 0.96f, 0.45f, 1.0f);
        else m_soloWhiteBtn->clearBorder();
        m_soloWhiteBtn->setLocked(!host || countdownLocked);
    }

    const bool showDesignate = (mode == MatchMode::OneVsOne || mode == MatchMode::OneVsMany);
    auto findIndexStr = [&](uint64_t tok) -> std::string {
        if (tok == 0) return "自動";
        for (const auto& p : m_session->getParticipants()) {
            if (p.token == tok) return "#" + std::to_string(p.displayIndex);
        }
        return "自動";
    };
    if (m_designateBlackBtn) {
        m_designateBlackBtn->setVisible(showDesignate && (mode == MatchMode::OneVsOne || solo == StoneColor::Black));
        m_designateBlackBtn->setLocked(!host || countdownLocked);
        if (m_session->getDesignatedBlackToken() != 0) m_designateBlackBtn->setBorder(4.0f, 0.20f, 0.96f, 0.45f, 1.0f);
        else m_designateBlackBtn->clearBorder();
        if (auto* l = m_designateBlackBtn->setLabel(*m_ctx.resources,
                toU32("指定黑子：" + findIndexStr(m_session->getDesignatedBlackToken())), 1.0f, 1.0f, 1.0f, 1.0f)) {
            l->setFontSize(22);
            m_designateBlackBtn->markTransformDirty();
        }
    }
    if (m_designateWhiteBtn) {
        m_designateWhiteBtn->setVisible(showDesignate && (mode == MatchMode::OneVsOne || solo == StoneColor::White));
        m_designateWhiteBtn->setLocked(!host || countdownLocked);
        if (m_session->getDesignatedWhiteToken() != 0) m_designateWhiteBtn->setBorder(4.0f, 0.20f, 0.96f, 0.45f, 1.0f);
        else m_designateWhiteBtn->clearBorder();
        if (auto* l = m_designateWhiteBtn->setLabel(*m_ctx.resources,
                toU32("指定白子：" + findIndexStr(m_session->getDesignatedWhiteToken())), 1.0f, 1.0f, 1.0f, 1.0f)) {
            l->setFontSize(22);
            m_designateWhiteBtn->markTransformDirty();
        }
    }

    if (m_roomStatusText) {
        if (countdownLocked) {
            int sec = std::max(0, static_cast<int>(std::ceil(m_session->getEnterCountdownSec())));
            m_roomStatusText->setText(toU32("準備結束！ " + std::to_string(sec) + " 秒後進入總統套房..."));
        } else {
            m_roomStatusText->setText(toU32(m_session->getStatusMessage()));
        }
    }

    if (m_startMatchBtn) {
        const int readyCnt = m_session->getReadyCount();
        const int totalCnt = m_session->getConnectedParticipantCount();
        std::string label = countdownLocked
            ? ("倒數進場中 (" + std::to_string(readyCnt) + "/" + std::to_string(totalCnt) + ")")
            : ("進入對戰 (" + std::to_string(readyCnt) + "/" + std::to_string(totalCnt) + ")");
        if (auto* l = m_startMatchBtn->setLabel(*m_ctx.resources, toU32(label), 1.0f, 1.0f, 1.0f, 1.0f)) {
            l->setFontSize(32);
            m_startMatchBtn->markTransformDirty();
        }
        m_startMatchBtn->setLocked(!m_session->canStartMatch());
    }

    // 右半邊：參與者陣營與準備按鈕（被選中者加亮綠色外框，未選中者無外框）
    const TeamChoice myChoice = m_session->getMyChoice();
    auto setChoiceBtn = [&](UIButton* btn, bool selected) {
        if (!btn) return;
        btn->setColors(selected ? activeTabColors() : inactiveTabColors());
        if (selected) {
            btn->setBorder(4.5f, 0.20f, 0.96f, 0.45f, 1.0f);
        } else {
            btn->clearBorder();
        }
        btn->setLocked(countdownLocked);
    };
    setChoiceBtn(m_choiceBlackBtn, myChoice == TeamChoice::Black);
    setChoiceBtn(m_choiceWhiteBtn, myChoice == TeamChoice::White);
    setChoiceBtn(m_choiceRandomBtn, myChoice == TeamChoice::Random);
    setChoiceBtn(m_choiceSpecBtn, myChoice == TeamChoice::Spectator);

    const auto& members = m_session->getParticipants();
    for (size_t i = 0; i < m_memberLines.size(); ++i) {
        if (!m_memberLines[i]) continue;
        if (i < members.size()) {
            const auto& p = members[i];
            std::string row = "#" + std::to_string(p.displayIndex);
            if (p.isHost) row += "[房主]";
            if (p.token == m_session->getMyToken()) row += "(你)";
            row += "  " + choiceLabel(p.choice);
            row += p.connected ? (p.ready ? "  [已準備]" : "  [未準備]") : "  [已斷線]";
            m_memberLines[i]->setText(toU32(row));
        } else {
            m_memberLines[i]->setText(U"");
        }
    }

    if (m_readyBtn) {
        const bool ready = m_session->isMyReady();
        m_readyBtn->setLocked(countdownLocked || myChoice == TeamChoice::Spectator);
        m_readyBtn->setColors(ready ? ButtonColors{
            .normal   = {0.62f, 0.30f, 0.26f, 1.0f},
            .hovered  = {0.72f, 0.38f, 0.34f, 1.0f},
            .pressed  = {0.48f, 0.22f, 0.18f, 1.0f},
            .disabled = {0.24f, 0.25f, 0.28f, 0.70f}
        } : ButtonColors{
            .normal   = {0.24f, 0.56f, 0.76f, 1.0f},
            .hovered  = {0.32f, 0.66f, 0.88f, 1.0f},
            .pressed  = {0.18f, 0.44f, 0.62f, 1.0f},
            .disabled = {0.24f, 0.25f, 0.28f, 0.70f}
        });
        const std::u32string txt = countdownLocked
            ? (ready ? U"已鎖定準備" : U"未準備（觀戰）")
            : (ready ? U"取消準備" : U"準備完成");
        if (auto* l = m_readyBtn->setLabel(*m_ctx.resources, txt, 1.0f, 1.0f, 1.0f, 1.0f)) {
            l->setFontSize(34);
            m_readyBtn->markTransformDirty();
        }
    }
}
