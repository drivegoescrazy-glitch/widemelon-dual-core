// EGL/GLES3 renderer and dual-panel compositor.
//
// One GL context owns two EGL surfaces (one per physical panel). The game
// scene is rendered once per frame into an offscreen target sized to the
// expanded logical canvas; each panel then presents its own slice of that
// target. Nothing is stretched: slices are cut from a wider camera, and
// letterboxing keeps the DS pixel grid intact.
#ifndef HGPORT_RENDERER_H
#define HGPORT_RENDERER_H

#include <memory>
#include <string>

#include "hgport/common.h"
#include "hgport/layout.h"
#include "hgport/widescreen.h"

struct ANativeWindow;

namespace hgport {

struct SceneStats {
    int visible_objects = 0;
    int total_objects = 0;
    double aspect = 4.0 / 3.0;
    double fovx_deg = 0.0;
    double fovy_deg = 0.0;
};

class Renderer {
public:
    static Renderer *Create(std::string *error);
    ~Renderer();

    // Attaches (or reattaches) a panel. Safe to call on every surfaceChanged.
    bool AttachPanel(bool primary, ANativeWindow *window, int width, int height,
                     std::string *error);
    void DetachPanel(bool primary);
    bool HasPanel(bool primary) const;
    void GetPanelSize(bool primary, int *width, int *height) const;

    // Presentation for the current panel geometry and mode.
    void SetPresentation(const DualLayout &layout, ScreenMode mode);

    // Renders one frame of the bring-up scene: this exercises the real
    // widescreen camera, culling, layout solver and dual-panel compositor that
    // the game core will use. Called with monotonic seconds.
    SceneStats RenderBringUpScene(double time_seconds, const LayoutInput &layout_input,
                                  ScreenMode mode, const CameraLens &lens, bool integer_scale);

    // Compositor entry point used by the game core: presents `texture`
    // (sized canvas_px) on both panels according to `layout_`.
    void PresentTexture(unsigned int texture, int canvas_width, int canvas_height,
                        ScreenMode mode);

    void SetLayoutText(const std::string &override_text);

    std::string LastError() const;

    // Clears both panels to a solid colour. Used as a visible fallback when the
    // scene target or the blit fails, so a failure never renders as black.
    void PresentSolidColour(unsigned int rgba);

    int PresentedFrames() const;
    std::string ConfigSummary() const;

private:
    Renderer();
    class Impl;
    std::unique_ptr<Impl> impl_;
    std::string error_;
};

}  // namespace hgport

#endif  // HGPORT_RENDERER_H
