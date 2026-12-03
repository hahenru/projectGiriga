#include <Scene/GameScene.h>
#include <Scene/SceneManager.h>
#include <Scene/MainMenuScene.h>
#include <Renderer/WorldRenderer.h>
#include <UI/UIButton.h>
#include <UI/UIText.h>
#include <Core/CoreContext.h>
#include <Resource/IResourceManager.h>
#include <iostream>

namespace {
    class SpinningCubeSpirit : public EchoSpirit {
    public:
        SpinningCubeSpirit(std::string name, float angularSpeed, glm::vec3 axis)
            : EchoSpirit(std::move(name)),
              m_angularSpeed(angularSpeed),
              m_axis(axis) {}

        void onUpdate(float dt, const SceneClock& /*clock*/) override {
            rotate(m_angularSpeed * dt, m_axis);
        }

    private:
        float m_angularSpeed = 1.0f;
        glm::vec3 m_axis{0.0f, 1.0f, 0.0f};
    };
}

std::unique_ptr<UIContainer> GameScene::createUI() {
    auto uiRoot = std::make_unique<UIContainer>();

    auto* btn = uiRoot->emplaceChild<UIButton>(0.0f, 0.0f, 200.0f, 50.0f);
    btn->setPositionPercent(50.0f, 80.0f);

    // ★ m_resources 改成 *m_ctx.resources
    auto* text = uiRoot->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"精確座標");
    text->setPositionPercent(12.34f, 56.78f);

    m_consoleWindow = uiRoot->emplaceChild<UIWindow>(
        180.0f, 100.0f, 440.0f, 260.0f,
        *m_ctx.resources, U"測試用視窗"
    );
    m_consoleWindow->setCloseOnEsc(true);

    auto* statusText = m_consoleWindow->emplaceContent<UIText>(20.0f, 50.0f, *m_ctx.resources, U"請輸入文字");
    statusText->setColor(0.3f, 0.9f, 0.4f, 1.0f);

    auto* btnBack = uiRoot->emplaceChild<UIButton>(50.0f, 500.0f, 180.0f, 50.0f);
    btnBack->setColors({
        .normal  = {0.4f, 0.4f, 0.45f, 1.0f},
        .hovered = {0.5f, 0.5f, 0.55f, 1.0f},
        .pressed = {0.3f, 0.3f, 0.35f, 1.0f}
    });
    btnBack->setOnClick([this]() {
        m_manager.switchScene<MainMenuScene>();
    });

    auto* backLabel = uiRoot->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"回主選單");
    backLabel->setPosition(btnBack->getX() + 20.0f, btnBack->getY() + 10.0f);

    return uiRoot;
}

void GameScene::onEnter() {
    std::cout << "[Scene] Entering GameScene...\n";

    m_mainCamera = spawnSpirit<Camera3D>("MainCamera", 60.0f, 0.1f, 200.0f);
    m_mainCamera->setPosition(0.0f, 1.6f, 4.2f);
    m_mainCamera->lookAt(glm::vec3(0.0f, 0.0f, 0.0f));

    m_demoCube = spawnSpirit<SpinningCubeSpirit>("DemoCube", 0.9f, glm::vec3(0.35f, 1.0f, 0.2f));
    m_demoCube->setPosition(0.0f, 0.0f, 0.0f);

    // 掛載子物件測試 3D Transform 父子階層繼承
    m_orbitCube = m_demoCube->emplaceChild<SpinningCubeSpirit>("OrbitCube", -2.2f, glm::vec3(0.0f, 1.0f, 0.0f));
    m_orbitCube->setPosition(1.8f, 0.4f, 0.0f);
    m_orbitCube->setScale(0.45f);
}

void GameScene::onExit() {
    clearAllSpirits();
    m_mainCamera = nullptr;
    m_demoCube = nullptr;
    m_orbitCube = nullptr;
    std::cout << "[Scene] Exiting GameScene (Game entities & console window destroyed).\n";
}

void GameScene::renderWorld(void* cmdHandle, WorldRenderer& renderer, float aspectRatio) {
    if (!m_mainCamera || !cmdHandle) return;

    auto cmd = static_cast<VkCommandBuffer>(cmdHandle);
    renderer.begin(cmd, m_mainCamera->getViewProjectionMatrix(aspectRatio));

    if (m_demoCube && m_demoCube->isActive()) {
        renderer.drawCube(m_demoCube->getWorldMatrix());
    }
    if (m_orbitCube && m_orbitCube->isActive()) {
        renderer.drawCube(m_orbitCube->getWorldMatrix());
    }

    renderer.end();
}