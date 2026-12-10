#ifndef GOMOKU_LAN_SESSION_H
#define GOMOKU_LAN_SESSION_H

#include <GomokuExport.h>
#include <GomokuLanProtocol.h>
#include <Network/NatTraversal.h>
#include <GomokuRules.h>
#include <Core/Identifiable.h>
#include <Event/EventBus.h>
#include <Network/ENetNode.h>
#include <array>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

struct LanParticipantView {
    uint64_t token = 0;
    uint32_t displayIndex = 0;
    GomokuLan::TeamChoice choice = GomokuLan::TeamChoice::Spectator;
    GomokuLan::AssignedRole assignedRole = GomokuLan::AssignedRole::Spectator;
    bool ready = false;
    bool connected = true;
    bool isHost = false;
};

struct LanVoteMarker {
    int row = 0;
    int col = 0;
    int count = 0;
};

struct LanMatchSnapshotView {
    std::array<std::array<StoneColor, GomokuRules::kBoardSize>, GomokuRules::kBoardSize> board{};
    StoneColor currentTurn = StoneColor::Black;
    GomokuStatus status = GomokuStatus::Playing;
    int moveCount = 0;
    int lastRow = -1;
    int lastCol = -1;
    std::vector<std::pair<int, int>> winningLine;

    int blackOnlineCount = 0;
    int whiteOnlineCount = 0;
    int spectatorOnlineCount = 0;
    int blackVotedCount = 0;
    int whiteVotedCount = 0;

    float blackTimeSec = 300.0f;
    float whiteTimeSec = 300.0f;
    float voteTimerSec = 10.0f;
    bool isRunoff = false;
    std::vector<std::pair<int, int>> runoffCandidates;
    std::vector<LanVoteMarker> visibleVotes; // 僅對當前落子方可見，對手永遠為空

    int blackUndoCount = 0;
    int whiteUndoCount = 0;
    int myTeamLockInVotes = 0;
    bool myHasVotedMove = false;
    bool myHasLockedIn = false;
    int myTeamUndoVotes = 0;
    int myTeamSurrenderVotes = 0;
    GomokuLan::AssignedRole myRole = GomokuLan::AssignedRole::Spectator;
    std::string endReason;

    // 總統套房開局同步狀態（等待全體載入 -> 5 秒倒數 -> 正式對局）
    GomokuLan::MatchStartStage startStage = GomokuLan::MatchStartStage::Playing;
    float startCountdownSec = 0.0f;
    int loadedPlayerCount = 0;
    int totalConnectedCount = 0;
};

class GOMOKU_API GomokuLanSession : public Identifiable {
public:
    GomokuLanSession(EventBus& eventBus, ENetNode* netNode, std::string tokenFilePath);
    ~GomokuLanSession() override;

    GomokuLanSession(const GomokuLanSession&) = delete;
    GomokuLanSession& operator=(const GomokuLanSession&) = delete;

    // 每幀由當前場景呼叫推進計時器（敲門重試、心跳、進場倒數、對局計時與投票判定）
    void update(float dt);

    static constexpr uint16_t kDefaultPortMin = 13390;
    static constexpr uint16_t kDefaultPortMax = 13400;

    // 連線 / 開房 / 更換監聽端口 / 離開（離開區域網路設定場景時清除主機 token 表並關閉連線）
    // port == 0 時，會自動從 13390 到 13400 共 11 個預設端口逐一嘗試（含 UPnP 避撞）
    bool hostRoom(uint16_t port = 0);
    bool changeHostPort(uint16_t newPort);
    bool startKnocking(const std::string& addressText);
    void cancelKnocking();
    void leaveAndReset();
    void returnToRoomFromMatch();

    // 深度連結解析（支援 gomaru://knockthedoor?ip=...&port=... 與 https://gomoku.hahenru.com/join?ip=...&port=...）
    static bool parseDeepLinkToAddress(const std::string& url, std::string& outAddress);
    // 遊戲內唯一對外複製網址（僅輸出 https://gomoku.hahenru.com/join?ip=...&port=...）
    std::string buildShareUrl() const;
    // 讀取上次成功連線過的目標地址（供大廳輸入框預設自動帶入）
    std::string loadLastConnectedAddress() const;

