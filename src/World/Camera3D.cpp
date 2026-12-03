#include <World/Camera3D.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

Camera3D::Camera3D(std::string name, float fovDegrees, float nearPlane, float farPlane)
    : EchoSpirit(std::move(name)),
      m_projection(CameraProjection::Perspective),
      m_fovDegrees(fovDegrees),
      m_nearPlane(nearPlane),
      m_farPlane(farPlane) {}

void Camera3D::setPerspective(float fovDegrees, float nearPlane, float farPlane) noexcept {
    m_projection = CameraProjection::Perspective;
    m_fovDegrees = std::clamp(fovDegrees, 1.0f, 179.0f);
    m_nearPlane = std::max(0.001f, nearPlane);
    m_farPlane = std::max(m_nearPlane + 0.01f, farPlane);
}

void Camera3D::setOrthographic(float orthoHeight, float nearPlane, float farPlane) noexcept {
    m_projection = CameraProjection::Orthographic;
    m_orthoHeight = std::max(0.01f, orthoHeight);
    m_nearPlane = nearPlane;
    m_farPlane = (farPlane > nearPlane + 0.01f) ? farPlane : (nearPlane + 1.0f);
}

void Camera3D::lookAt(const glm::vec3& target, const glm::vec3& worldUp) noexcept {
    glm::vec3 eye = getWorldPosition();
    glm::vec3 dir = target - eye;
    if (glm::dot(dir, dir) < 1e-8f) return;

    glm::mat4 view = glm::lookAt(eye, target, glm::normalize(worldUp));
    glm::quat worldRot = glm::conjugate(glm::quat_cast(view));

    if (EchoSpirit* parent = getParent()) {
        glm::quat parentWorldRot = parent->getWorldRotation();
        setRotation(glm::inverse(parentWorldRot) * worldRot);
    } else {
        setRotation(worldRot);
    }
}

glm::mat4 Camera3D::getViewMatrix() const noexcept {
    return glm::inverse(getWorldMatrix());
}

glm::mat4 Camera3D::getProjectionMatrix(float aspectRatio) const noexcept {
    float safeAspect = (aspectRatio > 1e-4f) ? aspectRatio : 1.0f;
    glm::mat4 proj(1.0f);

    if (m_projection == CameraProjection::Orthographic) {
        float halfH = m_orthoHeight * 0.5f;
        float halfW = halfH * safeAspect;
        proj = glm::orthoRH_ZO(-halfW, halfW, -halfH, halfH, m_nearPlane, m_farPlane);
    } else {
        proj = glm::perspectiveRH_ZO(glm::radians(m_fovDegrees), safeAspect, m_nearPlane, m_farPlane);
    }

    // Vulkan NDC Y 軸朝下，翻轉投影矩陣 Y 軸以對齊右手世界座標 (+Y 朝上)
    proj[1][1] *= -1.0f;
    return proj;
}

glm::mat4 Camera3D::getViewProjectionMatrix(float aspectRatio) const noexcept {
    return getProjectionMatrix(aspectRatio) * getViewMatrix();
}

glm::vec2 Camera3D::screenToWorld2D(const glm::vec2& normalizedViewportPos, float aspectRatio) const noexcept {
    float safeAspect = (aspectRatio > 1e-4f) ? aspectRatio : 1.0f;
    float halfH = m_orthoHeight * 0.5f;
    float halfW = halfH * safeAspect;

    // 左上角 (0, 0) -> (-halfW, +halfH)，右下角 (1, 1) -> (+halfW, -halfH)
    float localX = (normalizedViewportPos.x * 2.0f - 1.0f) * halfW;
    float localY = (1.0f - normalizedViewportPos.y * 2.0f) * halfH;

    glm::vec4 worldPos = getWorldMatrix() * glm::vec4(localX, localY, 0.0f, 1.0f);
    return glm::vec2(worldPos.x, worldPos.y);
}
