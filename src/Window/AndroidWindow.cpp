#include <Window/AndroidWindow.h>

#ifdef __ANDROID__

#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan_android.h>
#include <Core/InputCode.h>
#include <Event/Event.h>
#include <Renderer/VulkanContext.h>
#include <System/LoggerSystem.h>
#include <stdexcept>

AndroidWindow::AndroidWindow(ANativeWindow* nativeWindow,
                             VulkanContext& vkCtx,
                             EventBus& eventBus,
                             LoggerSystem& logger,
                             bool rebuildWindowOnResume)
    : m_vkCtx(vkCtx),
      m_eventBus(eventBus),
      m_logger(logger),
      m_rebuildOnResume(rebuildWindowOnResume) {
    createSyncObjects();
    if (nativeWindow) {
        onWindowInit(nativeWindow);
    }
}

AndroidWindow::~AndroidWindow() {
    m_vkCtx.waitIdle();
    cleanupSyncObjects();
    destroySurfaceAndSwapchain();
}

void AndroidWindow::onWindowInit(ANativeWindow* nativeWindow) {
    if (!nativeWindow) return;

    // 若使用者關閉 rebuildWindowOnResume，切背景/鎖屏回來後保持無頭運行、不重建渲染表面
    if (m_hasInitializedOnce && !m_rebuildOnResume) {
        m_headlessSuspended = true;
        m_logger.info("[AndroidWindow] rebuildWindowOnResume=false，維持無頭模式且不恢復渲染。");
        return;
    }

    m_headlessSuspended = false;
    createSurfaceAndSwapchain(nativeWindow);
    m_hasInitializedOnce = true;

    int w = static_cast<int>(m_swapchainExtent.width);
    int h = static_cast<int>(m_swapchainExtent.height);
    if (w > 0 && h > 0) {
        m_eventBus.publish(WindowResizeEvent(w, h));
    }
}

void AndroidWindow::onWindowTerm() {
    m_vkCtx.waitIdle();
    destroySurfaceAndSwapchain();
    if (!m_rebuildOnResume) {
        m_headlessSuspended = true;
        m_logger.info("[AndroidWindow] 視窗已銷毀，依設定切換為背景無頭運行。");
    }
}

void AndroidWindow::onFocusChanged(bool focused) {
    m_windowFocused = focused;
    m_eventBus.publish(WindowFocusEvent(focused));
}

void AndroidWindow::getFramebufferSize(int& outWidth, int& outHeight) const {
    if (m_nativeWindow) {
        outWidth = ANativeWindow_getWidth(m_nativeWindow);
        outHeight = ANativeWindow_getHeight(m_nativeWindow);
    } else {
        outWidth = static_cast<int>(m_swapchainExtent.width);
        outHeight = static_cast<int>(m_swapchainExtent.height);
    }
}

int32_t AndroidWindow::handleInputEvent(const AInputEvent* event) {
    if (!event) return 0;

    const int32_t eventType = AInputEvent_getType(event);
    if (eventType == AINPUT_EVENT_TYPE_MOTION) {
        if (m_killSwitch && m_killSwitch->disableTouch) {
            return 0;
        }
        const int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        const double x = static_cast<double>(AMotionEvent_getX(event, 0));
        const double y = static_cast<double>(AMotionEvent_getY(event, 0));

        m_eventBus.publish(MouseMovedEvent(x, y));
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            m_eventBus.publish(MouseButtonEvent(InputCode::MouseLeft, InputCode::ActionPress, 0, x, y));
            return 1;
        } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
            m_eventBus.publish(MouseButtonEvent(InputCode::MouseLeft, InputCode::ActionRelease, 0, x, y));
            return 1;
        } else if (action == AMOTION_EVENT_ACTION_MOVE) {
            return 1;
        }
    } else if (eventType == AINPUT_EVENT_TYPE_KEY) {
        if (m_killSwitch && m_killSwitch->disableKeyboard) {
            return 0;
        }
        const int32_t keyCode = AKeyEvent_getKeyCode(event);
        const int32_t action = AKeyEvent_getAction(event);

        int mappedKey = keyCode;
        if (keyCode == AKEYCODE_BACK) {
            mappedKey = InputCode::KeyEscape;
        } else if (keyCode == AKEYCODE_ENTER) {
            mappedKey = InputCode::KeyEnter;
        } else if (keyCode == AKEYCODE_DEL) {
            mappedKey = InputCode::KeyBackspace;
        }

        const int mappedAction = (action == AKEY_EVENT_ACTION_DOWN) ? InputCode::ActionPress : InputCode::ActionRelease;
        KeyEvent keyEvent(mappedKey, keyCode, mappedAction, 0);
        m_eventBus.publish(keyEvent);

        if (!keyEvent.isHandled) {
            if (mappedAction == InputCode::ActionPress) {
                m_eventBus.publish(KeyPressedEvent(mappedKey, keyCode, 0));
            } else {
                m_eventBus.publish(KeyReleasedEvent(mappedKey, keyCode, 0));
            }
        }
        return keyEvent.isHandled ? 1 : 0;
    }

    return 0;
}

