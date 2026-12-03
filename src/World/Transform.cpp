#include <World/Transform.h>
#include <glm/gtc/matrix_transform.hpp>

Transform::Transform(const glm::vec3& position,
                     const glm::quat& rotation,
                     const glm::vec3& scale)
    : m_position(position),
      m_rotation(glm::normalize(rotation)),
      m_scale(scale),
      m_localDirty(true) {}

void Transform::setPosition(const glm::vec3& position) noexcept {
    m_position = position;
    m_localDirty = true;
}

void Transform::setPosition(float x, float y, float z) noexcept {
    m_position = glm::vec3(x, y, z);
    m_localDirty = true;
}

void Transform::translate(const glm::vec3& delta) noexcept {
    m_position += delta;
    m_localDirty = true;
}

void Transform::setRotation(const glm::quat& rotation) noexcept {
    m_rotation = glm::normalize(rotation);
    m_localDirty = true;
}

void Transform::setEulerAngles(const glm::vec3& radians) noexcept {
    m_rotation = glm::normalize(glm::quat(radians));
    m_localDirty = true;
}

void Transform::setEulerAnglesDegrees(const glm::vec3& degrees) noexcept {
    setEulerAngles(glm::radians(degrees));
}

void Transform::rotate(float angleRadians, const glm::vec3& axis) noexcept {
    glm::quat delta = glm::angleAxis(angleRadians, glm::normalize(axis));
    m_rotation = glm::normalize(delta * m_rotation);
    m_localDirty = true;
}

void Transform::setScale(const glm::vec3& scale) noexcept {
    m_scale = scale;
    m_localDirty = true;
}

void Transform::setScale(float uniformScale) noexcept {
    m_scale = glm::vec3(uniformScale, uniformScale, uniformScale);
    m_localDirty = true;
}

glm::vec3 Transform::getEulerAngles() const noexcept {
    return glm::eulerAngles(m_rotation);
}

glm::vec3 Transform::getEulerAnglesDegrees() const noexcept {
    return glm::degrees(getEulerAngles());
}

glm::vec3 Transform::getForward() const noexcept {
    return glm::normalize(m_rotation * glm::vec3(0.0f, 0.0f, -1.0f));
}

glm::vec3 Transform::getRight() const noexcept {
    return glm::normalize(m_rotation * glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::vec3 Transform::getUp() const noexcept {
    return glm::normalize(m_rotation * glm::vec3(0.0f, 1.0f, 0.0f));
}

const glm::mat4& Transform::getLocalMatrix() const noexcept {
    if (m_localDirty) {
        glm::mat4 translation = glm::translate(glm::mat4(1.0f), m_position);
        glm::mat4 rotation = glm::mat4_cast(m_rotation);
        glm::mat4 scaling = glm::scale(glm::mat4(1.0f), m_scale);
        m_localMatrix = translation * rotation * scaling;
        m_localDirty = false;
    }
    return m_localMatrix;
}
