# ProjectGirigara — 專案架構與開發脈絡

> **優先閱讀規範**：開始閱讀程式碼或進行任何功能設計與修改前，**請優先閱讀根目錄 `Specifications/` 資料夾底下的全部規格文件**（包含 `Specifications/UI/` 內的 UI 系統大綱與各組件規格、主迴圈模式規格、工具規格等），以確保實作與既有架構完全對齊。

- **專案目標**
  - **概要** : 實作一套具備「顯示與邏輯解耦」、「多實體原生輸入（Multi-Seat）」與「多場景並行模擬」的雙端（Client / Headless Server）遊戲引擎（Decoupled Multi-Scene & Multi-Input Game Engine）。
  - **介紹** : 本專案打破傳統遊戲引擎「單一執行個體僅綁定單一輸入焦點與單一主場景」的限制，建立顯示（Presentation）與邏輯模擬（Simulation）完全分離的多對多架構。透過攔截並區分作業系統底層的多組實體鍵盤與滑鼠訊號（Raw Input / Multi-device），引擎允許單一主機同時獨立操控多個角色，無需啟動多個遊戲視窗即可提供原生的本機多人（Local Co-op / Multi-Seat）與連線混合體驗。
  - **核心特色** : 
    - **多場景並行與雙端同構（Multi-Scene Concurrency）**: 特殊的場景管理器（`SceneManager`），讓客戶端如同伺服器端一樣，可以同時持有多個場景的實體進行計算；支援主執行緒（`MainThread`）、執行緒池（`ThreadPoolTask`）與獨立專屬執行緒（`DedicatedThread`）三種步進模式，並可透過 `UIViewport` 將任意背景掛載場景離屏渲染嵌入引擎視窗。
    - **局部時間軸與獨立步進（Decoupled Local Delta-Time）**: 摒棄傳統引擎依賴全域單一 `dt`（Global Delta-Time）的更新模式，將時間步進下放至各別場景與局部空間（`SceneClock`）。每個場景皆擁有獨立的時間縮放（Time Scale）、局部群組時間倍率與累加器，從底層架構上解決了「多人連線與多場景並存下，局部時間暫停（Time-Stop）或慢動作技能會引發全域時間悖論」的難題。

## 1. 嚴格 Coding Style 與專案紅線（必須無條件遵守）
- **標頭與實作分離**：除模板與極短內聯存取器外，盡可能將宣告放在 `include/`（`.h`）、實作分離至 `src/`（`.cpp`），減少編譯耦合。
- **傳統 Include Guard**：所有 `.h` 標頭檔**必須**使用傳統的 `#ifndef GIRIGARA_MODULE_FILENAME_H` / `#define` / `#endif`（**禁用** `#pragma once`）。
- **事件驅動優先 (`EventBus`)**：子系統之間能走事件系統就盡量透過 `EventBus` 發布/訂閱事件解耦，避免直接跨模組持有指標或強耦合；物件銷毀時使用 `Identifiable` / `Depersonalization` 搭配 `unsubscribeByOwner(getID())` 退訂。
- **鍵盤滑鼠事件的偵測**：一律走事件匯流排，避免任何UI耦合了GLFW。
- **資料與邏輯分離**：資料結構（如設定表、UI 屬性表 `UIPropMap`、事件結構體）與業務邏輯處理分離，避免把狀態與複雜邏輯混寫在單一巨型類別中。
- **現代 C++23 與 RAII**：
  - 使用 **C++23 或以上標準**（`-std=c++23`）。
  - **少用裸指標**（僅在非擁有權的觀察者或 C API 邊界使用），資源與生命週期一律使用 RAII（`std::unique_ptr`、`std::shared_ptr`、自訂 RAII Guard 如 `GlfwContext` / `VulkanContext` / `VulkanTexture` / `VulkanRenderTarget` / `ENetContext`）。
- **專案目錄絕不放第三方依賴**：`include/` 與 `src/` 僅存放專案自身程式碼，所有第三方函式庫（Vulkan SDK、VMA、vk-bootstrap、GLM、GLFW、FreeType2、miniaudio、miniz、ENet 等）皆由系統套件或外部 sysroot（如 `/usr/local` 或 `C:\Users\Hartitska\sysRoot`）提供。

