#include <UI/UIButton.h>
#include <UI/UIInputField.h>
#include <UI/UIText.h>
#include <UI/UIManager.h>
#include <UI/UIWindow.h>
#include <Event/Event.h>

namespace {
    // 遞迴搜尋 UIContainer 樹
    UIElement* findInTreeByName(UIContainer& root, const std::string& name) {
        if (root.getName() == name) return &root;
        for (const auto& child : root.getChildren()) {
            if (!child) continue;
            if (child->getName() == name) return child.get();
            if (auto* container = dynamic_cast<UIContainer*>(child.get())) {
                if (auto* found = findInTreeByName(*container, name)) {
                    return found;
                }
            }
        }
        return nullptr;
    }

    UIElement* findInTreeByID(UIContainer& root, uint64_t id) {
        if (root.getID().get() == id) return &root;
        for (const auto& child : root.getChildren()) {
            if (!child) continue;
            if (child->getID().get() == id) return child.get();
            if (auto* container = dynamic_cast<UIContainer*>(child.get())) {
                if (auto* found = findInTreeByID(*container, id)) {
                    return found;
                }
            }
        }
        return nullptr;
    }

    // 輔助函數
    void clampWindowsInContainer(UIContainer& container, float screenW, float screenH) {
        for (const auto& child : container.getChildren()) {
            if (!child) continue;
            if (auto* win = dynamic_cast<UIWindow*>(child.get())) {
                win->clampPosition(screenW, screenH);
                win->markTransformDirty();
            } else if (auto* subContainer = dynamic_cast<UIContainer*>(child.get())) {
                clampWindowsInContainer(*subContainer, screenW, screenH);
            }
        }
    }
}

UIManager::UIManager(VulkanContext& vkCtx, VkFormat colorFormat,
                     EventBus& eventBus,
                     IResourceManager& resources,
                     float screenWidth, float screenHeight)
    : m_renderer(vkCtx, colorFormat, screenWidth, screenHeight),
      m_eventBus(eventBus),
      m_resources(resources),
      m_screenWidth(screenWidth),
      m_screenHeight(screenHeight) {

    // 預先建立一個空的預設場景容器，確保任何時候呼叫 CreateUI 都不會誤塞進 m_overlayUI
    m_activeSceneUI = std::make_unique<UIContainer>(0.0f, 0.0f, screenWidth, screenHeight);
    m_activeSceneUI->setPassThrough(true);

    m_overlayUI.setPosition(0.0f, 0.0f);
    m_overlayUI.setSize(screenWidth, screenHeight);
    m_overlayUI.setPassThrough(true);

    m_popupUI.setPosition(0.0f, 0.0f);
    m_popupUI.setSize(screenWidth, screenHeight);
    m_popupUI.setPassThrough(true);

    // 註冊內建預設淡入淡出轉場渲染器
    registerTransitionRenderer("fade", std::make_unique<FadeTransitionRenderer>());

    bindEvents();
    m_factory.registerBuiltinTypes();
}

UIManager::~UIManager() {
    syncActiveInterstitialVisual(false, {});
    m_eventBus.unsubscribeByOwner(getID());
}

void UIManager::addOverlay(std::unique_ptr<UIElement> overlay) {
    if (overlay) {
        m_overlayUI.addChild(std::move(overlay));
    }
}

void UIManager::bringOverlayToFront(UIElement* overlay) {
    if (overlay) {
        m_overlayUI.bringToFront(overlay);
        m_overlayUI.setFocusedElement(overlay);
    }
}

void UIManager::registerTransitionRenderer(const std::string& key,
                                           std::unique_ptr<ISceneTransitionRenderer> renderer) {
    if (!key.empty() && renderer) {
        m_transitionRenderers[key] = std::move(renderer);
    }
}

void UIManager::registerInterstitialVisual(const std::string& key,
                                           std::unique_ptr<IInterstitialVisual> visual) {
    if (!key.empty() && visual) {
        m_interstitialVisuals[key] = std::move(visual);
    }
}

void UIManager::bindInterstitialImage(const std::string& key, const std::string& imageResourceKey) {
    if (!key.empty() && !imageResourceKey.empty()) {
        registerInterstitialVisual(key, std::make_unique<ImageInterstitialVisual>(m_resources, imageResourceKey));
    }
}

