#include <GomokuLanSession.h>
#include <Network/NetworkEvent.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <unordered_set>

using namespace GomokuLan;

namespace {
    constexpr int64_t kTokenExpirySeconds = 60 * 60; // 60 分鐘
    constexpr double kHeartbeatTimeoutSec = 60.0;    // 60 秒沒收到心跳判定斷線
    constexpr float kHeartbeatSendIntervalSec = 15.0f;
    constexpr int kMaxKnockAttempts = 6;
    constexpr float kMaxKnockDurationSec = 10.0f;
    constexpr float kKnockIntervalSec = kMaxKnockDurationSec / static_cast<float>(kMaxKnockAttempts);
    constexpr float kEnterCountdownDurationSec = 10.0f;
    constexpr float kInitialPlayerTimeSec = 300.0f;  // 5 分鐘
    constexpr float kVoteRoundDurationSec = 10.0f;   // 每 10 秒判定一次
    constexpr float kSingleRoundBonusSec = 7.0f;     // 單回合落子加 7 秒
    constexpr int kMaxUndoBeforeLoss = 5;
}

GomokuLanSession::GomokuLanSession(EventBus& eventBus, ENetNode* netNode, std::string tokenFilePath)
    : Identifiable("GomokuLanSession"),
      m_eventBus(eventBus),
      m_netNode(netNode),
      m_tokenFilePath(std::move(tokenFilePath)) {
    bindNetworkEvents();
}

GomokuLanSession::~GomokuLanSession() {
    leaveAndReset();
    unbindNetworkEvents();
}

void GomokuLanSession::bindNetworkEvents() {
    m_eventBus.subscribe<NetPeerConnectedEvent>([this](NetPeerConnectedEvent& e) {
        onPeerConnected(e.peerId);
    }, getID());

    m_eventBus.subscribe<NetPeerDisconnectedEvent>([this](NetPeerDisconnectedEvent& e) {
        onPeerDisconnected(e.peerId);
    }, getID());

    m_eventBus.subscribe<NetPacketReceivedEvent>([this](NetPacketReceivedEvent& e) {
        onPacketReceived(e.peerId, e.header.msgType, e.payload);
    }, getID());
}

void GomokuLanSession::unbindNetworkEvents() {
    m_eventBus.unsubscribeByOwner(getID());
}

int64_t GomokuLanSession::nowEpochSeconds() noexcept {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

double GomokuLanSession::nowSteadySeconds() noexcept {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
}

bool GomokuLanSession::parseAddress(const std::string& text, std::string& outHost, uint16_t& outPort) {
    std::string trimmed = text;
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.erase(trimmed.begin());
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
    if (trimmed.empty()) return false;

    const auto colonPos = trimmed.rfind(':');
    if (colonPos == std::string::npos) {
        outHost = trimmed;
        outPort = kDefaultPortMin;
        return !outHost.empty();
    }

    outHost = trimmed.substr(0, colonPos);
    const std::string portStr = trimmed.substr(colonPos + 1);
    if (outHost.empty() || portStr.empty()) return false;

    try {
        int portVal = std::stoi(portStr);
        if (portVal <= 0 || portVal > 65535) return false;
        outPort = static_cast<uint16_t>(portVal);
        return true;
    } catch (...) {
        return false;
    }
}

std::string GomokuLanSession::detectLocalLanIp() {
    return NatTraversal::detectRealLocalLanIp();
}

bool GomokuLanSession::parseDeepLinkToAddress(const std::string& url, std::string& outAddress) {
    // 支援：
    //   gomaru://knockthedoor?ip=192.168.1.50&port=25565
    //   https://gomoku.hahenru.com/join?ip=192.168.1.50&port=25565
    const auto qPos = url.find('?');
    if (qPos == std::string::npos) return false;

    const std::string query = url.substr(qPos + 1);
    std::string ip;
    std::string port = std::to_string(kDefaultPortMin);

    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        if (amp == std::string::npos) amp = query.size();
        const std::string pair = query.substr(pos, amp - pos);
        const auto eq = pair.find('=');
        if (eq != std::string::npos) {
            const std::string key = pair.substr(0, eq);
            const std::string val = pair.substr(eq + 1);
            if (key == "ip") ip = val;
            else if (key == "port") port = val;
        }
        pos = amp + 1;
    }

    if (ip.empty()) return false;
    std::string candidate = ip + ":" + port;
    std::string parsedHost;
    uint16_t parsedPort = 0;
    if (!parseAddress(candidate, parsedHost, parsedPort)) return false;

    outAddress = parsedHost + ":" + std::to_string(parsedPort);
    return true;
}

std::string GomokuLanSession::buildShareUrl() const {
    const std::string ip = m_suiteIp.empty() ? "127.0.0.1" : m_suiteIp;
    return "https://gomoku.hahenru.com/join?ip=" + ip + "&port=" + std::to_string(m_hostedPort);
}

std::string GomokuLanSession::loadLastConnectedAddress() const {
    if (m_tokenFilePath.empty()) return {};
    std::ifstream ifs(m_tokenFilePath);
    if (!ifs.is_open()) return {};

    std::string savedAddr;
    uint64_t savedToken = 0;
    int64_t savedEpoch = 0;
    if (!(ifs >> savedAddr >> savedToken >> savedEpoch)) return {};

    std::string host;
    uint16_t port = 0;
    if (!parseAddress(savedAddr, host, port)) return {};
    return host + ":" + std::to_string(port);
}

uint64_t GomokuLanSession::loadPersistedToken(const std::string& targetAddress) const {
    if (m_tokenFilePath.empty()) return 0;
    std::ifstream ifs(m_tokenFilePath);
    if (!ifs.is_open()) return 0;

    std::string savedAddr;
    uint64_t savedToken = 0;
    int64_t savedEpoch = 0;
    if (!(ifs >> savedAddr >> savedToken >> savedEpoch)) return 0;

    if (savedAddr != targetAddress || savedToken == 0) return 0;
    if ((nowEpochSeconds() - savedEpoch) > kTokenExpirySeconds) return 0;
    return savedToken;
}

void GomokuLanSession::savePersistedToken(const std::string& targetAddress, uint64_t token) const {
    if (m_tokenFilePath.empty() || token == 0) return;
    std::ofstream ofs(m_tokenFilePath, std::ios::trunc);
    if (!ofs.is_open()) return;
    ofs << targetAddress << " " << token << " " << nowEpochSeconds() << "\n";
}

uint64_t GomokuLanSession::generateUniqueToken() {
    static std::mt19937_64 rng(std::random_device{}());
    uint64_t tok = 0;
    do {
        tok = rng();
    } while (tok == 0 || m_tokenTable.contains(tok));
    return tok;
}

void GomokuLanSession::sendPacketToPeer(uint32_t peerId, uint16_t msgType, const std::vector<uint8_t>& payload) {
    m_eventBus.publish(NetSendPacketEvent(peerId, msgType, 0, payload, 0, true));
}

void GomokuLanSession::sendPacketToHost(uint16_t msgType, const std::vector<uint8_t>& payload) {
    m_eventBus.publish(NetSendPacketEvent(0, msgType, 0, payload, 0, true));
}

bool GomokuLanSession::hostRoom(uint16_t port) {
    leaveAndReset();
    if (!m_netNode) {
        m_statusMessage = "網路模組未啟用";
        ++m_revision;
        return false;
    }

    const bool autoRange = (port == 0);
    bool started = false;
    if (autoRange) {
        for (uint16_t cand = kDefaultPortMin; cand <= kDefaultPortMax; ++cand) {
            if (m_netNode->startServer(cand, 64, 2)) {
                started = true;
                break;
            }
        }
        if (!started) {
            m_statusMessage = "開房失敗：預設端口 " + std::to_string(kDefaultPortMin) +
                              "~" + std::to_string(kDefaultPortMax) + " 均已被佔用";
            ++m_revision;
            return false;
        }
    } else {
        if (!m_netNode->startServer(port, 64, 2)) {
            m_statusMessage = "開房失敗：無法監聽埠號 " + std::to_string(port);
            ++m_revision;
            return false;
        }
    }

    m_isHost = true;
    m_suiteIp = detectLocalLanIp();
    m_motelIp = "NAT鑿洞中...";
    m_natPortMapped = false;
    m_hostedPort = m_netNode->getBoundPort();
    m_phase = SessionPhase::InRoom;
    m_matchMode = MatchMode::OneVsOne;
    m_soloSide = StoneColor::Black;
    m_designatedBlackToken = 0;
    m_designatedWhiteToken = 0;
    m_enterCountdownSec = 0.0f;

    // 建立房主自身的 Token 紀錄
    m_myToken = generateUniqueToken();
    HostParticipant hostP;
    hostP.token = m_myToken;
    hostP.displayIndex = m_nextDisplayIndex++;
    hostP.peerId = UINT32_MAX;
    hostP.isHost = true;
    hostP.connected = true;
    hostP.ready = false;
    hostP.choice = TeamChoice::Black;
    hostP.lastHeartbeatTime = nowSteadySeconds();
    hostP.lastSeenEpoch = nowEpochSeconds();
    m_tokenTable[m_myToken] = hostP;

    m_statusMessage = "已開啟總統套房（監聽端口：" + std::to_string(m_hostedPort) + "）";
    hostRefreshLocalParticipantViews();
    const uint16_t upnpEndPort = autoRange ? kDefaultPortMax : m_hostedPort;
    startAsyncNatPunch(m_suiteIp, m_hostedPort, upnpEndPort);
    ++m_revision;
    return true;
}

void GomokuLanSession::startAsyncNatPunch(const std::string& localIp, uint16_t startPort, uint16_t endPort) {
    stopAsyncNatAndUnmap();
    {
        std::lock_guard<std::mutex> lock(m_natMutex);
        m_hasPendingNatResult = false;
    }
    m_motelIp = "NAT鑿洞中...";
    m_natPortMapped = false;

    m_natThread = std::jthread([this, localIp, startPort, endPort]() {
        NatTraversalResult res = NatTraversal::mapUdpPortAndQueryExternalIp(
            localIp, startPort, endPort, 3600, "GirigaraGomoku");
        {
            std::lock_guard<std::mutex> lock(m_natMutex);
            m_pendingNatResult = std::move(res);
            m_hasPendingNatResult = true;
        }
    });
}

