#ifndef GIRIGARA_CORE_GIRIGARA_LOOP_STATES_H
#define GIRIGARA_CORE_GIRIGARA_LOOP_STATES_H

#include <Girigara.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

// ==========================================
// 狀態 1：基礎遊戲持續迴圈模式（不間斷步進邏輯與渲染）
// 支援：
//  1) 直接以設定建構：Loop_even_matter_what_happens game(config);
//  2) 移動建構接管上一個狀態並清空之：Loop_even_matter_what_happens game(std::move(prevState));
//  3) 掛載為動態狀態物件：engine.setLoopState<Loop_even_matter_what_happens>();
// ==========================================
class GIRIGARA_API Loop_even_matter_what_happens : public Girigara {
public:
    explicit Loop_even_matter_what_happens(const GirigaraConfig& config = GirigaraConfig{});
    explicit Loop_even_matter_what_happens(Girigara&& prevState) noexcept;
    explicit Loop_even_matter_what_happens(Girigara::StateTag) noexcept;

    Loop_even_matter_what_happens(Loop_even_matter_what_happens&& other) noexcept;
    Loop_even_matter_what_happens& operator=(Loop_even_matter_what_happens&& other) noexcept;
    ~Loop_even_matter_what_happens() override = default;

    const char* getLoopStateName() const noexcept override { return "Loop_even_matter_what_happens"; }

protected:
    void runLoop(Girigara& host) override;
};

// ==========================================
// 狀態 2：事件阻塞模式（傳統軟體模式）
// 僅在收到鍵盤、滑鼠、觸控、視窗、網路事件，或外部喚醒時才更新邏輯與重繪畫面；
// 並支援可插拔定時執行緒（預設每隔 1 秒發出 FrameUpdateTickEvent 更新畫面）。
// 支援以 Until_the_Echo_Response(std::move(prevState), ...) 直接接管並清空上一個狀態。
// ==========================================
class GIRIGARA_API Until_the_Echo_Response : public Girigara {
public:
    explicit Until_the_Echo_Response(
        const GirigaraConfig& config = GirigaraConfig{},
        bool enableHeartbeat = false,
        std::chrono::milliseconds heartbeatInterval = std::chrono::milliseconds(1000));

    explicit Until_the_Echo_Response(
        Girigara&& prevState,
        bool enableHeartbeat = false,
        std::chrono::milliseconds heartbeatInterval = std::chrono::milliseconds(1000)) noexcept;

    explicit Until_the_Echo_Response(
        Girigara::StateTag,
        bool enableHeartbeat = false,
        std::chrono::milliseconds heartbeatInterval = std::chrono::milliseconds(1000)) noexcept;

    Until_the_Echo_Response(Until_the_Echo_Response&& other) noexcept;
    Until_the_Echo_Response& operator=(Until_the_Echo_Response&& other) noexcept;
    ~Until_the_Echo_Response() override;

    const char* getLoopStateName() const noexcept override { return "Until_the_Echo_Response"; }

    // 動態啟閉插入式定時更新執行緒（預設每隔 1 秒發出 FrameUpdateTickEvent 更新畫面）
    void setHeartbeatEnabled(bool enabled);
    bool isHeartbeatEnabled() const noexcept { return m_heartbeatEnabled.load(std::memory_order_acquire); }

    void setHeartbeatInterval(std::chrono::milliseconds interval);
    std::chrono::milliseconds getHeartbeatInterval() const noexcept;

protected:
    void runLoop(Girigara& host) override;
    void onBeforeMoveOut() noexcept override;

private:
    void startHeartbeatThread(Girigara& host);
    void stopHeartbeatThread() noexcept;

    std::atomic<bool> m_heartbeatEnabled{false};
    std::atomic<int64_t> m_heartbeatIntervalMs{1000};
    std::atomic<bool> m_heartbeatStopping{false};

    mutable std::mutex m_heartbeatMutex;
    std::condition_variable m_heartbeatCv;
    std::jthread m_heartbeatThread;
    Girigara* m_activeHost{nullptr};
};

#endif // GIRIGARA_CORE_GIRIGARA_LOOP_STATES_H
