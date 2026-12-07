# UIPanel 規格說明

- **標頭檔**：`include/UI/UIPanel.h`
- **實作檔**：`src/UI/UIPanel.cpp`
- **繼承**：`UIContainer`

## 定位與職責
具備實心／半透明背景色、外框線與內距（Padding）的標準矩形面板容器，常作為選單底板、側邊欄、卡片或自訂頁面容器。

## 核心介面
- **外觀設定**：
  - `setBackgroundColor(r, g, b, a)` / `setBackgroundColor(ColorRGBA)`（預設深灰半透明 `{0.10, 0.10, 0.14, 0.85}`）
  - `setBorderColor(r, g, b, a)` / `setBorderColor(ColorRGBA)`（預設 `{0.35, 0.35, 0.40, 1.00}`）
  - `setBorderWidth(float)`（預設 `1.0f`）
- **內距與內容區**：
  - `setPadding(top, right, bottom, left)` / `setPadding(all)`
  - `getContentWidth()` / `getContentHeight()`：扣除內距後的可用排版寬高。
- **覆寫**：`render(UIRenderer&)`、`handleMouseButton(...)`（非穿透模式下攔截落在面板範圍內的點擊）。
