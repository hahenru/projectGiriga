#ifndef GIRIGARA_WINDOW_ANDROID_WINDOW_H
#define GIRIGARA_WINDOW_ANDROID_WINDOW_H

#ifdef __ANDROID__

#include <Window/IPlatformWindow.h>
#include <Event/EventBus.h>
#include <VkBootstrap.h>
#include <android/native_window.h>
#include <android/input.h>
#include <array>
#include <functional>
#include <vector>

class LoggerSystem;
class VulkanContext;

class GIRIGARA_API AndroidWindow : public IPlatformWindow {
public:
    static constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;

    AndroidWindow(ANativeWindow* nativeWindow,
                  VulkanContext& vkCtx,
                  EventBus& eventBus,
                  LoggerSystem& logger,
                  bool rebuildWindowOnResume = true);
    ~AndroidWindow() override;

    AndroidWindow(const AndroidWindow&) = delete;
    AndroidWindow& operator=(const AndroidWindow&) = delete;

    // Android 生命週期回調（由 android_main 的 APP_CMD_* 呼叫）
    void onWindowInit(ANativeWindow* nativeWindow);
    void onWindowTerm();
    void onFocusChanged(bool focused);
    void requestClose() noexcept { m_shouldClose = true; }
    void setRebuildWindowOnResume(bool rebuild) noexcept { m_rebuildOnResume = rebuild; }
    void setPollCallback(std::function<void()> callback) { m_pollCallback = std::move(callback); }
    void setWaitCallback(std::function<void(int)> callback) { m_waitCallback = std::move(callback); }
    void setWakeCallback(std::function<void()> callback) { m_wakeCallback = std::move(callback); }

    // Android 原生輸入事件轉發至 EventBus（受 InputKillSwitch 總開關控制）
    int32_t handleInputEvent(const AInputEvent* event);

    bool shouldClose() const override { return m_shouldClose; }
    void pollEvents() const override {
        if (m_pollCallback) m_pollCallback();
    }
    void waitEvents(double timeoutSeconds = -1.0) const override {
        if (m_waitCallback) {
            const int timeoutMs = (timeoutSeconds < 0.0)
                ? -1
                : static_cast<int>(timeoutSeconds * 1000.0);
            m_waitCallback(timeoutMs);
        } else if (m_pollCallback) {
            m_pollCallback();
        }
    }
    void postEmptyEvent() const override {
        if (m_wakeCallback) m_wakeCallback();
    }
    bool isWindowFocused() const override { return m_windowFocused; }
    bool hasRenderSurface() const override { return m_surface != VK_NULL_HANDLE && !m_headlessSuspended; }
    void getFramebufferSize(int& outWidth, int& outHeight) const override;
    void setInputKillSwitch(const InputKillSwitch* killSwitch) noexcept override { m_killSwitch = killSwitch; }

    VkCommandBuffer beginCommandBuffer(uint32_t& outImageIndex) override;
    void beginSwapchainRendering(VkCommandBuffer cmd, uint32_t imageIndex) override;
    void endFrame(uint32_t imageIndex) override;

    VkFormat getSwapchainImageFormat() const override { return m_swapchainImageFormat; }
    VkExtent2D getSwapchainExtent() const override { return m_swapchainExtent; }

private:
    struct FrameSyncData {
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        VkSemaphore imageAvailableSemaphore = VK_NULL_HANDLE;
        VkSemaphore renderFinishedSemaphore = VK_NULL_HANDLE;
        VkFence inFlightFence = VK_NULL_HANDLE;
    };

    void createSurfaceAndSwapchain(ANativeWindow* nativeWindow);
    void destroySurfaceAndSwapchain();
    void recreateSwapchain();
    void createSyncObjects();
    void cleanupSyncObjects();

    ANativeWindow* m_nativeWindow = nullptr;
    VulkanContext& m_vkCtx;
    EventBus& m_eventBus;
    LoggerSystem& m_logger;
    const InputKillSwitch* m_killSwitch = nullptr;
    std::function<void()> m_pollCallback;
    std::function<void(int)> m_waitCallback;
    std::function<void()> m_wakeCallback;

    bool m_rebuildOnResume = true;
    bool m_hasInitializedOnce = false;
    bool m_headlessSuspended = false; // rebuildOnResume == false 時，切背景後永久保持無頭執行不恢復渲染
    bool m_windowFocused = true;
    bool m_shouldClose = false;

    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    vkb::Swapchain m_vkbSwapchain;
    VkFormat m_swapchainImageFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D m_swapchainExtent{ 0, 0 };
    std::vector<VkImage> m_swapchainImages;
    std::vector<VkImageView> m_swapchainImageViews;

    VkCommandPool m_commandPool = VK_NULL_HANDLE;
    std::array<FrameSyncData, MAX_FRAMES_IN_FLIGHT> m_frames{};
    uint32_t m_currentFrame = 0;
};

#endif // __ANDROID__

#endif // GIRIGARA_WINDOW_ANDROID_WINDOW_H
