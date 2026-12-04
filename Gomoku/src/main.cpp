#include <GomokuGame.h>
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    try {
        GomokuGame game;
        std::string launchUrl = (argc > 1 && argv[1]) ? std::string(argv[1]) : std::string{};
        return game.run(launchUrl);
    } catch (const std::exception& e) {
        std::cerr << "[Gomoku Fatal Error] " << e.what() << std::endl;
        return 1;
    }
}
