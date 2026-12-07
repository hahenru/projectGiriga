# UIManager 規格說明

- **標頭檔**：`include/UI/UIManager.h`
- **實作檔**：`src/UI/UIManager.cpp`
- **繼承**：`Identifiable`（匯出 `GIRIGARA_API`）

## 定位與職責
引擎 UI 總管，持有 `UIRenderer` 與 `UIFactory`，透過 `EventBus` 接收所有視窗與輸入事件，並以嚴格四層結構管理整個應用程式的 UI 生命週期與渲染。

## 四層 UI 樹架構（由底至頂）
1. **延遲消亡場景 UI（`m_dyingSceneUI`）**：場景切換時保留舊 UI 短暫存活（預設 `0.25s`）以供轉場或防閃爍。
2. **當前場景 UI（`m_activeSceneUI`）**：由當前活動 `Scene` 掛載的主介面。
3. **系統覆蓋層（`m_overlayUI`）**：供 `UIConsole`、開發者工具視窗、`UISettingsMenu` 等全域覆蓋使用。
4. **最頂層彈出層（`m_popupUI`）**：保留給右鍵選單、Tooltip 等最頂層彈出物。

## 核心介面
- `emplaceOverlay<T>(Args&&...)`、`addOverlay(...)`、`bringOverlayToFront(UIElement*)`
- `getPopupLayer()`、`getRootUI()`、`getFactory()`、`getRenderer()`、`getResources()`
- `findElementByName(const std::string&)`、`findElementByID(uint64_t)`
- `createElement(typeName, props, parent)`：透過內建 `UIFactory` 建立並可選掛載至 `parent`。
- `onWindowResize(width, height)`、`update(dt)`、`render(VkCommandBuffer cmd)`、`hasDyingSceneUI()`

## 設計細節
- 解構時透過 `m_eventBus.unsubscribeByOwner(getID())` 退訂所有事件。
