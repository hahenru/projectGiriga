#include <GomokuPresidentialScene.h>
#include <GomokuLanLobbyScene.h>
#include <Core/CoreContext.h>
#include <Core/GirigaraLoopStates.h>
#include <Core/InputCode.h>
#include <Inline/EncodingUtils.h>
#include <Renderer/UIRenderer.h>
#include <Scene/SceneManager.h>
#include <UI/UIButton.h>
#include <UI/UIPanel.h>
#include <UI/UIText.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

using namespace GomokuLan;

namespace {
    std::u32string toU32(const std::string& utf8) {
        return EncodingUtils::utf8ToUtf32(utf8);
    }

    std::string formatClock(float sec) {
        int total = std::max(0, static_cast<int>(std::ceil(sec)));
        int m = total / 60;
        int s = total % 60;
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
        return std::string(buf);
    }

    // 總統套房專屬棋盤視圖：依 LanMatchSnapshotView 渲染棋子、僅對落子方顯示的投票點、二次投票候選點
    class PresidentialBoardView final : public UIElement {
    public:
        PresidentialBoardView(float x, float y, float size, std::shared_ptr<GomokuLanSession> session)
            : UIElement(x, y, size, size, "PresidentialBoardView"),
              m_session(std::move(session)) {}

        void render(UIRenderer& renderer) override {
            if (!m_visible || !m_session) return;
            const auto& v = m_session->getMatchView();

            const float w = getLocalWidth();
            const float h = getLocalHeight();
            const float boardPx = std::min(w, h);
            const float gx = getGlobalX() + (w - boardPx) * 0.5f;
            const float gy = getGlobalY() + (h - boardPx) * 0.5f;
            const float padding = boardPx * 0.06f;
            const float gridSpan = boardPx - padding * 2.0f;
            const float step = gridSpan / static_cast<float>(GomokuRules::kBoardSize - 1);

            // 外框與原木底板
            const float border = 6.0f;
            renderer.drawQuad(gx - border, gy - border, boardPx + border * 2.0f, boardPx + border * 2.0f,
                              0.34f, 0.22f, 0.12f, 1.0f);
            renderer.drawQuad(gx, gy, boardPx, boardPx, 0.83f, 0.67f, 0.42f, 1.0f);

            // 15x15 格線
            const float lineThick = std::max(1.5f, boardPx * 0.0028f);
            for (int i = 0; i < GomokuRules::kBoardSize; ++i) {
                const float offset = padding + static_cast<float>(i) * step;
                renderer.drawQuad(gx + padding, gy + offset - lineThick * 0.5f, gridSpan, lineThick,
                                  0.18f, 0.13f, 0.08f, 0.95f);
                renderer.drawQuad(gx + offset - lineThick * 0.5f, gy + padding, lineThick, gridSpan,
                                  0.18f, 0.13f, 0.08f, 0.95f);
            }

            // 星位
            static constexpr int kStars[5][2] = { {3,3}, {3,11}, {7,7}, {11,3}, {11,11} };
            const float starSize = std::max(6.0f, step * 0.22f);
            for (const auto& s : kStars) {
                const float sx = gx + padding + static_cast<float>(s[1]) * step;
                const float sy = gy + padding + static_cast<float>(s[0]) * step;
                renderer.drawQuad(sx - starSize * 0.5f, sy - starSize * 0.5f, starSize, starSize,
                                  0.18f, 0.13f, 0.08f, 1.0f);
            }

            // 二次投票候選位置高亮（僅當己方為落子方且處於二次投票時顯示）
            const AssignedRole activeRole = (v.currentTurn == StoneColor::Black)
                ? AssignedRole::Black : AssignedRole::White;
            if (v.isRunoff && v.myRole == activeRole) {
                const float ring = step * 0.88f;
                for (const auto& cand : v.runoffCandidates) {
                    const float cx = gx + padding + static_cast<float>(cand.second) * step;
                    const float cy = gy + padding + static_cast<float>(cand.first) * step;
                    renderer.drawQuad(cx - ring * 0.5f, cy - ring * 0.5f, ring, ring,
                                      0.98f, 0.32f, 0.24f, 0.55f);
                }
            }

            // 投票標記（Host 已濾除對手投票，僅落子方能看見己方投票過程）
            for (const auto& vm : v.visibleVotes) {
                const float cx = gx + padding + static_cast<float>(vm.col) * step;
                const float cy = gy + padding + static_cast<float>(vm.row) * step;
                const float mark = step * 0.64f;
                if (v.currentTurn == StoneColor::Black) {
                    renderer.drawQuad(cx - mark * 0.5f, cy - mark * 0.5f, mark, mark,
                                      0.12f, 0.42f, 0.86f, 0.65f);
                } else {
                    renderer.drawQuad(cx - mark * 0.5f, cy - mark * 0.5f, mark, mark,
                                      0.20f, 0.82f, 0.58f, 0.65f);
                }
            }

            // 已落子棋子
            const float outer = step * 0.80f;
            const float inner = step * 0.68f;
            const float highlight = step * 0.20f;
            for (int r = 0; r < GomokuRules::kBoardSize; ++r) {
                for (int c = 0; c < GomokuRules::kBoardSize; ++c) {
                    const StoneColor sc = v.board[r][c];
                    if (sc == StoneColor::None) continue;

                    const float cx = gx + padding + static_cast<float>(c) * step;
                    const float cy = gy + padding + static_cast<float>(r) * step;

                    const bool isWin = std::any_of(v.winningLine.begin(), v.winningLine.end(),
                        [r, c](const auto& p) { return p.first == r && p.second == c; });
                    if (isWin) {
                        const float winRing = step * 0.92f;
                        renderer.drawQuad(cx - winRing * 0.5f, cy - winRing * 0.5f, winRing, winRing,
                                          0.98f, 0.80f, 0.20f, 0.95f);
                    }

                    if (sc == StoneColor::Black) {
                        renderer.drawQuad(cx - outer * 0.5f, cy - outer * 0.5f, outer, outer, 0.05f, 0.05f, 0.07f, 1.0f);
                        renderer.drawQuad(cx - inner * 0.5f, cy - inner * 0.5f, inner, inner, 0.12f, 0.13f, 0.16f, 1.0f);
                        renderer.drawQuad(cx - inner * 0.30f, cy - inner * 0.30f, highlight, highlight, 0.35f, 0.37f, 0.42f, 0.85f);
                    } else {
                        renderer.drawQuad(cx - outer * 0.5f, cy - outer * 0.5f, outer, outer, 0.28f, 0.25f, 0.22f, 1.0f);
                        renderer.drawQuad(cx - inner * 0.5f, cy - inner * 0.5f, inner, inner, 0.94f, 0.93f, 0.90f, 1.0f);
                        renderer.drawQuad(cx - inner * 0.28f, cy - inner * 0.28f, highlight, highlight, 1.0f, 1.0f, 1.0f, 1.0f);
                    }

                    if (v.lastRow == r && v.lastCol == c) {
                        const float dot = std::max(4.0f, step * 0.20f);
                        renderer.drawQuad(cx - dot * 0.5f, cy - dot * 0.5f, dot, dot, 0.92f, 0.24f, 0.24f, 1.0f);
                    }
                }
            }
        }

