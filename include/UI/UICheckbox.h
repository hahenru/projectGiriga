#ifndef GIRIGARA_UI_UI_CHECKBOX_H
#define GIRIGARA_UI_UI_CHECKBOX_H

#include <UI/UIToggleBase.h>
#include <Resource/IResourceManager.h>

#include <string>

struct CheckboxColors {
    ToggleColorRGBA uncheckedBg       = { 0.16f, 0.18f, 0.21f, 1.0f };
    ToggleColorRGBA uncheckedHoverBg  = { 0.22f, 0.25f, 0.29f, 1.0f };
    ToggleColorRGBA checkedBg         = { 43.0f / 255.0f, 217.0f / 255.0f, 78.0f / 255.0f, 1.0f }; // #2bd94e
    ToggleColorRGBA checkedHoverBg    = { 58.0f / 255.0f, 232.0f / 255.0f, 94.0f / 255.0f, 1.0f };
    ToggleColorRGBA disabledUnchecked = { 0.20f, 0.20f, 0.22f, 0.55f };
    ToggleColorRGBA disabledChecked   = { 43.0f / 255.0f, 217.0f / 255.0f, 78.0f / 255.0f, 0.45f };
    ToggleColorRGBA borderNormal      = { 0.52f, 0.56f, 0.62f, 1.0f };
    ToggleColorRGBA borderDisabled    = { 0.35f, 0.37f, 0.40f, 0.55f };
    ToggleColorRGBA checkmarkColor    = { 1.0f,  1.0f,  1.0f,  1.0f };
    ToggleColorRGBA checkmarkDisabled = { 0.90f, 0.90f, 0.90f, 0.70f };
};

class UIRenderer;
class UIText;

class UICheckbox : public UIToggleBase {
public:
    UICheckbox(float x, float y, float size = 24.0f);
    UICheckbox(float x, float y, float width, float height);
    ~UICheckbox() override = default;

    void setColors(const CheckboxColors& colors) { m_colors = colors; }
    const CheckboxColors& getColors() const { return m_colors; }

    void setCornerRadius(float radius) { m_cornerRadius = radius; }
    void setBorderWidth(float width) { m_borderWidth = width; }
    void setBoxSize(float size) { m_boxSize = size; updateLabelPosition(); }

    // 選填：於勾選方塊右側附加標籤文字
    UIText* setLabel(IResourceManager& resources, const std::u32string& text,
                     float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f,
                     std::string fontName = "default");
    UIText* getLabel() const { return m_label; }

    void setSize(float width, float height) override;
    void update(float dt) override;
    void render(UIRenderer& renderer) override;

private:
    void updateLabelPosition();

    CheckboxColors m_colors;
    float m_cornerRadius = 3.0f;
    float m_borderWidth  = 2.0f;
    float m_boxSize      = 0.0f; // 0 代表自動取 getLocalHeight()
    float m_labelGap     = 8.0f;

    UIText* m_label = nullptr;
};

#endif // GIRIGARA_UI_UI_CHECKBOX_H
