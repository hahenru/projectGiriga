#ifndef GOMOKU_RULES_H
#define GOMOKU_RULES_H

#include <GomokuExport.h>
#include <array>
#include <utility>
#include <vector>

enum class StoneColor {
    None,
    Black,
    White
};

enum class GomokuStatus {
    Playing,
    BlackWin,
    WhiteWin,
    Draw
};

class GOMOKU_API GomokuRules {
public:
    static constexpr int kBoardSize = 15;
    static constexpr int kWinCount = 5;

    GomokuRules();

    void reset() noexcept;

    // 嘗試在 (row, col) 落子；成功回傳 true 並自動切換回合或判定勝負
    bool placeStone(int row, int col);

    // 悔棋：撤銷最後一手，若原本已分勝負亦會恢復對弈狀態
    bool undo() noexcept;
    bool canUndo() const noexcept { return !m_history.empty(); }

    StoneColor getCell(int row, int col) const noexcept;
    StoneColor getCurrentTurn() const noexcept { return m_currentTurn; }
    GomokuStatus getStatus() const noexcept { return m_status; }
    int getMoveCount() const noexcept { return m_moveCount; }

    bool hasLastMove() const noexcept { return m_lastRow >= 0 && m_lastCol >= 0; }
    int getLastRow() const noexcept { return m_lastRow; }
    int getLastCol() const noexcept { return m_lastCol; }

    const std::vector<std::pair<int, int>>& getWinningLine() const noexcept { return m_winningLine; }

private:
    static bool isInBounds(int row, int col) noexcept {
        return row >= 0 && row < kBoardSize && col >= 0 && col < kBoardSize;
    }

    bool checkWinFrom(int row, int col, StoneColor color);

    std::array<std::array<StoneColor, kBoardSize>, kBoardSize> m_board{};
    StoneColor m_currentTurn = StoneColor::Black;
    GomokuStatus m_status = GomokuStatus::Playing;
    int m_moveCount = 0;
    int m_lastRow = -1;
    int m_lastCol = -1;
    std::vector<std::pair<int, int>> m_winningLine;
    std::vector<std::pair<int, int>> m_history;
};

#endif // GOMOKU_RULES_H
