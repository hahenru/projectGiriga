# UIText 規格說明

- **標頭檔**：`include/UI/UIText.h`
- **實作檔**：`src/UI/UIText.cpp`
- **繼承**：`UIElement`

## 定位與職責
以 FreeType 動態烘焙 UTF-32 文字為單通道（`R8`）CPU 點陣（`TextTexture`），交由 `UIRenderer::drawText` 依 `revision` 自動懶上傳至 GPU 渲染的文字元件。

## 核心介面
- **建構**：`UIText(x, y, IResourceManager&, const std::u32string& text, unsigned int fontSize = 0, std::string fontName = "default")`（`fontSize == 0` 使用字型預設大小）。
- **內容與字型**：
  - `setText(const std::u32string&)` / `getText()`
  - `setFontSize(unsigned int)` / `getFontSize()`
  - `setFontName(const std::string&)`：動態切換字型資源。
  - `setColor(r, g, b, a)`（預設純白）
  - `setAutoShrink(bool)`：預設 `true`，文字超出父容器寬度時自動等比縮小避免破版。

## 設計細節
- 文字本身不攔截滑鼠事件（`handleMouseMove` / `handleMouseButton` 皆不吞噬點擊）。
- 變更文字或字號時透過 `rebake()` 與 `updateMetrics()` 重新計算像素尺寸。