void GomokuLanSession::stopAsyncNatAndUnmap() {
    if (m_natThread.joinable()) {
        m_natThread.join();
    }
    if (m_natPortMapped && !m_natControlUrl.empty() && !m_natServiceType.empty() && m_natMappedPort != 0) {
        NatTraversal::unmapUdpPort(m_natControlUrl, m_natServiceType, m_natMappedPort);
    }
    m_natPortMapped = false;
    m_natControlUrl.clear();
    m_natServiceType.clear();
    m_natMappedPort = 0;
}

void GomokuLanSession::pollPendingNatResult() {
    NatTraversalResult res;
    {
        std::lock_guard<std::mutex> lock(m_natMutex);
        if (!m_hasPendingNatResult) return;
        res = std::move(m_pendingNatResult);
        m_hasPendingNatResult = false;
    }

    m_natPortMapped = res.portMapped;
    m_natControlUrl = res.gatewayControl;
    m_natServiceType = res.serviceType;
    m_natMappedPort = res.portMapped ? (res.mappedPort != 0 ? res.mappedPort : m_hostedPort) : 0;

    if (!res.externalIp.empty()) {
        m_motelIp = res.externalIp;
    } else {
        m_motelIp = "無法取得";
    }

    bool portSwitchedByUpnp = false;
    if (res.portMapped && m_natMappedPort != 0 && m_natMappedPort != m_hostedPort &&
        m_isHost && m_phase == SessionPhase::InRoom && m_netNode) {
        const uint16_t oldPort = m_hostedPort;
        m_netNode->shutdown();
        if (m_netNode->startServer(m_natMappedPort, 64, 2)) {
            m_hostedPort = m_netNode->getBoundPort();
            portSwitchedByUpnp = true;
            for (auto& [tok, p] : m_tokenTable) {
                if (!p.isHost) {
                    p.connected = false;
                    p.ready = false;
                    p.peerId = UINT32_MAX;
                    p.lastSeenEpoch = nowEpochSeconds();
                }
            }
            hostRefreshLocalParticipantViews();
        } else {
            // 極罕見競爭：本機該端口剛被搶走，還原舊端口並取消 UPnP 映射
            m_netNode->startServer(oldPort, 64, 2);
            NatTraversal::unmapUdpPort(m_natControlUrl, m_natServiceType, m_natMappedPort);
            m_natPortMapped = false;
            m_natMappedPort = 0;
        }
    }

    if (m_natPortMapped) {
        if (portSwitchedByUpnp) {
            m_statusMessage = "UPnP NAT 鑿洞成功（避開撞車，自動切換至端口 " +
                              std::to_string(m_hostedPort) + "，外網可連 " +
                              m_motelIp + ":" + std::to_string(m_hostedPort) + "）";
        } else {
            m_statusMessage = "UPnP NAT 鑿洞成功（外網可連 " + m_motelIp + ":" + std::to_string(m_hostedPort) + "）";
        }
    } else if (!res.detailMessage.empty()) {
        m_statusMessage = res.detailMessage;
    }

    if (m_isHost && (m_phase == SessionPhase::InRoom || m_phase == SessionPhase::EnteringCountdown)) {
        hostBroadcastRoomSnapshot();
    }
    ++m_revision;
}

bool GomokuLanSession::changeHostPort(uint16_t newPort) {
    if (!m_isHost || m_phase != SessionPhase::InRoom || !m_netNode) return false;
    if (newPort < 1024) {
        m_statusMessage = "端口必須為 1024 到 65535 之間的純數字";
        ++m_revision;
        return false;
    }

    const uint16_t oldPort = m_hostedPort;
    m_netNode->shutdown();
    if (!m_netNode->startServer(newPort, 64, 2)) {
        // 嘗試恢復舊端口
        m_netNode->startServer(oldPort, 64, 2);
        m_statusMessage = "更換端口失敗：無法監聽 " + std::to_string(newPort);
        ++m_revision;
        return false;
    }

    m_suiteIp = detectLocalLanIp();
    m_hostedPort = m_netNode->getBoundPort();

    // 關閉舊監聽端口後，既有遠端連線已斷開，將遠端參與者標記為離線（保留 Token 供重連）
    for (auto& [tok, p] : m_tokenTable) {
        if (!p.isHost) {
            p.connected = false;
            p.ready = false;
            p.peerId = UINT32_MAX;
            p.lastSeenEpoch = nowEpochSeconds();
        }
    }

    m_statusMessage = "已更換監聽端口為 " + std::to_string(m_hostedPort);
    hostRefreshLocalParticipantViews();
    startAsyncNatPunch(m_suiteIp, m_hostedPort, m_hostedPort);
    ++m_revision;
    return true;
}

bool GomokuLanSession::startKnocking(const std::string& addressText) {
    leaveAndReset();
    if (!m_netNode) {
        m_statusMessage = "網路模組未啟用";
        ++m_revision;
        return false;
    }

    if (!parseAddress(addressText, m_targetHost, m_targetPort)) {
        m_statusMessage = "位址格式錯誤，請輸入 ip:port 或 網址:port";
        ++m_revision;
        return false;
    }

    m_targetAddress = m_targetHost + ":" + std::to_string(m_targetPort);
    m_isHost = false;
    m_phase = SessionPhase::Knocking;
    m_knockAttempts = 1;
    m_knockElapsedSec = 0.0f;
    m_knockCooldownSec = kKnockIntervalSec;

    m_netNode->connectClient(m_targetHost, m_targetPort, 2);
    m_statusMessage = "正在嘗試敲門（第 1/6 次）...";
    ++m_revision;
    return true;
}

void GomokuLanSession::cancelKnocking() {
    if (m_phase == SessionPhase::Knocking) {
        if (m_netNode) m_netNode->shutdown();
        m_phase = SessionPhase::Disconnected;
        m_knockAttempts = 0;
        m_knockElapsedSec = 0.0f;
        m_statusMessage = "已取消敲門";
        ++m_revision;
    }
}

void GomokuLanSession::leaveAndReset() {
    stopAsyncNatAndUnmap();
    if (m_netNode) {
        m_netNode->shutdown();
    }
    // 依規格：退出區域網路設定場景或關閉遊戲時，清除主機的 Token 表紀錄
    m_tokenTable.clear();
    m_participants.clear();
    m_moveVotes.clear();
    m_lockInVotes.clear();
    m_undoVotes.clear();
    m_surrenderVotes.clear();
    m_runoffCandidates.clear();

    m_phase = SessionPhase::Disconnected;
    m_isHost = false;
    m_myToken = 0;
    m_nextDisplayIndex = 1;
    m_designatedBlackToken = 0;
    m_designatedWhiteToken = 0;
    m_enterCountdownSec = 0.0f;
    m_knockAttempts = 0;
    m_knockElapsedSec = 0.0f;
    m_knockCooldownSec = 0.0f;
    m_clientHeartbeatTimer = 0.0f;
    m_statusMessage.clear();
    ++m_revision;
}

void GomokuLanSession::returnToRoomFromMatch() {
    if (m_phase != SessionPhase::MatchEnded && m_phase != SessionPhase::InMatch) return;
    if (m_isHost) {
        m_phase = SessionPhase::InRoom;
        m_enterCountdownSec = 0.0f;
        for (auto& [tok, p] : m_tokenTable) {
            p.ready = false;
            p.assignedRole = AssignedRole::Spectator;
        }
        m_statusMessage = "對局結束，已返回房間";
        hostBroadcastRoomSnapshot();
    } else {
        m_phase = SessionPhase::InRoom;
    }
    ++m_revision;
}

