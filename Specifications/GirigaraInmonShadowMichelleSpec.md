# Girigara-Inmon-Shadow-Michelle 規格說明書

## 1. 定位與用途

`Girigara-Inmon-Shadow-Michelle`（位於 `tool-chine/Girigara-Inmon-Shadow-Michelle/`）是 `ProjectGirigara` 專屬的跨平台 **Android APK 確定性簽章、封裝對齊與金鑰輪替血統書工具**，同時提供**獨立 CLI 執行檔**與**純 C++23 動態函式庫**（`.so` / `.dll`）。

本工具整合 OpenSSL 3.x 與 `miniz`，用於完全取代 Android 建置流程中的 4 個外部工具：

| 被取代的外部工具 | 本工具對應能力 |
| :--- | :--- |
| **`keytool`** | 以 `PBKDF2-HMAC-SHA512` 確定性衍生 RSA-2048 私鑰與 X.509 自簽憑證（PKCS#12 / `.p12`，採 OpenSSL 3 預設 AES-256-CBC / PBES2），確保相同種子與參數永遠產生相同憑證指紋。 |
| **`zip`** | 使用 `miniz` 讀取 `aapt2 link` 產出的基礎 APK，合併 staging 目錄（`lib/*.so`、`classes.dex`、`assets/` 等），並以固定時間戳記輸出可重現的確定性 ZIP。 |
| **`zipalign`** | 封裝時透過 Local File Header `extra field` 自動完成對齊：`*.so` 一律採 `STORE` 不壓縮並對齊至 **16 KiB（16384 bytes）**（同時相容傳統 4 KiB 與 Android 15/16 的 16 KiB 分頁規範）；`*.arsc` 與其餘不壓縮檔對齊至 **4 bytes**。 |
| **`apksigner`** | 原生實作 **APK Signature Scheme v3（`0xf05368c0`）** 簽章器與 **AOSP `SigningCertificateLineage` v1（`0x3eff39d1`）** 二進位血統書生成器，**嚴格不寫入 v1 與 v2 簽章區塊**。 |

> **編譯依賴**：僅需支援 C++23 的 GCC/MinGW-w64、`OpenSSL 3.x`（`-lssl -lcrypto`）與 `miniz`（`-lminiz`）。建置產物位於 `build/tool-chine/Girigara-Inmon-Shadow-Michelle/{linux,win64,win64-cross}/`。

---

## 2. 動態庫匯出函數（C++23 ABI）

標頭檔：`tool-chine/Girigara-Inmon-Shadow-Michelle/GirigaraInmonShadowMichelle.hpp`

所有公開函式皆於 `extern "C++"` 下透過 `__asm__` 與 GCC `__attribute__((alias))` 以固定中文符號名稱匯出，回傳 `bool`（`true` 表示成功，`false` 表示失敗並輸出錯誤至 `stderr`）：

| 匯出符號名稱 | 內部本名 | 用途 |
| :--- | :--- | :--- |
| `葞血邇星期天造形師` | `genDebuggingKeystore` | 生成確定性 Debug 用 PKCS#12（`.p12`）金鑰庫 |
| `葞血邇星期二造形師` | `genReleaseKeystore` | 生成確定性 Release 用 PKCS#12（`.p12`）金鑰庫 |
| `葞血邇星期天賦形師` | `signDebugKey` | 對 APK 自動 4B/16KiB 對齊並以 Debug 金鑰執行純 v3 簽章（選填血統書） |
| `葞血邇星期二賦形師` | `signReleaseKey` | 對 APK 自動 4B/16KiB 對齊並以 Release 金鑰執行純 v3 簽章（選填血統書） |
| `天堂路由器` | `lineageRouterGirigara` | 依多代 `.p12` 金鑰庫生成 AOSP v1 二進位血統書（`SigningCertificateLineage`） |

### 2.1 金鑰庫生成函數簽名

