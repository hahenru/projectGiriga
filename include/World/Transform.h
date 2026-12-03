#ifndef GIRIGARA_WORLD_TRANSFORM_H
#define GIRIGARA_WORLD_TRANSFORM_H

#ifndef GLM_FORCE_RADIANS
#define GLM_FORCE_RADIANS
#endif
#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#endif

#include <Core/Export.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

class GIRIGARA_API Transform {
public:
    Transform() = default;
    Transform(const glm::vec3& position,
              const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
              const glm::vec3& scale = glm::vec3(1.0f, 1.0f, 1.0f));

    void setPosition(const glm::vec3& position) noexcept;
    void setPosition(float x, float y, float z) noexcept;
    void translate(const glm::vec3& delta) noexcept;

    void setRotation(const glm::quat& rotation) noexcept;
    void setEulerAngles(const glm::vec3& radians) noexcept;
    void setEulerAnglesDegrees(const glm::vec3& degrees) noexcept;
    void rotate(float angleRadians, const glm::vec3& axis) noexcept;

    void setScale(const glm::vec3& scale) noexcept;
    void setScale(float uniformScale) noexcept;

    const glm::vec3& getPosition() const noexcept { return m_position; }
    const glm::quat& getRotation() const noexcept { return m_rotation; }
    glm::vec3 getEulerAngles() const noexcept;
    glm::vec3 getEulerAnglesDegrees() const noexcept;
    const glm::vec3& getScale() const noexcept { return m_scale; }

    // 右手座標系局部方向向量（-Z 前方、+X 右方、+Y 上方）
    glm::vec3 getForward() const noexcept;
    glm::vec3 getRight() const noexcept;
    glm::vec3 getUp() const noexcept;

    const glm::mat4& getLocalMatrix() const noexcept;

private:
    glm::vec3 m_position{0.0f, 0.0f, 0.0f};
    glm::quat m_rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 m_scale{1.0f, 1.0f, 1.0f};

    mutable bool m_localDirty = true;
    mutable glm::mat4 m_localMatrix{1.0f};
};

#endif // GIRIGARA_WORLD_TRANSFORM_H
