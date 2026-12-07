# UIToggleBase 規格說明

- **標頭檔**：`include/UI/UIToggleBase.h`
- **實作檔**：`src/UI/UIToggleBase.cpp`
- **繼承**：`UIContainer`

## 定位與職責
`UICheckbox` 與 `UIToggleSwitch` 共用的抽象雙態切換基類，封裝完整的互動權限控制與**多對多互斥／連動／半連動圖狀傳播系統**（支援跨類別串接，例如勾選方塊與膠囊開關互相連動或互斥）。

## 互動與狀態控制
- `setChecked(bool checked, bool triggerRelations = true, bool triggerCallback = true)` / `isChecked()`
- `setInteractable(bool)` / `isInteractable()`：設為 `false` 時使用者無法直接點擊切換。
- `setAllowCheck(bool)` / `canCheck()`：單獨控制是否允許從「未勾選 → 勾選」。
- `setAllowUncheck(bool)` / `canUncheck()`：單獨控制是否允許從「勾選 → 未勾選」。
- `setRespondToRelationsWhenDisabled(bool)` / `respondsToRelationsWhenDisabled()`：預設 `true`，允許「不能互動但仍可接受其他控制項的互斥或連動」。
- `canUserToggle()`：綜合判斷目前點擊是否能改變狀態。
- `setOnChange(std::function<void(bool)>)`

## 關聯模式（`ToggleLinkMode`）
| 模式 | 來源變 `true` | 來源變 `false` | 便捷函式 |
| :--- | :--- | :--- | :--- |
| `Sync` | 目標 → `true` | 目標 → `false` | `linkSync(other, bidirectional = true)` |
| `Mutex` | 目標 → `false` | 不變 | `linkMutex(other, bidirectional = true)` |
| `Inverse` | 目標 → `false` | 目標 → `true` | `linkInverse(other, bidirectional = true)` |
| `HalfSyncOnCheck` | 目標 → `true` | 不變 | `linkHalfSyncOnCheck(target, bidirectional = false)` |
| `HalfSyncOnUncheck` | 不變 | 目標 → `false` | `linkHalfSyncOnUncheck(target, bidirectional = false)` |
| `HalfInverseOnUncheck` | 不變 | 目標 → `true` | `linkHalfInverseOnUncheck(target, bidirectional = false)` |

## 安全性設計
- **防無窮遞迴**：狀態傳播過程維護 `std::unordered_set<const UIToggleBase*> visited`，即使關聯成環也不會死循環。
- **RAII 斷連**：解構子自動通知所有上游與下游節點解除連結，杜絕懸空指標。