        bool handleMouseMove(double, double) override { return false; }

        bool handleMouseButton(int button, int action, int, double x, double y) override {
            if (!m_visible || !m_session || !contains(x, y)) return false;
            if (button == InputCode::MouseLeft && action == InputCode::ActionPress) {
                const float w = getLocalWidth();
                const float h = getLocalHeight();
                const float boardPx = std::min(w, h);
                const float gx = getGlobalX() + (w - boardPx) * 0.5f;
                const float gy = getGlobalY() + (h - boardPx) * 0.5f;
                const float padding = boardPx * 0.06f;
                const float gridSpan = boardPx - padding * 2.0f;
                if (gridSpan <= 1.0f) return true;

                const float step = gridSpan / static_cast<float>(GomokuRules::kBoardSize - 1);
                const double relX = x - static_cast<double>(gx + padding);
                const double relY = y - static_cast<double>(gy + padding);
                const int col = static_cast<int>(std::lround(relX / static_cast<double>(step)));
                const int row = static_cast<int>(std::lround(relY / static_cast<double>(step)));
                if (row >= 0 && row < GomokuRules::kBoardSize && col >= 0 && col < GomokuRules::kBoardSize) {
                    m_session->castMoveVote(row, col);
                }
            }
            return true;
        }

    private:
        std::shared_ptr<GomokuLanSession> m_session;
    };
}

