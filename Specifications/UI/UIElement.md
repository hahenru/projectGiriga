# UIElement 規格說明

- **標頭檔**：`include/UI/UIElement.h`
- **實作檔**：`src/UI/UIElement.cpp`
- **繼承**：`Identifiable`

## 定位與職責
所有 UI 控制項的抽象基類，負責管理節點身分（UUID / Name）、父子連結、局部與全域座標換算、像素／百分比雙單位、可見性、焦點狀態與矩形命中測試。

## 核心介面
- **純虛擬介面**：
  - `render(UIRenderer& renderer)`
  - `handleMouseMove(double x, double y)`
  - `handleMouseButton(int button, int action, int mods, double x, double y)`
- **可選覆寫**：
  - `handleKey(int key, int scancode, int action, int mods)`（預設回傳 `false`）
  - `update(float dt)` / `onUpdate(float dt)`
  - `canBringToFront()`（預設 `false`，浮動視窗可覆寫為 `true`）
  - `markTransformDirty()`（供容器向下傳播髒標記）
- **定位與尺寸**：
  - 像素模式：`setPosition(x, y)`、`setSize(width, height)`
  - 百分比模式：`setPositionPercent(xPercent, yPercent)`、`setSizePercent(wPercent, hPercent)`（`100.0f` = 100%）
  - 換算存取：`getLocalX/Y/Width/Height()`、`getX/Y/Width/Height()`、`getGlobalX/Y()`
- **狀態與命中**：
  - `setVisible(bool)` / `isVisible()`
  - `setFocused(bool)` / `isFocused()`
  - `contains(double x, double y)`
  - `setName(const std::string&)`（同步更新 `UIRegistry`）

## 設計細節
- 全域座標採用 `mutable m_isTransformDirty` 延遲快取，僅在變換髒掉時透過 `updateGlobalTransform()` 向上累加父節點座標。
- 建構／解構時自動向 `UIRegistry` 註冊與註銷。
