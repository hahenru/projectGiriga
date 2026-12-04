# Gomoku（吳梓琦）

基於 **ProjectGirigara**（C++23 + Vulkan 1.3）引擎開發的跨平台五子棋遊戲，支援 **Linux**、**Windows 64-bit** 與 **Android (arm64-v8a)**。  
除了傳統單機雙人對弈外，更內建可讓多人同時參與投票決策的「**總統套房**」區域網路／遠端多人對戰模式。

---

## 功能特色

### 1. 單機雙人對弈
- 標準 15×15 棋盤與五子連線勝負判定。
- 支援悔棋、重新開局與自適應視窗排版。
- 靜態待機時採用引擎省電主迴圈模式（`Until_the_Echo_Response`），大幅降低 CPU/GPU 耗電。

### 2. 區域網路／遠端多人對戰（「總統套房」）
- **開房與連線**：
  - 輸入 `ip:port` 或 `網址:port` 點擊「嘗試敲門」（10 秒內最多自動重試 6 次），或直接點擊「開個總統套房」開房。
  - 支援 **Token 持久化斷線重連**（有效期 60 分鐘），再次開啟大廳時會自動帶入上次成功連線的地址。
  - 支援複製房間分享網址（`https://gomoku.hahenru.com/join?ip=...&port=...`），Android 端支援透過深度連結直接開啟並進入對應房間。
- **NAT 鑿洞與智慧選埠**：
  - 預設從端口 **`13390` ~ `13400`**（共 11 個端口）逐一偵測，避開本機與路由器 UPnP 埠衝突。
  - 內建純 C++ 跨平台真實區網 IP 偵測（自動跳過 AdGuard / VPN 虛擬介面）、UPnP IGD UDP 埠轉發（NAT 鑿洞）與 STUN 外網 IP 查詢，並於大廳顯示 **套房IP（內網）** 與 **摩鐵IP（路由器外網）**。
  - 房主可隨時透過「指定端口（1024~65535）」手動更換監聽端口。
- **房間規則與分隊**：
  - 支援 **1 對 1**、**1 對多**（可選黑子或白子為單人方）、**多對多** 模式，所有模式均允許多人加入並自由選擇黑子、白子、隨機抽選或觀戰。
  - 支援房主指定出戰成員、10 秒進場準備鎖定倒數與人數不足自動中斷回房保護。
- **總統套房對局機制**：
  - **10 秒集體投票落子**：落子方達 **70%** 以上投票即於最高票位置落子；若平票則進入限縮候選點的二次投票，再次平票則隨機擇一。投票過程對對手完全隱藏。
  - **下好離手**：當已鎖定人數達 **70%** 且超過 **50%** 指向同一位置時，無須等待倒數直接落子。
  - **獨立讀秒計時**：雙方各 5 分鐘，單回合內（10 秒內）完成落子往回加 7 秒，超時判負。
  - **集體悔棋與投降**：對手尚未落子前，達 **60%** 同意即可悔棋（依 `(10 + 對手本回合已耗秒數) × 3` 扣時，若扣完低於 10 秒則保底拉回 10 秒並累計警告計數，累計達 5 次後再觸發即判負）；達 **80%** 同意即可直接投降。

### 3. 遊戲設定與致謝
- 支援切換「**遊戲中禁止螢幕暗下**」（Android 端啟用 `KEEP_SCREEN_ON` 與 `WAKE_LOCK`）。
- 設定外框左下角點擊純文字「**致謝**」，可彈出滿版可滾動視窗閱讀 `assets/infomation.txt` 內容（支援滑鼠滾輪、觸控拖曳與 `ESC` 關閉）。

---

## 目錄結構

```text
Gomoku/
├── include/          # 遊戲標頭檔（規則、場景、連線 Session、協定）
├── src/              # 遊戲原始碼（含 Desktop main.cpp 與 Android 橋接）
├── assets/           # 五子棋專屬資源（字體、infomation.txt 等，與引擎資源隔離）
├── android/          # AndroidManifest.xml 與輕量 Java Activity 橋接層
└── Makefile          # Linux / Windows 64-bit / Android APK 三平台建置腳本
```

> **資源合併機制**：編譯打包時，會自動將引擎核心編譯好的 SPIR-V shader（`../assets/shaders/*.spv`）與本專案 `Gomoku/assets/` 合併輸出至執行目錄的 `assets/`，不污染引擎原始資源夾。

---

## 編譯與打包

所有指令皆於專案根目錄（`ProjectGirigara/`）或 `Gomoku/` 目錄下執行（以下以專案根目錄為例，請依機器核心數調整 `-j`）：

### Linux（原生）
```bash
make -j$(nproc) linux-lib-fanchfe
make -C Gomoku -j$(nproc) linux
# 執行
cd Gomoku/build/linux && ./gomoku
```

### Windows 64-bit（Linux 交叉編譯，MinGW-w64 `-mwindows` 無小黑框）
```bash
make -j$(nproc) win64-lib-fanchfe
make -C Gomoku -j$(nproc) win64
```
產出位於 `Gomoku/build/win64_cross/`（已靜態連結 `libgcc`、`libstdc++` 與 `libwinpthread`，不需額外附帶 MinGW DLL）。  
打包發布壓縮檔（僅納入執行必需檔案）：
```bash
cd Gomoku/build/win64_cross && zip -r ../Gomoku-win64.zip gomoku.exe game1.dll fanchfe.dll assets
```

### Android APK（arm64-v8a，minSdk 33 / targetSdk 36）
需先備妥 Android SDK / NDK（預設自動偵測 `~/Android/Sdk`）與 arm64 sysroot：
```bash
make -C Gomoku -j$(nproc) android-apk
```
產出已測試簽名的 APK：`Gomoku/build/android/com.hahenru.gomoku-debug.apk`。

---

## 系統需求與連線提示

- **圖形驅動**：需支援 **Vulkan 1.3**（Windows 端使用顯卡驅動自帶的 `vulkan-1.dll`）。
- **防火牆放行**：開房主機使用 **UDP** 協定（預設端口範圍 `13390~13400`），若區域網路內其他裝置無法連線，請確認系統防火牆（如 Windows Defender 或 Linux `firewalld`）已允許該 UDP 端口或本程式通過。
