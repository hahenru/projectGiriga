#include <Server/ServerResourceManager.h>
#include <System/LoggerSystem.h>
#include <fstream>
#include <sstream>
#include <algorithm>

ServerResourceManager::ServerResourceManager(LoggerSystem& logger)
: m_logger(logger) {}

IResource* ServerResourceManager::getInternal(std::type_index type, const std::string& name) {
    auto mapIt = m_registry.find(type);
    if (mapIt == m_registry.end()) return nullptr;

    auto resIt = mapIt->second.find(name);
    if (resIt == mapIt->second.end()) return nullptr;

    return resIt->second.get();
}

bool ServerResourceManager::hasInternal(std::type_index type, const std::string& name) const {
    auto mapIt = m_registry.find(type);
    if (mapIt == m_registry.end()) return false;
    return mapIt->second.find(name) != mapIt->second.end();
}

bool ServerResourceManager::reload(const std::type_index type, const std::string& name) {
    auto* res = getInternal(type, name);
    return res ? res->reload() : false;
}

// --- 封包掛載實作 ---
bool ServerResourceManager::mountArchive(const std::string& archivePath, const GpkArchive::Key256& key) {
    if (std::find(m_mountedPaths.begin(), m_mountedPaths.end(), archivePath) != m_mountedPaths.end()) {
        return true; // 已掛載過同路徑封包，直接跳過
    }

    auto archive = std::make_unique<GpkArchive>();
    if (!archive->open(archivePath, key)) {
        return false;
    }

    m_archives.push_back(std::move(archive));
    m_mountedPaths.push_back(archivePath);
    return true;
}

bool ServerResourceManager::extractFromArchives(const std::string& virtualPath, std::vector<uint8_t>& outBytes) const {
    // 逆向遍歷：後掛載的 Patch 封包優先覆蓋先掛載的基礎封包
    for (auto it = m_archives.rbegin(); it != m_archives.rend(); ++it) {
        if ((*it)->extractFile(virtualPath, outBytes)) {
            return true;
        }
    }
    return false;
}