GomokuPresidentialScene::GomokuPresidentialScene(CoreContext& ctx,
                                                 SceneManager& manager,
                                                 std::shared_ptr<GomokuAppContext> appCtx)
    : Scene(ctx, manager),
      m_appCtx(appCtx ? std::move(appCtx) : std::make_shared<GomokuAppContext>()),
      m_session(m_appCtx->lanSession),
      m_alive(std::make_shared<bool>(true)) {
    setName("GomokuPresidentialScene");
}

void GomokuPresidentialScene::onEnter() {
    *m_alive = true;
    m_lastSyncedRevision = 0;
    m_endReturnDelaySec = 0.0f;
    m_returningToLobby = false;
    // 進入總統套房：切換引擎為高速持續迴圈模式，確保藍綠色呼吸燈與倒數流暢 60fps
    if (m_appCtx && m_appCtx->engine) {
        m_appCtx->engine->setLoopState<Loop_even_matter_what_happens>();
    }
    if (m_ctx.logger) {
        m_ctx.logger->info("[Gomoku] 進入總統套房多人對戰場景（切換為 Loop_even_matter_what_happens）");
    }
}

void GomokuPresidentialScene::onExit() {
    *m_alive = false;
    // 離開總統套房：退回事件阻塞省電模式（含 1 秒定時線程）
    if (m_appCtx && m_appCtx->engine) {
        m_appCtx->engine->setLoopState<Until_the_Echo_Response>(true, std::chrono::milliseconds(1000));
    }
    m_bgPanel = nullptr;
    m_sidePanel = nullptr;
    m_roleText = nullptr;
    m_turnText = nullptr;
    m_voteTimerText = nullptr;
    m_blackInfoText = nullptr;
    m_whiteInfoText = nullptr;
    m_extraInfoText = nullptr;
    m_lockInBtn = nullptr;
    m_undoBtn = nullptr;
    m_surrenderBtn = nullptr;
}

void GomokuPresidentialScene::update(const SceneClock& clock) {
    Scene::update(clock);
    if (!m_session) return;
    m_session->update(clock.rawDt);

    if (m_session->getRevision() != m_lastSyncedRevision) {
        syncUIFromMatch();
    }
    updateTurnBreathingBackground();

    // 遊戲結束後停留 3 秒（或斷線時）自動回到「區域網路對戰設定場景」
    if (!m_returningToLobby &&
        (m_session->getPhase() == SessionPhase::MatchEnded ||
         m_session->getPhase() == SessionPhase::InRoom ||
         m_session->getPhase() == SessionPhase::Disconnected)) {
        m_endReturnDelaySec += clock.rawDt;
        if (m_endReturnDelaySec >= 3.0f || m_session->getPhase() == SessionPhase::InRoom) {
            m_returningToLobby = true;
            m_session->returnToRoomFromMatch();
            m_manager.switchScene<GomokuLanLobbyScene>(m_appCtx);
        }
    }
}

