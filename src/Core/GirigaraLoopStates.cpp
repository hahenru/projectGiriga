#include <Core/GirigaraLoopStates.h>
#include <Event/Event.h>
#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

// ==========================================
// Loop_even_matter_what_happens
// ==========================================

Loop_even_matter_what_happens::Loop_even_matter_what_happens(const GirigaraConfig& config)
    : Girigara(config) {}

Loop_even_matter_what_happens::Loop_even_matter_what_happens(Girigara&& prevState) noexcept
    : Girigara(std::move(prevState)) {}

Loop_even_matter_what_happens::Loop_even_matter_what_happens(Girigara::StateTag tag) noexcept
    : Girigara(tag) {}

Loop_even_matter_what_happens::Loop_even_matter_what_happens(Loop_even_matter_what_happens&& other) noexcept
    : Girigara(std::move(other)) {}

Loop_even_matter_what_happens& Loop_even_matter_what_happens::operator=(Loop_even_matter_what_happens&& other) noexcept {
    if (this != &other) {
        Girigara::operator=(std::move(other));
    }
    return *this;
}

void Loop_even_matter_what_happens::runLoop(Girigara& host) {
    runContinuousLoop(host);
}

// ==========================================
// Until_the_Echo_Response
// ==========================================

Until_the_Echo_Response::Until_the_Echo_Response(const GirigaraConfig& config,
                                                 bool enableHeartbeat,
                                                 std::chrono::milliseconds heartbeatInterval)
    : Girigara(config),
      m_heartbeatEnabled(enableHeartbeat),
      m_heartbeatIntervalMs(std::max<int64_t>(1, heartbeatInterval.count())) {}

Until_the_Echo_Response::Until_the_Echo_Response(Girigara&& prevState,
                                                 bool enableHeartbeat,
                                                 std::chrono::milliseconds heartbeatInterval) noexcept
    : Girigara(std::move(prevState)),
      m_heartbeatEnabled(enableHeartbeat),
      m_heartbeatIntervalMs(std::max<int64_t>(1, heartbeatInterval.count())) {}

Until_the_Echo_Response::Until_the_Echo_Response(Girigara::StateTag tag,
                                                 bool enableHeartbeat,
                                                 std::chrono::milliseconds heartbeatInterval) noexcept
    : Girigara(tag),
      m_heartbeatEnabled(enableHeartbeat),
      m_heartbeatIntervalMs(std::max<int64_t>(1, heartbeatInterval.count())) {}

Until_the_Echo_Response::Until_the_Echo_Response(Until_the_Echo_Response&& other) noexcept
    : Girigara(std::move(other)),
      m_heartbeatEnabled(other.m_heartbeatEnabled.exchange(false, std::memory_order_acq_rel)),
      m_heartbeatIntervalMs(other.m_heartbeatIntervalMs.load(std::memory_order_acquire)) {}

Until_the_Echo_Response& Until_the_Echo_Response::operator=(Until_the_Echo_Response&& other) noexcept {
    if (this != &other) {
        stopHeartbeatThread();
        other.stopHeartbeatThread();
        Girigara::operator=(std::move(other));
        m_heartbeatEnabled.store(other.m_heartbeatEnabled.exchange(false, std::memory_order_acq_rel),
                                 std::memory_order_release);
        m_heartbeatIntervalMs.store(other.m_heartbeatIntervalMs.load(std::memory_order_acquire),
                                    std::memory_order_release);
    }
    return *this;
}

Until_the_Echo_Response::~Until_the_Echo_Response() {
    stopHeartbeatThread();
}

void Until_the_Echo_Response::onBeforeMoveOut() noexcept {
    stopHeartbeatThread();
    std::lock_guard<std::mutex> lock(m_heartbeatMutex);
    m_activeHost = nullptr;
}

void Until_the_Echo_Response::setHeartbeatEnabled(bool enabled) {
    m_heartbeatEnabled.store(enabled, std::memory_order_release);

    Girigara* hostToStart = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_heartbeatMutex);
        if (enabled && m_activeHost && !m_heartbeatThread.joinable()) {
            hostToStart = m_activeHost;
        }
    }

    if (enabled) {
        if (hostToStart) {
            startHeartbeatThread(*hostToStart);
        }
    } else {
        stopHeartbeatThread();
    }
}

void Until_the_Echo_Response::setHeartbeatInterval(std::chrono::milliseconds interval) {
    const int64_t clamped = std::max<int64_t>(1, interval.count());
    m_heartbeatIntervalMs.store(clamped, std::memory_order_release);
    m_heartbeatCv.notify_all();
}

std::chrono::milliseconds Until_the_Echo_Response::getHeartbeatInterval() const noexcept {
    return std::chrono::milliseconds(m_heartbeatIntervalMs.load(std::memory_order_acquire));
}

