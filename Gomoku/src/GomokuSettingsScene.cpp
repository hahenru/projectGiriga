#include <GomokuSettingsScene.h>
#include <GomokuBoardScene.h>
#include <GomokuMenuScene.h>
#include <Core/CoreContext.h>
#include <Core/InputCode.h>
#include <Event/Event.h>
#include <Event/EventBus.h>
#include <Inline/EncodingUtils.h>
#include <Renderer/UIRenderer.h>
#include <Scene/SceneManager.h>
#include <System/FileSystem.h>
#include <UI/UIButton.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace {

    // 純文字可點擊元件（不使用按鈕背景，僅以文字與細底線呈現互動提示）
    class ClickableText final : public UIText {
    public:
        ClickableText(float x, float y, IResourceManager& resources,
                      const std::u32string& text, unsigned int fontSize,
                      std::function<void()> onClick)
            : UIText(x, y, resources, text, fontSize),
              m_onClick(std::move(onClick)) {
            setColor(0.88f, 0.80f, 0.56f, 1.0f);
        }

        void render(UIRenderer& renderer) override {
            if (!m_visible) return;
            UIText::render(renderer);

            const float gx = getGlobalX();
            const float gy = getGlobalY();
            const float w = std::max(getLocalWidth(), static_cast<float>(getFontSize()) * 2.0f);
            const float h = std::max(getLocalHeight(), static_cast<float>(getFontSize()) * 1.15f);
            if (m_hovered) {
                renderer.drawQuad(gx, gy + h + 2.0f, w, 2.0f, 1.0f, 0.94f, 0.72f, 0.95f);
            } else {
                renderer.drawQuad(gx, gy + h + 2.0f, w, 1.5f, 0.88f, 0.80f, 0.56f, 0.60f);
            }
        }

        bool handleMouseMove(double x, double y) override {
            if (!m_visible) return false;
            const bool inside = hitTestExpanded(x, y);
            if (inside != m_hovered) {
                m_hovered = inside;
                if (m_hovered) {
                    setColor(1.0f, 0.94f, 0.72f, 1.0f);
                } else {
                    setColor(0.88f, 0.80f, 0.56f, 1.0f);
                }
            }
            return inside;
        }

        bool handleMouseButton(int button, int action, int /*mods*/, double x, double y) override {
            if (!m_visible) return false;
            if (button != InputCode::MouseLeft) return false;

            const bool inside = hitTestExpanded(x, y);
            if (action == InputCode::ActionPress && inside) {
                m_pressed = true;
                return true;
            }
            if (action == InputCode::ActionRelease) {
                const bool shouldTrigger = m_pressed && inside;
                m_pressed = false;
                if (shouldTrigger && m_onClick) {
                    m_onClick();
                    return true;
                }
            }
            return false;
        }

    private:
        bool hitTestExpanded(double x, double y) const {
            const float gx = getGlobalX();
            const float gy = getGlobalY();
            const float w = std::max(getLocalWidth(), static_cast<float>(getFontSize()) * 2.2f);
            const float h = std::max(getLocalHeight(), static_cast<float>(getFontSize()) * 1.3f);
            const float pad = 12.0f;
            return x >= static_cast<double>(gx - pad) &&
                   x <= static_cast<double>(gx + w + pad) &&
                   y >= static_cast<double>(gy - pad) &&
                   y <= static_cast<double>(gy + h + pad);
        }

        std::function<void()> m_onClick;
        bool m_hovered = false;
        bool m_pressed = false;
    };

    // 滿版文字滾動視窗（支援自動折行、滑鼠滾輪、觸控/滑鼠上下拖曳與 ESC 關閉）
    class CreditsScrollOverlay final : public UIContainer {
    public:
        CreditsScrollOverlay(IResourceManager& resources, EventBus& eventBus)
            : UIContainer(0.0f, 0.0f, 1280.0f, 720.0f),
              m_resources(resources),
              m_eventBus(eventBus) {
            setName("CreditsScrollOverlay");
            setSizePercent(100.0f, 100.0f);
            setVisible(false);

            // 頂部標題
            m_titleText = emplaceChild<UIText>(0.0f, 0.0f, m_resources, U"致謝", 52);
            m_titleText->setPositionPercent(6.0f, 5.0f);
            m_titleText->setColor(0.96f, 0.87f, 0.64f, 1.0f);

            // 右上角關閉按鈕
            m_closeBtn = emplaceChild<UIButton>(0.0f, 0.0f, 110.0f, 64.0f);
            m_closeBtn->setPositionPercent(85.0f, 4.5f);
            m_closeBtn->setSizePercent(10.0f, 9.5f);
            m_closeBtn->setColors({
                .normal   = {0.36f, 0.24f, 0.26f, 1.0f},
                .hovered  = {0.50f, 0.30f, 0.34f, 1.0f},
                .pressed  = {0.26f, 0.16f, 0.18f, 1.0f},
                .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
            });
            if (auto* lbl = m_closeBtn->setLabel(m_resources, U"關閉", 0.98f, 0.94f, 0.90f, 1.0f)) {
                lbl->setFontSize(30);
            }
            m_closeBtn->setOnClick([this]() {
                close();
            });

            // 訂閱滑鼠滾輪與 ESC 鍵
            m_eventBus.subscribe<MouseScrolledEvent>([this](MouseScrolledEvent& e) {
                if (!m_visible) return;
                scrollBy(static_cast<float>(-e.yoffset) * 64.0f);
                e.isHandled = true;
            }, getID());

            m_eventBus.subscribe<KeyPressedEvent>([this](KeyPressedEvent& e) {
                if (!m_visible) return;
                if (e.key == InputCode::KeyEscape) {
                    close();
                    e.isHandled = true;
                }
            }, getID());
        }

        ~CreditsScrollOverlay() override {
            m_eventBus.unsubscribeByOwner(getID());
        }

        void openWithText(const std::u32string& content) {
            m_rawContent = content;
            m_scrollY = 0.0f;
            m_dragging = false;
            m_lastWrappedWidth = -1.0f;
            setVisible(true);
            rebuildLinesIfNeeded();
        }

        void close() {
            m_dragging = false;
            setVisible(false);
        }

        void render(UIRenderer& renderer) override {
            if (!m_visible) return;

            rebuildLinesIfNeeded();

            const float gx = getGlobalX();
            const float gy = getGlobalY();
            const float w = getLocalWidth();
            const float h = getLocalHeight();

            // 1. 滿版深色背景
            renderer.drawQuad(gx, gy, w, h, 0.07f, 0.08f, 0.11f, 0.97f);

            // 2. 滾動框外框與內底色
            float vx = 0.0f, vy = 0.0f, vw = 0.0f, vh = 0.0f;
            getViewportRect(vx, vy, vw, vh);

            const float border = 2.0f;
            renderer.drawQuad(vx - border, vy - border, vw + border * 2.0f, vh + border * 2.0f,
                              0.72f, 0.58f, 0.34f, 0.85f);
            renderer.drawQuad(vx, vy, vw, vh, 0.12f, 0.14f, 0.19f, 0.98f);

            // 3. 標題與關閉按鈕（子節點）
            UIContainer::render(renderer);

            // 4. 滾動內容區（剪裁繪製）
            const float padX = std::max(24.0f, vw * 0.035f);
            const float padY = 24.0f;
            const float lineStep = static_cast<float>(m_fontSize) * 1.55f;

            renderer.pushClipRect(vx + 2.0f, vy + 2.0f, std::max(1.0f, vw - 4.0f), std::max(1.0f, vh - 4.0f));
            for (size_t i = 0; i < m_lineItems.size(); ++i) {
                const float lineY = vy + padY + static_cast<float>(i) * lineStep - m_scrollY;
                if (lineY + lineStep < vy || lineY > vy + vh) continue;
                if (m_lineItems[i]) {
                    m_lineItems[i]->setPosition(vx + padX, lineY);
                    m_lineItems[i]->render(renderer);
                }
            }
            renderer.popClipRect();

            // 5. 右側捲動軸指示條
            const float trackW = 8.0f;
            const float trackX = vx + vw - trackW - 8.0f;
            const float trackY = vy + 10.0f;
            const float trackH = std::max(20.0f, vh - 20.0f);
            renderer.drawQuad(trackX, trackY, trackW, trackH, 0.20f, 0.23f, 0.30f, 0.65f);

            if (m_maxScroll > 0.5f) {
                const float totalH = vh + m_maxScroll;
                const float thumbH = std::clamp(trackH * (vh / totalH), 36.0f, trackH);
                const float ratio = std::clamp(m_scrollY / m_maxScroll, 0.0f, 1.0f);
                const float thumbY = trackY + ratio * (trackH - thumbH);
                renderer.drawQuad(trackX, thumbY, trackW, thumbH, 0.78f, 0.64f, 0.38f, 0.92f);
            } else {
                renderer.drawQuad(trackX, trackY, trackW, trackH, 0.78f, 0.64f, 0.38f, 0.45f);
            }
        }

        bool handleMouseMove(double x, double y) override {
            if (!m_visible) return false;
            if (m_dragging) {
                const double dy = y - m_lastDragY;
                m_lastDragY = y;
                scrollBy(static_cast<float>(-dy));
                return true;
            }
            UIContainer::handleMouseMove(x, y);
            return true; // 滿版覆蓋，阻擋穿透到底層
        }

        bool handleMouseButton(int button, int action, int mods, double x, double y) override {
            if (!m_visible) return false;

            // 先讓關閉按鈕處理
            if (m_closeBtn && m_closeBtn->handleMouseButton(button, action, mods, x, y)) {
                return true;
            }

            if (button == InputCode::MouseLeft) {
                if (action == InputCode::ActionPress) {
                    float vx = 0.0f, vy = 0.0f, vw = 0.0f, vh = 0.0f;
                    getViewportRect(vx, vy, vw, vh);
                    if (x >= vx && x <= vx + vw && y >= vy && y <= vy + vh) {
                        m_dragging = true;
                        m_lastDragY = y;
                    }
                } else if (action == InputCode::ActionRelease) {
                    m_dragging = false;
                }
            }
            return true; // 滿版覆蓋，阻擋穿透到底層
        }

    private:
        void getViewportRect(float& vx, float& vy, float& vw, float& vh) const {
            const float gx = getGlobalX();
            const float gy = getGlobalY();
            const float w = getLocalWidth();
            const float h = getLocalHeight();
            vx = gx + w * 0.05f;
            vy = gy + h * 0.16f;
            vw = std::max(120.0f, w * 0.90f);
            vh = std::max(120.0f, h * 0.79f);
        }

        void scrollBy(float delta) {
            m_scrollY = std::clamp(m_scrollY + delta, 0.0f, m_maxScroll);
        }

        void rebuildLinesIfNeeded() {
            float vx = 0.0f, vy = 0.0f, vw = 0.0f, vh = 0.0f;
            getViewportRect(vx, vy, vw, vh);
            if (vw <= 1.0f || vh <= 1.0f) return;

            const float padX = std::max(24.0f, vw * 0.035f);
            const float availWidth = std::max(120.0f, vw - padX * 2.0f - 24.0f);
            if (std::abs(availWidth - m_lastWrappedWidth) < 2.0f && !m_lineItems.empty()) {
                updateMaxScroll(vh);
                return;
            }

            m_lastWrappedWidth = availWidth;
            m_lineItems.clear();

            const float halfWidth = static_cast<float>(m_fontSize) * 0.56f;
            const float fullWidth = static_cast<float>(m_fontSize) * 1.04f;

            std::vector<std::u32string> wrapped;
            std::u32string current;
            float currentW = 0.0f;

            for (char32_t ch : m_rawContent) {
                if (ch == U'\r') continue;
                if (ch == U'\n') {
                    wrapped.push_back(std::move(current));
                    current.clear();
                    currentW = 0.0f;
                    continue;
                }
                const float cw = (ch < 0x80) ? halfWidth : fullWidth;
                if (!current.empty() && currentW + cw > availWidth) {
                    wrapped.push_back(std::move(current));
                    current.clear();
                    currentW = 0.0f;
                }
                current.push_back(ch);
                currentW += cw;
            }
            if (!current.empty() || wrapped.empty()) {
                wrapped.push_back(std::move(current));
            }

            m_lineItems.reserve(wrapped.size());
            for (const auto& line : wrapped) {
                if (line.empty()) {
                    m_lineItems.push_back(nullptr); // 保留空行間距
                } else {
                    auto item = std::make_unique<UIText>(0.0f, 0.0f, m_resources, line, m_fontSize);
                    item->setAutoShrink(false);
                    item->setColor(0.92f, 0.93f, 0.96f, 1.0f);
                    m_lineItems.push_back(std::move(item));
                }
            }

            updateMaxScroll(vh);
        }

        void updateMaxScroll(float vh) {
            const float lineStep = static_cast<float>(m_fontSize) * 1.55f;
            const float contentH = 48.0f + static_cast<float>(m_lineItems.size()) * lineStep;
            m_maxScroll = std::max(0.0f, contentH - vh);
            m_scrollY = std::clamp(m_scrollY, 0.0f, m_maxScroll);
        }

        IResourceManager& m_resources;
        EventBus& m_eventBus;
        UIText* m_titleText = nullptr;
        UIButton* m_closeBtn = nullptr;

        unsigned int m_fontSize = 30;
        std::u32string m_rawContent;
        std::vector<std::unique_ptr<UIText>> m_lineItems;
        float m_lastWrappedWidth = -1.0f;
        float m_scrollY = 0.0f;
        float m_maxScroll = 0.0f;
        bool m_dragging = false;
        double m_lastDragY = 0.0;
    };

} // namespace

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

