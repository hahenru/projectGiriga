# UIHorizontalLayout 規格說明

- **標頭檔**：`include/UI/UIHorizontalLayout.h`
- **實作檔**：`src/UI/UIHorizontalLayout.cpp`
- **繼承**：`UIContainer`

## 定位與職責
水平自動排版容器，於每幀 `update(dt)` 更新子節點前執行 `performLayout()`，將所有可見子元件依序由左至右排列。

## 核心介面
- `setPadding(float padding)` / `setPadding(left, right, top, bottom)`（預設四周皆 `10.0f`）
- `setSpacing(float spacing)` / `getSpacing()`（子元件水平間距，預設 `8.0f`）
- `setFitHeight(bool fit)` / `isFitHeight()`：若設為 `true`，自動將子元件高度拉伸為 `容器高度 - paddingTop - paddingBottom`。
