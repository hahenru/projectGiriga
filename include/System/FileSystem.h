#ifndef GIRIGARA_SYSTEM_FILE_SYSTEM_H
#define GIRIGARA_SYSTEM_FILE_SYSTEM_H

#include <Core/Identifiable.h>
#include <Event/EventBus.h>
#include <System/LoggerSystem.h>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class FileSystem : public Identifiable {
public:
    using FileDropCallback = std::function<void(const std::vector<std::string>&)>;

    FileSystem(EventBus& eventBus, LoggerSystem& logger);
    ~FileSystem() override;

    FileSystem(const FileSystem&) = delete;
    FileSystem& operator=(const FileSystem&) = delete;

    // C++ 端檔案操作介面
    bool exists(const std::string& path) const;
    bool isDirectory(const std::string& path) const;
    bool isRegularFile(const std::string& path) const;
    bool readBinary(const std::string& path, std::vector<uint8_t>& outData) const;
    bool writeBinary(const std::string& path, const std::vector<uint8_t>& data) const;

    void setFileDropCallback(FileDropCallback callback);

    // Android 平台專用：註冊 AAssetManager*（非 Android 平台為無操作）
    static void setAndroidAssetManager(void* assetManager) noexcept;
    static void* getAndroidAssetManager() noexcept;

private:
    void bindEvents();
    void handleFileDrop(const std::vector<std::string>& paths);

    EventBus& m_eventBus;
    LoggerSystem& m_logger;
    FileDropCallback m_dropCallback;
};

#endif // GIRIGARA_SYSTEM_FILE_SYSTEM_H
