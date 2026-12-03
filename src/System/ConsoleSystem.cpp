#include <System/ConsoleSystem.h>
#include <sstream>

ConsoleSystem::ConsoleSystem(LoggerSystem& logger)
    : m_logger(logger) {
    registerCommand("clear", [this](const std::vector<std::string>&) {
        m_logger.clear();
    });

    registerCommand("help", [this](const std::vector<std::string>&) {
        std::string list = "[Console] 可用指令:";
        for (const auto& [name, _] : m_commands) {
            list += " " + name;
        }
        m_logger.log(list);
    });
}

void ConsoleSystem::registerCommand(const std::string& name, CommandHandler handler) {
    if (!name.empty() && handler) {
        m_commands[name] = std::move(handler);
    }
}

void ConsoleSystem::unregisterCommand(const std::string& name) {
    m_commands.erase(name);
}

void ConsoleSystem::executeCommand(const std::string& cmd) {
    if (cmd.empty()) return;

    m_logger.log("> " + cmd);
    m_commandHistory.push_back(cmd);

    std::istringstream iss(cmd);
    std::string commandName;
    if (!(iss >> commandName)) return;

    std::vector<std::string> args;
    std::string arg;
    while (iss >> arg) {
        args.push_back(std::move(arg));
    }

    auto it = m_commands.find(commandName);
    if (it != m_commands.end()) {
        it->second(args);
    } else {
        m_logger.warn("[Console] 未知指令: " + commandName + "（輸入 help 查看可用指令）");
    }
}
