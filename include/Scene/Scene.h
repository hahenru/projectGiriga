#ifndef GIRIGARA_SCENE_SCENE_H
#define GIRIGARA_SCENE_SCENE_H

#include <memory>
#include <mutex>
#include <string>
#include <cstdint>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include <Core/Export.h>
#include <Core/Identifiable.h>
#include <Core/SceneClock.h>
#include <World/EchoSpirit.h>

class CoreContext;
class SceneManager;
class UIContainer;
#ifndef GIRIGARA_SERVER
class WorldRenderer;
#endif

struct SceneNetMessage {
    uint32_t peerId = 0;
    uint8_t channel = 0;
    uint16_t msgType = 0;
    uint32_t sequence = 0;
    std::vector<uint8_t> payload;
};

enum class SceneExecutionMode {
    MainThread,         // 在主迴圈執行（適合依賴主執行緒或 UI 互動的場景）
    ThreadPoolTask,     // 丟入 ThreadPool 並行步進（適合多數副本、野外地圖）
    DedicatedThread     // 分配專屬 std::jthread 獨立固定時鐘步進（適合大型主世界地圖）
};

class GIRIGARA_API Scene : public Identifiable {
public:
    Scene(CoreContext& ctx, SceneManager& manager);
    ~Scene() override;

    virtual void onEnter() {}
    virtual void onExit() {}
    virtual void onSuspend() {}
    virtual void onResume() {}

    // 轉場生命週期鉤子（可選覆寫，預設為空，不主動干預 AudioSystem 同曲續播）
    virtual void onTransitionOutStart() {}
    virtual void onTransitionInComplete() {}

    // 系統返回 / 預測返回場景攔截（僅由 SceneManager 派發給堆疊最頂層場景；回傳 true 表示已消化或禁止返回）
    virtual bool onBackNavigation(int phase, float progress, int swipeEdge) {
        (void)phase; (void)progress; (void)swipeEdge;
        return false;
    }

    // 接收完整的局部時鐘上下文（自動推進所有 EchoSpirit 與局部時間群組）
    virtual void update(const SceneClock& clock) {
        updateSpirits(clock);
    }

    // 執行緒安全網路收件匣：由主執行緒投遞，於場景自身步進執行緒的 update() 前自動派發
    void enqueueNetMessage(SceneNetMessage msg);
    void drainNetMessages();
    virtual void onNetMessage(const SceneNetMessage& msg) { (void)msg; }

#ifndef GIRIGARA_SERVER
    virtual void renderWorld(void* cmdHandle, WorldRenderer& renderer, float aspectRatio) {
        (void)cmdHandle;
        (void)renderer;
        (void)aspectRatio;
    }
#endif
    virtual std::unique_ptr<UIContainer> createUI();

    // EchoSpirit 生命週期與場景物件樹管理
    template <typename T, typename... Args>
    T* spawnSpirit(Args&&... args) {
        static_assert(std::is_base_of_v<EchoSpirit, T>, "T must derive from EchoSpirit");
        auto spirit = std::make_unique<T>(std::forward<Args>(args)...);
        T* rawPtr = spirit.get();
        addRootSpirit(std::move(spirit));
        return rawPtr;
    }

    void addRootSpirit(std::unique_ptr<EchoSpirit> spirit);
    EchoSpirit* findSpiritById(uint64_t id) const;
    EchoSpirit* findSpiritByName(const std::string& name) const;
    const std::vector<std::unique_ptr<EchoSpirit>>& getRootSpirits() const noexcept { return m_rootSpirits; }

    void updateSpirits(const SceneClock& clock);
    void flushSpiritLifecycle();
    void clearAllSpirits();

    // 時鐘與時間暫停控制 API
    SceneClock& getClock() noexcept { return m_clock; }
    const SceneClock& getClock() const noexcept { return m_clock; }

    void setTimeScale(float scale) noexcept { m_clock.sceneTimeScale = scale; }
    float getTimeScale() const noexcept { return m_clock.sceneTimeScale; }

    void setGroupTimeScale(uint32_t groupId, float scale) {
        if (groupId == 0) return;
        m_clock.groupScales[groupId] = scale;
    }
    void clearGroupTimeScale(uint32_t groupId) {
        m_clock.groupScales.erase(groupId);
    }

    void setPaused(bool paused) noexcept { m_clock.isPaused = paused; }
    bool isPaused() const noexcept { return m_clock.isPaused; }

    CoreContext& getContext() noexcept { return m_ctx; }
    const CoreContext& getContext() const noexcept { return m_ctx; }

protected:
    CoreContext& m_ctx;
    SceneManager& m_manager;
    SceneClock m_clock;

private:
    friend class EchoSpirit;

    void registerSpiritInternal(EchoSpirit* spirit);
    void unregisterSpiritInternal(EchoSpirit* spirit);
    void notifySpiritPendingDestroy() noexcept { m_hasPendingDestroys = true; }

    std::vector<std::unique_ptr<EchoSpirit>> m_rootSpirits;
    std::vector<std::unique_ptr<EchoSpirit>> m_pendingSpawns;
    std::unordered_map<uint64_t, EchoSpirit*> m_spiritById;
    bool m_isUpdatingSpirits = false;
    bool m_hasPendingDestroys = false;

    std::mutex m_netInboxMutex;
    std::vector<SceneNetMessage> m_netInbox;
};

#endif // GIRIGARA_SCENE_SCENE_H