void Until_the_Echo_Response::startHeartbeatThread(Girigara& host) {
    stopHeartbeatThread();

    m_heartbeatStopping.store(false, std::memory_order_release);
    m_heartbeatThread = std::jthread([this, &host]() {
        uint64_t tickCount = 0;
        auto lastTick = std::chrono::steady_clock::now();

        while (!m_heartbeatStopping.load(std::memory_order_acquire) &&
               m_heartbeatEnabled.load(std::memory_order_acquire)) {
            const auto interval = std::chrono::milliseconds(
                m_heartbeatIntervalMs.load(std::memory_order_acquire)
            );

            std::unique_lock<std::mutex> lock(m_heartbeatMutex);
            m_heartbeatCv.wait_for(lock, interval, [this]() {
                return m_heartbeatStopping.load(std::memory_order_acquire) ||
                       !m_heartbeatEnabled.load(std::memory_order_acquire);
            });

            if (m_heartbeatStopping.load(std::memory_order_acquire) ||
                !m_heartbeatEnabled.load(std::memory_order_acquire)) {
                break;
            }

            const auto now = std::chrono::steady_clock::now();
            const float dtSec = std::chrono::duration<float>(now - lastTick).count();
            lastTick = now;

            // 排入每秒更新脈衝事件，EventBus::enqueue 會自動呼叫 host.requestWakeup() 喚醒主迴圈
            host.getEventBus().enqueue(FrameUpdateTickEvent(++tickCount, dtSec));
        }
    });
}

void Until_the_Echo_Response::stopHeartbeatThread() noexcept {
    m_heartbeatStopping.store(true, std::memory_order_release);
    m_heartbeatCv.notify_all();
    if (m_heartbeatThread.joinable()) {
        m_heartbeatThread.join();
    }
}

void Until_the_Echo_Response::runLoop(Girigara& host) {
    {
        std::lock_guard<std::mutex> lock(m_heartbeatMutex);
        m_activeHost = &host;
    }

    if (m_heartbeatEnabled.load(std::memory_order_acquire)) {
        startHeartbeatThread(host);
    }

    using clock = std::chrono::steady_clock;
    auto lastUpdate = clock::now();

    // 進入事件阻塞模式時先繪製首幀，確保畫面立即呈現而非黑屏
    bool needsRedraw = true;
    int lastFbW = 0;
    int lastFbH = 0;
    uint64_t lastEventVersion = host.getEventBus().getEventVersion();

    while (shouldContinueLoop(host)) {
        pollHostInputsAndNetwork(host, 0);

        const bool resized = syncHostWindowResize(host, lastFbW, lastFbH);
        const uint64_t currentEventVersion = host.getEventBus().getEventVersion();
        const bool wokeUp = consumeHostWakeup(host);
        const bool pendingUI = hasHostPendingUIWork(host);

        if (needsRedraw || resized || wokeUp || currentEventVersion != lastEventVersion ||
            host.getEventBus().hasQueuedEvents() || pendingUI) {
            lastEventVersion = currentEventVersion;
            needsRedraw = false;

            const auto now = clock::now();
            float dt = std::chrono::duration<float>(now - lastUpdate).count();
            lastUpdate = now;
            dt = std::clamp(dt, 1.0f / 120.0f, 0.25f);

            stepHostLogic(host, dt);
            const bool rendered = renderHostWindows(host);

            // 若轉場動畫啟動，暫時切入與 Loop_even_matter_what_happens 相同的連續幀率迴圈直到轉場結束，避免阻塞卡頓
            if (isHostTransitioning(host) && shouldContinueLoop(host)) {
                runContinuousLoopWhile(host, [&host]() { return isHostTransitioning(host); });
                lastUpdate = clock::now();
                needsRedraw = true;
                continue;
            }

            // 若因視窗縮放導致 Swapchain 重建而略過該幀繪製，立即補畫一幀再休眠
            if (!rendered && shouldContinueLoop(host)) {
                needsRedraw = true;
                continue;
            }

            // 若剛完成場景切換（m_dyingSceneUI 尚在 0.25s 過渡生命期），短暫推進直到退場完畢再進入深層阻塞
            if (hasHostPendingUIWork(host) && shouldContinueLoop(host)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }
        }

        if (!shouldContinueLoop(host)) {
            break;
        }

        // 若網路子系統啟用，使用 20ms 有界阻塞以即時接住 ENet UDP 封包；否則無限阻塞直到有輸入或定時喚醒（0% CPU）
        const double waitTimeoutSec = (host.getNetwork() != nullptr) ? 0.02 : -1.0;
        waitHostForEventsOrWakeup(host, waitTimeoutSec);
    }

    stopHeartbeatThread();
    {
        std::lock_guard<std::mutex> lock(m_heartbeatMutex);
        m_activeHost = nullptr;
    }
}
