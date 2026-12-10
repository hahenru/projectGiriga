#ifndef GIRIGARA_EVENT_EVENT_H
#define GIRIGARA_EVENT_EVENT_H

#include <UI/UIContainer.h>
#include <Scene/SceneTransition.h>

#include <memory>
#include <string>
#include <vector>
#include <variant>
#include <Core/Depersonalization.h>

// 基礎事件類別
class Event {
public:
    virtual ~Event() = default;
    mutable bool isHandled = false; // 是否已被消耗（阻止繼續向下派發）
};

// 鍵盤基礎事件
class KeyEvent : public Event {
public:
    KeyEvent(int key, int scancode, int action, int mods)
    : key(key), scancode(scancode), action(action), mods(mods) {}

    int key;
    int scancode;
    int action;
    int mods;
};

// 鍵盤按下事件
class KeyPressedEvent : public KeyEvent {
public:
    KeyPressedEvent(int key, int scancode, int mods)
    : KeyEvent(key, scancode, 1 /* GLFW_PRESS */, mods) {}
};

// 鍵盤放開事件
class KeyReleasedEvent : public KeyEvent {
public:
    KeyReleasedEvent(int key, int scancode, int mods)
    : KeyEvent(key, scancode, 0 /* GLFW_RELEASE */, mods) {}
};

// 字元/文字輸入事件（供 UI 文字框、主控台輸入中英文字元）
class CharInputEvent : public Event {
public:
    explicit CharInputEvent(unsigned int codepoint)
    : codepoint(codepoint) {}

    unsigned int codepoint;
};

// 滑鼠移動事件
class MouseMovedEvent : public Event {
public:
    MouseMovedEvent(double x, double y)
    : x(x), y(y) {}

    double x;
    double y;
};

// 滑鼠按鍵事件
class MouseButtonEvent : public Event {
public:
    MouseButtonEvent(int button, int action, int mods, double x, double y)
    : button(button), action(action), mods(mods), x(x), y(y) {}

    int button;
    int action;
    int mods;
    double x;
    double y;
};

// 視窗聚焦事件
class WindowFocusEvent : public Event {
public:
    explicit WindowFocusEvent(bool focused)
    : focused(focused) {}

    bool focused;
};

// 視窗緩衝區/大小改變事件
class WindowResizeEvent : public Event {
public:
    WindowResizeEvent(int width, int height)
    : width(width), height(height) {}

    int width;
    int height;
};

// 當前場景 UI 樹變更事件（所有權直接移交；若 outSuspendedUI 非空，舊 UI 將暫存而不淡出銷毀）
// 若 silentDisposeOld 為 true，舊 UI 仍留存 0.25s 防 UAF 但不再渲染（用於轉場完全遮蔽後的切換）
class SceneUIChangedEvent : public Event {
public:
    explicit SceneUIChangedEvent(std::unique_ptr<UIContainer> newUI,
                                 std::unique_ptr<UIContainer>* outSuspendedUI = nullptr,
                                 bool silentDisposeOld = false)
        : uiTree(std::move(newUI)),
          outSuspendedUI(outSuspendedUI),
          silentDisposeOld(silentDisposeOld) {}

    std::unique_ptr<UIContainer> uiTree;
    std::unique_ptr<UIContainer>* outSuspendedUI = nullptr;
    bool silentDisposeOld = false;
};

// 轉場狀態與畫面進度廣播事件（由 SceneManager 推送給 UIManager 與 Girigara 主迴圈）
class SceneTransitionStateEvent : public Event {
public:
    SceneTransitionStateEvent(bool active,
                              TransitionPhase phase,
                              float progress,
                              float loadProgress,
                              std::string rendererKey = {},
                              std::string interstitialKey = {},
                              bool showInterstitial = false)
        : active(active),
          phase(phase),
          progress(progress),
          loadProgress(loadProgress),
          rendererKey(std::move(rendererKey)),
          interstitialKey(std::move(interstitialKey)),
          showInterstitial(showInterstitial) {}

    bool active = false;
    TransitionPhase phase = TransitionPhase::None;
    float progress = 0.0f;
    float loadProgress = 1.0f;
    std::string rendererKey;
    std::string interstitialKey;
    bool showInterstitial = false;
};

// 預載過場場景 UI 掛載/歸還事件（僅作用於 UIManager 第 3 層轉場層，絕不觸碰場景堆疊）
class InterstitialUIChangedEvent : public Event {
public:
    explicit InterstitialUIChangedEvent(std::unique_ptr<UIContainer> ui,
                                        std::unique_ptr<UIContainer>* outReturnUI = nullptr)
        : uiTree(std::move(ui)), outReturnUI(outReturnUI) {}

