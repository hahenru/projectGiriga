#include <System/FileSystem.h>
#include <Inline/PathDecode.h>
#include <Event/Event.h>
#include <filesystem>
#include <fstream>
#ifdef __ANDROID__
#include <android/asset_manager.h>
#endif

namespace fs = std::filesystem;

namespace {
    void* g_androidAssetManager = nullptr;
}

void FileSystem::setAndroidAssetManager(void* assetManager) noexcept {
    g_androidAssetManager = assetManager;
}

void* FileSystem::getAndroidAssetManager() noexcept {
    return g_androidAssetManager;
}

FileSystem::FileSystem(EventBus& eventBus, LoggerSystem& logger)
: m_eventBus(eventBus), m_logger(logger) {
    bindEvents();
}

FileSystem::~FileSystem() {
    m_eventBus.unsubscribeByOwner(getID());
}

void FileSystem::bindEvents() {
    m_eventBus.subscribe<FileDropEvent>([this](FileDropEvent& e) {
        handleFileDrop(e.paths);
    }, getID());
}

void FileSystem::setFileDropCallback(FileDropCallback callback) {
    m_dropCallback = std::move(callback);
}

void FileSystem::handleFileDrop(const std::vector<std::string>& paths) {
    if (paths.empty() || !m_dropCallback) return;
    m_dropCallback(paths);
}

bool FileSystem::exists(const std::string& path) const {
    std::error_code ec;
    return std::filesystem::exists(pathFromUtf8(path), ec);
}

bool FileSystem::isDirectory(const std::string& path) const {
    std::error_code ec;
    return std::filesystem::is_directory(pathFromUtf8(path), ec);
}

bool FileSystem::isRegularFile(const std::string& path) const {
    std::error_code ec;
    return std::filesystem::is_regular_file(pathFromUtf8(path), ec);
}

bool FileSystem::readBinary(const std::string& path, std::vector<uint8_t>& outData) const {
    std::ifstream in(fs::path(path), std::ios::binary | std::ios::ate);
    if (in.is_open()) {
        std::streamsize sz = in.tellg();
        in.seekg(0, std::ios::beg);
        if (sz < 0) return false;

        outData.resize(static_cast<size_t>(sz));
        if (sz > 0) {
            in.read(reinterpret_cast<char*>(outData.data()), sz);
            if (!in.good() && !in.eof()) {
                outData.clear();
                return false;
            }
        }
        return true;
    }

#ifdef __ANDROID__
    if (auto* mgr = static_cast<AAssetManager*>(g_androidAssetManager)) {
        std::string assetPath = path;
        if (assetPath.rfind("./assets/", 0) == 0) {
            assetPath.erase(0, 9);
        } else if (assetPath.rfind("assets/", 0) == 0) {
            assetPath.erase(0, 7);
        }
        if (AAsset* asset = AAssetManager_open(mgr, assetPath.c_str(), AASSET_MODE_BUFFER)) {
            off_t len = AAsset_getLength(asset);
            if (len >= 0) {
                outData.resize(static_cast<size_t>(len));
                if (len > 0) {
                    AAsset_read(asset, outData.data(), static_cast<size_t>(len));
                }
                AAsset_close(asset);
                return true;
            }
            AAsset_close(asset);
        }
    }
#endif

    return false;
}

bool FileSystem::writeBinary(const std::string& path, const std::vector<uint8_t>& data) const {
    fs::path p(path);
    if (p.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
    }

    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    return out.good();
}
