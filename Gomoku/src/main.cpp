#include <GomokuGame.h>
#include <exception>
#include <iostream>

int main() {
    try {
        GomokuGame game;
        return game.run();
    } catch (const std::exception& e) {
        std::cerr << "[Gomoku Fatal Error] " << e.what() << std::endl;
        return 1;
    }
}