std::unique_ptr<UIContainer> GomokuPresidentialScene::createUI() {
    auto root = std::make_unique<UIContainer>();
    auto alive = m_alive;

    m_bgPanel = root->emplaceChild<UIPanel>(0.0f, 0.0f, 100.0f, 100.0f);
    m_bgPanel->setSizePercent(100.0f, 100.0f);
    m_bgPanel->setBackgroundColor(0.10f, 0.11f, 0.14f, 1.0f);
    m_bgPanel->setBorderWidth(0.0f);

    // 左側：總統套房 15x15 棋盤
    auto* boardView = m_bgPanel->emplaceChild<PresidentialBoardView>(0.0f, 0.0f, 640.0f, m_session);
    boardView->setPositionPercent(3.5f, 6.0f);
    boardView->setSizePercent(54.0f, 88.0f);

    // 右側：資訊與操作側邊欄
    m_sidePanel = m_bgPanel->emplaceChild<UIPanel>(0.0f, 0.0f, 360.0f, 640.0f);
    m_sidePanel->setPositionPercent(59.5f, 6.0f);
    m_sidePanel->setSizePercent(37.0f, 88.0f);
    m_sidePanel->setBackgroundColor(0.15f, 0.17f, 0.22f, 0.96f);
    m_sidePanel->setBorderColor(0.76f, 0.62f, 0.34f, 0.88f);
    m_sidePanel->setBorderWidth(2.5f);
    auto* sidePanel = m_sidePanel;

    auto* heading = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"總統套房", 52);
    heading->setPositionPercent(6.0f, 3.5f);
    heading->setColor(0.98f, 0.86f, 0.56f, 1.0f);

    m_roleText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"身分：觀戰", 28);
    m_roleText->setPositionPercent(6.0f, 14.5f);
    m_roleText->setColor(0.84f, 0.92f, 1.0f, 1.0f);

    m_turnText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"目前回合：黑方投票", 30);
    m_turnText->setPositionPercent(6.0f, 22.0f);
    m_turnText->setColor(0.96f, 0.88f, 0.66f, 1.0f);

    m_voteTimerText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"本次判定倒數：10 秒", 26);
    m_voteTimerText->setPositionPercent(6.0f, 30.0f);
    m_voteTimerText->setColor(0.96f, 0.72f, 0.42f, 1.0f);

    m_blackInfoText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"黑方：0人 (已投0)  05:00", 26);
    m_blackInfoText->setPositionPercent(6.0f, 38.0f);
    m_blackInfoText->setColor(0.95f, 0.90f, 0.74f, 1.0f);

    m_whiteInfoText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"白方：0人 (已投0)  05:00", 26);
    m_whiteInfoText->setPositionPercent(6.0f, 45.0f);
    m_whiteInfoText->setColor(0.92f, 0.95f, 1.0f, 1.0f);

    m_extraInfoText = sidePanel->emplaceChild<UIText>(0.0f, 0.0f, *m_ctx.resources, U"觀戰：0人  |  手數：0", 24);
    m_extraInfoText->setPositionPercent(6.0f, 52.0f);
    m_extraInfoText->setColor(0.76f, 0.82f, 0.90f, 1.0f);

    // 1. 下好離手藍色按鈕（置於悔棋按鈕上方；>=70% 按下且 >50% 選同一位置時直接落子）
    m_lockInBtn = sidePanel->emplaceChild<UIButton>(0.0f, 0.0f, 220.0f, 56.0f);
    m_lockInBtn->setPositionPercent(7.0f, 58.0f);
    m_lockInBtn->setSizePercent(86.0f, 10.5f);
    m_lockInBtn->setColors({
        .normal   = {0.18f, 0.46f, 0.82f, 1.0f},
        .hovered  = {0.26f, 0.56f, 0.94f, 1.0f},
        .pressed  = {0.12f, 0.34f, 0.64f, 1.0f},
        .disabled = {0.24f, 0.25f, 0.28f, 0.65f}
    });
    if (auto* l = m_lockInBtn->setLabel(*m_ctx.resources, U"下好離手 (0/0)", 1.0f, 1.0f, 1.0f, 1.0f)) {
        l->setFontSize(28);
    }
    m_lockInBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->castLockInVote();
        syncUIFromMatch();
    });

    // 2. 悔棋按鈕（60% 觸發，對手回合尚未落子前可按，低於 10 秒保底計數達 5 次再觸發判負）
    m_undoBtn = sidePanel->emplaceChild<UIButton>(0.0f, 0.0f, 220.0f, 56.0f);
    m_undoBtn->setPositionPercent(7.0f, 70.5f);
    m_undoBtn->setSizePercent(86.0f, 10.5f);
    m_undoBtn->setColors({
        .normal   = {0.66f, 0.48f, 0.22f, 1.0f},
        .hovered  = {0.78f, 0.58f, 0.28f, 1.0f},
        .pressed  = {0.52f, 0.36f, 0.16f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* l = m_undoBtn->setLabel(*m_ctx.resources, U"悔棋 (0/5)", 1.0f, 1.0f, 1.0f, 1.0f)) {
        l->setFontSize(28);
    }
    m_undoBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        m_session->castUndoVote();
        syncUIFromMatch();
    });

    // 3. 投降按鈕（取代重新開局，80% 參與者投降直接結束）
    m_surrenderBtn = sidePanel->emplaceChild<UIButton>(0.0f, 0.0f, 220.0f, 56.0f);
    m_surrenderBtn->setPositionPercent(7.0f, 83.0f);
    m_surrenderBtn->setSizePercent(86.0f, 10.5f);
    m_surrenderBtn->setColors({
        .normal   = {0.62f, 0.24f, 0.26f, 1.0f},
        .hovered  = {0.74f, 0.30f, 0.32f, 1.0f},
        .pressed  = {0.48f, 0.18f, 0.20f, 1.0f},
        .disabled = {0.25f, 0.25f, 0.25f, 0.6f}
    });
    if (auto* l = m_surrenderBtn->setLabel(*m_ctx.resources, U"投降", 1.0f, 1.0f, 1.0f, 1.0f)) {
        l->setFontSize(30);
    }
    m_surrenderBtn->setOnClick([this, alive]() {
        if (!*alive || !m_session) return;
        if (m_session->getPhase() == SessionPhase::MatchEnded) {
            m_returningToLobby = true;
            m_session->returnToRoomFromMatch();
            m_manager.switchScene<GomokuLanLobbyScene>(m_appCtx);
        } else {
            m_session->castSurrenderVote();
            syncUIFromMatch();
        }
    });

    syncUIFromMatch();
    return root;
}

