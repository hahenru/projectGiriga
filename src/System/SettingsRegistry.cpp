#include <System/SettingsRegistry.h>
#include <UI/UIButton.h>

SettingsRegistry::SettingsRegistry(EventBus& eventBus, LoggerSystem& logger)
: m_eventBus(eventBus),
m_logger(logger) {
    bindEvents();
}

SettingsRegistry::~SettingsRegistry() {
    m_eventBus.unsubscribeByOwner(getID());
}

void SettingsRegistry::bindEvents() {
    // 監聽遠端設定修改請求（支援路徑與 UUID 兩種模式）
    m_eventBus.subscribe<RemoteSettingRequestEvent>([this](RemoteSettingRequestEvent& e) {
        if (!e.path.empty()) {
            e.succeeded = setByName(e.path, e.value, e.force);
        } else if (e.uuid != 0) {
            e.succeeded = setByUUID(e.uuid, e.value, e.force);
        }
    }, getID());
}

uint64_t SettingsRegistry::registerSetting(const std::string& className,
    const std::string& groupName,
    const std::string& keyName,
    std::function<void(const SettingValue&)> setter,
    std::function<SettingValue()> getter,
    UIElement* uiElement) {
        SettingItem item;
        item.className = className;
        item.groupName = groupName;
        item.keyName = keyName;
        item.fullPath = className + "." + groupName + "." + keyName;
        item.setter = std::move(setter);
        item.getter = std::move(getter);
        item.boundUIElement = uiElement;

        uint64_t rawId = item.id.get();

        m_itemsByPath[item.fullPath] = item;
        m_pathToUUID[item.fullPath] = rawId;
        m_uuidToPath[rawId] = item.fullPath;

        m_logger.info("[Settings] 已註冊設定項目: " + item.fullPath + " (ID: " + std::to_string(rawId) + ")");
        return rawId;
}

void SettingsRegistry::bindUIElement(uint64_t uuid, UIElement* elem) {
    if (auto* item = findByUUID(uuid)) {
        item->boundUIElement = elem;
    }
}

bool SettingsRegistry::setByName(const std::string& path, const SettingValue& val, bool force) {
    auto* item = findByName(path);
    if (!item) {
        m_logger.warn("[Settings] 找不到設定項目: " + path);
        return false;
    }

    if (!item->isEnabled && !force) {
        m_logger.warn("[Settings] " + path + " 目前處於停用狀態 (Disabled)");
        return false;
    }

    if (item->setter) {
        item->setter(val);
        m_logger.info("[Settings] " + path + " 數值已更新");

        // 廣播設定已變更事件，通知 UISettingsMenu 同步刷新畫面控制項
        m_eventBus.publish(SettingChangedEvent{
            item->fullPath,
            item->id.get(),
            val
        });
    }
    return true;
}

bool SettingsRegistry::setByUUID(uint64_t uuid, const SettingValue& val, bool force) {
    auto* item = findByUUID(uuid);
    if (!item) {
        m_logger.warn("[Settings] 找不到 UUID 為 " + std::to_string(uuid) + " 的設定項目");
        return false;
    }
    return setByName(item->fullPath, val, force);
}

void SettingsRegistry::setEnabled(uint64_t uuid, bool enabled) {
    auto* item = findByUUID(uuid);
    if (!item) return;

    item->isEnabled = enabled;
    m_logger.info("[Settings] " + item->fullPath + " 狀態變更為: " + (enabled ? "啟用" : "停用"));

    if (item->boundUIElement) {
        if (auto* btn = dynamic_cast<UIButton*>(item->boundUIElement)) {
            btn->setLocked(!enabled);
        }
    }
}

SettingItem* SettingsRegistry::findByName(const std::string& path) {
    auto it = m_itemsByPath.find(path);
    return it != m_itemsByPath.end() ? &it->second : nullptr;
}

SettingItem* SettingsRegistry::findByUUID(uint64_t uuid) {
    auto it = m_uuidToPath.find(uuid);
    if (it != m_uuidToPath.end()) {
        return findByName(it->second);
    }
    return nullptr;
}
