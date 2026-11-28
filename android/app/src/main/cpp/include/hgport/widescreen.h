// True widescreen camera and dual-panel presentation math.
//
// The DS build hardcodes a 4:3 projection (src/camera.c: Camera_InitInternal
// sets perspective.aspect to 4/3 and Camera_ApplyPerspectiveType feeds it to
// NNS_G3dGlbPerspective / NNS_G3dGlbOrtho). The port keeps the vertical field
// of view and the camera position untouched and widens the horizontal field of
// view, so real additional scenery is rendered at correct proportions instead
// of stretching the 4:3 image.
#ifndef HGPORT_WIDESCREEN_H
#define HGPORT_WIDESCREEN_H

#include <cmath>

#include "hgport/common.h"

namespace hgport {

constexpr double kPi = 3.14159265358979323846;

// Nitro's FX angle index: 0x10000 == 360 degrees.
inline double FxAngleToRadians(uint16_t index) {
    return (static_cast<double>(index) / 65536.0) * 2.0 * kPi;
}

struct CameraLens {
    double fovy_rad = 0.0;  // vertical field of view, unchanged from the DS build
    double aspect = 4.0 / 3.0;
    double z_near = 150.0;  // DS world units, matches camera.c
    double z_far = 900.0;

    double HorizontalFov() const { return 2.0 * std::atan(std::tan(fovy_rad * 0.5) * aspect); }
    // Scale applied to a 4:3 projection's x axis to widen it without touching y.
    double HorizontalStretch() const { return aspect / (4.0 / 3.0); }
};

// Column-major 4x4, directly uploadable to GLES with transpose=GL_FALSE.
struct Mat4 {
    float m[16];
};

Mat4 PerspectiveMatrix(const CameraLens &lens);
Mat4 OrthoMatrix(double top, double bottom, double left, double right, double z_near,
                 double z_far);
Mat4 LookAtMatrix(const float eye[3], const float target[3], const float up[3]);
Mat4 Multiply(const Mat4 &a, const Mat4 &b);

struct Frustum {
    float planes[6][4] = {};  // ax + by + cz + d >= 0 means "inside"
    void FromViewProjection(const Mat4 &vp);
    bool TestPoint(float x, float y, float z) const;
    bool TestSphere(float x, float y, float z, float radius) const;
    // Conservative cull used for the overworld: the DS engine culls against a
    // 4:3 frustum, which pops scenery that is now visible.
    bool TestAabb(const float mn[3], const float mx[3]) const;
};

// Logical placement of the game canvas on both physical panels.
struct DualLayout {
    RectF canvas;             // expanded logical canvas, in DS units
    RectF primary_dst;        // destination rectangle, panel pixels
    RectF secondary_dst;
    RectF primary_slice;      // normalised source rect inside the canvas
    RectF secondary_slice;
    float scale = 1.0f;       // panel pixels per DS unit
    bool has_secondary = false;
    bool classic = false;     // true: each panel shows its own DS screen
    float gap_band = 0.0f;    // logical width of the hinge band (0 when compact)
    // True fullscreen bottom screen: the lower panel is filled by its own view
    // instead of a stretched image or a letterboxed one.
    bool secondary_fullscreen = false;
    // DS-unit rectangle the bottom screen shows when `secondary_fullscreen` is
    // set: the whole 256x192 screen, grown to the panel's aspect ratio and
    // centred. The extra band is additional scene, so filling the panel needs
    // neither stretching nor cropping. `secondary_dst` is then the full panel.
    RectF secondary_view;
};

// Vertical field of view for a view that must keep the DS 4:3 horizontal
// extent. A panel wider than 4:3 keeps the camera's vertical FOV and widens
// horizontally; a narrower panel opens the vertical FOV instead, so the 4:3
// image is never cut off on either axis.
inline double SecondaryViewFovy(double fovy_rad, double view_aspect) {
    if (view_aspect <= 0.0) return fovy_rad;
    const double widen = (4.0 / 3.0) / view_aspect;
    if (widen <= 1.0) return fovy_rad;
    return 2.0 * std::atan(std::tan(fovy_rad * 0.5) * widen);
}

// Computes the presentation for the current panel geometry.
//   primary/secondary: physical panel rectangles in pixels (local to each panel)
//   gap_px: physical hinge gap to reserve
//   integer_scale: keep pixel-art at whole-number scale factors
//   gap_is_hole: content continues behind the hinge (true) or the two images are
//                placed edge to edge (false)
//   secondary_fullscreen: fill the lower panel with a view rendered at the
//                panel's own aspect ratio (`secondary_view`) instead of a
//                letterboxed 4:3 image. Uniform scale, no distortion, and the
//                whole DS screen stays visible.
DualLayout ComputeDualLayout(ScreenMode mode, const RectF &primary_px,
                             const RectF &secondary_px, float gap_px, bool integer_scale,
                             bool gap_is_hole, float ui_scale,
                             bool secondary_fullscreen = false);

// Aspect ratio the game camera must use for the expanded presentation.
double ExpandedAspect(const DualLayout &layout);
// 4:3 aspect used by the unmodified game.
inline double ClassicAspect() { return 4.0 / 3.0; }

// Maps a touch on a panel to DS canvas coordinates (0..255, 0..191 for the
// source screen the touch lands on). Returns false when the point misses the
// rendered image (letterbox area).
bool MapTouchToDs(const DualLayout &layout, ScreenMode mode, bool on_secondary, float px, float py,
                  float *ds_x, float *ds_y, bool *on_sub_screen);

}  // namespace hgport

#endif  // HGPORT_WIDESCREEN_H
