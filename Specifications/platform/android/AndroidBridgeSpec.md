# Project Girigara — Android 統一橋接器規格書 (`GirigaraActivity` + `AndroidBridge`)

> **對應實作檔案**：
> - Java 統一入口：`platform/android/GirigaraActivity.java`（`package com.hahenru.girigara;`）
> - C++ 統一橋接（預計）：`include/Platform/AndroidBridge.h`、`src/Platform/AndroidBridge.cpp`
> - 最低支援版本：**Android 13 (API 33)**，目標版本：**Android 16 (API 36)**
> - 建置鏈：純 GNU `Makefile` + `javac --release 11` + `d8` + `aapt2` + Michelle（**零 Gradle、零 AndroidX、零 `android_native_app_glue.c`**）

---

## 1. 設計目標與架構原則

1. **單一扁平 Java 原始碼**：
   所有 Android App（不論遊戲本體或 `Provider`）共用唯一一份 `platform/android/GirigaraActivity.java`。不建立深層 `java/com/hahenru/...` 原始碼目錄；由 `javac -d <outDir>` 自動產生符合 `com/hahenru/girigara/` 套件層級的 `.class` 輸出。
2. **包名與入口解耦**：
   各專案的 `AndroidManifest.xml` 無論 `package`（applicationId）為何，一律以完整類別名指定入口：
   ```xml
   <activity android:name="com.hahenru.girigara.GirigaraActivity" ... />
   ```
3. **純 `android.app.Activity` + `SurfaceView`**：
   取代舊版 `NativeActivity` 與 `android_native_app_glue`，由 `SurfaceView` 透過 JNI 傳遞 `Surface`，C++ 端以 `ANativeWindow_fromSurface()` 取得 `ANativeWindow*` 交由 `AndroidWindow` 建立 `VkAndroidSurfaceKHR`。
4. **JNI 效能紅線（推播優先、零反射、零高頻配置）**：
   - **禁止每幀輪詢**：事件（輸入、輸入框結果、Deep Link、焦點、安全區、過熱狀態）一律由 Java 端事件驅動 **Push** 進 C++。
   - **禁止高頻反射**：C++ 端在初始化時一次快取所有 `jmethodID` 並使用 `RegisterNatives` 綁定原生函式，引擎執行緒只在啟動時 `AttachCurrentThread` 一次、結束時 `DetachCurrentThread` 一次。
   - **高頻輸入零 GC 分配**：觸控、滑鼠、鍵盤、手把事件一律拆成基本型別（`int` / `float` / `long`）直接跨 JNI，不在高頻路徑中建立 Java 陣列或字串。
   - **大塊資料不經 Java `byte[]`**：資源讀取直接透過 `AAssetManager` 在 C++ 層處理。
5. **自訂鍵碼與多實體輸入（Multi-Seat）**：
   Java 端將原始 `KeyEvent.KEYCODE_*` 與 `InputEvent.getDeviceId()` 直接送進 C++ `AndroidBridge`，由 C++ 層統一映射至引擎自有鍵碼表（`include/Core/InputCode.h`）並推送至 `EventBus`，維持單一鍵碼真相來源。

---

## 2. 發行模式控制（1 份 Java + 2 份 Manifest + 1 份設定檔）

各遊戲專案透過兩份 Manifest 與一份打包於 `assets/girigara_android.cfg` 的純文字設定檔切換 Google Play 版與側載/開發版：

### 2.1 兩份 Manifest 分工
| 檔案 | 用途 | 關鍵差異 |
| :--- | :--- | :--- |
| `AndroidManifest.play.xml` | Google Play 正式版 | 若採共享庫模式則宣告 `<uses-static-library>`；若採獨立 APK/AAB 則無跨 App 依賴。**不包含** `<queries>`。 |
| `AndroidManifest.sideload.xml` | 側載 / 本機開發版 | 包含 `<queries><package android:name="com.hahenru.enging.girigara.v1.official.provider" /></queries>`，允許在 Android 11+ 探測 Provider 並回退。 |

### 2.2 `assets/girigara_android.cfg` 格式
純 `key=value`（支援 `#` 註解行）：

