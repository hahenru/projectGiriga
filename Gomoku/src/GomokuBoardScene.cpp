#include <GomokuBoardScene.h>
#include <GomokuBoardView.h>
#include <GomokuMenuScene.h>
#include <Core/CoreContext.h>
#include <Scene/SceneManager.h>
#include <UI/UIButton.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>

GomokuBoardScene::GomokuBoardScene(CoreContext& ctx, SceneManager& manager, std::function<void()> onExitGame)
    : Scene(ctx, manager),
      m_rules(std::make_shared<GomokuRules>()),
      m_alive(std::make_shared<bool>(true)),
      m_onExitGame(std::move(onExitGame)) {
    setName("GomokuBoardScene");
}

void GomokuBoardScene::onEnter() {
    *m_alive = true;
    m_rules->reset();
    if (m_ctx.logger) {
        m_ctx.logger->info("[Gomoku] 開始五子棋本地雙人對弈（15x15）");
    }
}

void GomokuBoardScene::onExit() {
    *m_alive = false;
    m_statusText = nullptr;
    m_moveCountText = nullptr;
}

void GomokuBoardScene::refreshStatusText() {
    if (m_statusText) {
        switch (m_rules->getStatus()) {
            case GomokuStatus::Playing:
                if (m_rules->getCurrentTurn() == StoneColor::Black) {
                    m_statusText->setText(U"目前回合：黑子落子");
                    m_statusText->setColor(0.95f, 0.88f, 0.68f, 1.0f);
                } else {
                    m_statusText->setText(U"目前回合：白子落子");
                    m_statusText->setColor(0.95f, 0.96f, 1.0f, 1.0f);
                }
                break;
            case GomokuStatus::BlackWin:
                m_statusText->setText(U"勝負已分：黑子獲勝！");
                m_statusText->setColor(1.0f, 0.82f, 0.28f, 1.0f);
                break;
            case GomokuStatus::WhiteWin:
                m_statusText->setText(U"勝負已分：白子獲勝！");
                m_statusText->setColor(0.45f, 0.95f, 0.65f, 1.0f);
                break;
            case GomokuStatus::Draw:
                m_statusText->setText(U"勝負已分：棋盤已滿，和局！");
                m_statusText->setColor(0.85f, 0.85f, 0.90f, 1.0f);
                break;
        }
    }

    if (m_moveCountText) {
        std::u32string countStr = U"手數：";
        std::string ascii = std::to_string(m_rules->getMoveCount());
        for (char ch : ascii) {
            countStr.push_back(static_cast<char32_t>(ch));
        }
        m_moveCountText->setText(countStr);
    }
}

std::unique_ptr<UIContainer> GomokuBoardScene::createUI() {
    auto root = std::make_unique<UIContainer>();

    // 背景底板
    auto* bg = root->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 100.0f);
    bg->setSizePercent(100.0f, 100.0f);
    bg->setBackgroundColor(0.10f, 0.11f, 0.14f, 1.0f);
    bg->setBorderWidth(0.0f);

    // 左側：15x15 五子棋棋盤（640x640，以 shared_ptr 共享規則避免 UI 淡出期間懸空參考）
    auto alive = m_alive;
    auto* boardView = bg->emplaceChild<GomokuBoardView>(40.0f, 40.0f, 640.0f, m_rules);
    boardView->setOnCellClick([this, alive](int row, int col) {
        if (!*alive) return;
        if (m_rules->placeStone(row, col)) {
            refreshStatusText();
        }
    });

    // 右側：資訊與操作側邊欄
    auto* sidePanel = bg->emplaceChild<UIPanel>(720.0f, 40.0f, 240.0f, 640.0f);
    sidePanel->setBackgroundColor(0.15f, 0.17f, 0.22f, 0.96f);
    sidePanel->setBorderColor(0.72f, 0.58f, 0.34f, 0.85f);
    sidePanel->setBorderWidth(2.0f);

    auto* heading = sidePanel->emplaceChild<UIText>(24.0f, 28.0f, *m_ctx.resources, U"五子棋對弈", 30);
    heading->setColor(0.96f, 0.86f, 0.62f, 1.0f);

    m_statusText = sidePanel->emplaceChild<UIText>(24.0f, 96.0f, *m_ctx.resources, U"目前回合：黑子落子", 20);
    m_moveCountText = sidePanel->emplaceChild<UIText>(24.0f, 144.0f, *m_ctx.resources, U"手數：0", 18);
    m_moveCountText->setColor(0.78f, 0.82f, 0.90f, 1.0f);

    // 重新開始按鈕
    auto* restartBtn = sidePanel->emplaceChild<UIButton>(24.0f, 220.0f, 192.0f, 52.0f);
    restartBtn->setColors({
        .normal   = {0.26f, 0.56f, 0.42f, 1.0f},
        .hovered  = {0.32f, 0.66f, 0.50f, 1.0f},
        .pressed  = {0.20f, 0.44f, 0.32f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    restartBtn->setLabel(*m_ctx.resources, U"重新開局", 1.0f, 1.0f, 1.0f, 1.0f);
    restartBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_rules->reset();
        refreshStatusText();
    });

    // 返回主選單按鈕
    auto* backBtn = sidePanel->emplaceChild<UIButton>(24.0f, 296.0f, 192.0f, 52.0f);
    backBtn->setColors({
        .normal   = {0.38f, 0.40f, 0.48f, 1.0f},
        .hovered  = {0.48f, 0.50f, 0.58f, 1.0f},
        .pressed  = {0.28f, 0.30f, 0.38f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    backBtn->setLabel(*m_ctx.resources, U"返回主選單", 1.0f, 1.0f, 1.0f, 1.0f);
    backBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_manager.switchScene<GomokuMenuScene>(m_onExitGame);
    });

    refreshStatusText();
    return root;
}
