#ifndef GOMOKU_GAME_H
#define GOMOKU_GAME_H

#include <GomokuExport.h>

class GOMOKU_API GomokuGame {
public:
    static constexpr const char* kPackageName = "com.hahenru.gomoku";

    // 啟動五子棋遊戲（使用混合端引擎 libfanchfe.so）
    int run();
};

#endif // GOMOKU_GAME_H