```ini
# 執行模式：
#   game     - 建立 Vulkan SurfaceView 並載入引擎與遊戲 .so
#   provider - 僅顯示引擎 Provider 版本、裝置狀態與一鍵分享按鈕
app_mode=game

# .so 載入策略：
#   play_standard            - 僅呼叫標準 System.loadLibrary()（適用 Play 獨立版與 <uses-static-library>）
#   sideload_provider_first  - 優先由 provider_package 載入引擎 .so，失敗則回退至 APK 內建 .so，仍缺則顯示錯誤頁不閃退
so_load_policy=sideload_provider_first

provider_package=com.hahenru.enging.girigara.v1.official.provider
engine_lib=fanchfe
game_lib=game1
provider_version_text=Project Girigara Engine v0.1.5
```

> **Google Play 靜態掃描防雷**：`GirigaraActivity.java` 內將跨 App 路徑載入集中隔離於 `tryLoadFromProvider(...)` 單一私有方法；若未來送審 Google Play 需徹底移除 `System.load(path)` 字節碼，只需將該方法抽成編譯期替換的空殼即可，其餘橋接邏輯無需變動。

---

## 3. 已內建之橋接能力清單

| 類別 | 能力 | 呼叫方向 | 說明 |
| :--- | :--- | :--- | :--- |
| **畫布與生命週期** | `SurfaceView`、`onResume/onPause/onDestroy`、焦點 | Java → C++ | 傳遞 `Surface`、`surfaceChanged` 尺寸與焦點狀態 |
| **多實體輸入** | 多點觸控、鍵盤、滑鼠（含指標鎖定）、手把搖桿/熱插拔 | Java → C++ | 全面攜帶 `deviceId` 與 `pointerId`，支援 `requestPointerCapture()` |
| **視窗控制** | 沉浸式全螢幕、`KEEP_SCREEN_ON`、安全區邊距、螢幕方向、高更新率 | 雙向 | API 33+ `WindowInsetsController`、`Surface.setFrameRate()` |
| **返回與預測返回** | 系統返回攔截、預測返回手勢進度、退至背景、Toast 提示 | 雙向 | API 34+ `OnBackAnimationCallback` / API 33 `OnBackInvokedCallback`、`moveTaskToBack(true)` |
| **文字與剪貼簿** | 原生輸入框彈窗、軟鍵盤、剪貼簿複製/讀取 | 雙向 | 輸入結果直接 Push 回 C++，不再每幀輪詢 |
| **網路輔助** | `WifiManager.MulticastLock` | C++ → Java | 區網 UDP 廣播/組播探索必備，防止手機濾掉封包 |
| **震動回饋** | 手機馬達震動、手把馬達震動 | C++ → Java | 使用 API 31+ `VibratorManager` / `InputDevice.getVibratorManager()` |
| **外部互動** | 系統分享（`ACTION_SEND`）、開啟外部瀏覽器（`ACTION_VIEW`）、Deep Link | 雙向 | 免掛 WebView 依賴，支援直接分享連結或匯出報告 |
| **裝置狀態診斷** | 系統版本、型號、ABI、記憶體、螢幕/DPI/更新率、電量、過熱狀態、語系 | 雙向 | 可供 C++ 查詢，亦可一鍵透過系統分享匯出，免 `run-as` |

---

## 3.1 系統返回攔截與預測返回（Predictive Back）規格

### Java 層（Android 13~16 原生支援）
- 在 `AndroidManifest.*.xml` 的 `<application>` 加上 `android:enableOnBackInvokedCallback="true"`（Android 16 / targetSdk 36 已預設啟用）。
- `GirigaraActivity` 啟動時自動向 `getOnBackInvokedDispatcher()` 註冊回調：
  - **API 34+ (Android 14~16)**：註冊 `OnBackAnimationCallback`，將 `onBackStarted`、`onBackProgressed(progress, swipeEdge, touchX, touchY)`、`onBackCancelled`、`onBackInvoked` 四個階段即時 Push 至 `nativeOnBackGesture(...)`，讓 C++ UI 可實作跟隨手指滑動的預測返回動畫。
  - **API 33 (Android 13)**：自動降級註冊 `OnBackInvokedCallback`，於確認返回時送出 `BACK_PHASE_INVOKED`。