```cpp
bool 葞血邇星期天造形師( // genDebuggingKeystore
    const std::string& keystorePath,   // 輸出的 .p12 路徑
    const std::string& password,       // 金鑰庫密碼
    const std::string& customSeed,     // 確定性私鑰衍生種子（不可為空）
    const std::string& keyAlias,       // 金鑰別名
    int pbkdf2Iterations,              // PBKDF2-HMAC-SHA512 迭代次數（Debug 建議 10000）
    std::int64_t serialNumber,         // X.509 憑證序號（正整數）
    const std::string& notBeforeUtc,   // 保留參數（實際時間以 notBeforeEpoch 為準）
    std::time_t notBeforeEpoch,        // 憑證生效 Unix Timestamp（依 RFC 5280 自動編碼）
    int validDays,                     // 憑證有效天數（例如 10000 天）
    const std::string& countryCode,    // 國家代碼 C（嚴格 2 碼 ISO 3166-1 alpha-2）
    const std::string& organization,   // 組織名稱 O（支援 UTF-8，可為空）
    const std::string& commonName,     // 擁有者名稱 CN（支援 UTF-8）
    const std::string& saltPrefix      // Salt 前綴，用於隔離不同專案或環境的金鑰空間
);

bool 葞血邇星期二造形師( // genReleaseKeystore
    const std::string& keystorePath,
    const std::string& password,
    const std::string& secretSeed,     // Release 機密種子（建議搭配 pbkdf2Iterations = 600000）
    const std::string& keyAlias,
    int pbkdf2Iterations,
    std::int64_t serialNumber,
    const std::string& notBeforeUtc,
    std::time_t notBeforeEpoch,
    int validDays,
    const std::string& countryCode,
    const std::string& organization,
    const std::string& commonName,
    const std::string& saltPrefix
);
```

### 2.2 APK 純 v3 簽章函數簽名

```cpp
bool 葞血邇星期天賦形師( // signDebugKey
    const std::string& keystorePath,    // .p12 金鑰庫路徑
    const std::string& password,        // 金鑰庫密碼
    const std::string& keyAlias,        // 金鑰別名
    const std::string& unsignedApkPath, // 未簽章輸入 APK（內部會自動重新對齊並剝離舊簽章）
    const std::string& signedApkPath,   // 輸出已簽章 APK 路徑
    const std::string& lineagePath,     // 選填：血統書檔案路徑（無輪替時傳空字串 ""）
    int rotationMinSdkVersion           // v3 Signer 的 minSdkVersion（< 28 時預設為 28）
);

bool 葞血邇星期二賦形師( // signReleaseKey
    const std::string& keystorePath,
    const std::string& password,
    const std::string& keyAlias,
    const std::string& unsignedApkPath,
    const std::string& signedApkPath,
    const std::string& lineagePath,
    int rotationMinSdkVersion
);
```

### 2.3 血統書生成函數簽名

```cpp
bool 天堂路由器( // lineageRouterGirigara
    const std::string& outputLineagePath,               // 輸出二進位血統書路徑（如 lineage.bin）
    const std::vector<std::string>& keystorePaths,      // 依世代排序：[0]=創始舊金鑰, [1]=第一代新金鑰...（至少 2 把）
    const std::vector<std::string>& passwords,          // 對應每把金鑰庫的密碼
    const std::vector<std::string>& keyAliases,         // 對應每把金鑰庫的別名
    const std::vector<std::uint32_t>& capabilitiesFlags // 權限遮罩陣列（0x1F = 全權限繼承）
);
```

---

## 3. CLI 指令總覽

獨立執行檔支援 6 種指令模式（以下以 `<michelle>` 代表對應平台執行檔路徑）：

### 3.1 `gen-debug` — 生成確定性 Debug 金鑰庫
```bash
<michelle> gen-debug <keystore.p12> <password> [customSeed] [CN]
```
- 預設值：`keyAlias = "devkey"`、`pbkdf2Iterations = 10000`、`validDays = 10000`、`countryCode = "TW"`、`saltPrefix = "Girigara-Sunday-Dev::v1"`。
- 若省略 `customSeed` / `CN`，將套用內建開發預設值。