std::u32string GomokuSettingsScene::loadCreditsContent() const {
    std::vector<uint8_t> bytes;
    if (m_ctx.fileSystem && m_ctx.fileSystem->readBinary("assets/infomation.txt", bytes) && !bytes.empty()) {
        size_t offset = 0;
        // 略過 UTF-8 BOM
        if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
            offset = 3;
        }
        std::string utf8(reinterpret_cast<const char*>(bytes.data() + offset), bytes.size() - offset);
        return EncodingUtils::utf8ToUtf32(utf8);
    }
    return U"無法讀取 assets/infomation.txt";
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

    // 設定項目面板（外框）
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

    // 滿版文字滾動框（掛載於 root 最上層）
    auto* creditsOverlay = root->emplaceChild<CreditsScrollOverlay>(*m_ctx.resources, *m_ctx.eventBus);

    // 外框左下角的可點擊純文字「致謝」（不使用按鈕）
    auto* creditsLink = card->emplaceChild<ClickableText>(
        0.0f, 0.0f, *m_ctx.resources, U"致謝", 32,
        [this, alive, creditsOverlay]() {
            if (!*alive || !creditsOverlay) return;
            creditsOverlay->openWithText(loadCreditsContent());
        }
    );
    creditsLink->setPositionPercent(4.0f, 84.0f);

    refreshKeepScreenOnButton();
    return root;
}
