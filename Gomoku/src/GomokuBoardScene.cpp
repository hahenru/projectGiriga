#include <GomokuBoardScene.h>
#include <GomokuBoardView.h>
#include <GomokuMenuScene.h>
#include <GomokuSettingsScene.h>
#include <Core/CoreContext.h>
#include <Renderer/UIRenderer.h>
#include <Scene/SceneManager.h>
#include <UI/UIButton.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>
#include <algorithm>

namespace {
    // 無紋理程序化小齒輪按鈕（字型不含 U+2699，改以 drawQuad 繪製清晰齒輪圖示）
    class GomokuGearButton final : public UIButton {
    public:
        GomokuGearButton(float x, float y, float w, float h)
            : UIButton(x, y, w, h) {}

        void render(UIRenderer& renderer) override {
            if (!isVisible()) return;
            UIButton::render(renderer);

            const float gx = getGlobalX();
            const float gy = getGlobalY();
            const float w = getLocalWidth();
            const float h = getLocalHeight();
            const float cx = gx + w * 0.5f;
            const float cy = gy + h * 0.5f;
            const float s = std::min(w, h) * 0.58f;

            const float r = 0.94f, g = 0.89f, b = 0.74f, a = 1.0f;

            // 上下左右 4 個齒
            const float toothLong = s * 0.96f;
            const float toothThick = s * 0.24f;
            renderer.drawQuad(cx - toothThick * 0.5f, cy - toothLong * 0.5f, toothThick, toothLong, r, g, b, a);
            renderer.drawQuad(cx - toothLong * 0.5f, cy - toothThick * 0.5f, toothLong, toothThick, r, g, b, a);

            // 四個斜角齒（小方塊近似 8 齒外輪廓）
            const float diagOffset = s * 0.28f;
            const float diagSize = s * 0.24f;
            renderer.drawQuad(cx - diagOffset - diagSize * 0.5f, cy - diagOffset - diagSize * 0.5f, diagSize, diagSize, r, g, b, a);
            renderer.drawQuad(cx + diagOffset - diagSize * 0.5f, cy - diagOffset - diagSize * 0.5f, diagSize, diagSize, r, g, b, a);
            renderer.drawQuad(cx - diagOffset - diagSize * 0.5f, cy + diagOffset - diagSize * 0.5f, diagSize, diagSize, r, g, b, a);
            renderer.drawQuad(cx + diagOffset - diagSize * 0.5f, cy + diagOffset - diagSize * 0.5f, diagSize, diagSize, r, g, b, a);

            // 齒輪本體與中央孔洞
            const float body = s * 0.64f;
            renderer.drawQuad(cx - body * 0.5f, cy - body * 0.5f, body, body, r, g, b, a);

            const float hole = s * 0.28f;
            renderer.drawQuad(cx - hole * 0.5f, cy - hole * 0.5f, hole, hole, 0.20f, 0.23f, 0.30f, 1.0f);
        }
    };
}

GomokuBoardScene::GomokuBoardScene(CoreContext& ctx,
                                   SceneManager& manager,
                                   std::shared_ptr<GomokuAppContext> appCtx,
                                   std::shared_ptr<GomokuRules> existingRules)
    : Scene(ctx, manager),
      m_rules(existingRules ? std::move(existingRules) : std::make_shared<GomokuRules>()),
      m_shouldResetOnEnter(existingRules == nullptr),
      m_alive(std::make_shared<bool>(true)),
      m_appCtx(appCtx ? std::move(appCtx) : std::make_shared<GomokuAppContext>()) {
    setName("GomokuBoardScene");
}

