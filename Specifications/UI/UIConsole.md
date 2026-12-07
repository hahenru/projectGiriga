# UIConsole 規格說明

- **標頭檔**：`include/UI/UIConsole.h`
- **實作檔**：`src/UI/UIConsole.cpp`
- **繼承**：`UIContainer`

## 定位與職責
引擎內建除錯主控台（由 `~` / `` ` `` 鍵喚出），整合 `LoggerSystem` 日誌顯示與 `ConsoleSystem` 指令執行，採用固定大小虛擬物件池渲染大量日誌以維持極低記憶體與 GPU 負擔。

## 核心架構
- **背景特效**：透過 `UIRenderer::drawConsoleBgQuad` 使用 `console_bg.frag.spv` 渲染動態氣泡背景。
- **固定物件池（`kPoolCapacity = 150`）**：內部永遠只維護 150 個 `UIText` 節點，透過 `syncVirtualViewport()` 依據 `UIScrollView` 捲動位置動態綁定可見行。
- **自動折行**：依當前視窗寬度將原始 UTF-8 日誌折行快取至 `m_wrappedLines`，視窗縮放時透過 `rebuildWrappedLines()` 重算。
- **指令輸入列**：底部配置 `m_inputPrompt` 與 `UIInputField`，按下 Enter 即派發至 `ConsoleSystem`。

## 核心介面
- `setSize(width, height)` / `layoutChildren(width, height)`
- `setVisible(bool)`（開啟時自動聚焦輸入框）
- `getInputField()`
- 解構時退訂 `EventBus` 所有事件。