void AndroidWindow::createSurfaceAndSwapchain(ANativeWindow* nativeWindow) {
    destroySurfaceAndSwapchain();
    m_nativeWindow = nativeWindow;

    VkAndroidSurfaceCreateInfoKHR surfInfo{};
    surfInfo.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    surfInfo.window = m_nativeWindow;

    if (vkCreateAndroidSurfaceKHR(m_vkCtx.getInstance(), &surfInfo, nullptr, &m_surface) != VK_SUCCESS) {
        m_nativeWindow = nullptr;
        throw std::runtime_error("[AndroidWindow] Failed to create VkAndroidSurfaceKHR");
    }

    int w = ANativeWindow_getWidth(m_nativeWindow);
    int h = ANativeWindow_getHeight(m_nativeWindow);
    if (w <= 0 || h <= 0) return;

    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_vkCtx.getPhysicalDevice(), m_surface, &caps);
    VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)) {
        if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) {
            compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
            compositeAlpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR) {
            compositeAlpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
        }
    }

    vkb::SwapchainBuilder builder{
        m_vkCtx.getPhysicalDevice(),
        m_vkCtx.getDevice(),
        m_surface
    };

    auto swapRet = builder
        .set_desired_format({ VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR })
        .add_fallback_format({ VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR })
        .set_desired_present_mode(VK_PRESENT_MODE_FIFO_KHR)
        .set_pre_transform_flags(VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
        .set_composite_alpha_flags(compositeAlpha)
        .set_desired_extent(static_cast<uint32_t>(w), static_cast<uint32_t>(h))
        .build();

    if (!swapRet) {
        throw std::runtime_error("[AndroidWindow] Failed to create Android Swapchain: " + swapRet.error().message());
    }

    m_vkbSwapchain = swapRet.value();
    m_swapchainImageFormat = m_vkbSwapchain.image_format;
    m_swapchainExtent = m_vkbSwapchain.extent;
    m_swapchainImages = m_vkbSwapchain.get_images().value();
    m_swapchainImageViews = m_vkbSwapchain.get_image_views().value();
}

void AndroidWindow::destroySurfaceAndSwapchain() {
    if (!m_swapchainImageViews.empty()) {
        m_vkbSwapchain.destroy_image_views(m_swapchainImageViews);
        m_swapchainImageViews.clear();
    }
    m_swapchainImages.clear();
    if (m_vkbSwapchain.swapchain != VK_NULL_HANDLE) {
        vkb::destroy_swapchain(m_vkbSwapchain);
        m_vkbSwapchain = {};
    }
    if (m_surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(m_vkCtx.getInstance(), m_surface, nullptr);
        m_surface = VK_NULL_HANDLE;
    }
    m_nativeWindow = nullptr;
}

void AndroidWindow::recreateSwapchain() {
    if (!m_nativeWindow || m_headlessSuspended) return;
    m_vkCtx.waitIdle();
    ANativeWindow* win = m_nativeWindow;
    createSurfaceAndSwapchain(win);
}