void GomokuLanSession::update(float /*fallbackDt*/) {
    pollPendingNatResult();
    const double nowSteady = nowSteadySeconds();
    if (m_lastUpdateSteadySec <= 0.0) {
        m_lastUpdateSteadySec = nowSteady;
        return;
    }
    const float dt = static_cast<float>(std::clamp(nowSteady - m_lastUpdateSteadySec, 0.0, 2.0));
    m_lastUpdateSteadySec = nowSteady;
    if (dt <= 0.0f) return;

    // 1. 客戶端敲門重試邏輯（10 秒，最多 6 次；一旦連上即切入 Authenticating，絕不再重試）
    if (m_phase == SessionPhase::Knocking) {
        m_knockElapsedSec += dt;
        m_knockCooldownSec -= dt;

        if (m_knockElapsedSec >= kMaxKnockDurationSec) {
            if (m_netNode) m_netNode->shutdown();
            m_phase = SessionPhase::Disconnected;
            m_statusMessage = "敲門逾時（10 秒 / 6 次皆未回應）";
            ++m_revision;
            return;
        }

        if (m_knockCooldownSec <= 0.0f && m_knockAttempts < kMaxKnockAttempts) {
            ++m_knockAttempts;
            m_knockCooldownSec = kKnockIntervalSec;
            if (m_netNode) {
                m_netNode->connectClient(m_targetHost, m_targetPort, 2);
            }
            m_statusMessage = "正在嘗試敲門（第 " + std::to_string(m_knockAttempts) + "/6 次）...";
            ++m_revision;
        }
        return;
    }

    // 1b. 已連上等待房主回覆 Token（最多等 5 秒，不再重複 connectClient）
    if (m_phase == SessionPhase::Authenticating) {
        m_authElapsedSec += dt;
        if (m_authElapsedSec >= 5.0f) {
            if (m_netNode) m_netNode->shutdown();
            m_phase = SessionPhase::Disconnected;
            m_statusMessage = "Token 驗證逾時，請重新嘗試敲門";
            ++m_revision;
        }
        return;
    }

    // 2. 客戶端每 15 秒送一次心跳包，並平滑推進本地倒數顯示
    if (!m_isHost && m_phase != SessionPhase::Disconnected && m_myToken != 0) {
        m_clientHeartbeatTimer += dt;
        if (m_clientHeartbeatTimer >= kHeartbeatSendIntervalSec) {
            m_clientHeartbeatTimer = 0.0f;
            ByteWriter w;
            w.writeU64(m_myToken);
            sendPacketToHost(Msg::HeartbeatPing, w.take());
        }
        if (m_phase == SessionPhase::EnteringCountdown && m_enterCountdownSec > 0.0f) {
            m_enterCountdownSec = std::max(0.0f, m_enterCountdownSec - dt);
            ++m_revision;
        } else if (m_phase == SessionPhase::InMatch &&
                   m_matchView.startStage == MatchStartStage::Countdown &&
                   m_matchView.startCountdownSec > 0.0f) {
            m_matchView.startCountdownSec = std::max(0.0f, m_matchView.startCountdownSec - dt);
            ++m_revision;
        }
        return;
    }

    // 3. 房主權威邏輯
    if (!m_isHost || m_phase == SessionPhase::Disconnected) return;

    // 更新房主自身心跳時間並檢查其他參與者是否超過 60 秒斷線
    if (auto* self = findParticipantByToken(m_myToken)) {
        self->lastHeartbeatTime = nowSteadySeconds();
        self->lastSeenEpoch = nowEpochSeconds();
    }
    hostCheckHeartbeats();

    if (m_phase == SessionPhase::EnteringCountdown) {
        m_enterCountdownSec -= dt;
        if (m_enterCountdownSec <= 0.0f) {
            m_enterCountdownSec = 0.0f;
            if (!hostHasValidMatchup()) {
                m_phase = SessionPhase::InRoom;
                m_statusMessage = "進場中斷：雙方人數不足，已回到房間";
                hostBroadcastRoomSnapshot();
            } else {
                hostFinalizeTeamAssignments();
                hostStartPresidentialMatch();
            }
        } else {
            m_snapshotSyncAccum += dt;
            if (m_snapshotSyncAccum >= 0.5f) {
                m_snapshotSyncAccum = 0.0f;
                hostBroadcastRoomSnapshot();
            }
        }
        ++m_revision;
    } else if (m_phase == SessionPhase::InMatch) {
        // 開局同步階段 1：等待全體已連線玩家回應「總統套房場景載入完成」
        if (m_matchStartStage == MatchStartStage::WaitingPlayers) {
            hostCheckAllMatchScenesLoaded();
            m_snapshotSyncAccum += dt;
            if (m_snapshotSyncAccum >= 0.5f) {
                m_snapshotSyncAccum = 0.0f;
                hostBroadcastMatchSnapshot();
            } else {
                hostRebuildLocalMatchView();
            }
            ++m_revision;
            return;
        }

        // 開局同步階段 2：全體載入完畢，執行 5 秒開局倒數計時，倒數歸零才開始正式遊戲循環
        if (m_matchStartStage == MatchStartStage::Countdown) {
            m_matchStartCountdownSec -= dt;
            if (m_matchStartCountdownSec <= 0.0f) {
                m_matchStartCountdownSec = 0.0f;
                m_matchStartStage = MatchStartStage::Playing;
                m_snapshotSyncAccum = 0.0f;
                hostBroadcastMatchSnapshot();
            } else {
                m_snapshotSyncAccum += dt;
                if (m_snapshotSyncAccum >= 0.2f) {
                    m_snapshotSyncAccum = 0.0f;
                    hostBroadcastMatchSnapshot();
                } else {
                    hostRebuildLocalMatchView();
                }
            }
            ++m_revision;
            return;
        }

        // 開局同步階段 3（Playing）：正式遊戲循環，僅輪到的那一方倒數對局時間（各 5 分鐘）
        const StoneColor turn = m_hostRules.getCurrentTurn();
        if (turn == StoneColor::Black) {
            m_blackTimeSec -= dt;
            if (m_blackTimeSec <= 0.0f) {
                m_blackTimeSec = 0.0f;
                m_phase = SessionPhase::MatchEnded;
                m_hostEndReason = "黑方時間耗盡，白方獲勝！";
                hostBroadcastMatchSnapshot();
                ++m_revision;
                return;
            }
        } else {
            m_whiteTimeSec -= dt;
            if (m_whiteTimeSec <= 0.0f) {
                m_whiteTimeSec = 0.0f;
                m_phase = SessionPhase::MatchEnded;
                m_hostEndReason = "白方時間耗盡，黑方獲勝！";
                hostBroadcastMatchSnapshot();
                ++m_revision;
                return;
            }
        }

        m_turnElapsedSec += dt;
        m_voteTimerSec -= dt;
        if (m_voteTimerSec <= 0.0f) {
            hostResolveVoteRound();
        }

        m_snapshotSyncAccum += dt;
        if (m_snapshotSyncAccum >= 0.5f) {
            m_snapshotSyncAccum = 0.0f;
            hostBroadcastMatchSnapshot();
        }
        ++m_revision;
    }
}

GomokuLanSession::HostParticipant* GomokuLanSession::findParticipantByPeer(uint32_t peerId) {
    for (auto& [tok, p] : m_tokenTable) {
        if (!p.isHost && p.peerId == peerId && p.connected) {
            return &p;
        }
    }
    return nullptr;
}

GomokuLanSession::HostParticipant* GomokuLanSession::findParticipantByToken(uint64_t token) {
    auto it = m_tokenTable.find(token);
    return (it != m_tokenTable.end()) ? &it->second : nullptr;
}

void GomokuLanSession::hostCheckHeartbeats() {
    const double now = nowSteadySeconds();
    const int64_t epoch = nowEpochSeconds();
    bool changed = false;

    for (auto it = m_tokenTable.begin(); it != m_tokenTable.end();) {
        auto& p = it->second;
        if (!p.isHost) {
            if (p.connected && (now - p.lastHeartbeatTime) > kHeartbeatTimeoutSec) {
                p.connected = false;
                p.ready = false;
                m_moveVotes.erase(p.token);
                m_lockInVotes.erase(p.token);
                m_undoVotes.erase(p.token);
                m_surrenderVotes.erase(p.token);
                changed = true;
            }
            if (!p.connected && (epoch - p.lastSeenEpoch) > kTokenExpirySeconds) {
                it = m_tokenTable.erase(it);
                changed = true;
                continue;
            }
        }
        ++it;
    }

    if (changed) {
        if (m_phase == SessionPhase::InRoom || m_phase == SessionPhase::EnteringCountdown) {
            if (m_phase == SessionPhase::EnteringCountdown && !hostHasValidMatchup()) {
                m_phase = SessionPhase::InRoom;
                m_enterCountdownSec = 0.0f;
                m_statusMessage = "進場中斷：有參與者斷線導致人數不足";
            }
            hostBroadcastRoomSnapshot();
        } else if (m_phase == SessionPhase::InMatch) {
            hostCheckAllMatchScenesLoaded();
            hostBroadcastMatchSnapshot();
        }
        ++m_revision;
    }
}

bool GomokuLanSession::hostHasValidMatchup() const noexcept {
    int readyBlack = 0;
    int readyWhite = 0;
    int readyRandom = 0;
    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.connected || !p.ready) continue;
        if (p.choice == TeamChoice::Black) ++readyBlack;
        else if (p.choice == TeamChoice::White) ++readyWhite;
        else if (p.choice == TeamChoice::Random) ++readyRandom;
    }

    if (readyBlack >= 1 && readyWhite >= 1) return true;
    if (readyBlack == 0 && readyRandom >= 1 && (readyRandom + readyWhite) >= 2) return true;
    if (readyWhite == 0 && readyRandom >= 1 && (readyRandom + readyBlack) >= 2) return true;
    return false;
}

bool GomokuLanSession::canStartMatch() const noexcept {
    if (!m_isHost || m_phase != SessionPhase::InRoom) return false;
    return hostHasValidMatchup();
}

void GomokuLanSession::setMatchMode(MatchMode mode) {
    if (!m_isHost || m_phase != SessionPhase::InRoom) return;
    m_matchMode = mode;
    hostBroadcastRoomSnapshot();
    ++m_revision;
}

void GomokuLanSession::setSoloSide(StoneColor soloSide) {
    if (!m_isHost || m_phase != SessionPhase::InRoom) return;
    if (soloSide != StoneColor::Black && soloSide != StoneColor::White) return;
    m_soloSide = soloSide;
    hostBroadcastRoomSnapshot();
    ++m_revision;
}

void GomokuLanSession::cycleDesignatedBlack() {
    if (!m_isHost || m_phase != SessionPhase::InRoom) return;
    std::vector<uint64_t> tokens;
    tokens.push_back(0); // 0 = 不指定
    for (const auto& p : m_participants) {
        if (!p.connected) continue;
        // 1對1 時不允許將黑白雙方同時指定為同一人
        if (m_matchMode == MatchMode::OneVsOne && m_designatedWhiteToken != 0 && p.token == m_designatedWhiteToken) {
            continue;
        }
        tokens.push_back(p.token);
    }
    auto it = std::find(tokens.begin(), tokens.end(), m_designatedBlackToken);
    if (it == tokens.end() || (it + 1) == tokens.end()) {
        m_designatedBlackToken = tokens.front();
    } else {
        m_designatedBlackToken = *(it + 1);
    }
    hostBroadcastRoomSnapshot();
    ++m_revision;
}

void GomokuLanSession::cycleDesignatedWhite() {
    if (!m_isHost || m_phase != SessionPhase::InRoom) return;
    std::vector<uint64_t> tokens;
    tokens.push_back(0);
    for (const auto& p : m_participants) {
        if (!p.connected) continue;
        // 1對1 時不允許將黑白雙方同時指定為同一人
        if (m_matchMode == MatchMode::OneVsOne && m_designatedBlackToken != 0 && p.token == m_designatedBlackToken) {
            continue;
        }
        tokens.push_back(p.token);
    }
    auto it = std::find(tokens.begin(), tokens.end(), m_designatedWhiteToken);
    if (it == tokens.end() || (it + 1) == tokens.end()) {
        m_designatedWhiteToken = tokens.front();
    } else {
        m_designatedWhiteToken = *(it + 1);
    }
    hostBroadcastRoomSnapshot();
    ++m_revision;
}