- 提供 C++ 呼叫的輔助方法：
  - `setSystemBackInterceptEnabled(boolean)`：設為 `false` 時取消註冊，交還系統播放原生「縮回桌面」預測返回動畫。
  - `moveTaskToBackground()`：呼叫 `moveTaskToBack(true)`，退回桌面但不關閉軟體。
  - `showToast(message, longDuration)`：用於「兩秒內連按兩次退出」提示。

### C++ 層三關返回管線與混合式場景堆疊（跨平台通用）
當系統（Android 預測返回或桌機 ESC）發布 `BackNavigationEvent`（含 `phase`、`progress`、`swipeEdge`、`isHandled`、`isBlocked`）時，依序走三關：

1. **第一關：UI 層優先攔截（`UIManager` 透過 `subscribePriority<BackNavigationEvent>`）**
   - `UIElement` 新增虛函式 `handleBackNavigation(int phase, float progress, int swipeEdge)` 與零額外記憶體成本之 `m_blockBackNavigation`（利用對齊空隙，不於 `UIContainer` 塞入 `std::function`，避免 `UIButton`/`UIPanel` 等衍生類膨脹）。
   - `UIContainer` 由頂層可見子元件往回遍歷，最後檢查自身 `m_blockBackNavigation`。
   - `UIWindow` 覆寫 `handleBackNavigation()`，先問內部 `m_container`，再依既有的 `m_closeOnEsc` 關閉視窗。
   - `UIManager` 依序派發：`m_popupUI` → `m_overlayUI` → `m_activeSceneUI`；任一層處理即設 `e.isHandled = true`。
2. **第二關：場景層與混合式返回堆疊（`SceneManager` 唯一訂閱 `BackNavigationEvent`）**
   - `Scene` 僅新增 1 個零實例大小開銷的虛函式 `virtual bool onBackNavigation(int phase, float progress, int swipeEdge)`；`SceneManager` 只派發給**目前堆疊最頂層場景**，避免背景掛載或暫停中的場景誤觸。
   - **混合式堆疊（`SceneStackRetention`）**：
     - `RebuildOnPop`（預設）：切走時銷毀實體，僅保留 factory 以便 `popScene()` 時重建。
     - `SuspendInMemory`：切走時保留 `SceneSlot` 與 `UIContainer`（透過 `SceneUIChangedEvent` 暫存而不送進 `m_dyingSceneUI`），可選 `keepUpdatingWhenSuspended` 決定背景是否繼續步進，返回時原樣喚醒。
   - **導航操作與防循環溢出**：
     - `switchScene<T>()`：清空整個堆疊並設為新根場景。
     - `pushScene<T>(retention, ...)`：壓入新層；若堆疊中已存在同型別場景，自動執行 `ClearTop` 回捲防止循環溢出，並設有最大堆疊深度上限。
     - `replaceTopScene<T>(...)`：平級切換，原地替換頂端而不驚動上一級。
     - `popScene()`：退回上一層（自動依 `retention` 決定喚醒或重建）。
3. **第三關：堆疊最底層的 4 種退出策略（`enum class BackRootPolicy`）**
   當 `BackNavigationEvent`（`Invoked`）跑完前兩關仍為 `isHandled == false && isBlocked == false`（已在堆疊最底層），依設定執行：

| 策略 (`BackRootPolicy`) | 行為說明 |
| :--- | :--- |
| `Ignore` | 完全忽略返回事件，不做任何動作。 |
| `DoubleTap2sToExit` | 兩秒內（預設 `2000ms`，可自訂）第一次觸發時記錄時間並顯示提示（`showToast` 或 C++ UI 提示）；若兩秒內再次觸發，則執行退出（可設定退至背景或關閉軟體）。 |
| `MoveToBackground` | 立刻呼叫 `moveTaskToBackground()`（`moveTaskToBack(true)`），離開畫面但保持程序在背景存活（配合 `GirigaraConfig::rebuildWindowOnResume`）。 |
| `CloseApp` | 立刻呼叫 `engine->stop()` 安全釋放資源後呼叫 `finishActivity()` 徹底關閉軟體。 |

