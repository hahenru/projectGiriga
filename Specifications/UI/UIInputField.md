# UIInputField 規格說明

- **標頭檔**：`include/UI/UIInputField.h`（Header-only）
- **繼承**：`UIContainer`

## 定位與職責
單行 UTF-8 文字輸入框，透過 `EventBus` 優先訂閱 `CharInputEvent` 與 `KeyEvent` 接收文字輸入、退格刪除與 Enter 送出，並內建閃爍游標、純數字過濾、字數上限與 Android／行動端原生輸入法掛鉤。

## 核心介面
- **建構**：`UIInputField(x, y, width, height, IResourceManager&, EventBus&, fontSize = 18, fontName = "default")`
- **文字與限制**：
  - `setText(const std::string&)` / `getText()`
  - `setOnSubmit(std::function<void(const std::string&)>)`
  - `setClearOnSubmit(bool)`（預設 `true`）
  - `setNumericOnly(bool)`（預設 `false`）
  - `setMaxLength(size_t)`（`0` 代表不限）
  - `setFontSize(unsigned int)` / `getFontSize()`
- **平台輸入法掛鉤**：
  - `UIInputField::setPlatformInputHandler(PlatformInputHandler)`：供 Android 等平台在點擊輸入框時彈出系統輸入對話框並安全回填（使用 `std::shared_ptr<bool> m_alive` 防止非同步回調懸空）。

## 設計細節
- 阻擋 `` ` `` 與 `~` 字元避免與 `UIConsole` 喚出鍵衝突。
- 解構時將 `*m_alive = false` 並透過 `m_eventBus.unsubscribeByOwner(getID())` 退訂事件。
