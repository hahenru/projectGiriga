#ifndef GIRIGARA_UI_UI_TOGGLE_BASE_H
#define GIRIGARA_UI_UI_TOGGLE_BASE_H

#include <UI/UIContainer.h>

#include <array>
#include <functional>
#include <unordered_set>
#include <vector>

using ToggleColorRGBA = std::array<float, 4>;

// 勾選方塊與開關共用的關聯規則模式
enum class ToggleLinkMode {
    Sync,                 // 完整連動：來源變 true -> 目標變 true；來源變 false -> 目標變 false
    Mutex,                // 互斥：來源變 true -> 目標變 false（一個打勾另一個就取消）
    Inverse,              // 反向互斥：來源變 true -> 目標變 false；來源變 false -> 目標變 true
    HalfSyncOnCheck,      // 半連動（僅選取時）：只有來源變 true 時，目標跟著變 true
    HalfSyncOnUncheck,    // 半連動（僅取消選取時）：只有來源變 false 時，目標跟著變 false
    HalfInverseOnUncheck  // 半互斥（僅取消選取時）：只有來源變 false 時，目標變 true
};

// 單條關聯規則資料結構
struct ToggleRelation {
    class UIToggleBase* target = nullptr;
    ToggleLinkMode mode = ToggleLinkMode::Sync;
};

// 勾選方塊 (UICheckbox) 與膠囊開關 (UIToggleSwitch) 的共用狀態機與關聯基類
class UIToggleBase : public UIContainer {
public:
    using ChangeCallback = std::function<void(bool checked)>;

    UIToggleBase(float x, float y, float width, float height);
    ~UIToggleBase() override;

    // 狀態設定與查詢
    void setChecked(bool checked, bool triggerRelations = true, bool triggerCallback = true);
    bool isChecked() const { return m_checked; }

    // 互動權限控制：
    // - setInteractable(false)：使用者無法直接點擊切換，但預設仍可被其他控制項的互斥/連動改變狀態
    void setInteractable(bool interactable);
    bool isInteractable() const { return m_interactable; }

    // 細粒度互動控制（可分別限制「允許打勾」與「允許取消打勾」）
    void setAllowCheck(bool allow) { m_allowCheck = allow; }
    bool canCheck() const { return m_allowCheck; }

    void setAllowUncheck(bool allow) { m_allowUncheck = allow; }
    bool canUncheck() const { return m_allowUncheck; }

    // 不能互動時是否仍接受來自其他控制項的互斥 / 連動（預設為 true）
    void setRespondToRelationsWhenDisabled(bool allow) { m_respondToRelationsWhenDisabled = allow; }
    bool respondsToRelationsWhenDisabled() const { return m_respondToRelationsWhenDisabled; }

    // 綜合判斷目前使用者點擊是否能改變狀態
    bool canUserToggle() const;

    // 狀態變更回調
    void setOnChange(ChangeCallback callback) { m_onChange = std::move(callback); }

    // ==========================================
    // 互斥與連動關聯介面（支援 UICheckbox 與 UIToggleSwitch 互相串接）
    // ==========================================
    void addRelation(UIToggleBase* target, ToggleLinkMode mode, bool bidirectional = false);
    void removeRelation(UIToggleBase* target);
    void clearRelations();

    // 便捷建立雙向 / 單向關聯的輔助函式
    void linkSync(UIToggleBase* other, bool bidirectional = true);
    void linkMutex(UIToggleBase* other, bool bidirectional = true);
    void linkInverse(UIToggleBase* other, bool bidirectional = true);
    void linkHalfSyncOnCheck(UIToggleBase* target, bool bidirectional = false);
    void linkHalfSyncOnUncheck(UIToggleBase* target, bool bidirectional = false);
    void linkHalfInverseOnUncheck(UIToggleBase* target, bool bidirectional = false);

    // 互動事件（走引擎 InputCode，零 GLFW 耦合）
    bool handleMouseMove(double x, double y) override;
    bool handleMouseButton(int button, int action, int mods, double x, double y) override;

    bool isHovered() const { return m_isHovered; }
    bool isPressed() const { return m_isPressed; }

protected:
    // 供子類在狀態改變時同步視覺動畫等內部狀態
    virtual void onCheckedChanged(bool checked, bool immediate);

    bool m_checked = false;
    bool m_interactable = true;
    bool m_allowCheck = true;
    bool m_allowUncheck = true;
    bool m_respondToRelationsWhenDisabled = true;

    bool m_isHovered = false;
    bool m_isPressed = false;

private:
    void applyStateInternal(bool newChecked,
                            bool triggerRelations,
                            bool triggerCallback,
                            bool fromRelation,
                            std::unordered_set<const UIToggleBase*>& visited);
    void propagateRelations(bool newChecked, std::unordered_set<const UIToggleBase*>& visited);
    void registerIncomingSource(UIToggleBase* source);
    void unregisterIncomingSource(UIToggleBase* source);

    std::vector<ToggleRelation> m_relations;
    std::vector<UIToggleBase*> m_incomingSources;
    ChangeCallback m_onChange = nullptr;
};

#endif // GIRIGARA_UI_UI_TOGGLE_BASE_H
