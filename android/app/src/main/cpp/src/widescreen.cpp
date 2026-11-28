#include "hgport/widescreen.h"

#include <algorithm>
#include <cstring>

namespace hgport {

Mat4 PerspectiveMatrix(const CameraLens &lens) {
    Mat4 out{};
    const double f = 1.0 / std::tan(lens.fovy_rad * 0.5);
    out.m[0] = static_cast<float>(f / lens.aspect);
    out.m[5] = static_cast<float>(f);
    out.m[10] = static_cast<float>((lens.z_far + lens.z_near) / (lens.z_near - lens.z_far));
    out.m[11] = -1.0f;
    out.m[14] = static_cast<float>((2.0 * lens.z_far * lens.z_near) /
                                   (lens.z_near - lens.z_far));
    return out;
}

Mat4 OrthoMatrix(double top, double bottom, double left, double right, double z_near,
                 double z_far) {
    Mat4 out{};
    out.m[0] = static_cast<float>(2.0 / (right - left));
    out.m[5] = static_cast<float>(2.0 / (top - bottom));
    out.m[10] = static_cast<float>(-2.0 / (z_far - z_near));
    out.m[12] = static_cast<float>(-(right + left) / (right - left));
    out.m[13] = static_cast<float>(-(top + bottom) / (top - bottom));
    out.m[14] = static_cast<float>(-(z_far + z_near) / (z_far - z_near));
    out.m[15] = 1.0f;
    return out;
}

Mat4 Multiply(const Mat4 &a, const Mat4 &b) {
    Mat4 out{};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            out.m[col * 4 + row] = sum;
        }
    }
    return out;
}

namespace {
void NormalizePlane(float p[4]) {
    const float len = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (len <= 1e-6f) return;
    for (int i = 0; i < 4; ++i) p[i] /= len;
}
}  // namespace

Mat4 LookAtMatrix(const float eye[3], const float target[3], const float up[3]) {
    float fx = target[0] - eye[0];
    float fy = target[1] - eye[1];
    float fz = target[2] - eye[2];
    float flen = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (flen < 1e-6f) flen = 1.0f;
    fx /= flen;
    fy /= flen;
    fz /= flen;
    // s = f x up
    float sx = fy * up[2] - fz * up[1];
    float sy = fz * up[0] - fx * up[2];
    float sz = fx * up[1] - fy * up[0];
    float slen = std::sqrt(sx * sx + sy * sy + sz * sz);
    if (slen < 1e-6f) slen = 1.0f;
    sx /= slen;
    sy /= slen;
    sz /= slen;
    // u = s x f
    const float ux = sy * fz - sz * fy;
    const float uy = sz * fx - sx * fz;
    const float uz = sx * fy - sy * fx;

    Mat4 out{};
    out.m[0] = sx;
    out.m[1] = ux;
    out.m[2] = -fx;
    out.m[4] = sy;
    out.m[5] = uy;
    out.m[6] = -fy;
    out.m[8] = sz;
    out.m[9] = uz;
    out.m[10] = -fz;
    out.m[12] = -(sx * eye[0] + sy * eye[1] + sz * eye[2]);
    out.m[13] = -(ux * eye[0] + uy * eye[1] + uz * eye[2]);
    out.m[14] = (fx * eye[0] + fy * eye[1] + fz * eye[2]);
    out.m[15] = 1.0f;
    return out;
}

void Frustum::FromViewProjection(const Mat4 &vp) {
    const float *m = vp.m;
    // Rows of the matrix (column-major storage).
    auto row = [&](int r, int i) { return m[i * 4 + r]; };
    for (int i = 0; i < 4; ++i) {
        planes[0][i] = row(3, i) + row(0, i);  // left
        planes[1][i] = row(3, i) - row(0, i);  // right
        planes[2][i] = row(3, i) + row(1, i);  // bottom
        planes[3][i] = row(3, i) - row(1, i);  // top
        planes[4][i] = row(3, i) + row(2, i);  // near
        planes[5][i] = row(3, i) - row(2, i);  // far
    }
    for (int i = 0; i < 6; ++i) NormalizePlane(planes[i]);
}

bool Frustum::TestPoint(float x, float y, float z) const {
    for (int i = 0; i < 6; ++i) {
        if (planes[i][0] * x + planes[i][1] * y + planes[i][2] * z + planes[i][3] < 0.0f)
            return false;
    }
    return true;
}