    // 房主控制
    void setMatchMode(GomokuLan::MatchMode mode);
    void setSoloSide(StoneColor soloSide);
    void cycleDesignatedBlack();
    void cycleDesignatedWhite();
    bool canStartMatch() const noexcept;
    bool startMatchCountdown();

    // 參與者控制
    void setMyTeamChoice(GomokuLan::TeamChoice choice);
    void toggleMyReady();

    // 總統套房對戰操作
    void notifyMatchSceneLoaded();
    void castMoveVote(int row, int col);
    void castLockInVote();
    void castUndoVote();
    void castSurrenderVote();

    // 狀態查詢
    GomokuLan::SessionPhase getPhase() const noexcept { return m_phase; }
    bool isHost() const noexcept { return m_isHost; }
    uint64_t getMyToken() const noexcept { return m_myToken; }
    const std::string& getSuiteIp() const noexcept { return m_suiteIp; }
    const std::string& getMotelIp() const noexcept { return m_motelIp; }
    bool isNatPortMapped() const noexcept { return m_natPortMapped; }
    uint16_t getHostedPort() const noexcept { return m_hostedPort; }
    GomokuLan::MatchMode getMatchMode() const noexcept { return m_matchMode; }
    StoneColor getSoloSide() const noexcept { return m_soloSide; }
    uint64_t getDesignatedBlackToken() const noexcept { return m_designatedBlackToken; }
    uint64_t getDesignatedWhiteToken() const noexcept { return m_designatedWhiteToken; }
    float getEnterCountdownSec() const noexcept { return m_enterCountdownSec; }
    int getKnockAttempts() const noexcept { return m_knockAttempts; }
    float getKnockElapsedSec() const noexcept { return m_knockElapsedSec; }
    const std::string& getStatusMessage() const noexcept { return m_statusMessage; }
    const std::vector<LanParticipantView>& getParticipants() const noexcept { return m_participants; }
    const LanMatchSnapshotView& getMatchView() const noexcept { return m_matchView; }
    int getReadyCount() const noexcept;
    int getConnectedParticipantCount() const noexcept;
    bool isMyReady() const noexcept;
    GomokuLan::TeamChoice getMyChoice() const noexcept;
    uint64_t getRevision() const noexcept { return m_revision; }

private:
    struct HostParticipant {
        uint64_t token = 0;
        uint32_t displayIndex = 0;
        uint32_t peerId = UINT32_MAX;
        bool isHost = false;
        bool connected = true;
        bool ready = false;
        bool matchSceneLoaded = false;
        GomokuLan::TeamChoice choice = GomokuLan::TeamChoice::Spectator;
        GomokuLan::AssignedRole assignedRole = GomokuLan::AssignedRole::Spectator;
        double lastHeartbeatTime = 0.0;
        int64_t lastSeenEpoch = 0;
    };

    void bindNetworkEvents();
    void unbindNetworkEvents();

    static bool parseAddress(const std::string& text, std::string& outHost, uint16_t& outPort);
    static std::string detectLocalLanIp();
    static int64_t nowEpochSeconds() noexcept;
    static double nowSteadySeconds() noexcept;

    uint64_t loadPersistedToken(const std::string& targetAddress) const;
    void savePersistedToken(const std::string& targetAddress, uint64_t token) const;
    uint64_t generateUniqueToken();

    void sendPacketToPeer(uint32_t peerId, uint16_t msgType, const std::vector<uint8_t>& payload);
    void sendPacketToHost(uint16_t msgType, const std::vector<uint8_t>& payload);

    // Host 端核心邏輯
    HostParticipant* findParticipantByPeer(uint32_t peerId);
    HostParticipant* findParticipantByToken(uint64_t token);
    void hostCheckHeartbeats();
    bool hostHasValidMatchup() const noexcept;
    void hostFinalizeTeamAssignments();
    void hostStartPresidentialMatch();
    void hostCheckAllMatchScenesLoaded();
    void hostResolveVoteRound();
    void hostCheckEarlyLockIn();
    void hostApplyPlacedStone(int row, int col, StoneColor turn);
    void hostCheckUndoTrigger(GomokuLan::AssignedRole requesterRole);
    void hostCheckSurrenderTrigger(GomokuLan::AssignedRole requesterRole);
    void hostBroadcastRoomSnapshot();
    void hostBroadcastMatchSnapshot();
    void hostRefreshLocalParticipantViews();
    void hostRebuildLocalMatchView();

