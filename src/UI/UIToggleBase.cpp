#include <UI/UIToggleBase.h>
#include <Core/InputCode.h>

#include <algorithm>

UIToggleBase::UIToggleBase(float x, float y, float width, float height)
    : UIContainer(x, y, width, height) {
    setPassThrough(false);
}

UIToggleBase::~UIToggleBase() {
    // 析構時安全清除所有雙向關聯，防止懸空指標
    clearRelations();

    auto incomingCopy = m_incomingSources;
    m_incomingSources.clear();
    for (UIToggleBase* src : incomingCopy) {
        if (src) {
            src->removeRelation(this);
        }
    }
}

void UIToggleBase::setInteractable(bool interactable) {
    m_interactable = interactable;
    if (!m_interactable) {
        m_isPressed = false;
    }
}

bool UIToggleBase::canUserToggle() const {
    if (!m_interactable) {
        return false;
    }
    return m_checked ? m_allowUncheck : m_allowCheck;
}

void UIToggleBase::setChecked(bool checked, bool triggerRelations, bool triggerCallback) {
    std::unordered_set<const UIToggleBase*> visited;
    applyStateInternal(checked, triggerRelations, triggerCallback, false, visited);
}

void UIToggleBase::onCheckedChanged(bool checked, bool immediate) {
    (void)checked;
    (void)immediate;
}

void UIToggleBase::applyStateInternal(bool newChecked,
                                      bool triggerRelations,
                                      bool triggerCallback,
                                      bool fromRelation,
                                      std::unordered_set<const UIToggleBase*>& visited) {
    if (visited.contains(this)) {
        return;
    }
    visited.insert(this);

    // 若來自其他控制項的互斥/連動，但本控制項不可互動且設定為不接受連動，則忽略
    if (fromRelation && !m_interactable && !m_respondToRelationsWhenDisabled) {
        return;
    }

    const bool changed = (m_checked != newChecked);
    m_checked = newChecked;

    if (changed) {
        onCheckedChanged(m_checked, !triggerCallback && !fromRelation);
        if (triggerCallback && m_onChange) {
            m_onChange(m_checked);
        }
    }

    if (triggerRelations) {
        propagateRelations(m_checked, visited);
    }
}

void UIToggleBase::propagateRelations(bool newChecked, std::unordered_set<const UIToggleBase*>& visited) {
    // 複製一份快照，避免 callback 途中修改關聯表導致迭代器失效
    const auto relationsCopy = m_relations;
    for (const ToggleRelation& rel : relationsCopy) {
        if (!rel.target || visited.contains(rel.target)) {
            continue;
        }

        switch (rel.mode) {
            case ToggleLinkMode::Sync:
                rel.target->applyStateInternal(newChecked, true, true, true, visited);
                break;

            case ToggleLinkMode::Mutex:
                if (newChecked) {
                    rel.target->applyStateInternal(false, true, true, true, visited);
                }
                break;

            case ToggleLinkMode::Inverse:
                rel.target->applyStateInternal(!newChecked, true, true, true, visited);
                break;

            case ToggleLinkMode::HalfSyncOnCheck:
                if (newChecked) {
                    rel.target->applyStateInternal(true, true, true, true, visited);
                }
                break;

            case ToggleLinkMode::HalfSyncOnUncheck:
                if (!newChecked) {
                    rel.target->applyStateInternal(false, true, true, true, visited);
                }
                break;

            case ToggleLinkMode::HalfInverseOnUncheck:
                if (!newChecked) {
                    rel.target->applyStateInternal(true, true, true, true, visited);
                }
                break;
        }
    }
}

void UIToggleBase::registerIncomingSource(UIToggleBase* source) {
    if (!source || source == this) return;
    if (std::find(m_incomingSources.begin(), m_incomingSources.end(), source) == m_incomingSources.end()) {
        m_incomingSources.push_back(source);
    }
}

void UIToggleBase::unregisterIncomingSource(UIToggleBase* source) {
    std::erase(m_incomingSources, source);
}

void UIToggleBase::addRelation(UIToggleBase* target, ToggleLinkMode mode, bool bidirectional) {
    if (!target || target == this) return;

    auto it = std::find_if(m_relations.begin(), m_relations.end(), [target](const ToggleRelation& r) {
        return r.target == target;
    });
    if (it != m_relations.end()) {
        it->mode = mode;
    } else {
        m_relations.push_back({ target, mode });
        target->registerIncomingSource(this);
    }

    if (bidirectional) {
        target->addRelation(this, mode, false);
    }
}

void UIToggleBase::removeRelation(UIToggleBase* target) {
    if (!target) return;
    const auto removed = std::erase_if(m_relations, [target](const ToggleRelation& r) {
        return r.target == target;
    });
    if (removed > 0) {
        target->unregisterIncomingSource(this);
    }
}

void UIToggleBase::clearRelations() {
    for (const ToggleRelation& rel : m_relations) {
        if (rel.target) {
            rel.target->unregisterIncomingSource(this);
        }
    }
    m_relations.clear();
}

void UIToggleBase::linkSync(UIToggleBase* other, bool bidirectional) {
    addRelation(other, ToggleLinkMode::Sync, bidirectional);
}

void UIToggleBase::linkMutex(UIToggleBase* other, bool bidirectional) {
    addRelation(other, ToggleLinkMode::Mutex, bidirectional);
}

void UIToggleBase::linkInverse(UIToggleBase* other, bool bidirectional) {
    addRelation(other, ToggleLinkMode::Inverse, bidirectional);
}

void UIToggleBase::linkHalfSyncOnCheck(UIToggleBase* target, bool bidirectional) {
    addRelation(target, ToggleLinkMode::HalfSyncOnCheck, bidirectional);
}

void UIToggleBase::linkHalfSyncOnUncheck(UIToggleBase* target, bool bidirectional) {
    addRelation(target, ToggleLinkMode::HalfSyncOnUncheck, bidirectional);
}

void UIToggleBase::linkHalfInverseOnUncheck(UIToggleBase* target, bool bidirectional) {
    addRelation(target, ToggleLinkMode::HalfInverseOnUncheck, bidirectional);
}

bool UIToggleBase::handleMouseMove(double x, double y) {
    if (!isVisible()) {
        m_isHovered = false;
        m_isPressed = false;
        return false;
    }

    UIContainer::handleMouseMove(x, y);

    m_isHovered = contains(x, y);
    if (!m_isHovered || !canUserToggle()) {
        m_isPressed = false;
    }
    return m_isHovered;
}

bool UIToggleBase::handleMouseButton(int button, int action, int mods, double x, double y) {
    (void)mods;
    if (!isVisible()) return false;

    if (button == InputCode::MouseLeft) {
        if (action == InputCode::ActionPress) {
            if (contains(x, y)) {
                if (!canUserToggle()) {
                    return true; // 吞噬點擊但不改變狀態
                }
                m_isPressed = true;
                return true;
            }
        } else if (action == InputCode::ActionRelease) {
            if (m_isPressed && contains(x, y)) {
                m_isPressed = false;
                if (!canUserToggle()) {
                    return true;
                }
                setChecked(!m_checked, true, true);
                return true;
            }
            m_isPressed = false;
        }
    }
    return false;
}
