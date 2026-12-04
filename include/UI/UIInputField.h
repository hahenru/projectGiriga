#ifndef GIRIGARA_UI_UI_INPUT_FIELD_H
#define GIRIGARA_UI_UI_INPUT_FIELD_H

#include <UI/UIContainer.h>
#include <UI/UIText.h>
#include <Event/EventBus.h>
#include <Renderer/UIRenderer.h>
#include <Resource/IResourceManager.h>
#include <Core/InputCode.h>
#include <Inline/EncodingUtils.h>
#include <string>
#include <functional>
#include <memory>

class UIInputField : public UIContainer {
public:
    using SubmitCallback = std::function<void(const std::string&)>;
    using PlatformInputHandler = std::function<void(
        const std::string& currentText,
        bool numericOnly,
        std::function<void(const std::string&)> onCommit)>;

    static PlatformInputHandler& platformInputHandler() {
        static PlatformInputHandler handler;
        return handler;
    }

    static void setPlatformInputHandler(PlatformInputHandler handler) {
        platformInputHandler() = std::move(handler);
    }

	UIInputField(float x, float y, float width, float height,
				 IResourceManager& resources, EventBus& eventBus, unsigned int fontSize = 18,
				 std::string fontName = "default")
		: UIContainer(x, y, width, height),
		  m_resources(resources),
		  m_fontName(std::move(fontName)),
		  m_eventBus(eventBus),
		  m_fontSize(fontSize) {
		
		m_textLabel = emplaceChild<UIText>(
			6.0f, (height - static_cast<float>(fontSize)) * 0.5f,
			m_resources, U"", fontSize, m_fontName
		);
		
        m_textLabel->setColor(1.0f, 1.0f, 1.0f, 1.0f);

        bindEvents();
    }

    ~UIInputField() override {
        if (m_alive) *m_alive = false;
        m_eventBus.unsubscribeByOwner(getID());
    }

    void setOnSubmit(SubmitCallback callback) { m_onSubmit = std::move(callback); }
    void setClearOnSubmit(bool clearOnSubmit) noexcept { m_clearOnSubmit = clearOnSubmit; }
    void setNumericOnly(bool numericOnly) noexcept { m_numericOnly = numericOnly; }
    void setMaxLength(size_t maxLength) noexcept { m_maxLength = maxLength; }

    void setText(const std::string& text) {
        m_text = text;
        syncTextLabel();
    }

    const std::string& getText() const { return m_text; }

    void setFontSize(unsigned int fontSize) {
        if (m_fontSize == fontSize) return;
        m_fontSize = fontSize;
        if (m_textLabel) {
            m_textLabel->setFontSize(m_fontSize);
            m_textLabel->setPosition(6.0f, (getHeight() - static_cast<float>(m_fontSize)) * 0.5f);
        }
    }

    unsigned int getFontSize() const { return m_fontSize; }

    void setSize(float width, float height) override {
        UIContainer::setSize(width, height);
        if (m_textLabel) {
            m_textLabel->setPosition(6.0f, (height - static_cast<float>(m_fontSize)) * 0.5f);
        }
    }

    void update(float dt) override {
        UIContainer::update(dt);
        if (isFocused()) {
            m_cursorBlinkTime += dt;
            if (m_cursorBlinkTime >= 0.5f) {
                m_cursorVisible = !m_cursorVisible;
                m_cursorBlinkTime = 0.0f;
            }
        } else {
            m_cursorVisible = false;
        }
    }

    void render(UIRenderer& renderer) override {
        if (!isVisible()) return;

        const float w = getLocalWidth();
        const float h = getLocalHeight();

        if (m_textLabel) {
            m_textLabel->setPosition(8.0f, std::max(2.0f, (h - m_textLabel->getLocalHeight()) * 0.5f));
        }

        // 1. 繪製輸入框底色與外框
        const float border = isFocused() ? 2.5f : 1.5f;
        if (isFocused()) {
            renderer.drawQuad(getGlobalX() - border, getGlobalY() - border,
                              w + border * 2.0f, h + border * 2.0f,
                              0.82f, 0.68f, 0.36f, 0.95f);
        } else {
            renderer.drawQuad(getGlobalX() - border, getGlobalY() - border,
                              w + border * 2.0f, h + border * 2.0f,
                              0.45f, 0.48f, 0.56f, 0.85f);
        }
        renderer.drawQuad(getGlobalX(), getGlobalY(), w, h, 0.10f, 0.11f, 0.15f, 0.92f);

        // 2. 透過 UIContainer 繪製 UIText
        UIContainer::render(renderer);

        // 3. 游標渲染
        if (m_cursorVisible) {
            float textWidth = (m_textLabel && m_textLabel->getLocalWidth() > 0.0f) ? m_textLabel->getLocalWidth() : 0.0f;
            float cursorX = getGlobalX() + 8.0f + textWidth + 2.0f;
            float cursorH = std::min(h * 0.72f, static_cast<float>(m_fontSize));
            float cursorY = getGlobalY() + (h - cursorH) * 0.5f;
            renderer.drawQuad(cursorX, cursorY, 2.0f, cursorH, 1.0f, 1.0f, 1.0f, 1.0f);
        }
    }

