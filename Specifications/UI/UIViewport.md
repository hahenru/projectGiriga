# UIViewport 規格說明

- **標頭檔**：`include/UI/UIViewport.h`
- **實作檔**：`src/UI/UIViewport.cpp`
- **繼承**：`UIElement`

## 定位與職責
引擎編輯器與多場景渲染專用的**離屏視口控制項**。內部持有專屬的 `VulkanRenderTarget`（含 `VK_FORMAT_D32_SFLOAT` 深度緩衝），可在主迴圈 Pass 1 將指定 `SceneID` 的 3D/2D 世界離屏渲染至貼圖，再於 Pass 2 由 `UIManager` 合成顯示於視窗或 `UIWindow` 中。

## 核心介面
- **建構**：`UIViewport(x, y, width, height, VulkanContext&, UIRenderer&, SceneID targetScene = 0)`
- **目標場景**：`setTargetScene(SceneID)` / `getTargetScene()`
- **雙階段渲染**：
  - Pass 1：`renderSceneOffscreen(VkCommandBuffer cmd, SceneManager&, WorldRenderer&)`
  - Pass 2：`render(UIRenderer&)`（透過 `UIRenderer::drawTexture` 繪製離屏渲染結果）
- **輸入**：`handleMouseMove` / `handleMouseButton`。