### 3.2 `gen-release` — 生成確定性 Release 金鑰庫
```bash
<michelle> gen-release <keystore.p12> <password> <secretSeed> [CN]
```
- `secretSeed` 為必填參數。
- 預設值：`keyAlias = "releasekey"`、`pbkdf2Iterations = 600000`、`validDays = 10000`、`countryCode = "TW"`、`saltPrefix = "Girigara-Tuesday-Release::v1"`。

### 3.3 `pack` — 以 `miniz` 合併封裝並執行 4B / 16 KiB 對齊
```bash
<michelle> pack <base.apk> <stage_dir> <aligned_out.apk>
```
- 讀取 `aapt2 link` 產出的 `<base.apk>`，自動清除任何舊 `META-INF` v1 簽章檔，合併 `<stage_dir>` 內所有檔案（如 `lib/arm64-v8a/*.so`、`classes.dex`、`assets/`）。
- `*.so` 自動不壓縮並對齊 16 KiB；`*.arsc` 對齊 4 bytes；其餘檔案以 Raw DEFLATE 壓縮並固定時間戳記。

### 3.4 `sign-debug` — 以 Debug 金鑰執行純 v3 簽章
```bash
<michelle> sign-debug <keystore.p12> <password> <unsigned.apk> <signed.apk> [lineage.bin]
```
- 預設使用 `keyAlias = "devkey"` 與 `rotationMinSdkVersion = 33`。
- 簽章前會自動在記憶體中確保 ZIP 對齊並剝離舊簽章區塊，最後僅寫入 APK Signature Scheme v3 區塊與 4096-byte Verity Padding。

### 3.5 `sign-release` — 以 Release 金鑰執行純 v3 簽章
```bash
<michelle> sign-release <keystore.p12> <password> <unsigned.apk> <signed.apk> [lineage.bin]
```
- 預設使用 `keyAlias = "releasekey"` 與 `rotationMinSdkVersion = 33`。

### 3.6 `lineage` — 生成兩代血統書（`SigningCertificateLineage` v1）
```bash
<michelle> lineage <out_lineage.bin> <old.p12> <old_pass> <old_alias> <new.p12> <new_pass> <new_alias>
```
- 預設賦予新舊節點 `capabilities = 0x1F`（`INSTALLED_DATA | SHARED_USER_ID | PERMISSION | ROLLBACK | AUTH`）。
- 若需串接 3 代以上金鑰，請透過動態庫呼叫 `天堂路由器`。

---

## 4. 專案 Makefile 整合

根目錄 `PROVIDER.mk` 與 `Gomoku/Makefile`（Windows 與 Linux 皆適用）已自動串接本工具，建置 APK 時可透過以下變數覆寫簽章設定：

- **Provider APK**（`make android-provider-apk`）：
  - `ANDROID_PROVIDER_KEY_SEED`（預設 `GirigaraProviderDebugSeed_2026`）
  - `ANDROID_PROVIDER_KEY_PASS`（預設 `android`）
  - `ANDROID_PROVIDER_LINEAGE`（選填，預設為空）
- **Gomoku APK**（`make -C Gomoku android-apk`）：
  - `ANDROID_KEY_SEED`（預設 `GomokuDebugSeed_2026`）
  - `ANDROID_KEY_PASS`（預設 `android`）
  - `ANDROID_LINEAGE`（選填，預設為空）

---

## 5. 安全與規範備註

- **僅支援 Android 9+（實務對齊本專案 minSdk 33 / Android 13+）**：因刻意不寫入 v1/v2 區塊，僅支援 v3 的系統可驗證安裝。
- **種子等同私鑰**：由於私鑰完全由 `seed` 與參數確定性衍生，正式發布用的 `secretSeed` 必須以與私鑰同等的機密等級妥善保管，切勿寫入公開版本控制。