## 2. 技術棧與建置規範
- **語言**：純 C++23（已全面移除 Lua 腳本系統與依賴）。
- **圖形與渲染架構（純 Vulkan 1.3，已完全移除 OpenGL / GLAD）**：
  - **核心層**：`GlfwContext`（`GLFW_NO_API`）+ `VulkanContext`（透過 `vk-bootstrap` 初始化 Vulkan 1.3，啟用 `dynamicRendering` 與 `synchronization2`，採 `defer_surface_initialization()` 支援多視窗，Present Queue 共用 Graphics Queue）+ **VMA**（`vk_mem_alloc.h`）管理顯存緩衝區與貼圖。
  - **數學庫**：**GLM**（強制定義 `GLM_FORCE_RADIANS` 與 `GLM_FORCE_DEPTH_ZERO_TO_ONE`，對齊 Vulkan 左上原點與 `[0, 1]` 深度範圍）。
  - **著色器管線**：純 Vulkan GLSL 450，透過 `glslc` 編譯為 SPIR-V（`assets/shaders/*.spv`），包含 UI 管線（`ui.vert/frag`、`console_bg.frag`，48-byte `UIPushConstants`）、3D 世界管線（`world3d.vert/frag`，128-byte `World3DPushConstants`）與 2D Sprite 管線（`sprite2d.vert/frag`，96-byte `Sprite2DPushConstants`，支援 UV 裁切與 Alpha 混合）。
  - **雙階段渲染與離屏視口**：`WindowManager` 管理獨立 `VkSurfaceKHR` 與 `VkSwapchainKHR`，主迴圈分為 **Pass 1**（`beginCommandBuffer` 後由 `EngineScene` 呼叫各 `UIViewport::renderSceneOffscreen` 渲染至含 `VK_FORMAT_D32_SFLOAT` 深度緩衝的 `VulkanRenderTarget`）與 **Pass 2**（`beginSwapchainRendering` 後由 `UIManager::render` 合成所有 `UIWindow` 與全螢幕 UI，最後 `endFrame` 提交呈現）。
  - **文字與圖片懶上傳**：`TextTexture` 僅在 CPU 端烘焙單通道點陣與維護 `m_revision`，由 `UIRenderer` 依 `revision` 自動懶上傳並快取至 GPU `VulkanTexture`；`WorldRenderer` 亦支援 `ImageResource` 自動懶上傳與熱重載。
- **建置系統**：純 GNU `Makefile`（不使用 CMake），`include/` 與 `src/` 嚴格 1:1 目錄對齊。
- **分流建置目標與動態庫命名（純 C++23 匯出，嚴格禁用 `extern "C"` C ABI）**：
  - `projectGIRIGARA` / **`libfanchfe.so` / `fanchfe.dll`**：預設混合端（Integrated Client，含本機內建無頭 Server 能力）。
  - `projectGIRIGARA_pure_client` / **`libakira.so` / `akira.dll`**：純客戶端（定義 `GIRIGARA_PURE_CLIENT`，零 Server 模組與無頭分身依賴，僅連線遠端伺服器，亦為 Android 打包主力）。
  - `projectGIRIGARA_server` / **`libnoryk.so` / `noryk.dll`**：無頭伺服器（定義 `GIRIGARA_SERVER`，零視窗、零音訊、零 Vulkan、零 `SettingsRegistry` 依賴，讀取自動生成的 `server.cfg`）。
  - `projectGIRIGARA_engine`：獨立遊戲引擎編輯器工作區入口（`src/engine_main.cpp` + `EngineScene`），支援在 `UIWindow` 中內嵌即時離屏 3D/2D 渲染的 `UIViewport` 視口與 `~` 鍵喚出 `UIConsole`。
- **開發與發版環境**：Fedora Linux (KDE Plasma on Wayland, HiDPI)、Windows 原生 MinGW-w64 與 Android NDK（**最低 Android 13 / API 33，目標 Android 16 / API 36，不允許更低**），支援 Linux 端交叉編譯 Windows 版與 Flatpak (`com.hahenru.girigara`) / RPM 打包。
- **輸入總開關與 Android 視窗生命週期**：
  - `InputKillSwitch`（`include/Core/InputKillSwitch.h`）：集中封鎖鍵盤、文字輸入、滑鼠移動/按鍵/滾輪、觸控、手把、檔案拖放等事件於進入 `EventBus` 之前。
  - `GirigaraConfig::rebuildWindowOnResume`：控制 Android 切背景 / 鎖屏回來是否重建渲染視窗；設為 `false` 時不結束軟體，保持無頭背景運行且不恢復渲染。
- **資源封包**：保留 `GpkArchive` 與 `miniz` 依賴以備未來調整。
- **專案架構設計** : 絕不使用 ECS 架構，盡可能使用傳統 OOP；並以「**Server 權威計算、Client 純輸入與顯示**」為雙端分離原則。

