# UISlantedLayout 規格說明

- **標頭檔**：`include/UI/UISlantedLayout.h`
- **實作檔**：`src/UI/UISlantedLayout.cpp`
- **繼承**：`UIContainer`

## 定位與職責
階梯式斜向排版容器。與 `UIVerticalLayout` 類似將子元件由上至下排列，但每往下一格會額外疊加固定的 X 軸水平偏移量，適合用於風格化主選單或斜向按鈕清單。

## 核心介面
- `setPadding(float left, float top)`（預設 `10.0f, 10.0f`）
- `setSpacing(float spacing)`（垂直間距，預設 `8.0f`）
- `setSlantOffsetX(float offset)`：每一項相對前一個元件的 X 軸偏移像素（正數向右傾斜、負數向左傾斜，預設 `20.0f`）。