bool Frustum::TestSphere(float x, float y, float z, float radius) const {
    for (int i = 0; i < 6; ++i) {
        if (planes[i][0] * x + planes[i][1] * y + planes[i][2] * z + planes[i][3] < -radius)
            return false;
    }
    return true;
}

bool Frustum::TestAabb(const float mn[3], const float mx[3]) const {
    for (int i = 0; i < 6; ++i) {
        const float px = planes[i][0] >= 0.0f ? mx[0] : mn[0];
        const float py = planes[i][1] >= 0.0f ? mx[1] : mn[1];
        const float pz = planes[i][2] >= 0.0f ? mx[2] : mn[2];
        if (planes[i][0] * px + planes[i][1] * py + planes[i][2] * pz + planes[i][3] < 0.0f)
            return false;
    }
    return true;
}

namespace {

RectF FitScreen(const RectF &panel, int src_w, int src_h, bool integer_scale, float ui_scale) {
    RectF dst;
    if (panel.empty()) return dst;
    float s = std::min(panel.w / static_cast<float>(src_w),
                       panel.h / static_cast<float>(src_h));
    if (integer_scale) {
        s = std::floor(s);
        if (s < 1.0f) s = std::min(panel.w / static_cast<float>(src_w),
                                   panel.h / static_cast<float>(src_h));
    }
    s *= (ui_scale > 0.0f ? ui_scale : 1.0f);
    dst.w = static_cast<float>(src_w) * s;
    dst.h = static_cast<float>(src_h) * s;
    if (dst.w > panel.w) dst.w = panel.w;
    if (dst.h > panel.h) dst.h = panel.h;
    dst.x = panel.x + (panel.w - dst.w) * 0.5f;
    dst.y = panel.y + (panel.h - dst.h) * 0.5f;
    return dst;
}

// The full DS screen grown to the panel's aspect ratio and centred: the whole
// 4:3 image stays visible and the extra band is additional scene, so filling a
// panel needs neither stretching nor cropping.
RectF FitView(float panel_aspect) {
    RectF view;
    if (!(panel_aspect > 0.0f)) return view;
    const float screen_w = static_cast<float>(kDsScreenWidth);
    const float screen_h = static_cast<float>(kDsScreenHeight);
    const float screen_aspect = screen_w / screen_h;
    if (panel_aspect >= screen_aspect) {
        view.h = screen_h;
        view.w = screen_h * panel_aspect;
    } else {
        view.w = screen_w;
        view.h = screen_w / panel_aspect;
    }
    view.x = (screen_w - view.w) * 0.5f;
    view.y = (screen_h - view.h) * 0.5f;
    return view;
}

void ApplyBottomFullscreen(DualLayout *layout, const RectF &secondary_px) {
    if (!layout->secondary_fullscreen) return;
    layout->secondary_dst = secondary_px;
    layout->secondary_view = FitView(secondary_px.w / secondary_px.h);
}

}  // namespace

