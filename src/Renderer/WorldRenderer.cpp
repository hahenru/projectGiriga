#include <Renderer/WorldRenderer.h>
#include <Renderer/VulkanContext.h>
#include <System/FileSystem.h>
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
#ifdef __ANDROID__
#include <android/asset_manager.h>
#endif

WorldRenderer::WorldRenderer(VulkanContext& vkCtx, VkFormat colorFormat, VkFormat depthFormat)
    : m_vkCtx(vkCtx) {
    createMeshPipeline(colorFormat, depthFormat);
    createUnitCubeMesh();

    createSpriteDescriptorResources();
    createSpritePipeline(colorFormat, depthFormat);
    createSpriteQuadMesh();

    const uint32_t whitePixel = 0xFFFFFFFF;
    m_whiteTexture = VulkanTexture(m_vkCtx, m_spriteDescPool, m_spriteDescSetLayout, &whitePixel, 1, 1, 4);
}

WorldRenderer::~WorldRenderer() {
    m_vkCtx.waitIdle();
    m_imageCache.clear();
    m_whiteTexture = VulkanTexture();
    destroyMesh(m_spriteQuad);
    destroyMesh(m_unitCube);

    VkDevice dev = m_vkCtx.getDevice();
    if (m_spritePipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(dev, m_spritePipeline, nullptr);
        m_spritePipeline = VK_NULL_HANDLE;
    }
    if (m_spritePipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(dev, m_spritePipelineLayout, nullptr);
        m_spritePipelineLayout = VK_NULL_HANDLE;
    }
    if (m_spriteDescPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(dev, m_spriteDescPool, nullptr);
        m_spriteDescPool = VK_NULL_HANDLE;
    }
    if (m_spriteDescSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(dev, m_spriteDescSetLayout, nullptr);
        m_spriteDescSetLayout = VK_NULL_HANDLE;
    }
    if (m_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(dev, m_pipeline, nullptr);
        m_pipeline = VK_NULL_HANDLE;
    }
    if (m_pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(dev, m_pipelineLayout, nullptr);
        m_pipelineLayout = VK_NULL_HANDLE;
    }
}

VkShaderModule WorldRenderer::loadShaderModule(const std::string& spvPath) {
    std::vector<uint32_t> buffer;
    size_t fileSize = 0;

    std::ifstream file(spvPath, std::ios::ate | std::ios::binary);
    if (file.is_open()) {
        fileSize = static_cast<size_t>(file.tellg());
        buffer.resize(fileSize / sizeof(uint32_t));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(fileSize));
    }
#ifdef __ANDROID__
    else if (auto* mgr = static_cast<AAssetManager*>(FileSystem::getAndroidAssetManager())) {
        std::string assetPath = spvPath;
        if (assetPath.rfind("./assets/", 0) == 0) assetPath.erase(0, 9);
        else if (assetPath.rfind("assets/", 0) == 0) assetPath.erase(0, 7);
        if (AAsset* asset = AAssetManager_open(mgr, assetPath.c_str(), AASSET_MODE_BUFFER)) {
            fileSize = static_cast<size_t>(AAsset_getLength(asset));
            buffer.resize(fileSize / sizeof(uint32_t));
            AAsset_read(asset, buffer.data(), fileSize);
            AAsset_close(asset);
        }
    }
#endif

    if (buffer.empty()) {
        throw std::runtime_error("[WorldRenderer] Failed to open SPIR-V file: " + spvPath);
    }

    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = fileSize;
    createInfo.pCode = buffer.data();

    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(m_vkCtx.getDevice(), &createInfo, nullptr, &module) != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create VkShaderModule: " + spvPath);
    }
    return module;
}