void AndroidWindow::createSyncObjects() {
    VkDevice dev = m_vkCtx.getDevice();

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = m_vkCtx.getGraphicsQueueFamily();
    vkCreateCommandPool(dev, &poolInfo, nullptr, &m_commandPool);

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkSemaphoreCreateInfo semInfo{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    VkFenceCreateInfo fenceInfo{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (auto& frame : m_frames) {
        vkAllocateCommandBuffers(dev, &allocInfo, &frame.commandBuffer);
        vkCreateSemaphore(dev, &semInfo, nullptr, &frame.imageAvailableSemaphore);
        vkCreateSemaphore(dev, &semInfo, nullptr, &frame.renderFinishedSemaphore);
        vkCreateFence(dev, &fenceInfo, nullptr, &frame.inFlightFence);
    }
}

void AndroidWindow::cleanupSyncObjects() {
    VkDevice dev = m_vkCtx.getDevice();
    for (auto& frame : m_frames) {
        if (frame.inFlightFence != VK_NULL_HANDLE) vkDestroyFence(dev, frame.inFlightFence, nullptr);
        if (frame.renderFinishedSemaphore != VK_NULL_HANDLE) vkDestroySemaphore(dev, frame.renderFinishedSemaphore, nullptr);
        if (frame.imageAvailableSemaphore != VK_NULL_HANDLE) vkDestroySemaphore(dev, frame.imageAvailableSemaphore, nullptr);
        frame = {};
    }
    if (m_commandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(dev, m_commandPool, nullptr);
        m_commandPool = VK_NULL_HANDLE;
    }
}

VkCommandBuffer AndroidWindow::beginCommandBuffer(uint32_t& outImageIndex) {
    if (!hasRenderSurface() || m_vkbSwapchain.swapchain == VK_NULL_HANDLE) {
        return VK_NULL_HANDLE;
    }

    VkDevice dev = m_vkCtx.getDevice();
    FrameSyncData& frame = m_frames[m_currentFrame];

    vkWaitForFences(dev, 1, &frame.inFlightFence, VK_TRUE, UINT64_MAX);
    VkResult res = vkAcquireNextImageKHR(dev, m_vkbSwapchain.swapchain, UINT64_MAX,
                                         frame.imageAvailableSemaphore, VK_NULL_HANDLE, &outImageIndex);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain();
        return VK_NULL_HANDLE;
    }
    if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR) {
        return VK_NULL_HANDLE;
    }

    vkResetFences(dev, 1, &frame.inFlightFence);
    vkResetCommandBuffer(frame.commandBuffer, 0);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(frame.commandBuffer, &beginInfo);
    return frame.commandBuffer;
}

void AndroidWindow::beginSwapchainRendering(VkCommandBuffer cmd, uint32_t imageIndex) {
    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.image = m_swapchainImages[imageIndex];
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    VkDependencyInfo depInfo{};
    depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    depInfo.imageMemoryBarrierCount = 1;
    depInfo.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &depInfo);

    VkRenderingAttachmentInfo colorAtt{};
    colorAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colorAtt.imageView = m_swapchainImageViews[imageIndex];
    colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.clearValue.color = {{ 0.08f, 0.09f, 0.12f, 1.0f }};

    VkRenderingInfo renderInfo{};
    renderInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    renderInfo.renderArea = { {0, 0}, m_swapchainExtent };
    renderInfo.layerCount = 1;
    renderInfo.colorAttachmentCount = 1;
    renderInfo.pColorAttachments = &colorAtt;

    vkCmdBeginRendering(cmd, &renderInfo);

    VkViewport vp{ 0.0f, 0.0f, static_cast<float>(m_swapchainExtent.width), static_cast<float>(m_swapchainExtent.height), 0.0f, 1.0f };
    VkRect2D scissor{ {0, 0}, m_swapchainExtent };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void AndroidWindow::endFrame(uint32_t imageIndex) {
    FrameSyncData& frame = m_frames[m_currentFrame];
    VkCommandBuffer cmd = frame.commandBuffer;

    vkCmdEndRendering(cmd);

    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrier.image = m_swapchainImages[imageIndex];
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    VkDependencyInfo depInfo{};
    depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    depInfo.imageMemoryBarrierCount = 1;
    depInfo.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &depInfo);

    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &frame.imageAvailableSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &frame.renderFinishedSemaphore;

    vkQueueSubmit(m_vkCtx.getGraphicsQueue(), 1, &submitInfo, frame.inFlightFence);

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &frame.renderFinishedSemaphore;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &m_vkbSwapchain.swapchain;
    presentInfo.pImageIndices = &imageIndex;

    VkResult res = vkQueuePresentKHR(m_vkCtx.getPresentQueue(), &presentInfo);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain();
    }

    m_currentFrame = (m_currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

#endif // __ANDROID__
