#ifndef GIRIGARA_RENDERER_WORLD_RENDERER_H
#define GIRIGARA_RENDERER_WORLD_RENDERER_H

#ifndef GLM_FORCE_RADIANS
#define GLM_FORCE_RADIANS
#endif
#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#endif

#include <Core/Export.h>
#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>
#include <Renderer/VulkanTexture.h>
#include <Resource/ImageResource.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class VulkanContext;

struct Vertex3D {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec3 color;
};

struct SpriteVertex2D {
    glm::vec3 position;
    glm::vec2 texCoord;
};

struct World3DPushConstants {
    glm::mat4 mvp;
    glm::mat4 model;
};

struct Sprite2DPushConstants {
    glm::mat4 mvp;
    glm::vec4 color;
    glm::vec4 uvRect; // xy = offset, zw = scale
};

struct Mesh3D {
    VkBuffer vertexBuffer = VK_NULL_HANDLE;
    VmaAllocation vertexAllocation = VK_NULL_HANDLE;
    VkBuffer indexBuffer = VK_NULL_HANDLE;
    VmaAllocation indexAllocation = VK_NULL_HANDLE;
    uint32_t indexCount = 0;
};

class GIRIGARA_API WorldRenderer {
public:
    WorldRenderer(VulkanContext& vkCtx,
                  VkFormat colorFormat = VK_FORMAT_B8G8R8A8_UNORM,
                  VkFormat depthFormat = VK_FORMAT_D32_SFLOAT);
    ~WorldRenderer();

    WorldRenderer(const WorldRenderer&) = delete;
    WorldRenderer& operator=(const WorldRenderer&) = delete;

    // 錄製單一視口（RenderTarget）的 3D / 純 2D / 2.5D 混合繪圖批次
    void begin(VkCommandBuffer cmd, const glm::mat4& viewProj);
    void end();

    // --- 3D Mesh 繪製 ---
    void drawMesh(const Mesh3D& mesh, const glm::mat4& model);
    void drawCube(const glm::mat4& model);

    // --- 純 2D / 2.5D Sprite 繪製（使用 EchoSpirit 的 Z 軸作為圖層深度）---
    void drawSprite(const glm::mat4& model,
                    const glm::vec4& color = glm::vec4(1.0f),
                    const glm::vec4& uvRect = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));

    void drawSprite(const glm::mat4& model,
                    const VulkanTexture& texture,
                    const glm::vec4& color = glm::vec4(1.0f),
                    const glm::vec4& uvRect = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));

    void drawSprite(const glm::mat4& model,
                    const ImageResource& image,
                    const glm::vec4& color = glm::vec4(1.0f),
                    const glm::vec4& uvRect = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));

    Mesh3D createMesh(const std::vector<Vertex3D>& vertices, const std::vector<uint32_t>& indices);
    void destroyMesh(Mesh3D& mesh);

private:
    enum class ActivePipeline {
        None,
        Mesh3D,
        Sprite2D
    };

    struct CachedTexture {
        VulkanTexture texture;
        uint64_t uploadedRevision = 0;
    };

    void createMeshPipeline(VkFormat colorFormat, VkFormat depthFormat);
    void createSpriteDescriptorResources();
    void createSpritePipeline(VkFormat colorFormat, VkFormat depthFormat);
    void createUnitCubeMesh();
    void createSpriteQuadMesh();
    VkShaderModule loadShaderModule(const std::string& spvPath);

    void ensureMeshPipelineBound();
    void ensureSpritePipelineBound();
    const VulkanTexture* getOrUploadTexture(const ImageResource& image);

    VulkanContext& m_vkCtx;

    // 3D Mesh 管線
    VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    Mesh3D m_unitCube;

    // 2D Sprite 管線（含 UV 貼圖與 Alpha 透明混合）
    VkDescriptorSetLayout m_spriteDescSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_spriteDescPool = VK_NULL_HANDLE;
    VkPipelineLayout m_spritePipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_spritePipeline = VK_NULL_HANDLE;
    Mesh3D m_spriteQuad;
    VulkanTexture m_whiteTexture;
    std::unordered_map<const ImageResource*, CachedTexture> m_imageCache;

    VkCommandBuffer m_currentCmd = VK_NULL_HANDLE;
    glm::mat4 m_viewProj{1.0f};
    ActivePipeline m_activePipeline = ActivePipeline::None;
};

#endif // GIRIGARA_RENDERER_WORLD_RENDERER_H
