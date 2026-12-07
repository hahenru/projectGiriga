# UIRegistry 規格說明

- **標頭檔**：`include/UI/UIRegistry.h`（Header-only 單例）
- **繼承**：無

## 定位與職責
全域 UI 節點註冊中心，提供執行緒安全的 UUID 生成與 `O(1)` 雜湊表查詢（依 UUID 或元件名稱），供 `UIManager` 與除錯工具快速定位任意存活中的 `UIElement`。

## 核心介面
- `UIRegistry::getInstance()`：取得單例。
- `generateUUID()`：透過 `std::atomic<uint64_t>` 自 1 起遞增產生全域唯一 ID（0 代表無效）。
- `registerElement(uint64_t uuid, const std::string& name, UIElement* element)`
- `unregisterElement(uint64_t uuid, const std::string& name)`：於 `UIElement` 解構或改名時安全註銷，會比對指標避免誤刪同名新物件。
- `findByName(const std::string& name)` / `findByUUID(uint64_t uuid)`