    std::unique_ptr<UIContainer> uiTree;
    std::unique_ptr<UIContainer>* outReturnUI = nullptr;
};

class MouseScrolledEvent : public Event {
public:
    MouseScrolledEvent(double xoffset, double yoffset, int mods = 0)
    : xoffset(xoffset), yoffset(yoffset), mods(mods) {}

    double xoffset;
    double yoffset;
    int mods; // ★ 攜帶修飾鍵 (GLFW_MOD_CONTROL, GLFW_MOD_SHIFT 等)
};

// 1. 遠端設定指令事件（Console 或 UI 皆可發布）
using RemoteSettingValue = std::variant<bool, int, float, std::string>;

class RemoteSettingRequestEvent : public Event {
public:
    // 依路徑修改 (如 "Audio.Volume.BGM")
    RemoteSettingRequestEvent(std::string path, RemoteSettingValue val, bool force = true)
    : path(std::move(path)), value(std::move(val)), force(force) {}

    // 依 UUID 修改
    RemoteSettingRequestEvent(uint64_t uuid, RemoteSettingValue val, bool force = true)
    : uuid(uuid), value(std::move(val)), force(force) {}

    std::string path;
    uint64_t uuid = 0;
    RemoteSettingValue value;
    bool force = true;
    bool succeeded = false; // 由 SettingsRegistry 處理後回填結果
};

// 3. 設定已實際變更廣播事件（通知 UISettingsMenu 同步刷新畫面控制項）
class SettingChangedEvent : public Event {
public:
    SettingChangedEvent(std::string path, uint64_t uuid, RemoteSettingValue val)
    : path(std::move(path)), uuid(uuid), value(std::move(val)) {}

    std::string path;
    uint64_t uuid;
    RemoteSettingValue value;
};

// 視窗拖放檔案/資料夾事件
class FileDropEvent : public Event {
public:
    explicit FileDropEvent(std::vector<std::string> paths)
    : paths(std::move(paths)) {}

    std::vector<std::string> paths;
};

// 壓縮檔案完成事件
class GpkPackCompletedEvent : public Event {
public:
    uint64_t taskId = 0;
    bool success = false;
    std::string outPath;
    std::string message;

    GpkPackCompletedEvent(uint64_t taskId, bool success, std::string outPath, std::string message)
        : taskId(taskId), success(success), outPath(std::move(outPath)), message(std::move(message)) {}
};

struct PlayBGMEvent : public Event {
    std::string filePath;
    bool loop = true;
    explicit PlayBGMEvent(std::string path, bool isLoop = true)
        : filePath(std::move(path)), loop(isLoop) {}
};

struct StopBGMEvent : public Event {};

struct PlaySFXEvent : public Event {
    std::string filePath;
    explicit PlaySFXEvent(std::string path)
        : filePath(std::move(path)) {}
};

// 事件阻塞模式（Until_the_Echo_Response）由插入式定時執行緒發出的畫面更新脈衝事件
class FrameUpdateTickEvent : public Event {
public:
    FrameUpdateTickEvent(uint64_t tickIndex, float deltaSeconds)
        : tickIndex(tickIndex), deltaSeconds(deltaSeconds) {}

    uint64_t tickIndex = 0;
    float deltaSeconds = 1.0f;
};

// Android 13~16 預測返回 / 系統返回階段
enum class BackNavigationPhase : int {
    Started    = 0,
    Progressed = 1,
    Cancelled  = 2,
    Invoked    = 3
};

// 場景堆疊最底層之返回退出策略
enum class BackRootPolicy : int {
    Ignore            = 0, // 完全忽略返回事件
    DoubleTap2sToExit = 1, // 兩秒內連續返回兩次才退出
    MoveToBackground  = 2, // 返回直接退至背景但不關閉軟體
    CloseApp          = 3  // 返回直接關閉軟體
};

// 系統返回 / 預測返回事件（派發順序：UIManager 優先 -> SceneManager 頂層場景與堆疊 -> 最底層策略）
class BackNavigationEvent : public Event {
public:
    BackNavigationEvent(BackNavigationPhase phase = BackNavigationPhase::Invoked,
                        float progress = 1.0f,
                        int swipeEdge = 0,
                        float touchX = 0.0f,
                        float touchY = 0.0f)
        : phase(phase), progress(progress), swipeEdge(swipeEdge), touchX(touchX), touchY(touchY) {}

    BackNavigationPhase phase = BackNavigationPhase::Invoked;
    float progress = 1.0f;
    int swipeEdge = 0;
    float touchX = 0.0f;
    float touchY = 0.0f;
    mutable bool isBlocked = false;
};
#endif // GIRIGARA_EVENT_EVENT_H