bool GomokuLanSession::startMatchCountdown() {
    if (!canStartMatch()) return false;

    // 所有未完成準備的參與者強制轉為觀戰
    for (auto& [tok, p] : m_tokenTable) {
        if (!p.connected) continue;
        if (!p.ready) {
            p.choice = TeamChoice::Spectator;
        }
    }

    m_phase = SessionPhase::EnteringCountdown;
    m_enterCountdownSec = kEnterCountdownDurationSec;
    m_snapshotSyncAccum = 0.0f;
    m_statusMessage = "準備結束！10 秒後進入總統套房（鎖定準備狀態）";
    hostBroadcastRoomSnapshot();
    ++m_revision;
    return true;
}

void GomokuLanSession::setMyTeamChoice(TeamChoice choice) {
    if (m_phase != SessionPhase::InRoom) return; // 倒數 10 秒期間禁止修改
    if (m_isHost) {
        if (auto* self = findParticipantByToken(m_myToken)) {
            self->choice = choice;
            if (choice == TeamChoice::Spectator) self->ready = false;
            hostBroadcastRoomSnapshot();
            ++m_revision;
        }
    } else if (m_myToken != 0) {
        ByteWriter w;
        w.writeU64(m_myToken);
        w.writeU8(static_cast<uint8_t>(choice));
        sendPacketToHost(Msg::SetTeamChoice, w.take());
    }
}

void GomokuLanSession::toggleMyReady() {
    if (m_phase != SessionPhase::InRoom) return; // 倒數 10 秒內按鈕無法觸發
    const bool nextReady = !isMyReady();
    if (m_isHost) {
        if (auto* self = findParticipantByToken(m_myToken)) {
            if (self->choice == TeamChoice::Spectator) {
                self->ready = false;
            } else {
                self->ready = nextReady;
            }
            hostBroadcastRoomSnapshot();
            ++m_revision;
        }
    } else if (m_myToken != 0) {
        ByteWriter w;
        w.writeU64(m_myToken);
        w.writeU8(nextReady ? 1 : 0);
        sendPacketToHost(Msg::SetReady, w.take());
    }
}

void GomokuLanSession::hostFinalizeTeamAssignments() {
    static std::mt19937 rng(std::random_device{}());

    std::vector<uint64_t> blackPool;
    std::vector<uint64_t> whitePool;
    std::vector<uint64_t> randomPool;
    std::unordered_set<uint64_t> alreadyAssigned;

    for (auto& [tok, p] : m_tokenTable) {
        p.assignedRole = AssignedRole::Spectator;
        if (!p.connected || !p.ready) continue;
        if (p.choice == TeamChoice::Black) blackPool.push_back(tok);
        else if (p.choice == TeamChoice::White) whitePool.push_back(tok);
        else if (p.choice == TeamChoice::Random) randomPool.push_back(tok);
    }

    auto markAssigned = [&](uint64_t tok) {
        alreadyAssigned.insert(tok);
        std::erase(blackPool, tok);
        std::erase(whitePool, tok);
        std::erase(randomPool, tok);
    };

    auto pickFromPool = [&](std::vector<uint64_t>& pool) -> uint64_t {
        if (pool.empty()) return 0;
        if (pool.size() == 1) {
            uint64_t w = pool.front();
            markAssigned(w);
            return w;
        }
        std::uniform_int_distribution<size_t> dist(0, pool.size() - 1);
        uint64_t w = pool[dist(rng)];
        markAssigned(w);
        return w;
    };

    // 依規格三層優先順序選取單人席位：1) 房主指定（排除已指派者）-> 2) 真的只有一人選擇 -> 3) 超過一人或無人時隨機抽選
    auto pickSingleSeat = [&](uint64_t designatedTok,
                              std::vector<uint64_t>& sidePool,
                              std::vector<uint64_t>& fallbackOtherPool) -> uint64_t {
        if (designatedTok != 0 && !alreadyAssigned.contains(designatedTok)) {
            if (auto* p = findParticipantByToken(designatedTok)) {
                if (p->connected && p->ready && p->choice != TeamChoice::Spectator) {
                    markAssigned(designatedTok);
                    return designatedTok;
                }
            }
        }
        if (uint64_t w = pickFromPool(sidePool); w != 0) return w;
        if (uint64_t w = pickFromPool(randomPool); w != 0) return w;
        // 若因房主跨陣營指定導致原本該方無人，從另一方剩餘已準備名單補位，確保絕不出現無人控制的一方
        if (uint64_t w = pickFromPool(fallbackOtherPool); w != 0) return w;
        return 0;
    };

    if (m_matchMode == MatchMode::OneVsOne) {
        // 防呆：若雙方誤指定同一人，取消白方重複指定
        const uint64_t desBlack = m_designatedBlackToken;
        const uint64_t desWhite = (m_designatedWhiteToken == desBlack) ? 0 : m_designatedWhiteToken;

        uint64_t b = pickSingleSeat(desBlack, blackPool, whitePool);
        uint64_t w = pickSingleSeat(desWhite, whitePool, blackPool);
        if (b != 0) m_tokenTable[b].assignedRole = AssignedRole::Black;
        if (w != 0) m_tokenTable[w].assignedRole = AssignedRole::White;
        // 其餘未中選者維持 Spectator
    } else if (m_matchMode == MatchMode::OneVsMany) {
        if (m_soloSide == StoneColor::Black) {
            uint64_t solo = pickSingleSeat(m_designatedBlackToken, blackPool, whitePool);
            if (solo != 0) m_tokenTable[solo].assignedRole = AssignedRole::Black;

            int manyCount = 0;
            for (uint64_t tok : whitePool) {
                m_tokenTable[tok].assignedRole = AssignedRole::White;
                ++manyCount;
            }
            for (uint64_t tok : randomPool) {
                m_tokenTable[tok].assignedRole = AssignedRole::White;
                ++manyCount;
            }
            // 若多人方因房主跨陣營指定而變成 0 人，將剩餘未指派的已準備者補進多人方
            if (manyCount == 0) {
                for (uint64_t tok : blackPool) {
                    m_tokenTable[tok].assignedRole = AssignedRole::White;
                }
            }
        } else {
            uint64_t solo = pickSingleSeat(m_designatedWhiteToken, whitePool, blackPool);
            if (solo != 0) m_tokenTable[solo].assignedRole = AssignedRole::White;

            int manyCount = 0;
            for (uint64_t tok : blackPool) {
                m_tokenTable[tok].assignedRole = AssignedRole::Black;
                ++manyCount;
            }
            for (uint64_t tok : randomPool) {
                m_tokenTable[tok].assignedRole = AssignedRole::Black;
                ++manyCount;
            }
            // 若多人方（黑子）因房主指定自己為白子而變成 0 人，將落選白子的已準備參與者補進黑子
            if (manyCount == 0) {
                for (uint64_t tok : whitePool) {
                    m_tokenTable[tok].assignedRole = AssignedRole::Black;
                }
            }
        }
    } else {
        // 多對多
        int bCount = 0;
        int wCount = 0;
        for (uint64_t tok : blackPool) {
            m_tokenTable[tok].assignedRole = AssignedRole::Black;
            ++bCount;
        }
        for (uint64_t tok : whitePool) {
            m_tokenTable[tok].assignedRole = AssignedRole::White;
            ++wCount;
        }
        std::shuffle(randomPool.begin(), randomPool.end(), rng);
        for (uint64_t tok : randomPool) {
            if (bCount <= wCount) {
                m_tokenTable[tok].assignedRole = AssignedRole::Black;
                ++bCount;
            } else {
                m_tokenTable[tok].assignedRole = AssignedRole::White;
                ++wCount;
            }
        }
    }
}

void GomokuLanSession::hostStartPresidentialMatch() {
    m_hostRules.reset();
    m_blackTimeSec = kInitialPlayerTimeSec;
    m_whiteTimeSec = kInitialPlayerTimeSec;
    m_voteTimerSec = kVoteRoundDurationSec;
    m_turnElapsedSec = 0.0f;
    m_turnVoteRounds = 0;
    m_isRunoff = false;
    m_runoffCandidates.clear();
    m_moveVotes.clear();
    m_lockInVotes.clear();
    m_undoVotes.clear();
    m_surrenderVotes.clear();
    m_blackUndoCount = 0;
    m_whiteUndoCount = 0;
    m_hostEndReason.clear();
    m_snapshotSyncAccum = 0.0f;

    for (auto& [tok, p] : m_tokenTable) {
        p.matchSceneLoaded = false;
    }
    m_matchStartStage = MatchStartStage::WaitingPlayers;
    m_matchStartCountdownSec = 5.0f;

    m_phase = SessionPhase::InMatch;
    m_statusMessage = "已進入總統套房，等待全體玩家載入場景...";
    hostBroadcastMatchSnapshot();
    ++m_revision;
}

void GomokuLanSession::hostCheckAllMatchScenesLoaded() {
    if (!m_isHost || m_phase != SessionPhase::InMatch ||
        m_matchStartStage != MatchStartStage::WaitingPlayers) {
        return;
    }

    int connectedCount = 0;
    int loadedCount = 0;
    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.connected) continue;
        ++connectedCount;
        if (p.matchSceneLoaded) ++loadedCount;
    }

    if (connectedCount > 0 && loadedCount >= connectedCount) {
        m_matchStartStage = MatchStartStage::Countdown;
        m_matchStartCountdownSec = 5.0f;
        m_snapshotSyncAccum = 0.0f;
        m_statusMessage = "全體玩家已載入完成，5 秒後開始對局！";
        hostBroadcastMatchSnapshot();
        ++m_revision;
    }
}

void GomokuLanSession::notifyMatchSceneLoaded() {
    if (m_phase != SessionPhase::InMatch) return;
    if (m_isHost) {
        if (auto* self = findParticipantByToken(m_myToken)) {
            self->matchSceneLoaded = true;
        }
        hostCheckAllMatchScenesLoaded();
        hostBroadcastMatchSnapshot();
        ++m_revision;
    } else if (m_myToken != 0) {
        ByteWriter w;
        w.writeU64(m_myToken);
        sendPacketToHost(Msg::MatchSceneLoaded, w.take());
    }
}