void GomokuPresidentialScene::syncUIFromMatch() {
    if (!m_session) return;
    m_lastSyncedRevision = m_session->getRevision();
    const auto& v = m_session->getMatchView();

    const bool ended = (m_session->getPhase() == SessionPhase::MatchEnded);
    const AssignedRole activeRole = (v.currentTurn == StoneColor::Black)
        ? AssignedRole::Black : AssignedRole::White;

    if (m_roleText) {
        std::string rStr = "你的陣營：";
        if (v.myRole == AssignedRole::Black) rStr += "黑方";
        else if (v.myRole == AssignedRole::White) rStr += "白方";
        else rStr += "觀戰者";
        m_roleText->setText(toU32(rStr));
    }

    if (m_turnText) {
        if (ended) {
            m_turnText->setText(toU32(v.endReason.empty() ? "對局結束，即將返回房間" : v.endReason));
            m_turnText->setColor(1.0f, 0.82f, 0.28f, 1.0f);
        } else if (v.currentTurn == StoneColor::Black) {
            m_turnText->setText(v.isRunoff ? U"黑方二次投票（同票決選）" : U"目前回合：黑方投票中");
            m_turnText->setColor(0.96f, 0.88f, 0.66f, 1.0f);
        } else {
            m_turnText->setText(v.isRunoff ? U"白方二次投票（同票決選）" : U"目前回合：白方投票中");
            m_turnText->setColor(0.95f, 0.97f, 1.0f, 1.0f);
        }
    }

    if (m_voteTimerText) {
        if (ended) {
            m_voteTimerText->setText(U"3 秒後自動返回區域網路設定...");
        } else {
            int sec = std::max(0, static_cast<int>(std::ceil(v.voteTimerSec)));
            m_voteTimerText->setText(toU32("10 秒判定倒數：" + std::to_string(sec) + " 秒（需>=70%）"));
        }
    }

    if (m_blackInfoText) {
        std::string s = "黑方：" + std::to_string(v.blackOnlineCount) + "人 (已投" +
                        std::to_string(v.blackVotedCount) + ")  " + formatClock(v.blackTimeSec);
        m_blackInfoText->setText(toU32(s));
    }

    if (m_whiteInfoText) {
        std::string s = "白方：" + std::to_string(v.whiteOnlineCount) + "人 (已投" +
                        std::to_string(v.whiteVotedCount) + ")  " + formatClock(v.whiteTimeSec);
        m_whiteInfoText->setText(toU32(s));
    }

    if (m_extraInfoText) {
        std::string s = "觀戰：" + std::to_string(v.spectatorOnlineCount) +
                        "人  |  手數：" + std::to_string(v.moveCount);
        m_extraInfoText->setText(toU32(s));
    }

    if (m_lockInBtn) {
        const bool canLockIn = !ended && v.myRole != AssignedRole::Spectator &&
                               v.myRole == activeRole && v.myHasVotedMove;
        m_lockInBtn->setLocked(!canLockIn);
        if (v.myHasLockedIn && !ended) {
            m_lockInBtn->setBorder(4.0f, 0.20f, 0.96f, 0.45f, 1.0f);
        } else {
            m_lockInBtn->clearBorder();
        }
        const int myTeamTotal = (v.myRole == AssignedRole::Black) ? v.blackOnlineCount : v.whiteOnlineCount;
        std::string lStr = (v.myHasLockedIn ? "已下好離手 (" : "下好離手 (") +
                           std::to_string(v.myTeamLockInVotes) + "/" +
                           std::to_string(myTeamTotal) + " 需70%)";
        if (auto* l = m_lockInBtn->setLabel(*m_ctx.resources, toU32(lStr), 1.0f, 1.0f, 1.0f, 1.0f)) {
            l->setFontSize(26);
            m_lockInBtn->markTransformDirty();
        }
    }

    if (m_undoBtn) {
        const bool canUndoNow = !ended && v.myRole != AssignedRole::Spectator &&
                                v.myRole != activeRole && v.moveCount > 0;
        m_undoBtn->setLocked(!canUndoNow);
        const int myUndoCnt = (v.myRole == AssignedRole::Black) ? v.blackUndoCount : v.whiteUndoCount;
        const int myTeamTotal = (v.myRole == AssignedRole::Black) ? v.blackOnlineCount : v.whiteOnlineCount;
        std::string uStr = "悔棋 (" + std::to_string(v.myTeamUndoVotes) + "/" +
                           std::to_string(myTeamTotal) + "  保底:" + std::to_string(myUndoCnt) + "/5)";
        if (auto* l = m_undoBtn->setLabel(*m_ctx.resources, toU32(uStr), 1.0f, 1.0f, 1.0f, 1.0f)) {
            l->setFontSize(26);
            m_undoBtn->markTransformDirty();
        }
    }

    if (m_surrenderBtn) {
        if (ended) {
            m_surrenderBtn->setLocked(false);
            if (auto* l = m_surrenderBtn->setLabel(*m_ctx.resources, U"立即返回區域網路設定", 1.0f, 1.0f, 1.0f, 1.0f)) {
                l->setFontSize(28);
                m_surrenderBtn->markTransformDirty();
            }
        } else {
            m_surrenderBtn->setLocked(v.myRole == AssignedRole::Spectator);
            const int myTeamTotal = (v.myRole == AssignedRole::Black) ? v.blackOnlineCount : v.whiteOnlineCount;
            std::string sStr = "投降 (" + std::to_string(v.myTeamSurrenderVotes) + "/" +
                               std::to_string(myTeamTotal) + " 需80%)";
            if (auto* l = m_surrenderBtn->setLabel(*m_ctx.resources, toU32(sStr), 1.0f, 1.0f, 1.0f, 1.0f)) {
                l->setFontSize(28);
                m_surrenderBtn->markTransformDirty();
            }
        }
    }
}

