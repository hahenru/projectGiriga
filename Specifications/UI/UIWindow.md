# UIWindow 規格說明

- **標頭檔**：`include/UI/UIWindow.h`
- **實作檔**：`src/UI/UIWindow.cpp`
- **繼承**：`UIElement`（內含獨立 `UIContainer m_container`）

## 定位與職責
可拖曳浮動視窗元件，內建標題列（預設高度 `35.0f`）、標題文字（`UIText`）、右上角關閉按鈕（`UIButton`）與內容區域容器，支援點擊置頂（`canBringToFront() == true`）、ESC 關閉與視窗縮放時的螢幕邊界防跑版約束。

## 核心介面
- **建構**：支援直接傳入標題 `std::u32string`（由資源管理器建構 `UIText`），或傳入外部建立的 `std::unique_ptr<UIText>`。
- **內容掛載**：`emplaceContent<T>(relX, relY, Args&&...)`：將子元件加入內部 `m_container`（座標相對於視窗內容區）。
- **標題與行為**：
  - `setTitle(std::unique_ptr<UIText>)` / `getTitleText()`
  - `setCloseOnEsc(bool)` / `isCloseOnEscEnabled()`（預設 `true`）
  - `setPosition(x, y)` / `clampPosition(screenW, screenH)` / `isDragging()`
- **變換傳播**：覆寫 `markTransformDirty()` 以同步標髒內部標題、關閉鈕與 `m_container`。
