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

    bindEvents();
    m_factory.registerBuiltinTypes();
}

UIManager::~UIManager() {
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

void UIManager::onWindowResize(float width, float height) {
    m_screenWidth = width;
    m_screenHeight = height;
    m_renderer.setScreenSize(width, height);

    if (m_activeSceneUI) {
        m_activeSceneUI->setSize(width, height);
    }

    m_overlayUI.setSize(width, height);
    for (auto& child : m_overlayUI.getChildren()) {
        // 全螢幕覆蓋型元件（如 Console、全螢幕設定頁）自動同步縮放
        if (child && child->getLocalX() == 0.0f && child->getLocalY() == 0.0f) {
            child->setSize(width, height);
        }
    }
    clampWindowsInContainer(m_overlayUI, width, height);

    m_popupUI.setSize(width, height);
}

void UIManager::bindEvents() {
    // A. 場景 UI 移交事件（支援混合式堆疊 SuspendInMemory 暫存舊 UI 不銷毀）
    m_eventBus.subscribe<SceneUIChangedEvent>([this](SceneUIChangedEvent& e) {
        if (m_activeSceneUI) {
            if (e.outSuspendedUI != nullptr) {
                *e.outSuspendedUI = std::move(m_activeSceneUI);
            } else {
                m_dyingSceneUI.push_back({ std::move(m_activeSceneUI), 0.0f, 0.25f });
            }
        }

        m_activeSceneUI = std::move(e.uiTree);
        if (!m_activeSceneUI) {
            m_activeSceneUI = std::make_unique<UIContainer>(0.0f, 0.0f, m_screenWidth, m_screenHeight);
        }
        m_activeSceneUI->setPosition(0.0f, 0.0f);
        m_activeSceneUI->setSize(m_screenWidth, m_screenHeight);
        m_activeSceneUI->setPassThrough(true);
    }, getID());

    // B. 視窗縮放事件
    m_eventBus.subscribe<WindowResizeEvent>([this](WindowResizeEvent& e) {
        onWindowResize(static_cast<float>(e.width), static_cast<float>(e.height));
    }, getID());

    // C. 滑鼠移動事件派發（由頂層往下：Popup -> Overlay -> Scene）
    m_eventBus.subscribe<MouseMovedEvent>([this](MouseMovedEvent& e) {
        if (m_popupUI.handleMouseMove(e.x, e.y)) return;
        if (m_overlayUI.handleMouseMove(e.x, e.y)) {
            clampWindowsInContainer(m_overlayUI, m_screenWidth, m_screenHeight);
            return;
        }

        if (m_activeSceneUI && m_activeSceneUI->isVisible()) {
            if (m_activeSceneUI->handleMouseMove(e.x, e.y)) {
                clampWindowsInContainer(*m_activeSceneUI, m_screenWidth, m_screenHeight);
            }
        }
    }, getID());

    // D. 滑鼠點擊事件派發（由頂層往下：Popup -> Overlay -> Scene）
    m_eventBus.subscribePriority<MouseButtonEvent>([this](MouseButtonEvent& e) {
        if (m_popupUI.handleMouseButton(e.button, e.action, e.mods, e.x, e.y)) {
            e.isHandled = true;
            return;
        }

        if (m_overlayUI.handleMouseButton(e.button, e.action, e.mods, e.x, e.y)) {
            e.isHandled = true;
            return;
        }

        if (m_activeSceneUI && m_activeSceneUI->isVisible()) {
            if (m_activeSceneUI->handleMouseButton(e.button, e.action, e.mods, e.x, e.y)) {
                e.isHandled = true;
            }
        }
    }, getID());

    // E. 系統返回 / 預測返回事件派發（第一關：由頂層往下 Popup -> Overlay -> ActiveSceneUI）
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

    if (m_activeSceneUI) {
        m_activeSceneUI->update(dt);
    }

    for (auto it = m_dyingSceneUI.begin(); it != m_dyingSceneUI.end();) {
        it->currentLifetime += dt;
        it->tree->update(dt);
        if (it->currentLifetime >= it->maxLifetime) {
            it = m_dyingSceneUI.erase(it);
        } else {
            ++it;
        }
    }
}

void UIManager::render(VkCommandBuffer cmd) {
    m_renderer.begin(cmd);
    for (auto& entry : m_dyingSceneUI) entry.tree->render(m_renderer);
    if (m_activeSceneUI && m_activeSceneUI->isVisible()) m_activeSceneUI->render(m_renderer);
    m_overlayUI.render(m_renderer);
    m_popupUI.render(m_renderer);
    m_renderer.end();
}

UIElement* UIManager::findElementByName(const std::string& name) {
    if (m_activeSceneUI) {
        if (auto* found = findInTreeByName(*m_activeSceneUI, name)) return found;
    }
    if (auto* found = findInTreeByName(m_overlayUI, name)) return found;
    return findInTreeByName(m_popupUI, name);
}

UIElement* UIManager::findElementByID(uint64_t id) {
    if (m_activeSceneUI) {
        if (auto* found = findInTreeByID(*m_activeSceneUI, id)) return found;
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