---

## 4. 預留擴充指令表（Extension Switch Table）

尚未有遊戲使用、預留日後補齊的系統級能力統一收斂於 `GirigaraActivity.dispatchExtensionCommand(int cmdId, int requestId, String arg1, String arg2)`，結果透過 `nativeOnExtensionResult(int cmdId, int requestId, int statusCode, String payload)` 非同步回傳 C++。

### 4.1 指令編號表（`EXT_CMD_*`）

| 常數名稱 | `cmdId` | 狀態 | `arg1` / `arg2` 規格 | 預期實作內容（日後補齊時參考） |
| :--- | :---: | :---: | :--- | :--- |
| `EXT_CMD_REQUEST_PERMISSION` | `1001` | 預留（Stub） | `arg1`: 權限字串（如 `android.permission.RECORD_AUDIO`）<br>`arg2`: 選用說明文字 | 呼叫 `checkSelfPermission()` / `requestPermissions()`，並於 `onRequestPermissionsResult()` 將授權結果回傳 `nativeOnExtensionResult`（`statusCode`: `0`=已授權、`-1`=拒絕、`-2`=永久拒絕）。 |
| `EXT_CMD_CHECK_PERMISSION` | `1002` | 預留（Stub） | `arg1`: 權限字串<br>`arg2`: 未使用 | 同步檢查 `checkSelfPermission()` 並立刻回傳狀態，不彈出系統對話框。 |
| `EXT_CMD_SAF_OPEN_DOCUMENT` | `2001` | 預留（Stub） | `arg1`: MIME Type（如 `*/*`、`application/octet-stream`）<br>`arg2`: 選用初始路徑提示 | 啟動 `Intent.ACTION_OPEN_DOCUMENT`（搭配 `CATEGORY_OPENABLE`），於 `onActivityResult()` 取得 `Uri` 後交由 `ContentResolver.openFileDescriptor(uri, "r")` 取得原生 FD 或複製至 `cacheDir`，再回傳路徑/FD 給 C++。 |
| `EXT_CMD_SAF_CREATE_DOCUMENT` | `2002` | 預留（Stub） | `arg1`: MIME Type（如 `text/plain`）<br>`arg2`: 建議檔名（如 `girigara_diag.txt`） | 啟動 `Intent.ACTION_CREATE_DOCUMENT`，使用者選好儲存位置後於 `onActivityResult()` 透過 `ContentResolver.openOutputStream(uri)` 寫出檔案並回報結果。 |
| `EXT_CMD_SAF_OPEN_TREE` | `2003` | 預留（Stub） | `arg1`: 未使用<br>`arg2`: 未使用 | 啟動 `Intent.ACTION_OPEN_DOCUMENT_TREE` 選取目錄並呼叫 `takePersistableUriPermission()`，供未來編輯器/模組目錄使用。 |

### 4.2 回傳狀態碼約定（`statusCode`）
- `0` (`EXT_STATUS_OK`)：成功，`payload` 攜帶結果字串（如選取的檔案路徑、URI 或 JSON/key-value）。
- `-1` (`EXT_STATUS_CANCELLED`)：使用者取消或拒絕權限。
- `-2` (`EXT_STATUS_NOT_IMPLEMENTED`)：該 `cmdId` 目前為預留 Stub，尚未實作。
- `-3` (`EXT_STATUS_ERROR`)：執行失敗，`payload` 攜帶錯誤訊息。

---

## 5. 日後補齊新指令的標準步驟

1. 在本規格書第 4.1 節新增或更新對應 `EXT_CMD_*` 規格與狀態。
2. 在 `platform/android/GirigaraActivity.java` 的 `dispatchExtensionCommand(...)` `switch` 區塊補上實作，並在對應生命週期回調（`onRequestPermissionsResult` / `onActivityResult`）呼叫 `nativeOnExtensionResult(...)`。
3. 若該指令需要新的 Manifest 權限（例如 `RECORD_AUDIO`），僅於**需要該功能的遊戲專案**的 `AndroidManifest.*.xml` 中宣告，不強加於所有遊戲。
