#ifndef GIRIGARA_UI_SCENE_TRANSITION_RENDERER_H
#define GIRIGARA_UI_SCENE_TRANSITION_RENDERER_H

#include <Core/Export.h>
#include <Scene/SceneTransition.h>
#include <Renderer/UIRenderer.h>
#include <Resource/IResourceManager.h>
#include <Resource/ImageResource.h>
#include <algorithm>
#include <string>

// 可抽換的轉場過渡動畫渲染器介面（可實作淡入淡出、滑動、百葉窗、自訂 Shader 等）
class GIRIGARA_API ISceneTransitionRenderer {
public:
    virtual ~ISceneTransitionRenderer() = default;

    virtual void render(UIRenderer& renderer,
                        TransitionPhase phase,
                        float progress,
                        float loadProgress,
                        float screenW,
                        float screenH) = 0;
};

// 內建預設淡入淡出轉場渲染器（註冊名："fade"）
class GIRIGARA_API FadeTransitionRenderer : public ISceneTransitionRenderer {
public:
    FadeTransitionRenderer(float r = 0.0f, float g = 0.0f, float b = 0.0f) noexcept
        : m_r(r), m_g(g), m_b(b) {}

    void setColor(float r, float g, float b) noexcept {
        m_r = r;
        m_g = g;
        m_b = b;
    }

    void render(UIRenderer& renderer,
                TransitionPhase phase,
                float progress,
                float /*loadProgress*/,
                float screenW,
                float screenH) override {
        const float p = std::clamp(progress, 0.0f, 1.0f);
        float alpha = 0.0f;

        switch (phase) {
            case TransitionPhase::OutToCover:
                alpha = p;
                break;
            case TransitionPhase::InterstitialIn:
                alpha = 1.0f - p;
                break;
            case TransitionPhase::InterstitialHold:
                alpha = 0.0f;
                break;
            case TransitionPhase::InterstitialOut:
                alpha = p;
                break;
            case TransitionPhase::InToReveal:
                alpha = 1.0f - p;
                break;
            case TransitionPhase::None:
            default:
                return;
        }

        if (alpha > 0.001f) {
            renderer.drawQuad(0.0f, 0.0f, screenW, screenH, m_r, m_g, m_b, alpha);
        }
    }

private:
    float m_r = 0.0f;
    float m_g = 0.0f;
    float m_b = 0.0f;
};

// 過場畫面內容介面（統一支援過場圖片、過場影片幀更新與自訂進度條繪製）
class GIRIGARA_API IInterstitialVisual {
public:
    virtual ~IInterstitialVisual() = default;

    virtual void onShow() {}
    virtual void onHide() {}
    virtual void update(float /*dt*/, float /*loadProgress*/) {}
    virtual void render(UIRenderer& renderer,
                        float screenW,
                        float screenH,
                        float loadProgress) = 0;
};

// 內建過場圖片視覺實作（直接綁定資源管理器內的 ImageResource）
class GIRIGARA_API ImageInterstitialVisual : public IInterstitialVisual {
public:
    ImageInterstitialVisual(IResourceManager& resources, std::string imageResourceKey)
        : m_resources(resources), m_imageKey(std::move(imageResourceKey)) {}

    void render(UIRenderer& renderer,
                float screenW,
                float screenH,
                float /*loadProgress*/) override {
        if (!m_imageKey.empty() && m_resources.has<ImageResource>(m_imageKey)) {
            renderer.drawImage(0.0f, 0.0f, screenW, screenH,
                               m_resources.get<ImageResource>(m_imageKey));
        } else {
            renderer.drawQuad(0.0f, 0.0f, screenW, screenH, 0.0f, 0.0f, 0.0f, 1.0f);
        }
    }

private:
    IResourceManager& m_resources;
    std::string m_imageKey;
};

#endif // GIRIGARA_UI_SCENE_TRANSITION_RENDERER_H
