#ifndef GIRIGARA_WINDOW_IPLATFORM_WINDOW_H
#define GIRIGARA_WINDOW_IPLATFORM_WINDOW_H

#include <Core/Export.h>
#include <Core/InputKillSwitch.h>
#include <vulkan/vulkan.h>
#include <cstdint>
#include <string>

class GIRIGARA_API IPlatformWindow {
public:
    virtual ~IPlatformWindow() = default;

    virtual bool shouldClose() const = 0;
    virtual void pollEvents() const = 0;
    // 事件阻塞等待（timeoutSeconds < 0 代表無限等待直到有 OS 事件或 postEmptyEvent 喚醒）
    virtual void waitEvents(double /*timeoutSeconds*/ = -1.0) const { pollEvents(); }
    // 跨執行緒喚醒正在 waitEvents() 中阻塞的主迴圈
    virtual void postEmptyEvent() const {}
    // 寫入系統剪貼簿
    virtual void setClipboardText(const std::string& /*text*/) const {}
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