DualLayout ComputeDualLayout(ScreenMode mode, const RectF &primary_px,
                             const RectF &secondary_px, float gap_px, bool integer_scale,
                             bool gap_is_hole, float ui_scale,
                             bool secondary_fullscreen) {
    DualLayout layout;
    layout.has_secondary = !secondary_px.empty();
    layout.secondary_fullscreen = secondary_fullscreen && layout.has_secondary;
    if (ui_scale <= 0.0f) ui_scale = 1.0f;

    if (mode == ScreenMode::ClassicDs || !layout.has_secondary) {
        layout.classic = true;
        layout.canvas = RectF{0.0f, 0.0f, static_cast<float>(kDsScreenWidth),
                              static_cast<float>(kDsScreenHeight)};
        layout.primary_dst =
            FitScreen(primary_px, kDsScreenWidth, kDsScreenHeight, integer_scale, ui_scale);
        if (layout.has_secondary) {
            layout.secondary_dst =
                FitScreen(secondary_px, kDsScreenWidth, kDsScreenHeight, integer_scale, ui_scale);
        }
        layout.primary_slice = RectF{0.0f, 0.0f, 1.0f, 1.0f};
        layout.secondary_slice = RectF{0.0f, 0.0f, 1.0f, 1.0f};
        // Scale is derived from the rendered height so UI in DS units maps 1:1.
        layout.scale = layout.primary_dst.h / static_cast<float>(kDsScreenHeight);
        // True fullscreen bottom screen: the panel is filled by its own view,
        // never by stretching the 4:3 image.
        ApplyBottomFullscreen(&layout, secondary_px);
        return layout;
    }

    // Expanded: a single logical canvas as wide as both panels together.
    float scale = std::min(primary_px.h, secondary_px.h) / static_cast<float>(kDsScreenHeight);
    if (integer_scale) {
        scale = std::floor(scale);
        if (scale < 1.0f) scale = 1.0f;
    }
    const float logical_primary_w = primary_px.w / scale;
    const float logical_secondary_w = secondary_px.w / scale;
    const float logical_gap = gap_is_hole ? gap_px / scale : 0.0f;

    layout.scale = scale;
    layout.gap_band = logical_gap;
    layout.canvas.w = logical_primary_w + logical_gap + logical_secondary_w;
    layout.canvas.h = static_cast<float>(kDsScreenHeight);
    layout.canvas.x = 0.0f;
    layout.canvas.y = 0.0f;

    layout.primary_slice = RectF{0.0f, 0.0f, logical_primary_w / layout.canvas.w, 1.0f};
    layout.secondary_slice =
        RectF{(logical_primary_w + logical_gap) / layout.canvas.w, 0.0f,
              logical_secondary_w / layout.canvas.w, 1.0f};

    const float dst_h = static_cast<float>(kDsScreenHeight) * scale;
    layout.primary_dst = RectF{primary_px.x, primary_px.y + (primary_px.h - dst_h) * 0.5f,
                               primary_px.w, dst_h};
    layout.secondary_dst =
        RectF{secondary_px.x, secondary_px.y + (secondary_px.h - dst_h) * 0.5f, secondary_px.w,
              dst_h};
    // True fullscreen bottom screen: the panel shows its own view instead of
    // this canvas's slice, so nothing is stretched or cropped.
    ApplyBottomFullscreen(&layout, secondary_px);
    return layout;
}

double ExpandedAspect(const DualLayout &layout) {
    if (layout.classic || layout.canvas.h <= 0.0f) return ClassicAspect();
    return layout.canvas.w / layout.canvas.h;
}

bool MapTouchToDs(const DualLayout &layout, ScreenMode mode, bool on_secondary, float px, float py,
                  float *ds_x, float *ds_y, bool *on_sub_screen) {
    const RectF &dst = on_secondary ? layout.secondary_dst : layout.primary_dst;
    if (dst.empty() || !Contains(dst, px, py)) return false;
    const float u = (px - dst.x) / dst.w;
    const float v = (py - dst.y) / dst.h;

    // True fullscreen: the panel shows its own view, so every point on it maps
    // into that view (points in the extra band land outside the DS screen, as
    // they should: that band is scene, not the touch surface).
    if (on_secondary && layout.secondary_fullscreen && !layout.secondary_view.empty()) {
        if (on_sub_screen) *on_sub_screen = true;
        *ds_x = layout.secondary_view.x + u * layout.secondary_view.w;
        *ds_y = layout.secondary_view.y + v * layout.secondary_view.h;
        return true;
    }

    if (mode == ScreenMode::ClassicDs || layout.classic) {
        if (on_sub_screen) *on_sub_screen = on_secondary;
        *ds_x = u * static_cast<float>(kDsScreenWidth);
        *ds_y = v * static_cast<float>(kDsScreenHeight);
        return true;
    }

    // Expanded: convert into canvas coordinates, then into the 256x192 source
    // space of the panel that was touched.
    const RectF &slice = on_secondary ? layout.secondary_slice : layout.primary_slice;
    const float canvas_x = (slice.x + u * slice.w) * layout.canvas.w;
    const float canvas_y = v * layout.canvas.h;
    const float panel_origin_x = on_secondary ? layout.primary_slice.w * layout.canvas.w +
                                                    layout.gap_band
                                              : 0.0f;
    const float panel_w = (on_secondary ? layout.secondary_slice.w : layout.primary_slice.w) *
                          layout.canvas.w;
    if (panel_w <= 0.0f) return false;
    if (on_sub_screen) *on_sub_screen = false;
    *ds_x = (canvas_x - panel_origin_x) / panel_w * static_cast<float>(kDsScreenWidth);
    *ds_y = canvas_y / layout.canvas.h * static_cast<float>(kDsScreenHeight);
    // The lower panel keeps acting as the touch surface for the adapted UI.
    if (on_secondary && on_sub_screen) *on_sub_screen = true;
    return true;
}

}  // namespace hgport
