# ProjectGirigara UI 系統大綱（UI Specification Overview）

本目錄收錄 `ProjectGirigara` 引擎 `include/UI/` 與 `src/UI/` 全部 **20 個 UI 模組與控制項** 的規格文件。

---

## 1. 架構設計原則

- **純 OOP 節點樹**：所有視覺元件皆繼承自 `UIElement`（進而繼承 `Identifiable`），容器型元件繼承自 `UIContainer`，以 `std::unique_ptr<UIElement>` 進行 RAII 生命週期管理。
- **像素與百分比雙單位**：所有節點皆支援 `UIUnit::Pixels` 與 `UIUnit::Percent`（`100.0f` = 100%，精確至 `0.01%`），搭配 `m_isTransformDirty` 延遲快取遞迴計算全域絕對座標。
- **嚴格解耦輸入**：所有滑鼠與鍵盤輸入一律透過 `EventBus` 與 `InputCode` 派發，嚴禁任何 UI 元件直接耦合 GLFW。
- **純 Vulkan 2D 渲染**：由 `UIRenderer` 統一繪製純色四邊形、平面圓角／膠囊／圓形 SDF、打勾 SDF、文字單通道點陣（CPU 懶烘焙 + GPU 依 `revision` 懶上傳）與離屏紋理。
- **嚴格四層管理**：`UIManager` 由底至頂維護「延遲消亡場景 UI → 當前場景 UI → 系統覆蓋層（Overlay）→ 彈出層（Popup）」。

---

## 2. 類別繼承階層

```text
Identifiable
├── UIManager（獨立四層管理器）
└── UIElement（抽象節點基類）
    ├── UIText（單通道點陣文字）
    ├── UIViewport（離屏 3D/2D 渲染視口）
    ├── UIWindow（可拖曳獨立視窗，內嵌 UIContainer）
    └── UIContainer（通用子節點容器）
        ├── UIPanel（帶背景、邊框、內距之面板）
        │   └── UISettingsMenu（分組分頁設定選單）
        ├── UIButton（按鈕：冷卻、鎖定、邊框、標籤）
        ├── UIToggleBase（雙態切換與互斥/連動基類）
        │   ├── UICheckbox（勾選方塊）
        │   └── UIToggleSwitch（平面膠囊開關 #2bd94e）
        ├── UIInputField（單行輸入框：UTF-8、數值過濾、Android 平台輸入掛鉤）
        ├── UIScrollView（自動剪裁捲動容器）
        ├── UIConsole（虛擬物件池除錯主控台）
        ├── UIHorizontalLayout（水平自動排版容器）
        ├── UIVerticalLayout（垂直自動排版容器）
        └── UISlantedLayout（斜向階梯排版容器）

輔助系統（非 UIElement）：
├── UIRegistry（全域 UUID / Name 單例索引表）
└── UIFactory（屬性表驅動之元件建構工廠）
```

---

## 3. 全組件規格索引

### 核心與管理層
| 組件 | 角色說明 | 規格文件 |
| :--- | :--- | :--- |
| `UIElement` | 所有 UI 控制項的抽象基類（座標、單位、命中測試、髒標記） | [UIElement.md](./UIElement.md) |
| `UIContainer` | 子節點樹管理、焦點、剪裁、穿透與輸入分發 | [UIContainer.md](./UIContainer.md) |
| `UIRegistry` | 全域 UUID 與元件名稱索引單例 | [UIRegistry.md](./UIRegistry.md) |
| `UIManager` | 四層 UI 樹管理、EventBus 綁定、縮放與渲染入口 | [UIManager.md](./UIManager.md) |
| `UIFactory` | 透過字串類型名稱與 `UIPropMap` 動態生成內建／自訂控制項 | [UIFactory.md](./UIFactory.md) |

### 基礎視覺與互動控制項
| 組件 | 角色說明 | 規格文件 |
| :--- | :--- | :--- |
| `UIPanel` | 帶背景色、邊框與 Padding 的容器面板 | [UIPanel.md](./UIPanel.md) |
| `UIText` | FreeType 動態烘焙文字（UTF-32、自適應縮放） | [UIText.md](./UIText.md) |
| `UIButton` | 支援冷卻、鎖定、外框與置中文字標籤的按鈕 | [UIButton.md](./UIButton.md) |
| `UIToggleBase` | 勾選／開關共用狀態機與互斥／連動／半連動關聯系統 | [UIToggleBase.md](./UIToggleBase.md) |
| `UICheckbox` | 平面抗鋸齒打勾方塊（含可選標籤與完整狀態） | [UICheckbox.md](./UICheckbox.md) |
| `UIToggleSwitch` | 平面膠囊型開關（`#2bd94e`、白色圓球、滑動動畫） | [UIToggleSwitch.md](./UIToggleSwitch.md) |
| `UIInputField` | UTF-8 單行輸入框（游標閃爍、僅數字、平台軟鍵盤掛鉤） | [UIInputField.md](./UIInputField.md) |

### 排版與捲動容器
| 組件 | 角色說明 | 規格文件 |
| :--- | :--- | :--- |
| `UIScrollView` | 自動剪裁邊界與垂直捲動容器 | [UIScrollView.md](./UIScrollView.md) |
| `UIHorizontalLayout` | 水平自動排列容器（支援 `fitHeight`） | [UIHorizontalLayout.md](./UIHorizontalLayout.md) |
| `UIVerticalLayout` | 垂直自動排列容器（支援 `fitWidth`） | [UIVerticalLayout.md](./UIVerticalLayout.md) |
| `UISlantedLayout` | 階梯式 X 軸斜向偏移排版容器 | [UISlantedLayout.md](./UISlantedLayout.md) |

### 複合與引擎內建元件
| 組件 | 角色說明 | 規格文件 |
| :--- | :--- | :--- |
| `UIWindow` | 可拖曳、帶標題列與關閉鈕、支援邊界約束與置頂的浮動視窗 | [UIWindow.md](./UIWindow.md) |
| `UIViewport` | 內嵌 `VulkanRenderTarget` 離屏渲染指定 `SceneID` 的視口 | [UIViewport.md](./UIViewport.md) |
| `UIConsole` | 固定物件池 + 動態折行 + 著色器氣泡背景的除錯主控台 | [UIConsole.md](./UIConsole.md) |
| `UISettingsMenu` | 支援分組與排序權重動態註冊分頁的設定選單 | [UISettingsMenu.md](./UISettingsMenu.md) |
