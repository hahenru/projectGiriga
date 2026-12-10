#include <GomokuMenuScene.h>
#include <GomokuBoardScene.h>
#include <GomokuLanLobbyScene.h>
#include <GomokuSettingsScene.h>
#include <Core/CoreContext.h>
#include <Inline/EncodingUtils.h>
#include <Scene/SceneManager.h>
#include <System/FileSystem.h>
#include <UI/UIButton.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>
#include <cstdint>
#include <string>
#include <vector>

GomokuMenuScene::GomokuMenuScene(CoreContext& ctx,
                                 SceneManager& manager,
                                 std::shared_ptr<GomokuAppContext> appCtx)
    : Scene(ctx, manager),
      m_alive(std::make_shared<bool>(true)),
      m_appCtx(appCtx ? std::move(appCtx) : std::make_shared<GomokuAppContext>()) {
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
    auto alive = m_alive;

    // 滿版深色背景（無紋理，外框金邊點綴）
    auto* bg = root->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 100.0f);
    bg->setSizePercent(100.0f, 100.0f);
    bg->setBackgroundColor(0.11f, 0.12f, 0.16f, 1.0f);
    bg->setBorderColor(0.76f, 0.62f, 0.36f, 0.75f);
    bg->setBorderWidth(4.0f);

    // 標題與副標題（文字放大一倍：42 -> 84，20 -> 40）
    auto* title = bg->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"五子棋  GOMOKU", 84);
    title->setPositionPercent(6.0f, 12.0f);
    title->setColor(0.96f, 0.87f, 0.64f, 1.0f);

    auto* subtitle = bg->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"本地雙人對弈（無 AI・純勝負判定）", 40);
    subtitle->setPositionPercent(6.0f, 32.0f);
    subtitle->setColor(0.76f, 0.80f, 0.88f, 1.0f);

    // 裝飾橫線
    auto* accentLine = bg->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 4.0f);
    accentLine->setPositionPercent(6.0f, 44.0f);
    accentLine->setSizePercent(42.0f, 0.6f);
    accentLine->setBackgroundColor(0.76f, 0.62f, 0.36f, 0.65f);
    accentLine->setBorderWidth(0.0f);

    // 按鈕區域：置於畫面右下角，寬度 1.3 倍（34.5%）、高度 1.5 倍（13.5%）
    // 1. 開始雙人對弈
    auto* startBtn = bg->emplaceChild<UIButton>(0.0f, 0.0f, 312.0f, 84.0f);
    startBtn->setPositionPercent(60.0f, 34.0f);
    startBtn->setSizePercent(34.5f, 13.5f);
    startBtn->setColors({
        .normal   = {0.72f, 0.54f, 0.26f, 1.0f},
        .hovered  = {0.82f, 0.64f, 0.34f, 1.0f},
        .pressed  = {0.58f, 0.42f, 0.18f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = startBtn->setLabel(*m_ctx.resources, U"開始雙人對弈", 1.0f, 1.0f, 1.0f, 1.0f)) {
        lbl->setFontSize(40);
    }
    startBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_manager.switchScene<GomokuBoardScene>(m_appCtx);
    });

    // 2. 區域網路對戰（置於「開始雙人對弈」與「設定」之間）
    auto* lanBtn = bg->emplaceChild<UIButton>(0.0f, 0.0f, 312.0f, 84.0f);
    lanBtn->setPositionPercent(60.0f, 50.0f);
    lanBtn->setSizePercent(34.5f, 13.5f);
    lanBtn->setColors({
        .normal   = {0.22f, 0.52f, 0.64f, 1.0f},
        .hovered  = {0.30f, 0.62f, 0.76f, 1.0f},
        .pressed  = {0.16f, 0.40f, 0.50f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = lanBtn->setLabel(*m_ctx.resources, U"區域網路對戰", 1.0f, 1.0f, 1.0f, 1.0f)) {
        lbl->setFontSize(40);
    }
    lanBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_manager.switchScene<GomokuLanLobbyScene>(m_appCtx);
    });

    // 3. 設定按鈕
    auto* settingsBtn = bg->emplaceChild<UIButton>(0.0f, 0.0f, 312.0f, 84.0f);
    settingsBtn->setPositionPercent(60.0f, 66.0f);
    settingsBtn->setSizePercent(34.5f, 13.5f);
    settingsBtn->setColors({
        .normal   = {0.28f, 0.34f, 0.46f, 1.0f},
        .hovered  = {0.36f, 0.44f, 0.58f, 1.0f},
        .pressed  = {0.20f, 0.25f, 0.34f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = settingsBtn->setLabel(*m_ctx.resources, U"設定", 0.96f, 0.96f, 0.98f, 1.0f)) {
        lbl->setFontSize(40);
    }
    settingsBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        m_manager.pushScene<GomokuSettingsScene>(
            SceneStackRetention::SuspendInMemory, false,
            m_appCtx, GomokuReturnTarget::Menu
        );
    });

    // 4. 離開遊戲
    auto* exitBtn = bg->emplaceChild<UIButton>(0.0f, 0.0f, 312.0f, 84.0f);
    exitBtn->setPositionPercent(60.0f, 82.0f);
    exitBtn->setSizePercent(34.5f, 13.5f);
    exitBtn->setColors({
        .normal   = {0.36f, 0.22f, 0.24f, 1.0f},
        .hovered  = {0.48f, 0.28f, 0.30f, 1.0f},
        .pressed  = {0.28f, 0.16f, 0.18f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* lbl = exitBtn->setLabel(*m_ctx.resources, U"離開遊戲", 0.95f, 0.90f, 0.90f, 1.0f)) {
        lbl->setFontSize(40);
    }
    exitBtn->setOnClick([this, alive]() {
        if (!*alive) return;
        if (m_appCtx && m_appCtx->onExitGame) {
            m_appCtx->onExitGame();
        }
    });

    // 左下角顯示 count.txt 編譯計數
    std::string buildCountText = "0";
    if (m_ctx.fileSystem) {
        std::vector<uint8_t> bytes;
        if (m_ctx.fileSystem->readBinary("assets/count.txt", bytes) ||
            m_ctx.fileSystem->readBinary("count.txt", bytes)) {
            size_t offset = 0;
            if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
                offset = 3;
            }
            std::string raw(reinterpret_cast<const char*>(bytes.data() + offset), bytes.size() - offset);
            const size_t first = raw.find_first_not_of(" \t\r\n");
            const size_t last = raw.find_last_not_of(" \t\r\n");
            if (first != std::string::npos && last != std::string::npos) {
                buildCountText = raw.substr(first, last - first + 1);
            }
        }
    }
    auto* buildCountLabel = bg->emplaceChild<UIText>(
        0.0f, 0.0f, *m_ctx.resources,
        EncodingUtils::utf8ToUtf32("Build #" + buildCountText), 26
    );
    buildCountLabel->setPositionPercent(3.0f, 92.0f);
    buildCountLabel->setColor(0.68f, 0.72f, 0.80f, 0.85f);

    return root;
}
