#ifndef GIRIGARA_WORLD_CAMERA3D_H
#define GIRIGARA_WORLD_CAMERA3D_H

#include <Core/Export.h>
#include <World/EchoSpirit.h>

enum class CameraProjection {
    Perspective,
    Orthographic
};

class GIRIGARA_API Camera3D : public EchoSpirit {
public:
    Camera3D() = default;
    explicit Camera3D(std::string name, float fovDegrees = 60.0f, float nearPlane = 0.1f, float farPlane = 1000.0f);
    ~Camera3D() override = default;

    // 切換為 3D 透視投影模式
    void setPerspective(float fovDegrees, float nearPlane = 0.1f, float farPlane = 1000.0f) noexcept;
    // 切換為純 2D / 等距正交投影模式（orthoHeight 為畫面縱向可見的世界單位高度）
    void setOrthographic(float orthoHeight, float nearPlane = -100.0f, float farPlane = 100.0f) noexcept;

    void lookAt(const glm::vec3& target, const glm::vec3& worldUp = glm::vec3(0.0f, 1.0f, 0.0f)) noexcept;

    CameraProjection getProjectionType() const noexcept { return m_projection; }
    float getFovDegrees() const noexcept { return m_fovDegrees; }
    float getOrthoHeight() const noexcept { return m_orthoHeight; }
    float getNearPlane() const noexcept { return m_nearPlane; }
    float getFarPlane() const noexcept { return m_farPlane; }

    glm::mat4 getViewMatrix() const noexcept;
    // Vulkan 專用投影矩陣（[0, 1] 深度範圍 + Y 軸翻轉，自動依 Perspective / Orthographic 切換）
    glm::mat4 getProjectionMatrix(float aspectRatio) const noexcept;
    glm::mat4 getViewProjectionMatrix(float aspectRatio) const noexcept;

    // 純 2D 正交模式輔助：將視口正規化座標 ([0,1], [0,1]，左上原點) 轉為世界 2D 座標
    glm::vec2 screenToWorld2D(const glm::vec2& normalizedViewportPos, float aspectRatio) const noexcept;

private:
    CameraProjection m_projection = CameraProjection::Perspective;
    float m_fovDegrees = 60.0f;
    float m_orthoHeight = 10.0f;
    float m_nearPlane = 0.1f;
    float m_farPlane = 1000.0f;
};

#endif // GIRIGARA_WORLD_CAMERA3D_H
