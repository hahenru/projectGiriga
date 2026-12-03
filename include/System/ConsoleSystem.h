#ifndef GIRIGARA_SYSTEM_CONSOLE_SYSTEM_H
#define GIRIGARA_SYSTEM_CONSOLE_SYSTEM_H

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include <System/LoggerSystem.h>

class ConsoleSystem {
public:
    using CommandHandler = std::function<void(const std::vector<std::string>& args)>;

    explicit ConsoleSystem(LoggerSystem& logger);

    void registerCommand(const std::string& name, CommandHandler handler);
    void unregisterCommand(const std::string& name);
    void executeCommand(const std::string& cmd);

    LoggerSystem& getLogger() { return m_logger; }
    const std::vector<std::string>& getHistory() const { return m_commandHistory; }

private:
    LoggerSystem& m_logger;
    std::vector<std::string> m_commandHistory;
    std::unordered_map<std::string, CommandHandler> m_commands;
};

#endif // GIRIGARA_SYSTEM_CONSOLE_SYSTEM_H
