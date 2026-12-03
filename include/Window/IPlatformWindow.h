#ifndef GIRIGARA_WINDOW_IPLATFORM_WINDOW_H
#define GIRIGARA_WINDOW_IPLATFORM_WINDOW_H

#include <Core/Export.h>
#include <Core/InputKillSwitch.h>
#include <vulkan/vulkan.h>
#include <cstdint>

class GIRIGARA_API IPlatformWindow {
public:
    virtual ~IPlatformWindow() = default;

    virtual bool shouldClose() const = 0;
    virtual void pollEvents() const = 0;
    virtual bool isWindowFocused() const = 0;
    virtual bool hasRenderSurface() const = 0;
    virtual void getFramebufferSize(int& outWidth, int& outHeight) const = 0;

    virtual void setInputKillSwitch(const InputKillSwitch* killSwitch) noexcept = 0;

    virtual VkCommandBuffer beginCommandBuffer(uint32_t& outImageIndex) = 0;
    virtual void beginSwapchainRendering(VkCommandBuffer cmd, uint32_t imageIndex) = 0;
    virtual void endFrame(uint32_t imageIndex) = 0;

    virtual VkFormat getSwapchainImageFormat() const = 0;
    virtual VkExtent2D getSwapchainExtent() const = 0;
};

#endif // GIRIGARA_WINDOW_IPLATFORM_WINDOW_H