void WorldRenderer::createMeshPipeline(VkFormat colorFormat, VkFormat depthFormat) {
    VkDevice dev = m_vkCtx.getDevice();

    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(World3DPushConstants);

    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushRange;

    if (vkCreatePipelineLayout(dev, &layoutInfo, nullptr, &m_pipelineLayout) != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create 3D VkPipelineLayout");
    }

    VkShaderModule vertModule = loadShaderModule("./assets/shaders/world3d.vert.spv");
    VkShaderModule fragModule = loadShaderModule("./assets/shaders/world3d.frag.spv");

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertModule;
    stages[0].pName = "main";

    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragModule;
    stages[1].pName = "main";

    VkVertexInputBindingDescription bindingDesc{};
    bindingDesc.binding = 0;
    bindingDesc.stride = sizeof(Vertex3D);
    bindingDesc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    std::array<VkVertexInputAttributeDescription, 3> attrDescs{};
    attrDescs[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex3D, position) };
    attrDescs[1] = { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex3D, normal) };
    attrDescs[2] = { 2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex3D, color) };

    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &bindingDesc;
    vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrDescs.size());
    vertexInput.pVertexAttributeDescriptions = attrDescs.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;

    VkPipelineColorBlendAttachmentState colorBlendAtt{};
    colorBlendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                   VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAtt.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAtt;

    std::array<VkDynamicState, 2> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkPipelineRenderingCreateInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    renderingInfo.colorAttachmentCount = 1;
    renderingInfo.pColorAttachmentFormats = &colorFormat;
    renderingInfo.depthAttachmentFormat = depthFormat;

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.pNext = &renderingInfo;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = m_pipelineLayout;

    VkResult res = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_pipeline);
    vkDestroyShaderModule(dev, fragModule, nullptr);
    vkDestroyShaderModule(dev, vertModule, nullptr);

    if (res != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create 3D Graphics Pipeline");
    }
}

void WorldRenderer::createSpriteDescriptorResources() {
    VkDevice dev = m_vkCtx.getDevice();

    VkDescriptorSetLayoutBinding samplerBinding{};
    samplerBinding.binding = 0;
    samplerBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    samplerBinding.descriptorCount = 1;
    samplerBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings = &samplerBinding;

    if (vkCreateDescriptorSetLayout(dev, &layoutInfo, nullptr, &m_spriteDescSetLayout) != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create Sprite VkDescriptorSetLayout");
    }

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = 1024;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 1024;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;

    if (vkCreateDescriptorPool(dev, &poolInfo, nullptr, &m_spriteDescPool) != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create Sprite VkDescriptorPool");
    }
}

void WorldRenderer::createSpritePipeline(VkFormat colorFormat, VkFormat depthFormat) {
    VkDevice dev = m_vkCtx.getDevice();

    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(Sprite2DPushConstants);

    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &m_spriteDescSetLayout;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushRange;

    if (vkCreatePipelineLayout(dev, &layoutInfo, nullptr, &m_spritePipelineLayout) != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create Sprite VkPipelineLayout");
    }

    VkShaderModule vertModule = loadShaderModule("./assets/shaders/sprite2d.vert.spv");
    VkShaderModule fragModule = loadShaderModule("./assets/shaders/sprite2d.frag.spv");

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertModule;
    stages[0].pName = "main";

    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragModule;
    stages[1].pName = "main";

    VkVertexInputBindingDescription bindingDesc{};
    bindingDesc.binding = 0;
    bindingDesc.stride = sizeof(SpriteVertex2D);
    bindingDesc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    std::array<VkVertexInputAttributeDescription, 2> attrDescs{};
    attrDescs[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SpriteVertex2D, position) };
    attrDescs[1] = { 1, 0, VK_FORMAT_R32G32_SFLOAT,    offsetof(SpriteVertex2D, texCoord) };

    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &bindingDesc;
    vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrDescs.size());
    vertexInput.pVertexAttributeDescriptions = attrDescs.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    // 2D Sprite 關閉背面剔除，允許直接用負縮放（scale.x = -1）做水平翻轉
    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    // 啟用深度測試（<= 允許同層後畫覆蓋先畫），直接用 Z 軸控制 2D 圖層順序
    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    // 標準 Alpha 透明混合
    VkPipelineColorBlendAttachmentState colorBlendAtt{};
    colorBlendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                   VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAtt.blendEnable = VK_TRUE;
    colorBlendAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAtt.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAtt.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAtt;

    std::array<VkDynamicState, 2> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkPipelineRenderingCreateInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    renderingInfo.colorAttachmentCount = 1;
    renderingInfo.pColorAttachmentFormats = &colorFormat;
    renderingInfo.depthAttachmentFormat = depthFormat;

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.pNext = &renderingInfo;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = m_spritePipelineLayout;

    VkResult res = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_spritePipeline);
    vkDestroyShaderModule(dev, fragModule, nullptr);
    vkDestroyShaderModule(dev, vertModule, nullptr);

    if (res != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create 2D Sprite Graphics Pipeline");
    }
}