    // 網路收包處理
    void onPeerConnected(uint32_t peerId);
    void onPeerDisconnected(uint32_t peerId);
    void onPacketReceived(uint32_t peerId, uint16_t msgType, const std::vector<uint8_t>& payload);

    void handleClientRoomSnapshot(const std::vector<uint8_t>& payload);
    void handleClientMatchSnapshot(const std::vector<uint8_t>& payload);

    EventBus& m_eventBus;
    ENetNode* m_netNode = nullptr;
    std::string m_tokenFilePath;

    GomokuLan::SessionPhase m_phase = GomokuLan::SessionPhase::Disconnected;
    bool m_isHost = false;
    void startAsyncNatPunch(const std::string& localIp, uint16_t startPort, uint16_t endPort);
    void stopAsyncNatAndUnmap();
    void pollPendingNatResult();

    uint64_t m_myToken = 0;
    std::string m_suiteIp = "127.0.0.1";
    std::string m_motelIp = "偵測中...";
    bool m_natPortMapped = false;
    std::string m_natControlUrl;
    std::string m_natServiceType;
    uint16_t m_natMappedPort = 0;
    std::mutex m_natMutex;
    bool m_hasPendingNatResult = false;
    NatTraversalResult m_pendingNatResult;
    std::jthread m_natThread;
    uint16_t m_hostedPort = kDefaultPortMin;
    std::string m_targetAddress;
    std::string m_targetHost;
    uint16_t m_targetPort = kDefaultPortMin;
    std::string m_statusMessage;
    uint64_t m_revision = 0;

    // 敲門重試狀態（10 秒，最多 6 次）與已連線驗證逾時（5 秒）
    int m_knockAttempts = 0;
    float m_knockElapsedSec = 0.0f;
    float m_knockCooldownSec = 0.0f;
    float m_authElapsedSec = 0.0f;

    // 心跳（每 15 秒送一次，60 秒超時斷線）與真實牆鐘追蹤
    float m_clientHeartbeatTimer = 0.0f;
    double m_lastUpdateSteadySec = 0.0;

    // 房間設定
    GomokuLan::MatchMode m_matchMode = GomokuLan::MatchMode::OneVsOne;
    StoneColor m_soloSide = StoneColor::Black;
    uint64_t m_designatedBlackToken = 0;
    uint64_t m_designatedWhiteToken = 0;
    float m_enterCountdownSec = 0.0f;

    // Host 權威 Token 表與對局狀態
    std::unordered_map<uint64_t, HostParticipant> m_tokenTable;
    uint32_t m_nextDisplayIndex = 1;
    GomokuRules m_hostRules;
    float m_blackTimeSec = 300.0f;
    float m_whiteTimeSec = 300.0f;
    float m_voteTimerSec = 10.0f;
    float m_turnElapsedSec = 0.0f;
    int m_turnVoteRounds = 0;
    bool m_isRunoff = false;
    std::vector<std::pair<int, int>> m_runoffCandidates;
    std::unordered_map<uint64_t, std::pair<int, int>> m_moveVotes;
    std::unordered_map<uint64_t, bool> m_lockInVotes;
    std::unordered_map<uint64_t, bool> m_undoVotes;
    std::unordered_map<uint64_t, bool> m_surrenderVotes;
    int m_blackUndoCount = 0;
    int m_whiteUndoCount = 0;
    std::string m_hostEndReason;
    float m_snapshotSyncAccum = 0.0f;
    GomokuLan::MatchStartStage m_matchStartStage = GomokuLan::MatchStartStage::Playing;
    float m_matchStartCountdownSec = 0.0f;

    // 檢視層資料（Host 與 Client 共用給 UI 顯示）
    std::vector<LanParticipantView> m_participants;
    LanMatchSnapshotView m_matchView;
};

#endif // GOMOKU_LAN_SESSION_H
