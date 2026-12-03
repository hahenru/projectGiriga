#include <Scene/Scene.h>
#include <Core/CoreContext.h>
#include <Event/EventBus.h>
#include <UI/UIContainer.h>
#include <algorithm>

Scene::Scene(CoreContext& ctx, SceneManager& manager)
    : m_ctx(ctx), m_manager(manager) {}

Scene::~Scene() {
    clearAllSpirits();
}

std::unique_ptr<UIContainer> Scene::createUI() {
    return nullptr;
}

void Scene::enqueueNetMessage(SceneNetMessage msg) {
    std::lock_guard<std::mutex> lock(m_netInboxMutex);
    m_netInbox.push_back(std::move(msg));
}

void Scene::drainNetMessages() {
    std::vector<SceneNetMessage> localMessages;
    {
        std::lock_guard<std::mutex> lock(m_netInboxMutex);
        if (m_netInbox.empty()) return;
        localMessages.swap(m_netInbox);
    }

    for (const auto& msg : localMessages) {
        onNetMessage(msg);
    }
}

void Scene::addRootSpirit(std::unique_ptr<EchoSpirit> spirit) {
    if (!spirit) return;

    EchoSpirit* rawPtr = spirit.get();
    rawPtr->attachToSceneRecursive(this);

    if (m_isUpdatingSpirits) {
        m_pendingSpawns.push_back(std::move(spirit));
    } else {
        m_rootSpirits.push_back(std::move(spirit));
        rawPtr->dispatchSpawn();
    }
}

EchoSpirit* Scene::findSpiritById(uint64_t id) const {
    auto it = m_spiritById.find(id);
    return (it != m_spiritById.end()) ? it->second : nullptr;
}

EchoSpirit* Scene::findSpiritByName(const std::string& name) const {
    for (const auto& [id, spirit] : m_spiritById) {
        (void)id;
        if (spirit && spirit->getName() == name && !spirit->isPendingDestroy()) {
            return spirit;
        }
    }
    return nullptr;
}

void Scene::updateSpirits(const SceneClock& clock) {
    m_isUpdatingSpirits = true;
    for (auto& spirit : m_rootSpirits) {
        if (spirit && spirit->isActive() && !spirit->isPendingDestroy()) {
            spirit->tick(clock);
        }
    }
    m_isUpdatingSpirits = false;

    flushSpiritLifecycle();
}

void Scene::flushSpiritLifecycle() {
    if (m_hasPendingDestroys) {
        m_hasPendingDestroys = false;

        for (auto& spirit : m_rootSpirits) {
            if (!spirit) continue;
            if (spirit->isPendingDestroy()) {
                spirit->dispatchDestroy();
            } else {
                spirit->purgeDestroyedChildren();
            }
        }

        std::erase_if(m_rootSpirits, [](const std::unique_ptr<EchoSpirit>& spirit) {
            return !spirit || spirit->isPendingDestroy();
        });

        for (auto& spirit : m_pendingSpawns) {
            if (spirit && spirit->isPendingDestroy()) {
                spirit->dispatchDestroy();
            }
        }

        std::erase_if(m_pendingSpawns, [](const std::unique_ptr<EchoSpirit>& spirit) {
            return !spirit || spirit->isPendingDestroy();
        });
    }

    if (!m_pendingSpawns.empty()) {
        auto newlySpawned = std::move(m_pendingSpawns);
        m_pendingSpawns.clear();

        for (auto& spirit : newlySpawned) {
            if (!spirit) continue;
            EchoSpirit* rawPtr = spirit.get();
            m_rootSpirits.push_back(std::move(spirit));
            rawPtr->dispatchSpawn();
        }
    }
}

void Scene::clearAllSpirits() {
    for (auto& spirit : m_rootSpirits) {
        if (spirit) {
            spirit->dispatchDestroy();
        }
    }
    for (auto& spirit : m_pendingSpawns) {
        if (spirit) {
            spirit->dispatchDestroy();
        }
    }
    m_rootSpirits.clear();
    m_pendingSpawns.clear();
    m_spiritById.clear();
    m_hasPendingDestroys = false;
    m_isUpdatingSpirits = false;
}

void Scene::registerSpiritInternal(EchoSpirit* spirit) {
    if (!spirit) return;
    m_spiritById[spirit->getID().get()] = spirit;
}

void Scene::unregisterSpiritInternal(EchoSpirit* spirit) {
    if (!spirit) return;
    m_spiritById.erase(spirit->getID().get());
    if (m_ctx.eventBus) {
        m_ctx.eventBus->unsubscribeByOwner(spirit->getID());
    }
}
