# UICheckbox 規格說明

- **標頭檔**：`include/UI/UICheckbox.h`
- **實作檔**：`src/UI/UICheckbox.cpp`
- **繼承**：`UIToggleBase` → `UIContainer`

## 定位與職責
平面風格勾選方塊控制項，使用 `UIRenderer::drawRoundedQuad` 與 `UIRenderer::drawCheckmark`（純 Vulkan SDF 反鋸齒）繪製外框、內底與打勾符號，支援全部 4 種互動／勾選組合與完整的互斥／連動／半連動關係。

## 核心介面
- **建構**：`UICheckbox(x, y, size = 24.0f)` 或 `UICheckbox(x, y, width, height)`（當包含右側文字標籤時可設較寬的命中區域）。
- **外觀設定**：
  - `setColors(const CheckboxColors&)`（勾選底色預設 `#2bd94e`，並為不可互動的未勾選／已勾選提供獨立降飽和灰階與半透明視覺）
  - `setCornerRadius(float)`（預設 `3.0f`）
  - `setBorderWidth(float)`（預設 `2.0f`）
  - `setBoxSize(float)`（`0` 代表自動取 `min(width, height)`）
- **標籤**：`setLabel(IResourceManager&, const std::u32string&, r, g, b, a, fontName)` / `getLabel()`（自動排版於方塊右側並垂直置中）。
- **狀態與關聯**：完整繼承自 [UIToggleBase](./UIToggleBase.md)。
