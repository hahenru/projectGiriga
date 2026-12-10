#ifndef GIRIGARA_SCENE_SCENE_TRANSITION_H
#define GIRIGARA_SCENE_SCENE_TRANSITION_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <Core/Export.h>

// 場景返回堆疊策略（讓無頭伺服器與純遊戲可關閉，UI 導覽類軟體可依需求啟用）
enum class SceneBackStackPolicy {
    Disabled,        // 停用返回堆疊與 BackNavigationEvent（無頭伺服器預設，純遊戲亦可選用）
    RebuildOnPop,    // 啟用返回堆疊，切走時銷毀舊場景僅留 factory
    SuspendInMemory  // 啟用返回堆疊，預設切走時在記憶體中保留場景與 UI（UI 導覽類軟體）
};

// 轉場模式（涵蓋三種切換流程）
enum class TransitionMode {
    Instant,       // 上一個場景 -> 下一個場景
    SinglePass,    // 上一個場景 -> 過場動畫 -> 下一個場景
    Interstitial   // 上一個場景 -> 過場動畫 -> 過場圖片/影片/預載場景 -> 過場動畫 -> 下一個場景
};

// 淡出階段舊場景的邏輯更新策略
enum class TransitionUpdatePolicy {
    FreezeOld,     // 凍結舊主場景 update()（方便未來轉場 Shader 取樣靜態畫面）
    KeepUpdating   // 舊主場景繼續 update()，但由轉場層鎖住輸入
};

// 轉場狀態機階段
enum class TransitionPhase {
    None = 0,
    OutToCover,       // 舊場景退場遮蔽 (progress: 0 -> 1)
    InterstitialIn,   // 過場畫面進場揭開 (progress: 0 -> 1)
    InterstitialHold, // 過場畫面停留，等待最短時間與背景載入票券歸零 (progress: loadProgress)
    InterstitialOut,  // 過場畫面退場遮蔽 (progress: 0 -> 1)
    InToReveal        // 新場景進場揭開 (progress: 0 -> 1)
};

// 轉場設定（可供全域預設或單次切換覆寫）
struct SceneTransitionConfig {
    bool enabled = false;                                           // 是否顯示轉場畫面
    TransitionMode mode = TransitionMode::SinglePass;               // 轉場模式
    TransitionUpdatePolicy oldSceneUpdatePolicy = TransitionUpdatePolicy::FreezeOld;
    float outDuration = 0.25f;                                      // 舊場景退場動畫長度 (秒)
    float inDuration = 0.25f;                                       // 新場景進場動畫長度 (秒)
    float interstitialInDuration = 0.20f;                           // 過場畫面進場動畫長度 (秒)
    float interstitialOutDuration = 0.20f;                          // 過場畫面退場動畫長度 (秒)
    float minInterstitialDuration = 0.50f;                          // 過場畫面最短停留時間 (秒)
    std::string rendererKey = "fade";                               // 轉場過渡動畫渲染器名稱
    std::string interstitialKey;                                    // 綁定的過場圖片 / 影片 / 預載過場場景 key
};

// 多資源並行載入追蹤器（由 TransitionLoadToken RAII 自動計數）
struct TransitionLoadTracker {
    std::atomic<uint32_t> pending{0};
    std::atomic<uint32_t> total{0};
    std::atomic<uint32_t> completed{0};
    std::function<void()> onAllComplete;

    bool isAllLoaded() const noexcept {
        return pending.load(std::memory_order_acquire) == 0;
    }

    float getProgress() const noexcept {
        const uint32_t t = total.load(std::memory_order_acquire);
        if (t == 0) return 1.0f;
        const uint32_t c = completed.load(std::memory_order_acquire);
        return (c >= t) ? 1.0f : static_cast<float>(c) / static_cast<float>(t);
    }
};

// RAII 載入票券：背景執行緒任務持有，離開作用域自動釋放並遞減 pending
class GIRIGARA_API TransitionLoadToken {
public:
    TransitionLoadToken() = default;
    explicit TransitionLoadToken(std::shared_ptr<TransitionLoadTracker> tracker)
        : m_tracker(std::move(tracker)) {}

    TransitionLoadToken(const TransitionLoadToken&) = delete;
    TransitionLoadToken& operator=(const TransitionLoadToken&) = delete;

    TransitionLoadToken(TransitionLoadToken&& other) noexcept
        : m_tracker(std::move(other.m_tracker)) {}

    TransitionLoadToken& operator=(TransitionLoadToken&& other) noexcept {
        if (this != &other) {
            release();
            m_tracker = std::move(other.m_tracker);
        }
        return *this;
    }

    ~TransitionLoadToken() {
        release();
    }

    void release() noexcept {
        if (!m_tracker) return;
        auto tracker = std::move(m_tracker);
        tracker->completed.fetch_add(1, std::memory_order_acq_rel);
        const uint32_t prev = tracker->pending.fetch_sub(1, std::memory_order_acq_rel);
        if (prev == 1 && tracker->onAllComplete) {
            tracker->onAllComplete();
        }
    }

    bool isValid() const noexcept { return m_tracker != nullptr; }

private:
    std::shared_ptr<TransitionLoadTracker> m_tracker;
};

#endif // GIRIGARA_SCENE_SCENE_TRANSITION_H