    bool handleMouseButton(int button, int action, int mods, double x, double y) override {
        (void)mods;
        if (button == InputCode::MouseLeft && action == InputCode::ActionPress) {
            const bool hit = contains(x, y);
            setFocused(hit);
            if (hit && platformInputHandler()) {
                auto alive = m_alive;
                platformInputHandler()(m_text, m_numericOnly, [this, alive](const std::string& committed) {
                    if (!*alive) return;
                    std::string filtered;
                    for (char c : committed) {
                        if (m_numericOnly && (c < '0' || c > '9')) continue;
                        if (m_maxLength > 0 && filtered.size() >= m_maxLength) break;
                        filtered.push_back(c);
                    }
                    setText(filtered);
                });
            }
            return hit;
        }
        return false;
    }

    bool handleMouseMove(double, double) override { return false; }

private:
    void syncTextLabel() {
        if (m_textLabel) {
            m_textLabel->setText(EncodingUtils::utf8ToUtf32(m_text));
        }
    }

	void bindEvents() {
        m_eventBus.subscribePriority<CharInputEvent>([this](CharInputEvent& e) {
            if (!this->isFocused() || !this->isVisible()) return;

            // 阻擋觸發 Console 的快捷鍵字元（` 與 ~）
            if (e.codepoint == '`' || e.codepoint == '~') {
                e.isHandled = true;
                return;
            }

            if (e.codepoint >= 32) {
                if (m_numericOnly && (e.codepoint < '0' || e.codepoint > '9')) {
                    e.isHandled = true;
                    return;
                }
                if (m_maxLength > 0 && m_text.size() >= m_maxLength) {
                    e.isHandled = true;
                    return;
                }
                std::u32string u32str(1, static_cast<char32_t>(e.codepoint));
                // ★ 修正：u32string 轉 string 要用 utf32ToUtf8
                m_text += EncodingUtils::utf32ToUtf8(u32str);
                syncTextLabel();
                e.isHandled = true;
            }
        }, getID());

        m_eventBus.subscribePriority<KeyEvent>([this](KeyEvent& e) {
            if (!this->isFocused() || !this->isVisible()) return;
            if (e.action == InputCode::ActionPress || e.action == InputCode::ActionRepeat) {
                if (e.key == InputCode::KeyBackspace && !m_text.empty()) {
                    auto u32 = EncodingUtils::utf8ToUtf32(m_text);
                    if (!u32.empty()) {
                        u32.pop_back();
                        // ★ 修正：u32string 轉回 string 要用 utf32ToUtf8
                        m_text = EncodingUtils::utf32ToUtf8(u32);
                        syncTextLabel();
                    }
                    e.isHandled = true;
                } else if (e.key == InputCode::KeyEnter) {
                    if (m_onSubmit) {
                        m_onSubmit(m_text);
                    }
                    if (m_clearOnSubmit) {
                        m_text.clear();
                        syncTextLabel();
                    }
                    e.isHandled = true;
                }
            }
        }, getID());
    }

    IResourceManager& m_resources;
	std::string m_fontName;
    EventBus& m_eventBus;
    UIText* m_textLabel{nullptr};
    SubmitCallback m_onSubmit;
    std::string m_text;
    unsigned int m_fontSize;
    float m_cursorBlinkTime = 0.0f;
    bool m_cursorVisible = false;
    bool m_clearOnSubmit = true;
    bool m_numericOnly = false;
    size_t m_maxLength = 0;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

#endif // GIRIGARA_UI_UI_INPUT_FIELD_H
