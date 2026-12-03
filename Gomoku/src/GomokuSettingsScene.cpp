#include <GomokuSettingsScene.h>
#include <GomokuBoardScene.h>
#include <GomokuMenuScene.h>
#include <Core/CoreContext.h>
#include <Scene/SceneManager.h>
#include <UI/UIButton.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>

GomokuSettingsScene::GomokuSettingsScene(CoreContext& ctx,
                                         SceneManager& manager,
                                         std::shared_ptr<GomokuAppContext> appCtx,
                                         GomokuReturnTarget returnTarget,
                                         std::shared_ptr<GomokuRules> savedRules)
    : Scene(ctx, manager),
      m_appCtx(std::move(appCtx)),
      m_returnTarget(returnTarget),
      m_savedRules(std::move(savedRules)),
      m_alive(std::make_shared<bool>(true)) {
    setName("GomokuSettingsScene");
}

void GomokuSettingsScene::onEnter() {
    *m_alive = true;
    if (m_ctx.logger) {
        m_ctx.logger->info("[Gomoku] 進入設定畫面");
    }
}

void GomokuSettingsScene::onExit() {
    *m_alive = false;
    m_keepScreenBtn = nullptr;
}

void GomokuSettingsScene::refreshKeepScreenOnButton() {
    if (!m_keepScreenBtn || !m_appCtx) return;

    if (m_appCtx->keepScreenOn) {
        m_keepScreenBtn->setColors({
            .normal   = {0.24f, 0.62f, 0.42f, 1.0f},
            .hovered  = {0.30f, 0.72f, 0.50f, 1.0f},
            .pressed  = {0.18f, 0.48f, 0.32f, 1.0f},
            .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
        });
        if (auto* lbl = m_keepScreenBtn->setLabel(*m_ctx.resources, U"開啟", 1.0f, 1.0f, 1.0f, 1.0f)) {
            lbl->setFontSize(36);
            m_keepScreenBtn->markTransformDirty();
        }
    } else {
        m_keepScreenBtn->setColors({
            .normal   = {0.34f, 0.36f, 0.44f, 1.0f},
            .hovered  = {0.44f, 0.46f, 0.54f, 1.0f},
            .pressed  = {0.26f, 0.28f, 0.36f, 1.0f},
            .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
        });
        if (auto* lbl = m_keepScreenBtn->setLabel(*m_ctx.resources, U"關閉", 0.92f, 0.92f, 0.95f, 1.0f)) {
            lbl->setFontSize(36);
            m_keepScreenBtn->markTransformDirty();
        }
    }
}

std::unique_ptr<UIContainer> GomokuSettingsScene::createUI() {
    auto root = std::make_unique<UIContainer>();
    auto alive = m_alive;

    // 滿版深色背景
    auto* bg = root->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 100.0f);
    bg->setSizePercent(100.0f, 100.0f);
    bg->setBackgroundColor(0.10f, 0.11f, 0.15f, 1.0f);
    bg->setBorderWidth(0.0f);

    // 左上角標題
    auto* title = bg->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"遊戲設定", 64);
    title->setPositionPercent(7.0f, 8.0f);
    title->setColor(0.96f, 0.87f, 0.64f, 1.0f);

    // 右上角向左箭頭返回按鈕
    auto* backArrowBtn = bg->emplaceChild<UIButton>(0.0f, 0.0f, 96.0f, 72.0f);
    backArrowBtn->setPositionPercent(86.0f, 6.0f);
    backArrowBtn->setSizePercent(9.0f, 12.0f);
    backArrowBtn->setColors({
        .normal   = {0.28f, 0.31f, 0.40f, 1.0f},
        .hovered  = {0.38f, 0.42f, 0.54f, 1.0f},
        .pressed  = {0.20f, 0.22f, 0.30f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = backArrowBtn->setLabel(*m_ctx.resources, U"←", 0.98f, 0.94f, 0.82f, 1.0f)) {
        lbl->setFontSize(46);
    }
    backArrowBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        if (m_returnTarget == GomokuReturnTarget::Board) {
            m_manager.switchScene<GomokuBoardScene>(m_appCtx, m_savedRules);
        } else {
            m_manager.switchScene<GomokuMenuScene>(m_appCtx);
        }
    });

    // 設定項目面板
    auto* card = bg->emplaceChild<UIPanel>(0.0f, 0.0f, 800.0f, 400.0f);
    card->setPositionPercent(7.0f, 26.0f);
    card->setSizePercent(86.0f, 62.0f);
    card->setBackgroundColor(0.15f, 0.17f, 0.23f, 0.96f);
    card->setBorderColor(0.72f, 0.58f, 0.34f, 0.85f);
    card->setBorderWidth(2.0f);

    // 設定項：遊戲中禁止螢幕暗下
    auto* keepScreenLabel = card->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"遊戲中禁止螢幕暗下", 42);
    keepScreenLabel->setPositionPercent(6.0f, 18.0f);
    keepScreenLabel->setColor(0.94f, 0.95f, 0.98f, 1.0f);

    auto* keepScreenDesc = card->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"開啟後於對弈期間保持螢幕恆亮，避免自動休眠變暗", 28);
    keepScreenDesc->setPositionPercent(6.0f, 36.0f);
    keepScreenDesc->setColor(0.72f, 0.76f, 0.86f, 1.0f);

    m_keepScreenBtn = card->emplaceChild<UIButton>(0.0f, 0.0f, 200.0f, 76.0f);
    m_keepScreenBtn->setPositionPercent(72.0f, 16.0f);
    m_keepScreenBtn->setSizePercent(22.0f, 22.0f);
    m_keepScreenBtn->setOnClick([this, alive]() {
        if (!*alive || !m_appCtx) return;
        m_appCtx->setKeepScreenOn(!m_appCtx->keepScreenOn);
        refreshKeepScreenOnButton();
        if (m_ctx.logger) {
            m_ctx.logger->info(m_appCtx->keepScreenOn
                                   ? "[Gomoku] 已開啟：遊戲中禁止螢幕暗下"
                                   : "[Gomoku] 已關閉：遊戲中禁止螢幕暗下");
        }
    });

    refreshKeepScreenOnButton();
    return root;
}
