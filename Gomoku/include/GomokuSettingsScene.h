#ifndef GOMOKU_SETTINGS_SCENE_H
#define GOMOKU_SETTINGS_SCENE_H

#include <GomokuAppContext.h>
#include <GomokuExport.h>
#include <GomokuRules.h>
#include <Scene/Scene.h>
#include <memory>

class UIToggleSwitch;
class UIElement;

enum class GomokuReturnTarget {
    Menu,
    Board,
    Presidential
};

class GOMOKU_API GomokuSettingsScene : public Scene {
public:
    GomokuSettingsScene(CoreContext& ctx,
                        SceneManager& manager,
                        std::shared_ptr<GomokuAppContext> appCtx,
                        GomokuReturnTarget returnTarget = GomokuReturnTarget::Menu,
                        std::shared_ptr<GomokuRules> savedRules = nullptr);
    ~GomokuSettingsScene() override = default;

    void onEnter() override;
    void onExit() override;
    bool onBackNavigation(int phase, float progress, int swipeEdge) override;
    std::unique_ptr<UIContainer> createUI() override;

private:
    void refreshKeepScreenOnButton();
    std::u32string loadCreditsContent() const;
    std::u32string loadExtraDebugInfoContent() const;

    std::shared_ptr<GomokuAppContext> m_appCtx;
    GomokuReturnTarget m_returnTarget = GomokuReturnTarget::Menu;
    std::shared_ptr<GomokuRules> m_savedRules;
    std::shared_ptr<bool> m_alive;
    UIToggleSwitch* m_keepScreenSwitch = nullptr;
    UIElement* m_creditsOverlay = nullptr;
};

#endif // GOMOKU_SETTINGS_SCENE_H
