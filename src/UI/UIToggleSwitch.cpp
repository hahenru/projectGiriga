#include <UI/UIToggleSwitch.h>
#include <Renderer/UIRenderer.h>

#include <algorithm>

UIToggleSwitch::UIToggleSwitch(float x, float y, float width, float height)
    : UIToggleBase(x, y, width, height) {}

void UIToggleSwitch::onCheckedChanged(bool checked, bool immediate) {
    if (immediate || m_animationSpeed <= 0.0f) {
        m_knobProgress = checked ? 1.0f : 0.0f;
    }
}

void UIToggleSwitch::update(float dt) {
    UIToggleBase::update(dt);

    const float target = m_checked ? 1.0f : 0.0f;
    if (m_animationSpeed <= 0.0f) {
        m_knobProgress = target;
    } else if (m_knobProgress != target) {
        const float step = m_animationSpeed * dt;
        if (m_knobProgress < target) {
            m_knobProgress = std::min(target, m_knobProgress + step);
        } else {
            m_knobProgress = std::max(target, m_knobProgress - step);
        }
    }
}

void UIToggleSwitch::render(UIRenderer& renderer) {
    if (!isVisible()) return;

    const float gx = getGlobalX();
    const float gy = getGlobalY();
    const float gw = getLocalWidth();
    const float gh = getLocalHeight();
    if (gw <= 0.0f || gh <= 0.0f) return;

    const bool interactive = canUserToggle();

    // 1. 決定平面膠囊底色（開啟時 #2bd94e）
    const float* trackColor = nullptr;
    if (!interactive) {
        trackColor = m_checked ? m_colors.disabledOnTrack.data() : m_colors.disabledOffTrack.data();
    } else if (m_checked) {
        trackColor = m_isHovered ? m_colors.onTrackHover.data() : m_colors.onTrack.data();
    } else {
        trackColor = m_isHovered ? m_colors.offTrackHover.data() : m_colors.offTrack.data();
    }

    // 2. 繪製平面膠囊（圓角半徑 = 高度一半，無陰影無立體感）
    const float capsuleRadius = gh * 0.5f;
    renderer.drawRoundedQuad(gx, gy, gw, gh, capsuleRadius, trackColor);

    // 3. 繪製中間的小白色圓球（垂直置中，隨狀態左右平順滑動）
    const float pad = std::max(2.0f, gh * m_knobPaddingRatio);
    const float knobDiameter = std::max(2.0f, gh - pad * 2.0f);
    const float minKnobX = gx + pad;
    const float maxKnobX = std::max(minKnobX, gx + gw - pad - knobDiameter);
    const float knobX = minKnobX + (maxKnobX - minKnobX) * m_knobProgress;
    const float knobY = gy + (gh - knobDiameter) * 0.5f;

    const float* knobColor = interactive ? m_colors.knobColor.data() : m_colors.knobDisabledColor.data();
    renderer.drawRoundedQuad(knobX, knobY, knobDiameter, knobDiameter, knobDiameter * 0.5f, knobColor);

    // 4. 繪製子節點（若有）
    UIContainer::render(renderer);
}
