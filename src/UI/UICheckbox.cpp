#include <UI/UICheckbox.h>
#include <UI/UIText.h>
#include <Renderer/UIRenderer.h>

#include <algorithm>

UICheckbox::UICheckbox(float x, float y, float size)
    : UIToggleBase(x, y, size, size) {}

UICheckbox::UICheckbox(float x, float y, float width, float height)
    : UIToggleBase(x, y, width, height) {}

UIText* UICheckbox::setLabel(IResourceManager& resources, const std::u32string& text,
                             float r, float g, float b, float a,
                             std::string fontName) {
    if (!m_label) {
        m_label = emplaceChild<UIText>(0.0f, 0.0f, resources, text, 0, std::move(fontName));
    } else {
        m_label->setText(text);
    }
    m_label->setColor(r, g, b, a);
    updateLabelPosition();
    return m_label;
}

void UICheckbox::setSize(float width, float height) {
    UIToggleBase::setSize(width, height);
    updateLabelPosition();
}

void UICheckbox::updateLabelPosition() {
    if (!m_label) return;

    const float curH = getLocalHeight();
    const float box = (m_boxSize > 0.0f) ? m_boxSize : std::min(getLocalWidth(), curH);
    const float lblH = m_label->getLocalHeight();
    m_label->setPosition(box + m_labelGap, (curH - lblH) * 0.5f);
}

void UICheckbox::update(float dt) {
    UIToggleBase::update(dt);
    if (m_label && isTransformDirty()) {
        updateLabelPosition();
    }
}

void UICheckbox::render(UIRenderer& renderer) {
    if (!isVisible()) return;

    const float gx = getGlobalX();
    const float gy = getGlobalY();
    const float gw = getLocalWidth();
    const float gh = getLocalHeight();

    const float box = (m_boxSize > 0.0f) ? m_boxSize : std::min(gw, gh);
    const float boxY = gy + (gh - box) * 0.5f;

    const bool interactive = canUserToggle();

    // 1. 決定外框與背景色
    const float* borderColor = interactive ? m_colors.borderNormal.data() : m_colors.borderDisabled.data();
    const float* fillColor = nullptr;

    if (!interactive) {
        fillColor = m_checked ? m_colors.disabledChecked.data() : m_colors.disabledUnchecked.data();
    } else if (m_checked) {
        fillColor = m_isHovered ? m_colors.checkedHoverBg.data() : m_colors.checkedBg.data();
        borderColor = fillColor;
    } else {
        fillColor = m_isHovered ? m_colors.uncheckedHoverBg.data() : m_colors.uncheckedBg.data();
    }

    // 2. 繪製外框與內底（平面無立體感）
    renderer.drawRoundedQuad(gx, boxY, box, box, m_cornerRadius, borderColor);
    const float bw = std::min(m_borderWidth, box * 0.25f);
    if (box > bw * 2.0f) {
        const float innerR = std::max(0.0f, m_cornerRadius - bw * 0.5f);
        renderer.drawRoundedQuad(gx + bw, boxY + bw, box - bw * 2.0f, box - bw * 2.0f, innerR, fillColor);
    }

    // 3. 若已勾選，繪製平面抗鋸齒打勾符號
    if (m_checked) {
        const float stroke = std::max(2.0f, box * 0.12f);
        const float* checkColor = interactive ? m_colors.checkmarkColor.data() : m_colors.checkmarkDisabled.data();
        renderer.drawCheckmark(gx, boxY, box, box, stroke, checkColor);
    }

    // 4. 繪製子節點（例如文字標籤）
    UIContainer::render(renderer);
}
