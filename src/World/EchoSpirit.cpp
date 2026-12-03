#include <World/EchoSpirit.h>
#include <Scene/Scene.h>
#include <algorithm>

EchoSpirit::EchoSpirit(std::string name)
    : Identifiable(std::move(name)) {}

void EchoSpirit::destroy() {
    if (m_pendingDestroy) return;
    markPendingDestroyRecursive();
    if (m_scene) {
        m_scene->notifySpiritPendingDestroy();
    }
}

void EchoSpirit::markPendingDestroyRecursive() noexcept {
    m_pendingDestroy = true;
    for (auto& child : m_children) {
        if (child) {
            child->markPendingDestroyRecursive();
        }
    }
}

void EchoSpirit::setPosition(const glm::vec3& position) noexcept {
    m_transform.setPosition(position);
    markTransformDirty();
}

void EchoSpirit::setPosition(float x, float y, float z) noexcept {
    m_transform.setPosition(x, y, z);
    markTransformDirty();
}

void EchoSpirit::translate(const glm::vec3& delta) noexcept {
    m_transform.translate(delta);
    markTransformDirty();
}

void EchoSpirit::setRotation(const glm::quat& rotation) noexcept {
    m_transform.setRotation(rotation);
    markTransformDirty();
}

void EchoSpirit::setEulerAngles(const glm::vec3& radians) noexcept {
    m_transform.setEulerAngles(radians);
    markTransformDirty();
}

void EchoSpirit::setEulerAnglesDegrees(const glm::vec3& degrees) noexcept {
    m_transform.setEulerAnglesDegrees(degrees);
    markTransformDirty();
}

void EchoSpirit::rotate(float angleRadians, const glm::vec3& axis) noexcept {
    m_transform.rotate(angleRadians, axis);
    markTransformDirty();
}

void EchoSpirit::setScale(const glm::vec3& scale) noexcept {
    m_transform.setScale(scale);
    markTransformDirty();
}

void EchoSpirit::setScale(float uniformScale) noexcept {
    m_transform.setScale(uniformScale);
    markTransformDirty();
}

void EchoSpirit::markTransformDirty() noexcept {
    m_worldDirty = true;
    for (auto& child : m_children) {
        if (child) {
            child->markTransformDirty();
        }
    }
}

const glm::mat4& EchoSpirit::getWorldMatrix() const noexcept {
    if (m_worldDirty) {
        if (m_parent) {
            m_worldMatrix = m_parent->getWorldMatrix() * m_transform.getLocalMatrix();
        } else {
            m_worldMatrix = m_transform.getLocalMatrix();
        }
        m_worldDirty = false;
    }
    return m_worldMatrix;
}

glm::vec3 EchoSpirit::getWorldPosition() const noexcept {
    const glm::mat4& world = getWorldMatrix();
    return glm::vec3(world[3]);
}

glm::quat EchoSpirit::getWorldRotation() const noexcept {
    if (m_parent) {
        return glm::normalize(m_parent->getWorldRotation() * m_transform.getRotation());
    }
    return m_transform.getRotation();
}

void EchoSpirit::addChild(std::unique_ptr<EchoSpirit> child) {
    if (!child) return;
    child->m_parent = this;
    child->markTransformDirty();

    EchoSpirit* rawChild = child.get();
    if (m_scene) {
        rawChild->attachToSceneRecursive(m_scene);
    }

    m_children.push_back(std::move(child));

    if (m_spawned && !rawChild->m_spawned) {
        rawChild->dispatchSpawn();
    }
}

void EchoSpirit::attachToSceneRecursive(Scene* scene) {
    m_scene = scene;
    if (m_scene) {
        m_scene->registerSpiritInternal(this);
    }
    for (auto& child : m_children) {
        if (child) {
            child->attachToSceneRecursive(scene);
        }
    }
}

void EchoSpirit::dispatchSpawn() {
    if (!m_spawned && !m_pendingDestroy) {
        m_spawned = true;
        onSpawn();
    }
    // 使用索引遍歷，允許 onSpawn() 內部安全新增子物件
    for (size_t i = 0; i < m_children.size(); ++i) {
        if (m_children[i] && !m_children[i]->m_spawned && !m_children[i]->m_pendingDestroy) {
            m_children[i]->dispatchSpawn();
        }
    }
}

void EchoSpirit::tick(const SceneClock& clock) {
    if (!m_active || m_pendingDestroy) return;

    const float effectiveDt = m_ignoreTimeScale
        ? clock.rawDt
        : clock.getEffectiveDt(m_timeGroupId, m_localTimeScale);

    if (effectiveDt > 0.0f || m_updateWhenFrozen) {
        onUpdate(effectiveDt, clock);
    }

    // 若在 onUpdate 中自我銷毀，不再推進子節點
    if (m_pendingDestroy) return;

    // 使用索引遍歷，允許 onUpdate() 期間安全 emplaceChild
    for (size_t i = 0; i < m_children.size(); ++i) {
        if (m_children[i] && m_children[i]->m_active && !m_children[i]->m_pendingDestroy) {
            m_children[i]->tick(clock);
        }
    }
}

void EchoSpirit::dispatchDestroy() {
    if (m_destroyDispatched) return;
    m_destroyDispatched = true;

    // 先由子到父清理，確保子節點銷毀時父節點仍完整可用
    for (auto& child : m_children) {
        if (child) {
            child->dispatchDestroy();
        }
    }

    onDestroy();

    if (m_scene) {
        m_scene->unregisterSpiritInternal(this);
    }
}

void EchoSpirit::purgeDestroyedChildren() {
    for (auto& child : m_children) {
        if (!child) continue;
        if (child->m_pendingDestroy) {
            child->dispatchDestroy();
        } else {
            child->purgeDestroyedChildren();
        }
    }

    std::erase_if(m_children, [](const std::unique_ptr<EchoSpirit>& child) {
        return !child || child->m_pendingDestroy;
    });
}