void GomokuLanSession::castMoveVote(int row, int col) {
    if (m_phase != SessionPhase::InMatch) return;
    if (m_isHost ? (m_matchStartStage != MatchStartStage::Playing)
                 : (m_matchView.startStage != MatchStartStage::Playing)) return;
    if (row < 0 || row >= GomokuRules::kBoardSize || col < 0 || col >= GomokuRules::kBoardSize) return;

    if (m_isHost) {
        auto* self = findParticipantByToken(m_myToken);
        if (!self || !self->connected) return;
        const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
            ? AssignedRole::Black : AssignedRole::White;
        if (self->assignedRole != activeRole) return;
        if (m_hostRules.getCell(row, col) != StoneColor::None) return;
        if (m_isRunoff) {
            const bool allowed = std::any_of(m_runoffCandidates.begin(), m_runoffCandidates.end(),
                [row, col](const auto& p) { return p.first == row && p.second == col; });
            if (!allowed) return;
        }
        m_moveVotes[m_myToken] = { row, col };
        m_lockInVotes.erase(m_myToken); // 更改落子位置後需重新確認「下好離手」
        hostBroadcastMatchSnapshot();
        ++m_revision;
    } else if (m_myToken != 0) {
        ByteWriter w;
        w.writeU64(m_myToken);
        w.writeU8(static_cast<uint8_t>(row));
        w.writeU8(static_cast<uint8_t>(col));
        sendPacketToHost(Msg::CastMoveVote, w.take());
    }
}

void GomokuLanSession::castLockInVote() {
    if (m_phase != SessionPhase::InMatch) return;
    if (m_isHost ? (m_matchStartStage != MatchStartStage::Playing)
                 : (m_matchView.startStage != MatchStartStage::Playing)) return;
    if (m_isHost) {
        auto* self = findParticipantByToken(m_myToken);
        if (!self || !self->connected) return;
        const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
            ? AssignedRole::Black : AssignedRole::White;
        if (self->assignedRole != activeRole) return;
        if (!m_moveVotes.contains(m_myToken)) return;

        m_lockInVotes[m_myToken] = true;
        hostCheckEarlyLockIn();
        hostBroadcastMatchSnapshot();
        ++m_revision;
    } else if (m_myToken != 0) {
        ByteWriter w;
        w.writeU64(m_myToken);
        sendPacketToHost(Msg::CastLockInVote, w.take());
    }
}

void GomokuLanSession::castUndoVote() {
    if (m_phase != SessionPhase::InMatch) return;
    if (m_isHost ? (m_matchStartStage != MatchStartStage::Playing)
                 : (m_matchView.startStage != MatchStartStage::Playing)) return;
    if (m_isHost) {
        auto* self = findParticipantByToken(m_myToken);
        if (!self || !self->connected) return;
        if (self->assignedRole == AssignedRole::Spectator) return;
        const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
            ? AssignedRole::Black : AssignedRole::White;
        // 只能在對手回合還沒落子前按悔棋
        if (self->assignedRole == activeRole || !m_hostRules.canUndo()) return;

        m_undoVotes[m_myToken] = true;
        hostCheckUndoTrigger(self->assignedRole);
        hostBroadcastMatchSnapshot();
        ++m_revision;
    } else if (m_myToken != 0) {
        ByteWriter w;
        w.writeU64(m_myToken);
        sendPacketToHost(Msg::CastUndoVote, w.take());
    }
}

void GomokuLanSession::castSurrenderVote() {
    if (m_phase != SessionPhase::InMatch) return;
    if (m_isHost ? (m_matchStartStage != MatchStartStage::Playing)
                 : (m_matchView.startStage != MatchStartStage::Playing)) return;
    if (m_isHost) {
        auto* self = findParticipantByToken(m_myToken);
        if (!self || !self->connected) return;
        if (self->assignedRole == AssignedRole::Spectator) return;

        m_surrenderVotes[m_myToken] = true;
        hostCheckSurrenderTrigger(self->assignedRole);
        hostBroadcastMatchSnapshot();
        ++m_revision;
    } else if (m_myToken != 0) {
        ByteWriter w;
        w.writeU64(m_myToken);
        sendPacketToHost(Msg::CastSurrenderVote, w.take());
    }
}

void GomokuLanSession::hostResolveVoteRound() {
    const StoneColor turn = m_hostRules.getCurrentTurn();
    const AssignedRole activeRole = (turn == StoneColor::Black) ? AssignedRole::Black : AssignedRole::White;

    int activeOnline = 0;
    int votedCount = 0;
    std::map<std::pair<int, int>, int> tally;

    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.connected || p.assignedRole != activeRole) continue;
        ++activeOnline;
        auto it = m_moveVotes.find(tok);
        if (it != m_moveVotes.end()) {
            const auto& cell = it->second;
            if (m_hostRules.getCell(cell.first, cell.second) == StoneColor::None) {
                ++votedCount;
                ++tally[cell];
            }
        }
    }

    // 落子方需 >= 70% 人數已落子才判定
    if (activeOnline == 0 || votedCount * 10 < activeOnline * 7 || tally.empty()) {
        ++m_turnVoteRounds;
        m_voteTimerSec = kVoteRoundDurationSec;
        hostBroadcastMatchSnapshot();
        return;
    }

    int maxVotes = 0;
    for (const auto& [cell, cnt] : tally) {
        maxVotes = std::max(maxVotes, cnt);
    }

    std::vector<std::pair<int, int>> topCells;
    for (const auto& [cell, cnt] : tally) {
        if (cnt == maxVotes) topCells.push_back(cell);
    }

    std::pair<int, int> chosenCell{ -1, -1 };
    if (topCells.size() == 1) {
        chosenCell = topCells.front();
    } else if (!m_isRunoff) {
        // 同票最高 -> 進入二次投票（只能投這幾個位置）
        m_isRunoff = true;
        m_runoffCandidates = std::move(topCells);
        m_moveVotes.clear();
        m_lockInVotes.clear();
        ++m_turnVoteRounds;
        m_voteTimerSec = kVoteRoundDurationSec;
        hostBroadcastMatchSnapshot();
        return;
    } else {
        // 二次投票仍同票 -> 隨機擇一落子
        static std::mt19937 rng(std::random_device{}());
        std::uniform_int_distribution<size_t> dist(0, topCells.size() - 1);
        chosenCell = topCells[dist(rng)];
    }

    if (chosenCell.first >= 0) {
        hostApplyPlacedStone(chosenCell.first, chosenCell.second, turn);
    }

    hostBroadcastMatchSnapshot();
}

void GomokuLanSession::hostApplyPlacedStone(int row, int col, StoneColor turn) {
    if (!m_hostRules.placeStone(row, col)) return;

    // 若只花一個回合（10 秒）就落子，時間往回加 7 秒；超過一回合則不加
    if (!m_isRunoff && m_turnVoteRounds == 0) {
        if (turn == StoneColor::Black) m_blackTimeSec += kSingleRoundBonusSec;
        else m_whiteTimeSec += kSingleRoundBonusSec;
    }

    m_moveVotes.clear();
    m_lockInVotes.clear();
    m_undoVotes.clear();
    m_isRunoff = false;
    m_runoffCandidates.clear();
    m_turnVoteRounds = 0;
    m_turnElapsedSec = 0.0f;
    m_voteTimerSec = kVoteRoundDurationSec;

    if (m_hostRules.getStatus() == GomokuStatus::BlackWin) {
        m_phase = SessionPhase::MatchEnded;
        m_hostEndReason = "五子連線：黑方獲勝！";
    } else if (m_hostRules.getStatus() == GomokuStatus::WhiteWin) {
        m_phase = SessionPhase::MatchEnded;
        m_hostEndReason = "五子連線：白方獲勝！";
    } else if (m_hostRules.getStatus() == GomokuStatus::Draw) {
        m_phase = SessionPhase::MatchEnded;
        m_hostEndReason = "棋盤已滿，雙方和局！";
    }
}

void GomokuLanSession::hostCheckEarlyLockIn() {
    if (m_phase != SessionPhase::InMatch) return;

    const StoneColor turn = m_hostRules.getCurrentTurn();
    const AssignedRole activeRole = (turn == StoneColor::Black) ? AssignedRole::Black : AssignedRole::White;

    int activeOnline = 0;
    int lockInCount = 0;
    std::map<std::pair<int, int>, int> tally;

    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.connected || p.assignedRole != activeRole) continue;
        ++activeOnline;
        auto it = m_moveVotes.find(tok);
        if (it != m_moveVotes.end() && m_hostRules.getCell(it->second.first, it->second.second) == StoneColor::None) {
            ++tally[it->second];
            if (m_lockInVotes.contains(tok) && m_lockInVotes[tok]) {
                ++lockInCount;
            }
        }
    }

    // 條件 1：>= 70% 人數按下「下好離手」
    if (activeOnline <= 0 || lockInCount * 10 < activeOnline * 7 || tally.empty()) return;

    // 條件 2：超過 50% 人數（嚴格 > 50%，即 maxVotes * 2 > activeOnline）都選擇了同一個位置
    std::pair<int, int> bestCell{ -1, -1 };
    int maxVotes = 0;
    for (const auto& [cell, cnt] : tally) {
        if (cnt > maxVotes) {
            maxVotes = cnt;
            bestCell = cell;
        }
    }

    if (bestCell.first >= 0 && maxVotes * 2 > activeOnline) {
        hostApplyPlacedStone(bestCell.first, bestCell.second, turn);
    }
}

