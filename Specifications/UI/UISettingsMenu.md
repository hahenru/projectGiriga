# UISettingsMenu 規格說明

- **標頭檔**：`include/UI/UISettingsMenu.h`
- **實作檔**：`src/UI/UISettingsMenu.cpp`
- **繼承**：`UIPanel` → `UIContainer`

## 定位與職責
引擎與遊戲共用的分組分頁設定選單面板。採用「左側分組頁籤欄（`UIVerticalLayout`）+ 右側動態內容區（`UIPanel`）+ 底部套用／取消按鈕」佈局，並由外部模組透過 `registerTab` 動態注入各設定分頁。

## 核心介面
- **動態註冊分頁**：
  ```cpp
  void registerTab(const std::string& group, const std::u32string& groupTitle, int groupOrder,
                   const std::string& tabId, const std::u32string& tabTitle, int tabOrder,
                   PageBuilder builder);
  ```
  - 依 `groupOrder` 與 `tabOrder` 自動排序並建立群組標題與頁籤按鈕。
  - `PageBuilder`：`std::function<void(UIPanel* contentArea, IResourceManager&, EventBus&)>`，用於在右側面板建構該分頁專屬的設定控制項。
- **開關與切換**：
  - `open()` / `close()`
  - `selectTab(const std::string& tabId)`
  - `setSize(width, height)` / `layoutChildren()`
  - `handleKey(...)`（支援 ESC 關閉）