void UIManager::syncActiveInterstitialVisual(bool shouldShow, const std::string& key) {
    const std::string nextKey = shouldShow ? key : std::string{};
    if (m_activeVisualKey == nextKey) return;

    if (!m_activeVisualKey.empty()) {
        auto it = m_interstitialVisuals.find(m_activeVisualKey);
        if (it != m_interstitialVisuals.end() && it->second) {
            it->second->onHide();
        }
    }

    m_activeVisualKey = nextKey;

    if (!m_activeVisualKey.empty()) {
        auto it = m_interstitialVisuals.find(m_activeVisualKey);
        if (it != m_interstitialVisuals.end() && it->second) {
            it->second->onShow();
        }
    }
}

void UIManager::onWindowResize(float width, float height) {
    if (width <= 0.0f || height <= 0.0f) return;
    m_screenWidth = width;
    m_screenHeight = height;
    m_renderer.setScreenSize(width, height);

    if (m_activeSceneUI) {
        m_activeSceneUI->setSize(width, height);
        m_activeSceneUI->markTransformDirty();
    }

    if (m_transitionInterstitialUI) {
        m_transitionInterstitialUI->setSize(width, height);
        m_transitionInterstitialUI->markTransformDirty();
    }

    m_overlayUI.setSize(width, height);
    for (auto& child : m_overlayUI.getChildren()) {
        // 全螢幕覆蓋型元件（如 Console、全螢幕設定頁）自動同步縮放
        if (child && child->getLocalX() == 0.0f && child->getLocalY() == 0.0f) {
            child->setSize(width, height);
        }
    }
    clampWindowsInContainer(m_overlayUI, width, height);
    m_overlayUI.markTransformDirty();

    m_popupUI.setSize(width, height);
    m_popupUI.markTransformDirty();
}

