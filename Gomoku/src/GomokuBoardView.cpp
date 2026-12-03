#include <GomokuBoardView.h>
#include <Core/InputCode.h>
#include <Renderer/UIRenderer.h>
#include <algorithm>
#include <cmath>

GomokuBoardView::GomokuBoardView(float x, float y, float size, std::shared_ptr<const GomokuRules> rules)
    : UIElement(x, y, size, size, "GomokuBoardView"),
      m_rules(std::move(rules)) {}

bool GomokuBoardView::screenToCell(double x, double y, int& outRow, int& outCol) const noexcept {
    const float w = getLocalWidth();
    const float h = getLocalHeight();
    const float boardPx = std::min(w, h);
    const float gx = getGlobalX() + (w - boardPx) * 0.5f;
    const float gy = getGlobalY() + (h - boardPx) * 0.5f;
    const float padding = boardPx * 0.06f;
    const float gridSpan = boardPx - padding * 2.0f;
    if (gridSpan <= 1.0f) return false;

    const float step = gridSpan / static_cast<float>(GomokuRules::kBoardSize - 1);
    const double relX = x - static_cast<double>(gx + padding);
    const double relY = y - static_cast<double>(gy + padding);

    const int col = static_cast<int>(std::lround(relX / static_cast<double>(step)));
    const int row = static_cast<int>(std::lround(relY / static_cast<double>(step)));

    if (row < 0 || row >= GomokuRules::kBoardSize || col < 0 || col >= GomokuRules::kBoardSize) {
        return false;
    }

    const double snappedX = static_cast<double>(col) * static_cast<double>(step);
    const double snappedY = static_cast<double>(row) * static_cast<double>(step);
    const double dx = relX - snappedX;
    const double dy = relY - snappedY;
    const double maxDist = static_cast<double>(step) * 0.48;

    if (dx * dx + dy * dy > maxDist * maxDist) {
        return false;
    }

    outRow = row;
    outCol = col;
    return true;
}

void GomokuBoardView::drawStone(UIRenderer& renderer, float cx, float cy, float cellSize,
                                StoneColor color, bool isLastMove, bool isWinning) const {
    const float outer = cellSize * 0.80f;
    const float inner = cellSize * 0.68f;
    const float highlight = cellSize * 0.20f;

    if (isWinning) {
        const float winRing = cellSize * 0.92f;
        renderer.drawQuad(cx - winRing * 0.5f, cy - winRing * 0.5f, winRing, winRing,
                          0.98f, 0.80f, 0.20f, 0.95f);
    }

    if (color == StoneColor::Black) {
        // 黑子外框 + 深黑本體 + 細微高光
        renderer.drawQuad(cx - outer * 0.5f, cy - outer * 0.5f, outer, outer,
                          0.05f, 0.05f, 0.07f, 1.0f);
        renderer.drawQuad(cx - inner * 0.5f, cy - inner * 0.5f, inner, inner,
                          0.12f, 0.13f, 0.16f, 1.0f);
        renderer.drawQuad(cx - inner * 0.30f, cy - inner * 0.30f, highlight, highlight,
                          0.35f, 0.37f, 0.42f, 0.85f);
    } else if (color == StoneColor::White) {
        // 白子暗邊 + 象牙白本體 + 亮白高光
        renderer.drawQuad(cx - outer * 0.5f, cy - outer * 0.5f, outer, outer,
                          0.28f, 0.25f, 0.22f, 1.0f);
        renderer.drawQuad(cx - inner * 0.5f, cy - inner * 0.5f, inner, inner,
                          0.94f, 0.93f, 0.90f, 1.0f);
        renderer.drawQuad(cx - inner * 0.28f, cy - inner * 0.28f, highlight, highlight,
                          1.0f, 1.0f, 1.0f, 1.0f);
    }

    if (isLastMove) {
        const float dot = std::max(4.0f, cellSize * 0.20f);
        renderer.drawQuad(cx - dot * 0.5f, cy - dot * 0.5f, dot, dot,
                          0.92f, 0.24f, 0.24f, 1.0f);
    }
}

