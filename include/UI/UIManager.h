#ifndef GIRIGARA_UI_UI_MANAGER_H
#define GIRIGARA_UI_UI_MANAGER_H

#include <Core/Export.h>
#include <Core/Identifiable.h>
#include <UI/UIContainer.h>
#include <UI/UIFactory.h>
#include <UI/SceneTransitionRenderer.h>
#include <Renderer/UIRenderer.h>
#include <Resource/IResourceManager.h>
#include <Event/EventBus.h>
#include <System/LoggerSystem.h>
#include <memory>
#include <vector>
#include <string>
#include <unordered_map>
#include <cstdint>

struct DyingUIEntry {
    std::unique_ptr<UIContainer> tree;
    float currentLifetime = 0.0f;
    float maxLifetime = 0.25f;
    bool renderable = true; // 轉場遮蔽後的靜默釋放設為 false：保留防 UAF 延遲但不渲染
};

class GIRIGARA_API UIManager : public Identifiable {
public:
    UIManager(VulkanContext& vkCtx, VkFormat colorFormat,
              EventBus& eventBus,
              IResourceManager& resources,
              float screenWidth, float screenHeight);

    ~UIManager() override;

    UIManager(const UIManager&) = delete;
    UIManager& operator=(const UIManager&) = delete;

    // 通用全域覆蓋層掛載介面（供 Engine 內建 Console、開發者視窗、設定選單使用）
    template <typename T, typename... Args>
    T* emplaceOverlay(Args&&... args) {
        return m_overlayUI.emplaceChild<T>(std::forward<Args>(args)...);
    }
    void addOverlay(std::unique_ptr<UIElement> overlay);
    void bringOverlayToFront(UIElement* overlay);

    // 轉場渲染器與過場圖片/影片註冊介面（對應第 3 層轉場層）
    void registerTransitionRenderer(const std::string& key, std::unique_ptr<ISceneTransitionRenderer> renderer);
    void registerInterstitialVisual(const std::string& key, std::unique_ptr<IInterstitialVisual> visual);
    void bindInterstitialImage(const std::string& key, const std::string& imageResourceKey);
    bool isTransitioning() const noexcept { return m_transitionActive; }

    // 預留給未來的右鍵選單 / Tooltip 等最頂層彈出物
    UIContainer& getPopupLayer() { return m_popupUI; }
    UIContainer& getRootUI() { return m_overlayUI; }
    UIFactory& getFactory() { return m_factory; }

    // 樹狀節點查詢與通用工廠建立
    UIElement* findElementByName(const std::string& name);
    UIElement* findElementByID(uint64_t id);
    UIElement* createElement(const std::string& typeName, const UIPropMap& props = {}, UIContainer* parent = nullptr);

    void onWindowResize(float width, float height);
    void update(float dt);
    void render(VkCommandBuffer cmd);
    bool hasDyingSceneUI() const noexcept { return !m_dyingSceneUI.empty(); }
    UIRenderer& getRenderer() { return m_renderer; }

    IResourceManager& getResources() { return m_resources; }

private:
    void bindEvents();
    void renderTransitionLayer();
    void syncActiveInterstitialVisual(bool shouldShow, const std::string& key);

    UIRenderer m_renderer;
    EventBus& m_eventBus;
    IResourceManager& m_resources;
    UIFactory m_factory;

    // 嚴格分層的五層結構（由底到頂）
    std::vector<DyingUIEntry> m_dyingSceneUI;                      // 1) 延遲消亡場景 UI（防 UAF）
    std::unique_ptr<UIContainer> m_activeSceneUI{nullptr};         // 2) 當前場景 UI
    std::unique_ptr<UIContainer> m_transitionInterstitialUI{nullptr}; // 3) 轉場畫面層（預載過場場景 UI）
    UIContainer m_overlayUI;                                       // 4) 引擎/系統覆蓋層（Console、開發者視窗、設定選單）
    UIContainer m_popupUI;                                         // 5) 最頂層彈出層（右鍵選單等）

    // 第 3 層轉場狀態與渲染器/過場視覺註冊表
    std::unordered_map<std::string, std::unique_ptr<ISceneTransitionRenderer>> m_transitionRenderers;
    std::unordered_map<std::string, std::unique_ptr<IInterstitialVisual>> m_interstitialVisuals;
    bool m_transitionActive = false;
    TransitionPhase m_transitionPhase = TransitionPhase::None;
    float m_transitionProgress = 0.0f;
    float m_transitionLoadProgress = 1.0f;
    std::string m_transitionRendererKey = "fade";
    std::string m_transitionInterstitialKey;
    bool m_transitionShowInterstitial = false;
    std::string m_activeVisualKey;

    float m_screenWidth = 800.0f;
    float m_screenHeight = 600.0f;
};

#endif // GIRIGARA_UI_UI_MANAGER_H
