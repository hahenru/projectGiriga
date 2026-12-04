#ifndef GOMOKU_APP_CONTEXT_H
#define GOMOKU_APP_CONTEXT_H

#include <functional>
#include <memory>
#include <string>

class ENetNode;
class Girigara;
class GomokuLanSession;

struct GomokuAppContext {
    bool keepScreenOn = false;
    Girigara* engine = nullptr;
    ENetNode* networkNode = nullptr;
    std::string tokenStoragePath = "gomoku_lan_token.dat";
    std::string pendingDeepLinkAddress;
    std::shared_ptr<GomokuLanSession> lanSession;
    std::function<void()> onExitGame;
    std::function<void(bool)> onSetKeepScreenOn;
    std::function<void(const std::string&)> onCopyToClipboard;

    void setKeepScreenOn(bool enabled) {
        keepScreenOn = enabled;
        if (onSetKeepScreenOn) {
            onSetKeepScreenOn(enabled);
        }
    }
};

#endif // GOMOKU_APP_CONTEXT_H
