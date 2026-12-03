#ifndef GOMOKU_BOARD_VIEW_H
#define GOMOKU_BOARD_VIEW_H

#include <GomokuExport.h>
#include <GomokuRules.h>
#include <UI/UIElement.h>
#include <functional>
#include <memory>

class UIRenderer;

// 無紋理純幾何五子棋棋盤元件（使用 UIRenderer::drawQuad 繪製格線、星位與黑白棋）
class GOMOKU_API GomokuBoardView : public UIElement {
public:
    using CellClickCallback = std::function<void(int row, int col)>;

    GomokuBoardView(float x, float y, float size, std::shared_ptr<const GomokuRules> rules);
    ~GomokuBoardView() override = default;

    void setOnCellClick(CellClickCallback callback) { m_onCellClick = std::move(callback); }

    void render(UIRenderer& renderer) override;
    bool handleMouseMove(double x, double y) override;
    bool handleMouseButton(int button, int action, int mods, double x, double y) override;

private:
    bool screenToCell(double x, double y, int& outRow, int& outCol) const noexcept;
    void drawStone(UIRenderer& renderer, float cx, float cy, float cellSize,
                   StoneColor color, bool isLastMove, bool isWinning) const;

    std::shared_ptr<const GomokuRules> m_rules;
    CellClickCallback m_onCellClick;
    int m_hoverRow = -1;
    int m_hoverCol = -1;
};

#endif // GOMOKU_BOARD_VIEW_H
