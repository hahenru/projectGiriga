#include <System/LoggerSystem.h>
#include <iostream>
#include <sstream>
#ifdef __ANDROID__
#include <android/log.h>
#endif

LoggerSystem::LoggerSystem(EventBus& eventBus, std::size_t maxHistoryLines)
: m_eventBus(eventBus),
m_maxHistoryLines(maxHistoryLines) {}

LoggerSystem::~LoggerSystem() = default;

void LoggerSystem::log(const std::string& message) {
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "Girigara", "%s", message.c_str());
#else
    std::cout << message << std::endl;
#endif

    std::istringstream stream(message);
    std::string line;
    while (std::getline(stream, line)) {
        m_logs.push_back(line);
        if (m_logs.size() > m_maxHistoryLines) {
            m_logs.pop_front();
        }
    }
    m_dirty = true;
}

void LoggerSystem::info(const std::string& message) {
    log("[INFO] " + message);
}

void LoggerSystem::warn(const std::string& message) {
    log("[WARN] " + message);
}

void LoggerSystem::error(const std::string& message) {
    log("[ERROR] " + message);
}

void LoggerSystem::clear() {
    m_logs.clear();
    m_dirty = true;
}