void UIManager::bindEvents() {
    // A. 場景 UI 移交事件（支援混合式堆疊 SuspendInMemory 暫存舊 UI，以及轉場遮蔽後的靜默釋放防 UAF）
    m_eventBus.subscribe<SceneUIChangedEvent>([this](SceneUIChangedEvent& e) {
        if (m_activeSceneUI) {
            if (e.outSuspendedUI != nullptr) {
                *e.outSuspendedUI = std::move(m_activeSceneUI);
            } else {
                m_dyingSceneUI.push_back({ std::move(m_activeSceneUI), 0.0f, 0.25f, !e.silentDisposeOld });
            }
        }

        m_activeSceneUI = std::move(e.uiTree);
        if (!m_activeSceneUI) {
            m_activeSceneUI = std::make_unique<UIContainer>(0.0f, 0.0f, m_screenWidth, m_screenHeight);
        }
        m_activeSceneUI->setPosition(0.0f, 0.0f);
        m_activeSceneUI->setSize(m_screenWidth, m_screenHeight);
        m_activeSceneUI->setPassThrough(true);
        m_activeSceneUI->markTransformDirty();
    }, getID());

    // A2. 轉場狀態同步事件（由 SceneManager 推送）
    m_eventBus.subscribe<SceneTransitionStateEvent>([this](SceneTransitionStateEvent& e) {
        m_transitionActive = e.active;
        m_transitionPhase = e.phase;
        m_transitionProgress = e.progress;
        m_transitionLoadProgress = e.loadProgress;
        m_transitionRendererKey = e.rendererKey.empty() ? "fade" : e.rendererKey;
        m_transitionInterstitialKey = e.interstitialKey;
        m_transitionShowInterstitial = e.active && e.showInterstitial;
        syncActiveInterstitialVisual(m_transitionShowInterstitial, m_transitionInterstitialKey);
    }, getID());

    // A3. 預載過場場景 UI 掛載/歸還事件（僅作用於第 3 層轉場層）
    m_eventBus.subscribe<InterstitialUIChangedEvent>([this](InterstitialUIChangedEvent& e) {
        if (m_transitionInterstitialUI && e.outReturnUI != nullptr) {
            *e.outReturnUI = std::move(m_transitionInterstitialUI);
        }
        m_transitionInterstitialUI = std::move(e.uiTree);
        if (m_transitionInterstitialUI) {
            m_transitionInterstitialUI->setPosition(0.0f, 0.0f);
            m_transitionInterstitialUI->setSize(m_screenWidth, m_screenHeight);
            m_transitionInterstitialUI->setPassThrough(true);
        }
    }, getID());

    // B. 視窗縮放事件
    m_eventBus.subscribe<WindowResizeEvent>([this](WindowResizeEvent& e) {
        onWindowResize(static_cast<float>(e.width), static_cast<float>(e.height));
    }, getID());

    // C. 滑鼠移動事件派發（由頂層往下：Popup -> Overlay -> TransitionLayer -> Scene）
    m_eventBus.subscribe<MouseMovedEvent>([this](MouseMovedEvent& e) {
        if (m_popupUI.handleMouseMove(e.x, e.y)) return;
        if (m_overlayUI.handleMouseMove(e.x, e.y)) {
            clampWindowsInContainer(m_overlayUI, m_screenWidth, m_screenHeight);
            return;
        }
        // 第 3 層轉場層：轉場期間鎖定下層場景滑鼠移動
        if (m_transitionActive) return;

        if (m_activeSceneUI && m_activeSceneUI->isVisible()) {
            if (m_activeSceneUI->handleMouseMove(e.x, e.y)) {
                clampWindowsInContainer(*m_activeSceneUI, m_screenWidth, m_screenHeight);
            }
        }
    }, getID());

    // D. 滑鼠點擊事件派發（由頂層往下：Popup -> Overlay -> TransitionLayer -> Scene）
    m_eventBus.subscribePriority<MouseButtonEvent>([this](MouseButtonEvent& e) {
        if (m_popupUI.handleMouseButton(e.button, e.action, e.mods, e.x, e.y)) {
            e.isHandled = true;
            return;
        }

        if (m_overlayUI.handleMouseButton(e.button, e.action, e.mods, e.x, e.y)) {
            e.isHandled = true;
            return;
        }

        // 第 3 層轉場層：轉場期間吞掉點擊，防止誤觸舊場景或連點重入
        if (m_transitionActive) {
            e.isHandled = true;
            return;
        }

        if (m_activeSceneUI && m_activeSceneUI->isVisible()) {
            if (m_activeSceneUI->handleMouseButton(e.button, e.action, e.mods, e.x, e.y)) {
                e.isHandled = true;
            }
        }
    }, getID());

    // E. 系統返回 / 預測返回事件派發（第一關：由頂層往下 Popup -> Overlay -> TransitionLayer -> ActiveSceneUI）
    m_eventBus.subscribePriority<BackNavigationEvent>([this](BackNavigationEvent& e) {
        const int phase = static_cast<int>(e.phase);
        if (m_popupUI.handleBackNavigation(phase, e.progress, e.swipeEdge)) {
            e.isHandled = true;
            return;
        }
        if (m_overlayUI.handleBackNavigation(phase, e.progress, e.swipeEdge)) {
            e.isHandled = true;
            return;
        }
        // 第 3 層轉場層：轉場期間封鎖系統返回與 Android 預測返回
        if (m_transitionActive) {
            e.isHandled = true;
            e.isBlocked = true;
            return;
        }
        if (m_activeSceneUI && m_activeSceneUI->isVisible()) {
            if (m_activeSceneUI->handleBackNavigation(phase, e.progress, e.swipeEdge)) {
                e.isHandled = true;
                if (m_activeSceneUI->isBackNavigationBlocked()) {
                    e.isBlocked = true;
                }
            }
        }
    }, getID());
}

void UIManager::update(float dt) {
    m_popupUI.update(dt);
    m_overlayUI.update(dt);

    if (m_transitionShowInterstitial) {
        if (m_transitionInterstitialUI) {
            m_transitionInterstitialUI->update(dt);
        }
        if (!m_activeVisualKey.empty()) {
            auto it = m_interstitialVisuals.find(m_activeVisualKey);
            if (it != m_interstitialVisuals.end() && it->second) {
                it->second->update(dt, m_transitionLoadProgress);
            }
        }
    }

    if (m_activeSceneUI) {
        m_activeSceneUI->update(dt);
    }

    for (auto it = m_dyingSceneUI.begin(); it != m_dyingSceneUI.end();) {
        it->currentLifetime += dt;
        if (it->renderable && it->tree) {
            it->tree->update(dt);
        }
        if (it->currentLifetime >= it->maxLifetime) {
            it = m_dyingSceneUI.erase(it);
        } else {
            ++it;
        }
    }
}

