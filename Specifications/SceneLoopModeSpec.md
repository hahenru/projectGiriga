# 場景主迴圈模式切換規格（Scene Loop Mode Specification）

## 背景與設計原則
`ProjectGirigara` 引擎核心（`Girigara`）以狀態模式（State Pattern）提供兩種主迴圈運作狀態：
1. **`Loop_even_matter_what_happens`（預設）**：全速持續渲染與更新主迴圈。
2. **`Until_the_Echo_Response`（選用省電模式）**：事件驅動休眠模式，僅在收到視窗／輸入／網路事件或心跳喚醒時重繪，適合靜態選單、棋盤或工具型場景。

> **核心原則**：`ProjectGirigara` 定位為**遊戲引擎**，因此引擎與所有場景的**預設模式一律維持全速運作（`Loop_even_matter_what_happens`）**，絕不預設為省電模式。只有在遊戲或特定場景明確需要極致省電、靜態畫面等待時，才主動覆寫或切換為 `Until_the_Echo_Response`。

---

## 建議引擎介面設計（供後續實作參考）

在 `Scene` 基底類別提供選用的虛擬函式（預設回傳全速模式）：

```cpp
enum class EngineLoopMode {
    LoopEvenMatterWhatHappens, // 預設：全速運作
    UntilTheEchoResponse       // 選用：事件驅動省電模式
};

class Scene {
public:
    virtual EngineLoopMode preferredLoopMode() const {
        return EngineLoopMode::LoopEvenMatterWhatHappens;
    }
};
```

### 切換行為
- `SceneManager` 在完成場景切換（`onExit()` 舊場景 → `onEnter()` 新場景）時，檢查新場景的 `preferredLoopMode()`。
- 若與引擎目前狀態不同，自動透過引擎狀態轉換介面（`setLoopState<...>()` / `transitionTo<...>()`）切換，確保離開特殊省電場景後能自動恢復全速（或反之），避免開發者手動切換後忘記復原。
- 遊戲仍可在場景執行期間動態呼叫引擎狀態切換（例如：進入靜態大廳時省電、開啟呼吸燈或即時動畫時切回全速）。

---

## 實戰驗證案例（Gomoku）
- `GomokuLanLobbyScene` / 靜態棋盤對弈：採用 `Until_the_Echo_Response`（搭配背景網路輪詢心跳），大幅降低待機 CPU/GPU 耗電。
- `GomokuPresidentialScene`（含即時呼吸燈與倒數讀秒動畫）：進場切為 `Loop_even_matter_what_happens` 確保流暢更新，退回大廳時再切回 `Until_the_Echo_Response`。
