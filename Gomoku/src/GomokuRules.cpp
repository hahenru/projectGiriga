#include <GomokuRules.h>

GomokuRules::GomokuRules() {
    reset();
}

void GomokuRules::reset() noexcept {
    for (auto& row : m_board) {
        row.fill(StoneColor::None);
    }
    m_currentTurn = StoneColor::Black;
    m_status = GomokuStatus::Playing;
    m_moveCount = 0;
    m_lastRow = -1;
    m_lastCol = -1;
    m_winningLine.clear();
}

bool GomokuRules::placeStone(int row, int col) {
    if (m_status != GomokuStatus::Playing) return false;
    if (!isInBounds(row, col)) return false;
    if (m_board[row][col] != StoneColor::None) return false;

    const StoneColor placed = m_currentTurn;
    m_board[row][col] = placed;
    m_lastRow = row;
    m_lastCol = col;
    ++m_moveCount;

    if (checkWinFrom(row, col, placed)) {
        m_status = (placed == StoneColor::Black) ? GomokuStatus::BlackWin : GomokuStatus::WhiteWin;
    } else if (m_moveCount >= kBoardSize * kBoardSize) {
        m_status = GomokuStatus::Draw;
    } else {
        m_currentTurn = (placed == StoneColor::Black) ? StoneColor::White : StoneColor::Black;
    }

    return true;
}

StoneColor GomokuRules::getCell(int row, int col) const noexcept {
    if (!isInBounds(row, col)) return StoneColor::None;
    return m_board[row][col];
}

bool GomokuRules::checkWinFrom(int row, int col, StoneColor color) {
    static constexpr int kDirs[4][2] = {
        { 0, 1 },  // 水平
        { 1, 0 },  // 垂直
        { 1, 1 },  // 主對角線
        { 1, -1 }  // 副對角線
    };

    for (const auto& dir : kDirs) {
        std::vector<std::pair<int, int>> line;
        line.emplace_back(row, col);

        for (int step = 1; step < kBoardSize; ++step) {
            int nr = row + dir[0] * step;
            int nc = col + dir[1] * step;
            if (!isInBounds(nr, nc) || m_board[nr][nc] != color) break;
            line.emplace_back(nr, nc);
        }

        for (int step = 1; step < kBoardSize; ++step) {
            int nr = row - dir[0] * step;
            int nc = col - dir[1] * step;
            if (!isInBounds(nr, nc) || m_board[nr][nc] != color) break;
            line.emplace_back(nr, nc);
        }

        if (static_cast<int>(line.size()) >= kWinCount) {
            m_winningLine = std::move(line);
            return true;
        }
    }

    return false;
}
