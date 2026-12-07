# UIContainer 規格說明

- **標頭檔**：`include/UI/UIContainer.h`
- **實作檔**：`src/UI/UIContainer.cpp`
- **繼承**：`UIElement`

## 定位與職責
通用 UI 子節點容器，負責以 RAII（`std::unique_ptr<UIElement>`）管理子樹生命週期、繪製順序（Z-order）、輸入分發、焦點追蹤、邊界剪裁與事件穿透控制。

## 核心介面
- **子節點管理**：
  - `emplaceChild<T>(Args&&...)`：原地建構子元件並自動呼叫 `setParent(this)`，回傳觀察用指標。
  - `addChild(std::unique_ptr<UIElement>)`、`clear()`、`getChildren()`
  - `bringToFront(UIElement* element)`：將指定子節點移至渲染列表尾端（最上層）。
- **行為設定**：
  - `setPassThrough(bool)` / `isPassThrough()`：預設 `false`（吞噬點擊）；設為 `true` 時若無子元件處理事件則允許穿透至下層。
  - `setClipToBounds(bool)`：啟用時於 `render()` 透過 `UIRenderer::pushClipRect` / `popClipRect` 剪裁子節點。
  - `setFocusedElement(UIElement*)` / `getFocusedElement()`
- **髒標記**：
  - `markTransformDirty()`：向下遞迴標髒所有子節點。
  - `markHierarchyDirty()` / `isHierarchyDirty()` / `clearHierarchyDirty()`：通知排版容器重新計算配置。

## 設計細節
- `render()` 由前至後遍歷子節點（索引越大越靠上層）。
- 滑鼠事件通常由後往前（最上層優先）分發，以符合視覺遮擋直覺。