void GomokuLanSession::hostCheckUndoTrigger(AssignedRole requesterRole) {
    int teamOnline = 0;
    int undoCountVotes = 0;
    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.connected || p.assignedRole != requesterRole) continue;
        ++teamOnline;
        if (m_undoVotes.contains(tok) && m_undoVotes[tok]) {
            ++undoCountVotes;
        }
    }

    // 60% 人數按下悔棋即觸發
    if (teamOnline <= 0 || undoCountVotes * 10 < teamOnline * 6) return;

    int& counter = (requesterRole == AssignedRole::Black) ? m_blackUndoCount : m_whiteUndoCount;
    float& myClock = (requesterRole == AssignedRole::Black) ? m_blackTimeSec : m_whiteTimeSec;
    // 懲罰扣秒：(10 + 對手這個回合消耗秒數) * 3，對手時間不補加
    const float penalty = (10.0f + m_turnElapsedSec) * 3.0f;
    const float afterPenalty = myClock - penalty;

    // 只有在扣完時間後小於 10 秒（觸發強制保底設為 10 秒）時才計數 +1；
    // 計數器已達 5 時若再次觸發保底，悔棋方才判負（時間足夠扣則不限次數、不計數）
    if (afterPenalty < 10.0f && counter >= kMaxUndoBeforeLoss) {
        m_phase = SessionPhase::MatchEnded;
        m_hostEndReason = (requesterRole == AssignedRole::Black)
            ? "黑方低於 10 秒悔棋保底已達 5 次上限，白方獲勝！"
            : "白方低於 10 秒悔棋保底已達 5 次上限，黑方獲勝！";
        return;
    }

    if (m_hostRules.undo()) {
        if (afterPenalty < 10.0f) {
            myClock = 10.0f;
            ++counter;
        } else {
            myClock = afterPenalty;
        }

        m_moveVotes.clear();
        m_lockInVotes.clear();
        m_undoVotes.clear();
        m_isRunoff = false;
        m_runoffCandidates.clear();
        m_turnVoteRounds = 0;
        m_turnElapsedSec = 0.0f;
        m_voteTimerSec = kVoteRoundDurationSec;
    }
}

void GomokuLanSession::hostCheckSurrenderTrigger(AssignedRole requesterRole) {
    int teamOnline = 0;
    int surrenderVotes = 0;
    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.connected || p.assignedRole != requesterRole) continue;
        ++teamOnline;
        if (m_surrenderVotes.contains(tok) && m_surrenderVotes[tok]) {
            ++surrenderVotes;
        }
    }

    // 80% 參與者選擇投降直接結束對局
    if (teamOnline > 0 && surrenderVotes * 10 >= teamOnline * 8) {
        m_phase = SessionPhase::MatchEnded;
        m_hostEndReason = (requesterRole == AssignedRole::Black)
            ? "黑方達成 80% 投降，白方獲勝！"
            : "白方達成 80% 投降，黑方獲勝！";
    }
}

void GomokuLanSession::hostRefreshLocalParticipantViews() {
    m_participants.clear();
    m_participants.reserve(m_tokenTable.size());
    for (const auto& [tok, p] : m_tokenTable) {
        LanParticipantView v;
        v.token = p.token;
        v.displayIndex = p.displayIndex;
        v.choice = p.choice;
        v.assignedRole = p.assignedRole;
        v.ready = p.ready;
        v.connected = p.connected;
        v.isHost = p.isHost;
        m_participants.push_back(v);
    }
    std::sort(m_participants.begin(), m_participants.end(),
              [](const LanParticipantView& a, const LanParticipantView& b) {
                  return a.displayIndex < b.displayIndex;
              });
}

void GomokuLanSession::hostBroadcastRoomSnapshot() {
    hostRefreshLocalParticipantViews();

    ByteWriter w;
    w.writeU8(static_cast<uint8_t>(m_phase));
    w.writeU8(static_cast<uint8_t>(m_matchMode));
    w.writeU8(static_cast<uint8_t>(m_soloSide));
    w.writeU64(m_designatedBlackToken);
    w.writeU64(m_designatedWhiteToken);
    w.writeF32(m_enterCountdownSec);
    w.writeString(m_suiteIp);
    w.writeString(m_motelIp);
    w.writeU8(m_natPortMapped ? 1 : 0);
    w.writeU16(m_hostedPort);
    w.writeString(m_statusMessage);

    w.writeU16(static_cast<uint16_t>(m_participants.size()));
    for (const auto& p : m_participants) {
        w.writeU64(p.token);
        w.writeU32(p.displayIndex);
        w.writeU8(static_cast<uint8_t>(p.choice));
        w.writeU8(static_cast<uint8_t>(p.assignedRole));
        w.writeU8(p.ready ? 1 : 0);
        w.writeU8(p.connected ? 1 : 0);
        w.writeU8(p.isHost ? 1 : 0);
    }

    const auto bytes = w.take();
    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.isHost && p.connected && p.peerId != UINT32_MAX) {
            sendPacketToPeer(p.peerId, Msg::RoomSnapshot, bytes);
        }
    }
}

void GomokuLanSession::hostRebuildLocalMatchView() {
    auto* self = findParticipantByToken(m_myToken);
    const AssignedRole myRole = self ? self->assignedRole : AssignedRole::Spectator;
    const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
        ? AssignedRole::Black : AssignedRole::White;

    LanMatchSnapshotView v;
    for (int r = 0; r < GomokuRules::kBoardSize; ++r) {
        for (int c = 0; c < GomokuRules::kBoardSize; ++c) {
            v.board[r][c] = m_hostRules.getCell(r, c);
        }
    }
    v.currentTurn = m_hostRules.getCurrentTurn();
    v.status = m_hostRules.getStatus();
    v.moveCount = m_hostRules.getMoveCount();
    v.lastRow = m_hostRules.getLastRow();
    v.lastCol = m_hostRules.getLastCol();
    v.winningLine = m_hostRules.getWinningLine();
    v.blackTimeSec = m_blackTimeSec;
    v.whiteTimeSec = m_whiteTimeSec;
    v.voteTimerSec = m_voteTimerSec;
    v.isRunoff = m_isRunoff;
    v.runoffCandidates = m_runoffCandidates;
    v.blackUndoCount = m_blackUndoCount;
    v.whiteUndoCount = m_whiteUndoCount;
    v.myRole = myRole;
    v.endReason = m_hostEndReason;
    v.startStage = m_matchStartStage;
    v.startCountdownSec = m_matchStartCountdownSec;
    v.loadedPlayerCount = 0;
    v.totalConnectedCount = 0;

    std::map<std::pair<int, int>, int> activeVoteMap;
    for (const auto& [tok, p] : m_tokenTable) {
        if (!p.connected) continue;
        ++v.totalConnectedCount;
        if (p.matchSceneLoaded) ++v.loadedPlayerCount;
        if (p.assignedRole == AssignedRole::Black) {
            ++v.blackOnlineCount;
            if (activeRole == AssignedRole::Black && m_moveVotes.contains(tok)) {
                ++v.blackVotedCount;
                ++activeVoteMap[m_moveVotes[tok]];
            }
        } else if (p.assignedRole == AssignedRole::White) {
            ++v.whiteOnlineCount;
            if (activeRole == AssignedRole::White && m_moveVotes.contains(tok)) {
                ++v.whiteVotedCount;
                ++activeVoteMap[m_moveVotes[tok]];
            }
        } else {
            ++v.spectatorOnlineCount;
        }
        if (p.assignedRole == myRole && myRole != AssignedRole::Spectator) {
            if (p.assignedRole == activeRole && m_lockInVotes.contains(tok) && m_lockInVotes[tok]) {
                ++v.myTeamLockInVotes;
            }
            if (m_undoVotes.contains(tok) && m_undoVotes[tok]) ++v.myTeamUndoVotes;
            if (m_surrenderVotes.contains(tok) && m_surrenderVotes[tok]) ++v.myTeamSurrenderVotes;
        }
    }
    v.myHasVotedMove = (myRole == activeRole) && m_moveVotes.contains(m_myToken);
    v.myHasLockedIn = (myRole == activeRole) && m_lockInVotes.contains(m_myToken) && m_lockInVotes[m_myToken];

    // 僅落子方可見投票過程
    if (myRole == activeRole) {
        for (const auto& [cell, cnt] : activeVoteMap) {
            v.visibleVotes.push_back({ cell.first, cell.second, cnt });
        }
    }

    m_matchView = std::move(v);
}

void GomokuLanSession::hostBroadcastMatchSnapshot() {
    hostRebuildLocalMatchView();

    const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
        ? AssignedRole::Black : AssignedRole::White;

    std::map<std::pair<int, int>, int> activeVoteMap;
    for (const auto& [tok, p] : m_tokenTable) {
        if (p.connected && p.assignedRole == activeRole && m_moveVotes.contains(tok)) {
            ++activeVoteMap[m_moveVotes[tok]];
        }
    }

    // 依每位客戶端所屬陣營獨立封裝（確保對手永遠收不到投票過程座標）
    for (const auto& [tok, target] : m_tokenTable) {
        if (target.isHost || !target.connected || target.peerId == UINT32_MAX) continue;

        int teamLockInVotes = 0;
        int teamUndoVotes = 0;
        int teamSurrenderVotes = 0;
        for (const auto& [otok, op] : m_tokenTable) {
            if (!op.connected || op.assignedRole != target.assignedRole || target.assignedRole == AssignedRole::Spectator) continue;
            if (op.assignedRole == activeRole && m_lockInVotes.contains(otok) && m_lockInVotes[otok]) ++teamLockInVotes;
            if (m_undoVotes.contains(otok) && m_undoVotes[otok]) ++teamUndoVotes;
            if (m_surrenderVotes.contains(otok) && m_surrenderVotes[otok]) ++teamSurrenderVotes;
        }
        const bool targetHasVoted = (target.assignedRole == activeRole) && m_moveVotes.contains(tok);
        const bool targetHasLocked = (target.assignedRole == activeRole) && m_lockInVotes.contains(tok) && m_lockInVotes[tok];

        ByteWriter w;
        w.writeU8(static_cast<uint8_t>(m_phase));
        w.writeU8(static_cast<uint8_t>(target.assignedRole));
        w.writeU8(static_cast<uint8_t>(m_hostRules.getCurrentTurn()));
        w.writeU8(static_cast<uint8_t>(m_hostRules.getStatus()));
        w.writeU16(static_cast<uint16_t>(m_hostRules.getMoveCount()));
        w.writeU8(static_cast<uint8_t>(m_hostRules.getLastRow() < 0 ? 255 : m_hostRules.getLastRow()));
        w.writeU8(static_cast<uint8_t>(m_hostRules.getLastCol() < 0 ? 255 : m_hostRules.getLastCol()));

        for (int r = 0; r < GomokuRules::kBoardSize; ++r) {
            for (int c = 0; c < GomokuRules::kBoardSize; ++c) {
                w.writeU8(static_cast<uint8_t>(m_hostRules.getCell(r, c)));
            }
        }

        const auto& winLine = m_hostRules.getWinningLine();
        w.writeU8(static_cast<uint8_t>(winLine.size()));
        for (const auto& cell : winLine) {
            w.writeU8(static_cast<uint8_t>(cell.first));
            w.writeU8(static_cast<uint8_t>(cell.second));
        }

        w.writeU16(static_cast<uint16_t>(m_matchView.blackOnlineCount));
        w.writeU16(static_cast<uint16_t>(m_matchView.whiteOnlineCount));
        w.writeU16(static_cast<uint16_t>(m_matchView.spectatorOnlineCount));
        w.writeU16(static_cast<uint16_t>(m_matchView.blackVotedCount));
        w.writeU16(static_cast<uint16_t>(m_matchView.whiteVotedCount));

        w.writeF32(m_blackTimeSec);
        w.writeF32(m_whiteTimeSec);
        w.writeF32(m_voteTimerSec);
        w.writeU8(m_isRunoff ? 1 : 0);

        w.writeU8(static_cast<uint8_t>(m_runoffCandidates.size()));
        for (const auto& cell : m_runoffCandidates) {
            w.writeU8(static_cast<uint8_t>(cell.first));
            w.writeU8(static_cast<uint8_t>(cell.second));
        }

        // 僅落子方可見投票標記；對手與觀戰者收到 0 筆
        if (target.assignedRole == activeRole) {
            w.writeU16(static_cast<uint16_t>(activeVoteMap.size()));
            for (const auto& [cell, cnt] : activeVoteMap) {
                w.writeU8(static_cast<uint8_t>(cell.first));
                w.writeU8(static_cast<uint8_t>(cell.second));
                w.writeU16(static_cast<uint16_t>(cnt));
            }
        } else {
            w.writeU16(0);
        }

        w.writeU8(static_cast<uint8_t>(m_blackUndoCount));
        w.writeU8(static_cast<uint8_t>(m_whiteUndoCount));
        w.writeU16(static_cast<uint16_t>(teamLockInVotes));
        w.writeU8(targetHasVoted ? 1 : 0);
        w.writeU8(targetHasLocked ? 1 : 0);
        w.writeU16(static_cast<uint16_t>(teamUndoVotes));
        w.writeU16(static_cast<uint16_t>(teamSurrenderVotes));
        w.writeString(m_hostEndReason);
        w.writeU8(static_cast<uint8_t>(m_matchStartStage));
        w.writeF32(m_matchStartCountdownSec);
        w.writeU16(static_cast<uint16_t>(m_matchView.loadedPlayerCount));
        w.writeU16(static_cast<uint16_t>(m_matchView.totalConnectedCount));

        sendPacketToPeer(target.peerId, Msg::MatchSnapshot, w.take());
    }
}

