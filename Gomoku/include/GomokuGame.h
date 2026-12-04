#ifndef GOMOKU_GAME_H
#define GOMOKU_GAME_H

#include <GomokuExport.h>
#include <string>

class GOMOKU_API GomokuGame {
public:
    static constexpr const char* kPackageName = "com.hahenru.gomoku";

    // 啟動五子棋遊戲（支援傳入深度連結網址直接進入區域網路對戰目標房間）
    int run(const std::string& launchUrl = {});
};

#endif // GOMOKU_GAME_H