## 3. 現有核心系統
- **世界物件與雙模投影 (`World/` + `Scene/`)**：
  - `Transform`：3D 空間變換資料結構（`glm::vec3` 位移/縮放 + 四元數 `glm::quat` 旋轉 + Dirty Flag 矩陣快取），零圖形依賴，Client / Server 共用。
  - `EchoSpirit`：純 OOP 遊戲物件基類（繼承 `Identifiable`），支援 RAII 父子階層世界矩陣繼承、安全延遲生成/銷毀（`Scene::spawnSpirit<T>()` / `destroy()` / `flushSpiritLifecycle()`），並原生綁定 `SceneClock::groupScales` 局部時間倍率。
  - `Camera3D`：繼承 `EchoSpirit`，支援 3D `Perspective`（`perspectiveRH_ZO` + Vulkan Y 翻轉）與純 2D `Orthographic`（`orthoRH_ZO` + `screenToWorld2D`）兩種投影模式。
  - `WorldRenderer`：整合 3D Mesh 管線（深度測試 + 背面剔除 + 簡易半球/方向光）與 2D Sprite 管線（Z 軸圖層深度 + UV 裁切 + Alpha 混合），同一渲染批次內自動切換。
- **網路與多場景路由 (`Network/`)**：
  - `ENetNode`：純底層傳輸封裝（`NetRole::Server` / `Client`）。
  - `NetworkProtocol`：24-byte 顯式 Little-Endian 可擴展線格式標頭（含 `magic`、`version`、`headerSize`、`flags`、`msgType`、`sequence`、`targetSceneId`、`payloadSize`）與可選 TLV 擴展段。
  - `NetworkSystem`：橋接 `ENetNode` ↔ `EventBus` ↔ `SceneManager`，維護多對多 `Peer ↔ SceneID` 路由表；入站依 `targetSceneId` 投遞至 `EventBus` 或各 `Scene` 專屬的執行緒安全收件匣（`Scene::enqueueNetMessage` / `drainNetMessages`），出站由各執行緒透過 `EventBus::enqueue(NetSendPacketEvent / NetBroadcastPacketEvent)` 安全發送。
- **UI 系統 (`UIManager` + `UIFactory`)**：
  - 支援像素與百分比定位（`xPercent`, `yPercent`, `wPercent`, `hPercent`）以適應 HiDPI 與視窗縮放。
  - 內建元件：`Panel`、`Text`（UTF-8/UTF-32 轉碼）、`Button`（含冷卻與鎖定狀態）、`Checkbox` / `ToggleSwitch`（共用 `UIToggleBase`，支援互斥／連動／半連動與不可互動聯動）、`InputField`、`Window`（可拖曳獨立視口容器）、`Viewport`（`UIViewport` 離屏渲染畫布）、`VerticalLayout`、`HorizontalLayout`、`SlantedLayout`、`ScrollView`、`UIConsole`（動態氣泡 `console_bg.frag.spv`）、`UISettingsMenu`（由 `SettingsRegistry` 驅動）。詳見 `Specifications/UI/README.md`。
- **Console 指令系統 (`ConsoleSystem`)**：純 C++ 指令註冊表（`registerCommand` / `unregisterCommand`，內建 `clear` 與 `help`）。

## 4. 當前待補齊的核心缺口
- **雙端狀態同步實戰**：建立 `EchoSpirit` 快照序列化（`MsgType::SpiritSnapshot`）與輸入指令（`MsgType::InputCommand`），加上 Client 端平滑插值與 `Pure Client` 外部連線設定（`client.cfg` / 連線 UI）。
- **輸入系統升級（Multi-Seat / Raw Input）**：在輸入事件中加入 `deviceId` / `seatId` / `windowId`，提供持續按鍵查詢（`isKeyDown`）與 Action Mapping，並逐步將剩餘 `GLFW_KEY_*` 抽離至 `InputCode` 與作業系統 Raw Input 後端；補上 `UIViewport` 局部座標與鍵盤焦點轉發。
- **3D/2D 內容與物理層**：高度圖地形（`TerrainData`，Server/Client 共用）或 `.obj`/`.gltf` 模型載入器、碰撞與物理系統（AABB/Sphere/Raycast 或串接物理庫）、材質/多光源/紋理 3D 著色器、2D 幀動畫。
- **編輯器與 UI 完善**：`EngineScene` 的 Hierarchy 物件樹、Inspector 屬性檢視器、Play/Pause 工具列與場景序列化；UI 右鍵選單、Slider/Checkbox、自訂游標與 200% HiDPI `UIWindow` 拖曳修復；`AudioSystem` 分軌音量與 `SettingsRegistry` 聯動。
- **跨平台與工程品質**：`Makefile` 補齊 Win64 Cross/Native 的 `pure-client` 目標、多視窗副視窗渲染（解除 `Girigara.cpp` `if (i == 0)` 限制）。

## 5. 協作輸出規範
- 修改既有檔案時請直接提供精準的局部修改區塊或完整函式，避免每次貼出整份數百行無關程式碼，並嚴格對齊上述架構與命名風格。
- 如果有需要特定功能或是函數，請不要瞎猜，應當請螢幕前的人類使用 `make map` 產生一個完整的 C++ 函數簽名地圖，內涵函數簽名和所在位置以及每一個檔案的依賴。