void GomokuLanSession::onPeerConnected(uint32_t peerId) {
    if (!m_isHost && m_phase == SessionPhase::Knocking) {
        // 客戶端敲門成功：立即離開 Knocking 進入 Authenticating，停止重試並向主機驗證 Token
        m_phase = SessionPhase::Authenticating;
        m_authElapsedSec = 0.0f;
        const uint64_t savedTok = loadPersistedToken(m_targetAddress);
        ByteWriter w;
        w.writeU64(savedTok);
        sendPacketToHost(Msg::HelloWithToken, w.take());
        m_statusMessage = "已連線，正在向房主驗證 Token...";
        m_clientHeartbeatTimer = 0.0f;
        ++m_revision;
    } else if (m_isHost) {
        (void)peerId;
    }
}

void GomokuLanSession::onPeerDisconnected(uint32_t peerId) {
    if (m_isHost) {
        if (auto* p = findParticipantByPeer(peerId)) {
            p->connected = false;
            p->ready = false;
            p->lastSeenEpoch = nowEpochSeconds();
            m_moveVotes.erase(p->token);
            m_undoVotes.erase(p->token);
            m_surrenderVotes.erase(p->token);

            if (m_phase == SessionPhase::EnteringCountdown && !hostHasValidMatchup()) {
                m_phase = SessionPhase::InRoom;
                m_enterCountdownSec = 0.0f;
                m_statusMessage = "進場中斷：參與者離線導致人數不足";
            }
            if (m_phase == SessionPhase::InRoom || m_phase == SessionPhase::EnteringCountdown) {
                hostBroadcastRoomSnapshot();
            } else if (m_phase == SessionPhase::InMatch) {
                hostCheckAllMatchScenesLoaded();
                hostBroadcastMatchSnapshot();
            }
            ++m_revision;
        }
    } else if (m_phase != SessionPhase::Knocking && m_phase != SessionPhase::Disconnected) {
        m_phase = SessionPhase::Disconnected;
        m_statusMessage = "與房主連線中斷";
        ++m_revision;
    }
}

void GomokuLanSession::onPacketReceived(uint32_t peerId, uint16_t msgType, const std::vector<uint8_t>& payload) {
    ByteReader r(payload.data(), payload.size());

    if (m_isHost) {
        if (msgType == Msg::HelloWithToken) {
            uint64_t reqToken = 0;
            r.readU64(reqToken);

            const int64_t epoch = nowEpochSeconds();
            const double steady = nowSteadySeconds();
            uint64_t assignedToken = 0;

            if (reqToken != 0) {
                if (auto* existing = findParticipantByToken(reqToken)) {
                    if (!existing->isHost && (epoch - existing->lastSeenEpoch) <= kTokenExpirySeconds) {
                        existing->peerId = peerId;
                        existing->connected = true;
                        existing->lastHeartbeatTime = steady;
                        existing->lastSeenEpoch = epoch;
                        assignedToken = reqToken;
                    }
                }
            }

            if (assignedToken == 0) {
                assignedToken = generateUniqueToken();
                HostParticipant np;
                np.token = assignedToken;
                np.displayIndex = m_nextDisplayIndex++;
                np.peerId = peerId;
                np.isHost = false;
                np.connected = true;
                np.ready = false;
                np.choice = (m_phase == SessionPhase::InRoom) ? TeamChoice::White : TeamChoice::Spectator;
                np.assignedRole = AssignedRole::Spectator;
                np.lastHeartbeatTime = steady;
                np.lastSeenEpoch = epoch;
                m_tokenTable[assignedToken] = np;
            }

            ByteWriter tokW;
            tokW.writeU64(assignedToken);
            sendPacketToPeer(peerId, Msg::TokenAssign, tokW.take());

            if (m_phase == SessionPhase::InMatch || m_phase == SessionPhase::MatchEnded) {
                hostBroadcastMatchSnapshot();
            } else {
                hostBroadcastRoomSnapshot();
            }
            ++m_revision;
        } else if (msgType == Msg::HeartbeatPing) {
            uint64_t tok = 0;
            if (r.readU64(tok)) {
                if (auto* p = findParticipantByToken(tok)) {
                    p->lastHeartbeatTime = nowSteadySeconds();
                    p->lastSeenEpoch = nowEpochSeconds();
                }
            }
        } else if (msgType == Msg::SetTeamChoice) {
            uint64_t tok = 0;
            uint8_t ch = 0;
            if (r.readU64(tok) && r.readU8(ch) && m_phase == SessionPhase::InRoom) {
                if (auto* p = findParticipantByToken(tok)) {
                    p->choice = static_cast<TeamChoice>(ch);
                    if (p->choice == TeamChoice::Spectator) p->ready = false;
                    hostBroadcastRoomSnapshot();
                    ++m_revision;
                }
            }
        } else if (msgType == Msg::SetReady) {
            uint64_t tok = 0;
            uint8_t rd = 0;
            if (r.readU64(tok) && r.readU8(rd)) {
                if (auto* p = findParticipantByToken(tok)) {
                    if (m_phase == SessionPhase::InRoom) {
                        p->ready = (rd != 0) && (p->choice != TeamChoice::Spectator);
                        hostBroadcastRoomSnapshot();
                        ++m_revision;
                    } else if (m_phase == SessionPhase::EnteringCountdown && rd == 0) {
                        // 依規格：10 秒內若仍收到取消準備消息，將他變成觀戰者；若人數不足則中斷進場回房間
                        p->ready = false;
                        p->choice = TeamChoice::Spectator;
                        if (!hostHasValidMatchup()) {
                            m_phase = SessionPhase::InRoom;
                            m_enterCountdownSec = 0.0f;
                            m_statusMessage = "進場中斷：有參與者取消準備導致人數不足，已回到房間";
                            for (const auto& [otok, op] : m_tokenTable) {
                                if (!op.isHost && op.connected && op.peerId != UINT32_MAX) {
                                    sendPacketToPeer(op.peerId, Msg::EnterAborted, {});
                                }
                            }
                        }
                        hostBroadcastRoomSnapshot();
                        ++m_revision;
                    }
                }
            }
        } else if (msgType == Msg::MatchSceneLoaded && m_phase == SessionPhase::InMatch) {
            uint64_t tok = 0;
            if (r.readU64(tok)) {
                if (auto* p = findParticipantByToken(tok)) {
                    if (p->connected && !p->matchSceneLoaded) {
                        p->matchSceneLoaded = true;
                        hostCheckAllMatchScenesLoaded();
                        hostBroadcastMatchSnapshot();
                        ++m_revision;
                    }
                }
            }
        } else if (msgType == Msg::CastMoveVote && m_phase == SessionPhase::InMatch &&
                   m_matchStartStage == MatchStartStage::Playing) {
            uint64_t tok = 0;
            uint8_t row = 0, col = 0;
            if (r.readU64(tok) && r.readU8(row) && r.readU8(col)) {
                if (auto* p = findParticipantByToken(tok)) {
                    const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
                        ? AssignedRole::Black : AssignedRole::White;
                    if (p->connected && p->assignedRole == activeRole &&
                        m_hostRules.getCell(row, col) == StoneColor::None) {
                        bool allowed = true;
                        if (m_isRunoff) {
                            allowed = std::any_of(m_runoffCandidates.begin(), m_runoffCandidates.end(),
                                [row, col](const auto& c) { return c.first == row && c.second == col; });
                        }
                        if (allowed) {
                            m_moveVotes[tok] = { row, col };
                            m_lockInVotes.erase(tok);
                            hostBroadcastMatchSnapshot();
                            ++m_revision;
                        }
                    }
                }
            }
        } else if (msgType == Msg::CastLockInVote && m_phase == SessionPhase::InMatch &&
                   m_matchStartStage == MatchStartStage::Playing) {
            uint64_t tok = 0;
            if (r.readU64(tok)) {
                if (auto* p = findParticipantByToken(tok)) {
                    const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
                        ? AssignedRole::Black : AssignedRole::White;
                    if (p->connected && p->assignedRole == activeRole && m_moveVotes.contains(tok)) {
                        m_lockInVotes[tok] = true;
                        hostCheckEarlyLockIn();
                        hostBroadcastMatchSnapshot();
                        ++m_revision;
                    }
                }
            }
        } else if (msgType == Msg::CastUndoVote && m_phase == SessionPhase::InMatch &&
                   m_matchStartStage == MatchStartStage::Playing) {
            uint64_t tok = 0;
            if (r.readU64(tok)) {
                if (auto* p = findParticipantByToken(tok)) {
                    const AssignedRole activeRole = (m_hostRules.getCurrentTurn() == StoneColor::Black)
                        ? AssignedRole::Black : AssignedRole::White;
                    if (p->connected && p->assignedRole != AssignedRole::Spectator &&
                        p->assignedRole != activeRole && m_hostRules.canUndo()) {
                        m_undoVotes[tok] = true;
                        hostCheckUndoTrigger(p->assignedRole);
                        hostBroadcastMatchSnapshot();
                        ++m_revision;
                    }
                }
            }
        } else if (msgType == Msg::CastSurrenderVote && m_phase == SessionPhase::InMatch &&
                   m_matchStartStage == MatchStartStage::Playing) {
            uint64_t tok = 0;
            if (r.readU64(tok)) {
                if (auto* p = findParticipantByToken(tok)) {
                    if (p->connected && p->assignedRole != AssignedRole::Spectator) {
                        m_surrenderVotes[tok] = true;
                        hostCheckSurrenderTrigger(p->assignedRole);
                        hostBroadcastMatchSnapshot();
                        ++m_revision;
                    }
                }
            }
        }
    } else {
        // Client 端收包
        if (msgType == Msg::TokenAssign) {
            uint64_t tok = 0;
            if (r.readU64(tok) && tok != 0) {
                m_myToken = tok;
                savePersistedToken(m_targetAddress, m_myToken);
                m_phase = SessionPhase::InRoom;
                m_statusMessage = "已進入房間（Token 已持久化 60 分鐘）";
                ++m_revision;
            }
        } else if (msgType == Msg::RoomSnapshot) {
            handleClientRoomSnapshot(payload);
        } else if (msgType == Msg::EnterAborted) {
            m_phase = SessionPhase::InRoom;
            m_enterCountdownSec = 0.0f;
            m_statusMessage = "進場已中斷，回到房間";
            ++m_revision;
        } else if (msgType == Msg::MatchSnapshot) {
            handleClientMatchSnapshot(payload);
        }
    }
}