void GomokuPresidentialScene::updateTurnBreathingBackground() {
    if (!m_bgPanel || !m_sidePanel || !m_session) return;

    const auto& v = m_session->getMatchView();
    const AssignedRole activeRole = (v.currentTurn == StoneColor::Black)
        ? AssignedRole::Black : AssignedRole::White;
    const bool isMyTurn = (m_session->getPhase() == SessionPhase::InMatch) &&
                          (v.myRole != AssignedRole::Spectator) &&
                          (v.myRole == activeRole);

    if (isMyTurn) {
        const double sec = std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count();
        const float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(sec * 2.4));
        // 輪到己方落子時，背景與側欄外框呈現明顯的藍綠色呼吸燈效果
        m_bgPanel->setBackgroundColor(
            0.05f + 0.04f * pulse,
            0.14f + 0.22f * pulse,
            0.18f + 0.24f * pulse,
            1.0f
        );
        m_sidePanel->setBorderColor(
            0.16f + 0.16f * pulse,
            0.70f + 0.26f * pulse,
            0.66f + 0.28f * pulse,
            1.0f
        );
    } else {
        m_bgPanel->setBackgroundColor(0.10f, 0.11f, 0.14f, 1.0f);
        m_sidePanel->setBorderColor(0.76f, 0.62f, 0.34f, 0.88f);
    }
}