void UIManager::renderTransitionLayer() {
    // 1) 若處於過場畫面階段，先繪製預載過場場景 UI 或綁定的過場圖片/影片
    if (m_transitionShowInterstitial) {
        if (m_transitionInterstitialUI && m_transitionInterstitialUI->isVisible()) {
            m_transitionInterstitialUI->render(m_renderer);
        } else if (!m_transitionInterstitialKey.empty()) {
            auto visIt = m_interstitialVisuals.find(m_transitionInterstitialKey);
            if (visIt != m_interstitialVisuals.end() && visIt->second) {
                visIt->second->render(m_renderer, m_screenWidth, m_screenHeight, m_transitionLoadProgress);
            } else if (m_resources.has<ImageResource>(m_transitionInterstitialKey)) {
                m_renderer.drawImage(0.0f, 0.0f, m_screenWidth, m_screenHeight,
                                     m_resources.get<ImageResource>(m_transitionInterstitialKey));
            } else {
                m_renderer.drawQuad(0.0f, 0.0f, m_screenWidth, m_screenHeight, 0.0f, 0.0f, 0.0f, 1.0f);
            }
        }
    }

    // 2) 繪製轉場過渡動畫（可抽換渲染器，未找到時退回預設 "fade"）
    ISceneTransitionRenderer* renderer = nullptr;
    if (auto it = m_transitionRenderers.find(m_transitionRendererKey); it != m_transitionRenderers.end()) {
        renderer = it->second.get();
    } else if (auto fallback = m_transitionRenderers.find("fade"); fallback != m_transitionRenderers.end()) {
        renderer = fallback->second.get();
    }

    if (renderer) {
        renderer->render(m_renderer, m_transitionPhase, m_transitionProgress,
                         m_transitionLoadProgress, m_screenWidth, m_screenHeight);
    }
}

void UIManager::render(VkCommandBuffer cmd) {
    m_renderer.begin(cmd);
    // 1) 延遲消亡場景 UI（防 UAF；靜默釋放條目不渲染）
    for (auto& entry : m_dyingSceneUI) {
        if (entry.renderable && entry.tree) {
            entry.tree->render(m_renderer);
        }
    }
    // 2) 當前場景 UI
    if (m_activeSceneUI && m_activeSceneUI->isVisible()) {
        m_activeSceneUI->render(m_renderer);
    }
    // 3) 轉場畫面層（位於場景 UI 之上、引擎覆蓋層之下）
    if (m_transitionActive) {
        renderTransitionLayer();
    }
    // 4) 引擎/系統覆蓋層（Console、開發者視窗、設定選單）
    m_overlayUI.render(m_renderer);
    // 5) 最頂層彈出層（右鍵選單等）
    m_popupUI.render(m_renderer);
    m_renderer.end();
}

UIElement* UIManager::findElementByName(const std::string& name) {
    if (m_activeSceneUI) {
        if (auto* found = findInTreeByName(*m_activeSceneUI, name)) return found;
    }
    if (m_transitionInterstitialUI) {
        if (auto* found = findInTreeByName(*m_transitionInterstitialUI, name)) return found;
    }
    if (auto* found = findInTreeByName(m_overlayUI, name)) return found;
    return findInTreeByName(m_popupUI, name);
}

UIElement* UIManager::findElementByID(uint64_t id) {
    if (m_activeSceneUI) {
        if (auto* found = findInTreeByID(*m_activeSceneUI, id)) return found;
    }
    if (m_transitionInterstitialUI) {
        if (auto* found = findInTreeByID(*m_transitionInterstitialUI, id)) return found;
    }
    if (auto* found = findInTreeByID(m_overlayUI, id)) return found;
    return findInTreeByID(m_popupUI, id);
}

UIElement* UIManager::createElement(const std::string& typeName, const UIPropMap& props, UIContainer* parent) {
    UIBuildContext ctx{ m_resources, m_eventBus };
    auto elem = m_factory.create(typeName, ctx, props);
    if (!elem) return nullptr;

    if (auto name = UIFactory::getString(props, "name"); !name.empty()) {
        elem->setName(name);
    }

    if (props.contains("xPercent") || props.contains("yPercent")) {
        elem->setPositionPercent(
            UIFactory::getFloat(props, "xPercent", 0.0f),
            UIFactory::getFloat(props, "yPercent", 0.0f)
        );
    }
    if (props.contains("wPercent") || props.contains("hPercent")) {
        elem->setSizePercent(
            UIFactory::getFloat(props, "wPercent", 100.0f),
            UIFactory::getFloat(props, "hPercent", 100.0f)
        );
    }

    UIElement* rawPtr = elem.get();
    // 預設永遠掛進 m_activeSceneUI，絕不落入 m_overlayUI
    UIContainer* target = parent ? parent : m_activeSceneUI.get();
    target->addChild(std::move(elem));
    return rawPtr;
}
