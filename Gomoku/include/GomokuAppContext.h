#ifndef GOMOKU_APP_CONTEXT_H
#define GOMOKU_APP_CONTEXT_H

#include <functional>

struct GomokuAppContext {
    bool keepScreenOn = false;
    std::function<void()> onExitGame;
    std::function<void(bool)> onSetKeepScreenOn;

    void setKeepScreenOn(bool enabled) {
        keepScreenOn = enabled;
        if (onSetKeepScreenOn) {
            onSetKeepScreenOn(enabled);
        }
    }
};

#endif // GOMOKU_APP_CONTEXT_H