Mesh3D WorldRenderer::createMesh(const std::vector<Vertex3D>& vertices, const std::vector<uint32_t>& indices) {
    Mesh3D mesh;
    if (vertices.empty() || indices.empty()) return mesh;

    VmaAllocator allocator = m_vkCtx.getAllocator();

    VkBufferCreateInfo vbInfo{};
    vbInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    vbInfo.size = vertices.size() * sizeof(Vertex3D);
    vbInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;

    VmaAllocationCreateInfo allocInfo{};
    allocInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;

    if (vmaCreateBuffer(allocator, &vbInfo, &allocInfo,
                        &mesh.vertexBuffer, &mesh.vertexAllocation, nullptr) != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create 3D vertex buffer");
    }

    void* mapped = nullptr;
    vmaMapMemory(allocator, mesh.vertexAllocation, &mapped);
    std::memcpy(mapped, vertices.data(), vbInfo.size);
    vmaUnmapMemory(allocator, mesh.vertexAllocation);

    VkBufferCreateInfo ibInfo{};
    ibInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    ibInfo.size = indices.size() * sizeof(uint32_t);
    ibInfo.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;

    if (vmaCreateBuffer(allocator, &ibInfo, &allocInfo,
                        &mesh.indexBuffer, &mesh.indexAllocation, nullptr) != VK_SUCCESS) {
        destroyMesh(mesh);
        throw std::runtime_error("[WorldRenderer] Failed to create 3D index buffer");
    }

    vmaMapMemory(allocator, mesh.indexAllocation, &mapped);
    std::memcpy(mapped, indices.data(), ibInfo.size);
    vmaUnmapMemory(allocator, mesh.indexAllocation);

    mesh.indexCount = static_cast<uint32_t>(indices.size());
    return mesh;
}

void WorldRenderer::destroyMesh(Mesh3D& mesh) {
    VmaAllocator allocator = m_vkCtx.getAllocator();
    if (mesh.indexBuffer != VK_NULL_HANDLE && mesh.indexAllocation != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator, mesh.indexBuffer, mesh.indexAllocation);
        mesh.indexBuffer = VK_NULL_HANDLE;
        mesh.indexAllocation = VK_NULL_HANDLE;
    }
    if (mesh.vertexBuffer != VK_NULL_HANDLE && mesh.vertexAllocation != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator, mesh.vertexBuffer, mesh.vertexAllocation);
        mesh.vertexBuffer = VK_NULL_HANDLE;
        mesh.vertexAllocation = VK_NULL_HANDLE;
    }
    mesh.indexCount = 0;
}

