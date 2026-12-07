# UIVerticalLayout 規格說明

- **標頭檔**：`include/UI/UIVerticalLayout.h`
- **實作檔**：`src/UI/UIVerticalLayout.cpp`
- **繼承**：`UIContainer`

## 定位與職責
垂直自動排版容器，於 `update(dt)` 更新子節點前執行 `performLayout()`，將所有可見子元件依序由上至下排列。常用於設定選單側邊欄、清單與表單排版。

## 核心介面
- `setPadding(float padding)` / `setPadding(left, right, top, bottom)`（預設四周皆 `10.0f`）
- `setSpacing(float spacing)`（子元件垂直間距，預設 `8.0f`）
- `setFitWidth(bool fit)`：若設為 `true`，自動將子元件寬度拉伸為 `容器寬度 - paddingLeft - paddingRight`。
