// HG/SS native Android port -- platform layer shared types.
//
// This layer deliberately contains no Pokémon game logic. It hosts the
// unmodified game core (see game_core.h) and provides everything the DS
// hardware used to provide: displays, input, timing, ROM assets and the
// widescreen presentation model.
#ifndef HGPORT_COMMON_H
#define HGPORT_COMMON_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace hgport {

// Native Nintendo DS LCD geometry (HW_LCD_WIDTH / HW_LCD_HEIGHT in NitroSDK).
constexpr int kDsScreenWidth = 256;
constexpr int kDsScreenHeight = 192;
constexpr int kDsCanvasHeight = kDsScreenHeight * 2;  // GF's unified 256x384 2D canvas
constexpr double kDsRefreshHz = 59.8261;             // 33513982 Hz / 560190 ticks per frame

struct RectF {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool empty() const { return w <= 0.0f || h <= 0.0f; }
};

struct RectI {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

inline RectI RoundRect(const RectF &r) {
    return RectI{static_cast<int>(r.x + 0.5f), static_cast<int>(r.y + 0.5f),
                 static_cast<int>(r.w + 0.5f), static_cast<int>(r.h + 0.5f)};
}

inline bool Contains(const RectF &r, float px, float py) {
    return px >= r.x && py >= r.y && px < r.right() && py < r.bottom();
}

inline RectF Intersect(const RectF &a, const RectF &b) {
    const float x0 = a.x > b.x ? a.x : b.x;
    const float y0 = a.y > b.y ? a.y : b.y;
    const float x1 = a.right() < b.right() ? a.right() : b.right();
    const float y1 = a.bottom() < b.bottom() ? a.bottom() : b.bottom();
    RectF out;
    out.x = x0;
    out.y = y0;
    out.w = x1 - x0;
    out.h = y1 - y0;
    if (out.w < 0.0f) out.w = 0.0f;
    if (out.h < 0.0f) out.h = 0.0f;
    return out;
}

// How the two physical panels are used.
enum class ScreenMode {
    // Both panels form one wide gameplay viewport; the camera is widened,
    // never stretched. Menus that used to live on the lower panel are
    // re-anchored (see layout.h).
    Expanded = 0,
    // 1:1 recreation of the DS arrangement: 4:3 top screen, 4:3 touch screen.
    ClassicDs = 1,
};

enum class DisplayTarget {
    Primary = 0,
    Secondary = 1,
    Span = 2,  // stretched across both panels (expanded mode HUD band)
};

const char *ScreenModeName(ScreenMode mode);

}  // namespace hgport

#endif  // HGPORT_COMMON_H
