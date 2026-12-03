#ifndef GIRIGARA_WORLD_ECHO_SPIRIT_H
#define GIRIGARA_WORLD_ECHO_SPIRIT_H

#include <Core/Export.h>
#include <Core/Identifiable.h>
#include <Core/SceneClock.h>
#include <World/Transform.h>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

class Scene;

class GIRIGARA_API EchoSpirit : public Identifiable {
public:
    EchoSpirit() = default;
    explicit EchoSpirit(std::string name);
    ~EchoSpirit() override = default;

    EchoSpirit(const EchoSpirit&) = delete;
    EchoSpirit& operator=(const EchoSpirit&) = delete;

    // 生命週期虛函式（供子類覆寫）
    virtual void onSpawn() {}
    virtual void onUpdate(float dt, const SceneClock& clock) {
        (void)dt;
        (void)clock;
    }
    virtual void onDestroy() {}

    // 狀態與延遲銷毀控制
    void setActive(bool active) noexcept { m_active = active; }
    bool isActive() const noexcept { return m_active; }
    bool isSpawned() const noexcept { return m_spawned; }
    bool isPendingDestroy() const noexcept { return m_pendingDestroy; }
    void destroy();

    // 3D 空間變換（修改後自動遞迴標髒子樹的世界矩陣快取）
    const Transform& getTransform() const noexcept { return m_transform; }
    void setPosition(const glm::vec3& position) noexcept;
    void setPosition(float x, float y, float z) noexcept;
    void translate(const glm::vec3& delta) noexcept;
    void setRotation(const glm::quat& rotation) noexcept;
    void setEulerAngles(const glm::vec3& radians) noexcept;
    void setEulerAnglesDegrees(const glm::vec3& degrees) noexcept;
    void rotate(float angleRadians, const glm::vec3& axis) noexcept;
    void setScale(const glm::vec3& scale) noexcept;
    void setScale(float uniformScale) noexcept;

    const glm::mat4& getWorldMatrix() const noexcept;
    glm::vec3 getWorldPosition() const noexcept;
    glm::quat getWorldRotation() const noexcept;
    void markTransformDirty() noexcept;

    // 局部時間軸（SceneClock）綁定控制
    void setTimeGroup(uint32_t groupId) noexcept { m_timeGroupId = groupId; }
    uint32_t getTimeGroup() const noexcept { return m_timeGroupId; }

    void setLocalTimeScale(float scale) noexcept { m_localTimeScale = scale; }
    float getLocalTimeScale() const noexcept { return m_localTimeScale; }

    void setIgnoreTimeScale(bool ignore) noexcept { m_ignoreTimeScale = ignore; }
    bool isIgnoringTimeScale() const noexcept { return m_ignoreTimeScale; }

    void setUpdateWhenFrozen(bool allow) noexcept { m_updateWhenFrozen = allow; }
    bool updatesWhenFrozen() const noexcept { return m_updateWhenFrozen; }

    // 父子階層管理（RAII 擁有子節點，非擁有觀察父節點與所屬 Scene）
    template <typename T, typename... Args>
    T* emplaceChild(Args&&... args) {
        static_assert(std::is_base_of_v<EchoSpirit, T>, "T must derive from EchoSpirit");
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        T* rawPtr = child.get();
        addChild(std::move(child));
        return rawPtr;
    }

    void addChild(std::unique_ptr<EchoSpirit> child);
    EchoSpirit* getParent() const noexcept { return m_parent; }
    Scene* getScene() const noexcept { return m_scene; }
    const std::vector<std::unique_ptr<EchoSpirit>>& getChildren() const noexcept { return m_children; }

private:
    friend class Scene;

    void attachToSceneRecursive(Scene* scene);
    void dispatchSpawn();
    void tick(const SceneClock& clock);
    void dispatchDestroy();
    void purgeDestroyedChildren();
    void markPendingDestroyRecursive() noexcept;

    Scene* m_scene = nullptr;
    EchoSpirit* m_parent = nullptr;
    std::vector<std::unique_ptr<EchoSpirit>> m_children;

    Transform m_transform;
    mutable bool m_worldDirty = true;
    mutable glm::mat4 m_worldMatrix{1.0f};

    uint32_t m_timeGroupId = 0;
    float m_localTimeScale = 1.0f;
    bool m_ignoreTimeScale = false;
    bool m_updateWhenFrozen = false;

    bool m_active = true;
    bool m_spawned = false;
    bool m_pendingDestroy = false;
    bool m_destroyDispatched = false;
};

#endif // GIRIGARA_WORLD_ECHO_SPIRIT_H
