# EventBus 規格說明

對應標頭：`include/Event/EventBus.h`、`include/Event/Event.h`

---

## 1. 角色與設計目標

`EventBus` 是 Project Girigara 的全域事件分派中樞，負責在引擎核心動態庫（`libfanchfe.so` / `fanchfe.dll`）與各遊戲動態庫（如 `libgame1.so` / `game1.dll`）之間進行解耦通訊，支援：

- **一般訂閱與優先訂閱**（`subscribe<T>` / `subscribePriority<T>`）
- **依訂閱憑證或擁有者一鍵退訂**（`unsubscribe` / `unsubscribeByOwner`）
- **同步立即派發**（`publish`）與**跨執行緒非同步佇列派發**（`enqueue` + `dispatchQueued`）
- **事件版本號與喚醒回調**（`getEventVersion` / `setEnqueueWakeupCallback`，供 `Until_the_Echo_Response` 事件阻塞模式喚醒主迴圈）

---

## 2. 事件型別鍵值設計（跨動態庫相容性）

目前 `m_subscribers` 採用 **`std::string(typeid(T).name())`** 作為事件分派表的鍵值（取代原本的 `std::type_index`）。

### 採用原因
- 在 Android NDK（`libc++`）跨 `.so` 邊界（包含 `sideload_provider_first` 或 `RTLD_LOCAL` 載入情境）下，header-only 事件類別（例如 `NetPacketReceivedEvent`、`NetSendPacketEvent`）會在引擎 `.so` 與遊戲 `.so` 各自生成一份弱符號 `typeinfo`。
- `std::type_index` 的雜湊與相等比較在該環境下依賴 `type_info` 指標位址，會導致跨 `.so` 發布與訂閱失配（例如主機端收不到封包而觸發 Token 驗證逾時）。
- 改採 `typeid(T).name()` 字串鍵後，同一編譯器 ABI 下各動態庫對同一事件型別會產出一致的型別名稱字串，徹底消除跨 `.so` / `.dll` RTTI 指標失配問題。

---

## 3. 未來演進註記（反射系統擴充）

> [!NOTE]
> **此處的型別鍵值實作未來可能需要修改，以應對更龐大的反射用途。**
>
> - 目前使用 `std::string(typeid(T).name())` 屬於輕量過渡方案，仍依賴 C++ RTTI 與編譯器 mangled name，且每次查詢需構造/比對字串。
> - 未來若專案導入完整的**自訂反射系統（Reflection System）**（例如統一的編譯期型別 ID / 64-bit 型別雜湊、跨語言腳本事件橋接、序列化與編輯器檢視器、事件繼承階層分派等），應將 `EventBus` 的鍵值升級為反射系統核發的穩定 `TypeID`（零字串配置、跨 ABI 一致、支援動態註冊與反射查詢）。
