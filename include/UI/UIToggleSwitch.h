#ifndef GIRIGARA_UI_UI_TOGGLE_SWITCH_H
#define GIRIGARA_UI_UI_TOGGLE_SWITCH_H

#include <UI/UIToggleBase.h>

struct ToggleSwitchColors {
    // 開啟時膠囊內部預設色：#2bd94e
    ToggleColorRGBA onTrack           = { 43.0f / 255.0f, 217.0f / 255.0f, 78.0f / 255.0f, 1.0f };
    ToggleColorRGBA onTrackHover      = { 55.0f / 255.0f, 228.0f / 255.0f, 90.0f / 255.0f, 1.0f };
    ToggleColorRGBA offTrack          = { 0.44f, 0.47f, 0.51f, 1.0f };
    ToggleColorRGBA offTrackHover     = { 0.50f, 0.53f, 0.58f, 1.0f };
    ToggleColorRGBA disabledOnTrack   = { 43.0f / 255.0f, 217.0f / 255.0f, 78.0f / 255.0f, 0.45f };
    ToggleColorRGBA disabledOffTrack  = { 0.32f, 0.34f, 0.37f, 0.45f };
    // 中間小白色圓球（純白平面無立體感）
    ToggleColorRGBA knobColor         = { 1.0f, 1.0f, 1.0f, 1.0f };
    ToggleColorRGBA knobDisabledColor = { 0.92f, 0.92f, 0.92f, 0.72f };
};

// 平面無立體感膠囊型開關：內含小白色圓球，開啟色預設 #2bd94e，狀態與互斥/連動邏輯與 UICheckbox 完全相同
class UIToggleSwitch : public UIToggleBase {
public:
    UIToggleSwitch(float x, float y, float width = 52.0f, float height = 28.0f);
    ~UIToggleSwitch() override = default;

    void setColors(const ToggleSwitchColors& colors) { m_colors = colors; }
    const ToggleSwitchColors& getColors() const { return m_colors; }

    // 圓球與膠囊邊緣的內距比例（預設 0.14f，使圓球居中且保持平面簡潔感）
    void setKnobPaddingRatio(float ratio) { m_knobPaddingRatio = ratio; }
    void setAnimationSpeed(float speed) { m_animationSpeed = speed; }

    void update(float dt) override;
    void render(UIRenderer& renderer) override;

protected:
    void onCheckedChanged(bool checked, bool immediate) override;

private:
    ToggleSwitchColors m_colors;
    float m_knobProgress     = 0.0f;  // 0.0f = 關閉(左), 1.0f = 開啟(右)
    float m_knobPaddingRatio = 0.14f;
    float m_animationSpeed   = 14.0f; // 每秒插值速率（0 代表瞬間切換）
};

#endif // GIRIGARA_UI_UI_TOGGLE_SWITCH_H
