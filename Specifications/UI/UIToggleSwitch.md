# UIToggleSwitch 規格說明

- **標頭檔**：`include/UI/UIToggleSwitch.h`
- **實作檔**：`src/UI/UIToggleSwitch.cpp`
- **繼承**：`UIToggleBase` → `UIContainer`

## 定位與職責
膠囊型、純平面、無立體感開關控制項。開啟時膠囊內部為 `#2bd94e`，中間配置一顆垂直置中、純白色的平面小圓球，切換狀態時左右平滑滑動；互動狀態與互斥／連動能力與 `UICheckbox` 完全一致。

## 核心介面
- **建構**：`UIToggleSwitch(x, y, width = 52.0f, height = 28.0f)`
- **外觀與動畫設定**：
  - `setColors(const ToggleSwitchColors&)`：
    - 開啟膠囊色預設 `#2bd94e`（`{43/255, 217/255, 78/255, 1.0}`）
    - 關閉膠囊色預設中性灰（`{0.44, 0.47, 0.51, 1.0}`）
    - 圓球預設純白（`{1.0, 1.0, 1.0, 1.0}`），不可互動時呈現柔和半透明
  - `setKnobPaddingRatio(float ratio)`（預設 `0.14f`）
  - `setAnimationSpeed(float speed)`（預設 `14.0f`；設為 `0` 則瞬間切換不播滑動動畫）
- **狀態與關聯**：完整繼承自 [UIToggleBase](./UIToggleBase.md)，可直接與其他 `UIToggleSwitch` 或 `UICheckbox` 進行互斥、連動與半連動。

## 渲染細節
- 使用 `UIRenderer::drawRoundedQuad`（`radius = height * 0.5f`）繪製反鋸齒平面膠囊與圓球，無陰影與立體漸層。