void GomokuBoardScene::onEnter() {
    *m_alive = true;
    if (m_shouldResetOnEnter) {
        m_rules->reset();
    }
    if (m_ctx.logger) {
        m_ctx.logger->info("[Gomoku] 進入五子棋本地雙人對弈（15x15）");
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
    auto alive = m_alive;

    // 背景底板
    auto* bg = root->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 100.0f);
    bg->setSizePercent(100.0f, 100.0f);
    bg->setBackgroundColor(0.10f, 0.11f, 0.14f, 1.0f);
    bg->setBorderWidth(0.0f);

    // 左側：15x15 五子棋棋盤
    auto* boardView = bg->emplaceChild<GomokuBoardView>(0.0f, 0.0f, 640.0f, m_rules);
    boardView->setPositionPercent(4.0f, 6.0f);
    boardView->setSizePercent(55.0f, 88.0f);
    boardView->setOnCellClick([this, alive](int row, int col) {
        if (!*alive) return;
        if (m_rules->placeStone(row, col)) {
            refreshStatusText();
        }
    });

    // 右側：資訊與操作側邊欄
    auto* sidePanel = bg->emplaceChild<UIPanel>(0.0f, 0.0f, 320.0f, 640.0f);
    sidePanel->setPositionPercent(61.0f, 6.0f);
    sidePanel->setSizePercent(35.0f, 88.0f);
    sidePanel->setBackgroundColor(0.15f, 0.17f, 0.22f, 0.96f);
    sidePanel->setBorderColor(0.72f, 0.58f, 0.34f, 0.85f);
    sidePanel->setBorderWidth(2.0f);

    // 小齒輪設定按鈕（側邊欄右上角，進入設定並保留目前棋局）
    auto* gearBtn = sidePanel->emplaceChild<GomokuGearButton>(0.0f, 0.0f, 64.0f, 64.0f);
    gearBtn->setPositionPercent(82.0f, 3.5f);
    gearBtn->setSizePercent(14.0f, 10.5f);
    gearBtn->setColors({
        .normal   = {0.24f, 0.27f, 0.35f, 1.0f},
        .hovered  = {0.34f, 0.38f, 0.48f, 1.0f},
        .pressed  = {0.18f, 0.20f, 0.28f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    gearBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_manager.pushScene<GomokuSettingsScene>(
            SceneStackRetention::SuspendInMemory, false,
            m_appCtx, GomokuReturnTarget::Board, m_rules
        );
    });

    // 第一行標題加大兩級字（40 -> 60），底下兩排加大一級（28 -> 36，24 -> 32）
    auto* heading = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"五子棋對弈", 60);
    heading->setPositionPercent(7.0f, 4.5f);
    heading->setColor(0.96f, 0.86f, 0.62f, 1.0f);

    m_statusText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"目前回合：黑子落子", 36);
    m_statusText->setPositionPercent(7.0f, 19.0f);

    m_moveCountText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"手數：0", 32);
    m_moveCountText->setPositionPercent(7.0f, 30.0f);
    m_moveCountText->setColor(0.78f, 0.82f, 0.90f, 1.0f);

    // 1. 悔棋按鈕（防誤按）
    auto* undoBtn = sidePanel->emplaceChild<UIButton>(0.0f, 0.0f, 220.0f, 60.0f);
    undoBtn->setPositionPercent(8.0f, 45.0f);
    undoBtn->setSizePercent(84.0f, 12.5f);
    undoBtn->setColors({
        .normal   = {0.66f, 0.48f, 0.22f, 1.0f},
        .hovered  = {0.78f, 0.58f, 0.28f, 1.0f},
        .pressed  = {0.52f, 0.36f, 0.16f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = undoBtn->setLabel(*m_ctx.resources, U"悔棋", 1.0f, 1.0f, 1.0f, 1.0f)) {
        lbl->setFontSize(34);
    }
    undoBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        if (m_rules->undo()) {
            refreshStatusText();
        }
    });

    // 2. 重新開局按鈕
    auto* restartBtn = sidePanel->emplaceChild<UIButton>(0.0f, 0.0f, 220.0f, 60.0f);
    restartBtn->setPositionPercent(8.0f, 61.5f);
    restartBtn->setSizePercent(84.0f, 12.5f);
    restartBtn->setColors({
        .normal   = {0.26f, 0.56f, 0.42f, 1.0f},
        .hovered  = {0.32f, 0.66f, 0.50f, 1.0f},
        .pressed  = {0.20f, 0.44f, 0.32f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = restartBtn->setLabel(*m_ctx.resources, U"重新開局", 1.0f, 1.0f, 1.0f, 1.0f)) {
        lbl->setFontSize(34);
    }
    restartBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_rules->reset();
        refreshStatusText();
    });

    // 3. 返回主選單按鈕
    auto* backBtn = sidePanel->emplaceChild<UIButton>(0.0f, 0.0f, 220.0f, 60.0f);
    backBtn->setPositionPercent(8.0f, 78.0f);
    backBtn->setSizePercent(84.0f, 12.5f);
    backBtn->setColors({
        .normal   = {0.38f, 0.40f, 0.48f, 1.0f},
        .hovered  = {0.48f, 0.50f, 0.58f, 1.0f},
        .pressed  = {0.28f, 0.30f, 0.38f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = backBtn->setLabel(*m_ctx.resources, U"返回主選單", 1.0f, 1.0f, 1.0f, 1.0f)) {
        lbl->setFontSize(34);
    }
    backBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_manager.switchScene<GomokuMenuScene>(m_appCtx);
    });

    refreshStatusText();
    return root;
}