void GomokuLanSession::handleClientRoomSnapshot(const std::vector<uint8_t>& payload) {
    ByteReader r(payload.data(), payload.size());
    uint8_t phaseU8 = 0, modeU8 = 0, soloU8 = 0, natU8 = 0;
    if (!r.readU8(phaseU8) || !r.readU8(modeU8) || !r.readU8(soloU8)) return;
    if (!r.readU64(m_designatedBlackToken) || !r.readU64(m_designatedWhiteToken)) return;
    if (!r.readF32(m_enterCountdownSec) || !r.readString(m_suiteIp) ||
        !r.readString(m_motelIp) || !r.readU8(natU8) ||
        !r.readU16(m_hostedPort) || !r.readString(m_statusMessage)) return;
    m_natPortMapped = (natU8 != 0);

    m_phase = static_cast<SessionPhase>(phaseU8);
    m_matchMode = static_cast<MatchMode>(modeU8);
    m_soloSide = static_cast<StoneColor>(soloU8);

    uint16_t count = 0;
    if (!r.readU16(count)) return;
    m_participants.clear();
    m_participants.reserve(count);
    for (uint16_t i = 0; i < count; ++i) {
        LanParticipantView p;
        uint8_t ch = 0, role = 0, rd = 0, conn = 0, host = 0;
        if (!r.readU64(p.token) || !r.readU32(p.displayIndex) ||
            !r.readU8(ch) || !r.readU8(role) || !r.readU8(rd) || !r.readU8(conn) || !r.readU8(host)) {
            break;
        }
        p.choice = static_cast<TeamChoice>(ch);
        p.assignedRole = static_cast<AssignedRole>(role);
        p.ready = (rd != 0);
        p.connected = (conn != 0);
        p.isHost = (host != 0);
        m_participants.push_back(p);
    }
    ++m_revision;
}

void GomokuLanSession::handleClientMatchSnapshot(const std::vector<uint8_t>& payload) {
    ByteReader r(payload.data(), payload.size());
    uint8_t phaseU8 = 0, roleU8 = 0, turnU8 = 0, statusU8 = 0;
    uint16_t moveCnt = 0;
    uint8_t lastR = 255, lastC = 255;

    if (!r.readU8(phaseU8) || !r.readU8(roleU8) || !r.readU8(turnU8) || !r.readU8(statusU8)) return;
    if (!r.readU16(moveCnt) || !r.readU8(lastR) || !r.readU8(lastC)) return;

    LanMatchSnapshotView v;
    v.myRole = static_cast<AssignedRole>(roleU8);
    v.currentTurn = static_cast<StoneColor>(turnU8);
    v.status = static_cast<GomokuStatus>(statusU8);
    v.moveCount = moveCnt;
    v.lastRow = (lastR == 255) ? -1 : static_cast<int>(lastR);
    v.lastCol = (lastC == 255) ? -1 : static_cast<int>(lastC);

    for (int row = 0; row < GomokuRules::kBoardSize; ++row) {
        for (int col = 0; col < GomokuRules::kBoardSize; ++col) {
            uint8_t cellU8 = 0;
            if (!r.readU8(cellU8)) return;
            v.board[row][col] = static_cast<StoneColor>(cellU8);
        }
    }

    uint8_t winLen = 0;
    if (!r.readU8(winLen)) return;
    for (uint8_t i = 0; i < winLen; ++i) {
        uint8_t wr = 0, wc = 0;
        if (!r.readU8(wr) || !r.readU8(wc)) return;
        v.winningLine.emplace_back(wr, wc);
    }

    uint16_t bo = 0, wo = 0, so = 0, bv = 0, wv = 0;
    if (!r.readU16(bo) || !r.readU16(wo) || !r.readU16(so) || !r.readU16(bv) || !r.readU16(wv)) return;
    v.blackOnlineCount = bo;
    v.whiteOnlineCount = wo;
    v.spectatorOnlineCount = so;
    v.blackVotedCount = bv;
    v.whiteVotedCount = wv;

    uint8_t runoffFlag = 0, runoffCount = 0;
    if (!r.readF32(v.blackTimeSec) || !r.readF32(v.whiteTimeSec) || !r.readF32(v.voteTimerSec) ||
        !r.readU8(runoffFlag) || !r.readU8(runoffCount)) return;
    v.isRunoff = (runoffFlag != 0);
    for (uint8_t i = 0; i < runoffCount; ++i) {
        uint8_t cr = 0, cc = 0;
        if (!r.readU8(cr) || !r.readU8(cc)) return;
        v.runoffCandidates.emplace_back(cr, cc);
    }

    uint16_t voteMarkerCount = 0;
    if (!r.readU16(voteMarkerCount)) return;
    for (uint16_t i = 0; i < voteMarkerCount; ++i) {
        uint8_t vr = 0, vc = 0;
        uint16_t vcnt = 0;
        if (!r.readU8(vr) || !r.readU8(vc) || !r.readU16(vcnt)) return;
        v.visibleVotes.push_back({ vr, vc, vcnt });
    }

    uint8_t bu = 0, wu = 0, hasVotedU8 = 0, hasLockedU8 = 0;
    uint16_t myLockIn = 0, myUndo = 0, mySurr = 0;
    if (!r.readU8(bu) || !r.readU8(wu) ||
        !r.readU16(myLockIn) || !r.readU8(hasVotedU8) || !r.readU8(hasLockedU8) ||
        !r.readU16(myUndo) || !r.readU16(mySurr) ||
        !r.readString(v.endReason)) return;
    v.blackUndoCount = bu;
    v.whiteUndoCount = wu;
    v.myTeamLockInVotes = myLockIn;
    v.myHasVotedMove = (hasVotedU8 != 0);
    v.myHasLockedIn = (hasLockedU8 != 0);
    v.myTeamUndoVotes = myUndo;
    v.myTeamSurrenderVotes = mySurr;

    uint8_t startStageU8 = static_cast<uint8_t>(MatchStartStage::Playing);
    float startCd = 0.0f;
    uint16_t loadedCnt = 0, totalConnCnt = 0;
    if (r.readU8(startStageU8) && r.readF32(startCd) &&
        r.readU16(loadedCnt) && r.readU16(totalConnCnt)) {
        v.startStage = static_cast<MatchStartStage>(startStageU8);
        v.startCountdownSec = startCd;
        v.loadedPlayerCount = loadedCnt;
        v.totalConnectedCount = totalConnCnt;
    }

    m_phase = static_cast<SessionPhase>(phaseU8);
    m_matchView = std::move(v);
    ++m_revision;
}

int GomokuLanSession::getReadyCount() const noexcept {
    int count = 0;
    for (const auto& p : m_participants) {
        if (p.connected && p.ready) ++count;
    }
    return count;
}

int GomokuLanSession::getConnectedParticipantCount() const noexcept {
    int count = 0;
    for (const auto& p : m_participants) {
        if (p.connected) ++count;
    }
    return count;
}

bool GomokuLanSession::isMyReady() const noexcept {
    for (const auto& p : m_participants) {
        if (p.token == m_myToken) return p.ready;
    }
    return false;
}

TeamChoice GomokuLanSession::getMyChoice() const noexcept {
    for (const auto& p : m_participants) {
        if (p.token == m_myToken) return p.choice;
    }
    return TeamChoice::Spectator;
}
