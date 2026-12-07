# UIScrollView 規格說明

- **標頭檔**：`include/UI/UIScrollView.h`（Header-only）
- **繼承**：`UIContainer`

## 定位與職責
支援自動邊界剪裁（`setClipToBounds(true)`）與垂直捲動的容器控制項。內部持有一個 `m_contentContainer` 承載所有捲動項目，透過負 Y 軸偏移實現捲動視窗效果。

## 核心介面
- **項目管理**：
  - `emplaceItem<T>(Args&&...)`：將項目新增至內部 `m_contentContainer`。
  - `clearItems()`：清空項目並重設捲動位置為 `0`。
- **捲動控制**：
  - `scroll(float delta)`：依增量捲動並自動夾限於 `[0, max(0, contentHeight - height)]`。
  - `scrollToBottom()`：捲動至最底部（常用於主控台與聊天室）。
  - `getScrollY()`
- **內容高度**：
  - `fitContentHeight()`：掃描子項目最大底部座標並自動更新 `m_contentHeight`。
  - `setContentHeight(float)` / `setSize(width, height)`
