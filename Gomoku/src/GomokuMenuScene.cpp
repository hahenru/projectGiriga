#include <GomokuMenuScene.h>
#include <GomokuBoardScene.h>
#include <Core/CoreContext.h>
#include <Scene/SceneManager.h>
#include <UI/UIButton.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>

GomokuMenuScene::GomokuMenuScene(CoreContext& ctx, SceneManager& manager, std::function<void()> onExitGame)
    : Scene(ctx, manager),
      m_alive(std::make_shared<bool>(true)),
      m_onExitGame(std::move(onExitGame)) {
    setName("GomokuMenuScene");
}

void GomokuMenuScene::onEnter() {
    *m_alive = true;
    if (m_ctx.logger) {
        m_ctx.logger->info("[Gomoku] 進入主選單場景 (com.hahenru.gomoku)");
    }
}

void GomokuMenuScene::onExit() {
    *m_alive = false;
    if (m_ctx.logger) {
        m_ctx.logger->info("[Gomoku] 離開主選單場景");
    }
}

std::unique_ptr<UIContainer> GomokuMenuScene::createUI() {
    auto root = std::make_unique<UIContainer>();

    // 全螢幕深色背景板（無紋理）
    auto* bg = root->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 100.0f);
    bg->setSizePercent(100.0f, 100.0f);
    bg->setBackgroundColor(0.11f, 0.12f, 0.16f, 1.0f);
    bg->setBorderWidth(0.0f);

    // 中央卡片容器
    auto* card = bg->emplaceChild<UIPanel>(0.0f, 0.0f, 440.0f, 360.0f);
    card->setPositionPercent(28.0f, 22.0f);
    card->setSizePercent(44.0f, 56.0f);
    card->setBackgroundColor(0.16f, 0.18f, 0.24f, 0.96f);
    card->setBorderColor(0.76f, 0.62f, 0.36f, 0.90f);
    card->setBorderWidth(2.0f);

    // 標題與副標題
    auto* title = card->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"五子棋  GOMOKU", 42);
    title->setPositionPercent(18.0f, 12.0f);
    title->setColor(0.96f, 0.87f, 0.64f, 1.0f);

    auto* subtitle = card->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"本地雙人對弈（無 AI・純勝負判定）", 20);
    subtitle->setPositionPercent(14.0f, 30.0f);
    subtitle->setColor(0.76f, 0.80f, 0.88f, 1.0f);

    // 開始遊戲按鈕
    auto* startBtn = card->emplaceChild<UIButton>(0.0f, 0.0f, 240.0f, 56.0f);
    startBtn->setPositionPercent(20.0f, 48.0f);
    startBtn->setSizePercent(60.0f, 16.0f);
    startBtn->setColors({
        .normal   = {0.72f, 0.54f, 0.26f, 1.0f},
        .hovered  = {0.82f, 0.64f, 0.34f, 1.0f},
        .pressed  = {0.58f, 0.42f, 0.18f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    auto alive = m_alive;
    startBtn->setLabel(*m_ctx.resources, U"開始雙人對弈", 1.0f, 1.0f, 1.0f, 1.0f);
    startBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_manager.switchScene<GomokuBoardScene>(m_onExitGame);
    });

    // 離開按鈕
    auto* exitBtn = card->emplaceChild<UIButton>(0.0f, 0.0f, 240.0f, 52.0f);
    exitBtn->setPositionPercent(20.0f, 70.0f);
    exitBtn->setSizePercent(60.0f, 15.0f);
    exitBtn->setColors({
        .normal   = {0.36f, 0.22f, 0.24f, 1.0f},
        .hovered  = {0.48f, 0.28f, 0.30f, 1.0f},
        .pressed  = {0.28f, 0.16f, 0.18f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    exitBtn->setLabel(*m_ctx.resources, U"離開遊戲", 0.95f, 0.90f, 0.90f, 1.0f);
    exitBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        if (m_onExitGame) {
            m_onExitGame();
        }
    });

    return root;
}