void WorldRenderer::createUnitCubeMesh() {
    const std::vector<Vertex3D> vertices = {
        // +Z (Front) - 藍綠色
        { {-0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.25f, 0.80f, 0.85f} },
        { { 0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.25f, 0.80f, 0.85f} },
        { { 0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.25f, 0.80f, 0.85f} },
        { {-0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.25f, 0.80f, 0.85f} },
        // -Z (Back) - 珊瑚紅
        { { 0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.90f, 0.35f, 0.40f} },
        { {-0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.90f, 0.35f, 0.40f} },
        { {-0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.90f, 0.35f, 0.40f} },
        { { 0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.90f, 0.35f, 0.40f} },
        // +X (Right) - 金黃色
        { { 0.5f, -0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.95f, 0.78f, 0.25f} },
        { { 0.5f, -0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {0.95f, 0.78f, 0.25f} },
        { { 0.5f,  0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {0.95f, 0.78f, 0.25f} },
        { { 0.5f,  0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.95f, 0.78f, 0.25f} },
        // -X (Left) - 紫羅蘭
        { {-0.5f, -0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.65f, 0.45f, 0.92f} },
        { {-0.5f, -0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {0.65f, 0.45f, 0.92f} },
        { {-0.5f,  0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {0.65f, 0.45f, 0.92f} },
        { {-0.5f,  0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.65f, 0.45f, 0.92f} },
        // +Y (Top) - 翡翠綠
        { {-0.5f,  0.5f,  0.5f}, { 0.0f,  1.0f,  0.0f}, {0.35f, 0.88f, 0.50f} },
        { { 0.5f,  0.5f,  0.5f}, { 0.0f,  1.0f,  0.0f}, {0.35f, 0.88f, 0.50f} },
        { { 0.5f,  0.5f, -0.5f}, { 0.0f,  1.0f,  0.0f}, {0.35f, 0.88f, 0.50f} },
        { {-0.5f,  0.5f, -0.5f}, { 0.0f,  1.0f,  0.0f}, {0.35f, 0.88f, 0.50f} },
        // -Y (Bottom) - 深灰藍
        { {-0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {0.42f, 0.48f, 0.58f} },
        { { 0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {0.42f, 0.48f, 0.58f} },
        { { 0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {0.42f, 0.48f, 0.58f} },
        { {-0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {0.42f, 0.48f, 0.58f} },
    };

    const std::vector<uint32_t> indices = {
         0,  1,  2,  2,  3,  0,
         4,  5,  6,  6,  7,  4,
         8,  9, 10, 10, 11,  8,
        12, 13, 14, 14, 15, 12,
        16, 17, 18, 18, 19, 16,
        20, 21, 22, 22, 23, 20
    };

    m_unitCube = createMesh(vertices, indices);
}

void WorldRenderer::createSpriteQuadMesh() {
    // 中心點在 (0, 0, 0)、寬高 1x1 的 2D Quad（UV 左上 (0,0) -> 右下 (1,1)）
    const std::array<SpriteVertex2D, 4> vertices = {{
        { {-0.5f, -0.5f, 0.0f}, {0.0f, 1.0f} },
        { { 0.5f, -0.5f, 0.0f}, {1.0f, 1.0f} },
        { { 0.5f,  0.5f, 0.0f}, {1.0f, 0.0f} },
        { {-0.5f,  0.5f, 0.0f}, {0.0f, 0.0f} }
    }};
    const std::array<uint32_t, 6> indices = { 0, 1, 2, 2, 3, 0 };

    VmaAllocator allocator = m_vkCtx.getAllocator();
    VmaAllocationCreateInfo allocInfo{};
    allocInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;

    VkBufferCreateInfo vbInfo{};
    vbInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    vbInfo.size = vertices.size() * sizeof(SpriteVertex2D);
    vbInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;

    if (vmaCreateBuffer(allocator, &vbInfo, &allocInfo,
                        &m_spriteQuad.vertexBuffer, &m_spriteQuad.vertexAllocation, nullptr) != VK_SUCCESS) {
        throw std::runtime_error("[WorldRenderer] Failed to create 2D sprite vertex buffer");
    }

    void* mapped = nullptr;
    vmaMapMemory(allocator, m_spriteQuad.vertexAllocation, &mapped);
    std::memcpy(mapped, vertices.data(), vbInfo.size);
    vmaUnmapMemory(allocator, m_spriteQuad.vertexAllocation);

    VkBufferCreateInfo ibInfo{};
    ibInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    ibInfo.size = indices.size() * sizeof(uint32_t);
    ibInfo.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;

    if (vmaCreateBuffer(allocator, &ibInfo, &allocInfo,
                        &m_spriteQuad.indexBuffer, &m_spriteQuad.indexAllocation, nullptr) != VK_SUCCESS) {
        destroyMesh(m_spriteQuad);
        throw std::runtime_error("[WorldRenderer] Failed to create 2D sprite index buffer");
    }

    vmaMapMemory(allocator, m_spriteQuad.indexAllocation, &mapped);
    std::memcpy(mapped, indices.data(), ibInfo.size);
    vmaUnmapMemory(allocator, m_spriteQuad.indexAllocation);

    m_spriteQuad.indexCount = static_cast<uint32_t>(indices.size());
}

void WorldRenderer::begin(VkCommandBuffer cmd, const glm::mat4& viewProj) {
    m_currentCmd = cmd;
    m_viewProj = viewProj;
    m_activePipeline = ActivePipeline::None;
}

void WorldRenderer::end() {
    m_currentCmd = VK_NULL_HANDLE;
    m_activePipeline = ActivePipeline::None;
}

void WorldRenderer::ensureMeshPipelineBound() {
    if (m_activePipeline == ActivePipeline::Mesh3D) return;
    vkCmdBindPipeline(m_currentCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
    m_activePipeline = ActivePipeline::Mesh3D;
}

void WorldRenderer::ensureSpritePipelineBound() {
    if (m_activePipeline == ActivePipeline::Sprite2D) return;
    vkCmdBindPipeline(m_currentCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_spritePipeline);
    m_activePipeline = ActivePipeline::Sprite2D;
}

const VulkanTexture* WorldRenderer::getOrUploadTexture(const ImageResource& image) {
    if (!image.isLoaded() || image.getPixels().empty()) return nullptr;

    auto& entry = m_imageCache[&image];
    if (entry.uploadedRevision != image.getRevision() || !entry.texture.isValid()) {
        entry.texture = VulkanTexture(
            m_vkCtx,
            m_spriteDescPool,
            m_spriteDescSetLayout,
            image.getPixels().data(),
            image.getWidth(),
            image.getHeight(),
            4
        );
        entry.uploadedRevision = image.getRevision();
    }
    return &entry.texture;
}

void WorldRenderer::drawMesh(const Mesh3D& mesh, const glm::mat4& model) {
    if (m_currentCmd == VK_NULL_HANDLE || mesh.indexCount == 0) return;
    ensureMeshPipelineBound();

    World3DPushConstants pc;
    pc.mvp = m_viewProj * model;
    pc.model = model;
    vkCmdPushConstants(m_currentCmd, m_pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(World3DPushConstants), &pc);

    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(m_currentCmd, 0, 1, &mesh.vertexBuffer, &offset);
    vkCmdBindIndexBuffer(m_currentCmd, mesh.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(m_currentCmd, mesh.indexCount, 1, 0, 0, 0);
}

void WorldRenderer::drawCube(const glm::mat4& model) {
    drawMesh(m_unitCube, model);
}

void WorldRenderer::drawSprite(const glm::mat4& model,
                               const glm::vec4& color,
                               const glm::vec4& uvRect) {
    drawSprite(model, m_whiteTexture, color, uvRect);
}

void WorldRenderer::drawSprite(const glm::mat4& model,
                               const VulkanTexture& texture,
                               const glm::vec4& color,
                               const glm::vec4& uvRect) {
    if (m_currentCmd == VK_NULL_HANDLE || !texture.isValid() || m_spriteQuad.indexCount == 0) return;
    ensureSpritePipelineBound();

    VkDescriptorSet descSet = texture.getDescriptorSet();
    vkCmdBindDescriptorSets(m_currentCmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            m_spritePipelineLayout, 0, 1, &descSet, 0, nullptr);

    Sprite2DPushConstants pc;
    pc.mvp = m_viewProj * model;
    pc.color = color;
    pc.uvRect = uvRect;
    vkCmdPushConstants(m_currentCmd, m_spritePipelineLayout, VK_SHADER_STAGE_VERTEX_BIT,
                       0, sizeof(Sprite2DPushConstants), &pc);

    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(m_currentCmd, 0, 1, &m_spriteQuad.vertexBuffer, &offset);
    vkCmdBindIndexBuffer(m_currentCmd, m_spriteQuad.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(m_currentCmd, m_spriteQuad.indexCount, 1, 0, 0, 0);
}

void WorldRenderer::drawSprite(const glm::mat4& model,
                               const ImageResource& image,
                               const glm::vec4& color,
                               const glm::vec4& uvRect) {
    const VulkanTexture* tex = getOrUploadTexture(image);
    if (!tex) return;
    drawSprite(model, *tex, color, uvRect);
}
