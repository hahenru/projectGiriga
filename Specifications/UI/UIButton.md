# UIButton 規格說明

- **標頭檔**：`include/UI/UIButton.h`
- **實作檔**：`src/UI/UIButton.cpp`
- **繼承**：`UIContainer`

## 定位與職責
標準可點擊按鈕控制項，支援四態配色（Normal / Hovered / Pressed / Disabled）、外框強調、防連點冷卻計時、外部鎖定與自動置中文字標籤。

## 核心介面
- **事件回調**：`setOnClick(ClickCallback)`（滑鼠左鍵在按鈕內按下並於按鈕內放開時觸發）。
- **外觀**：
  - `setColors(const ButtonColors&)`
  - `setBorder(width, r, g, b, a)` / `clearBorder()`
  - `setLabel(IResourceManager&, const std::u32string&, r, g, b, a, fontName)` / `getLabel()`（自動垂直與水平置中）。
- **狀態控制**：
  - `setCooldownDuration(float seconds)` / `isOnCooldown()`
  - `setLocked(bool)` / `isLocked()`（鎖定或冷卻時切換為 `disabled` 灰底並忽略點擊）
  - `isHovered()` / `isPressed()`

## 設計細節
- `setPassThrough(false)`，即使處於鎖定或冷卻狀態仍會吞噬點擊，避免誤觸按鈕下層元件。
- 尺寸變化或變換髒掉時自動呼叫 `updateLabelPosition()` 重新置中標籤。