void GomokuBoardView::render(UIRenderer& renderer) {
    if (!m_visible || !m_rules) return;

    const float w = getLocalWidth();
    const float h = getLocalHeight();
    const float boardPx = std::min(w, h);
    const float gx = getGlobalX() + (w - boardPx) * 0.5f;
    const float gy = getGlobalY() + (h - boardPx) * 0.5f;
    const float padding = boardPx * 0.06f;
    const float gridSpan = boardPx - padding * 2.0f;
    const float step = gridSpan / static_cast<float>(GomokuRules::kBoardSize - 1);

    // 1. 外框與原木色棋盤底板
    const float border = 6.0f;
    renderer.drawQuad(gx - border, gy - border, boardPx + border * 2.0f, boardPx + border * 2.0f,
                      0.34f, 0.22f, 0.12f, 1.0f);
    renderer.drawQuad(gx, gy, boardPx, boardPx,
                      0.83f, 0.67f, 0.42f, 1.0f);

    // 2. 15x15 棋盤格線
    const float lineThick = std::max(1.5f, boardPx * 0.0028f);
    for (int i = 0; i < GomokuRules::kBoardSize; ++i) {
        const float offset = padding + static_cast<float>(i) * step;
        // 橫線
        renderer.drawQuad(gx + padding, gy + offset - lineThick * 0.5f,
                          gridSpan, lineThick,
                          0.18f, 0.13f, 0.08f, 0.95f);
        // 直線
        renderer.drawQuad(gx + offset - lineThick * 0.5f, gy + padding,
                          lineThick, gridSpan,
                          0.18f, 0.13f, 0.08f, 0.95f);
    }

    // 3. 星位與天元 (3,3), (3,11), (7,7), (11,3), (11,11)
    static constexpr int kStars[5][2] = {
        { 3, 3 }, { 3, 11 }, { 7, 7 }, { 11, 3 }, { 11, 11 }
    };
    const float starSize = std::max(6.0f, step * 0.22f);
    for (const auto& s : kStars) {
        const float sx = gx + padding + static_cast<float>(s[1]) * step;
        const float sy = gy + padding + static_cast<float>(s[0]) * step;
        renderer.drawQuad(sx - starSize * 0.5f, sy - starSize * 0.5f, starSize, starSize,
                          0.18f, 0.13f, 0.08f, 1.0f);
    }

    // 4. 滑鼠懸停預覽落點
    if (m_rules->getStatus() == GomokuStatus::Playing &&
        m_hoverRow >= 0 && m_hoverCol >= 0 &&
        m_rules->getCell(m_hoverRow, m_hoverCol) == StoneColor::None) {
        const float hx = gx + padding + static_cast<float>(m_hoverCol) * step;
        const float hy = gy + padding + static_cast<float>(m_hoverRow) * step;
        const float preview = step * 0.72f;
        if (m_rules->getCurrentTurn() == StoneColor::Black) {
            renderer.drawQuad(hx - preview * 0.5f, hy - preview * 0.5f, preview, preview,
                              0.08f, 0.08f, 0.10f, 0.42f);
        } else {
            renderer.drawQuad(hx - preview * 0.5f, hy - preview * 0.5f, preview, preview,
                              0.96f, 0.96f, 0.96f, 0.50f);
        }
    }

    // 5. 繪製已落下的黑白棋子
    const auto& winLine = m_rules->getWinningLine();
    for (int r = 0; r < GomokuRules::kBoardSize; ++r) {
        for (int c = 0; c < GomokuRules::kBoardSize; ++c) {
            StoneColor color = m_rules->getCell(r, c);
            if (color == StoneColor::None) continue;

            const bool isLast = m_rules->hasLastMove() &&
                                m_rules->getLastRow() == r &&
                                m_rules->getLastCol() == c;
            const bool isWin = std::any_of(winLine.begin(), winLine.end(),
                                           [r, c](const auto& p) { return p.first == r && p.second == c; });

            const float cx = gx + padding + static_cast<float>(c) * step;
            const float cy = gy + padding + static_cast<float>(r) * step;
            drawStone(renderer, cx, cy, step, color, isLast, isWin);
        }
    }
}

bool GomokuBoardView::handleMouseMove(double x, double y) {
    if (!m_visible) return false;
    int r = -1;
    int c = -1;
    if (screenToCell(x, y, r, c)) {
        m_hoverRow = r;
        m_hoverCol = c;
        return true;
    }
    m_hoverRow = -1;
    m_hoverCol = -1;
    return contains(x, y);
}

bool GomokuBoardView::handleMouseButton(int button, int action, int /*mods*/, double x, double y) {
    if (!m_visible) return false;
    if (!contains(x, y)) return false;

    if (button == InputCode::MouseLeft && action == InputCode::ActionPress) {
        int r = -1;
        int c = -1;
        if (screenToCell(x, y, r, c) && m_onCellClick) {
            m_onCellClick(r, c);
        }
    }
    return true;
}
