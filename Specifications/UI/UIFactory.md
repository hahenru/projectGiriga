# UIFactory 規格說明

- **標頭檔**：`include/UI/UIFactory.h`
- **實作檔**：`src/UI/UIFactory.cpp`
- **繼承**：無

## 定位與職責
屬性驅動的 UI 控制項建構工廠。將具體元件標頭依賴封裝於 `UIFactory.cpp`，允許透過字串類型名稱與 `UIPropMap`（`std::variant<bool, int, float, std::string>`）動態建立控制項，方便資料驅動介面或編輯器序列化。

## 核心介面
- `registerBuiltinTypes()`：註冊所有引擎內建控制項。
- `registerType(typeName, CreatorFunc)` / `unregisterType(typeName)`
- `create(typeName, const UIBuildContext& ctx, const UIPropMap& props)`
- 輔助取值靜態函式：`getFloat`、`getInt`、`getString`、`getBool`。

## 內建註冊類型清單
| 類型名稱 | 對應類別 | 支援屬性鍵 |
| :--- | :--- | :--- |
| `"Button"` | `UIButton` | `x`, `y`, `w`, `h`, `text` |
| `"Text"` | `UIText` | `x`, `y`, `text`, `fontSize`, `font` |
| `"InputField"` | `UIInputField` | `x`, `y`, `w`, `h`, `fontSize` |
| `"Panel"` | `UIPanel` | `x`, `y`, `w`, `h` |
| `"Window"` | `UIWindow` | `x`, `y`, `w`, `h`, `title`, `titleFontSize`, `font` |
| `"Checkbox"` | `UICheckbox` | `x`, `y`, `w`, `h`, `checked`, `interactable`, `allowCheck`, `allowUncheck`, `text` |
| `"ToggleSwitch"` | `UIToggleSwitch` | `x`, `y`, `w`, `h`, `checked`, `interactable`, `allowCheck`, `allowUncheck` |
