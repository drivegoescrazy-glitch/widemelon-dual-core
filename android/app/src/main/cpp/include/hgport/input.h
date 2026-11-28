// Controller and touch input mapping for the DS button set.
#ifndef HGPORT_INPUT_H
#define HGPORT_INPUT_H

#include "hgport/common.h"
#include "hgport/widescreen.h"

namespace hgport {

enum DsButton : unsigned {
    kButtonA = 1u << 0,
    kButtonB = 1u << 1,
    kButtonX = 1u << 2,
    kButtonY = 1u << 3,
    kButtonL = 1u << 4,
    kButtonR = 1u << 5,
    kButtonStart = 1u << 6,
    kButtonSelect = 1u << 7,
    kButtonUp = 1u << 8,
    kButtonDown = 1u << 9,
    kButtonLeft = 1u << 10,
    kButtonRight = 1u << 11,
    kButtonLid = 1u << 12,
};

struct DsInputState {
    unsigned held = 0;
    bool touch_down = false;
    int touch_x = 0;  // 0..255 on the touch panel
    int touch_y = 0;  // 0..191
};

// Translates Android key codes (KEYCODE_BUTTON_A etc.) into DS buttons.
// Returns false when the key is not part of the DS button set.
bool MapAndroidKeycode(int keycode, DsButton *button);

// Updates the touch state from a physical panel touch. Returns false when the
// touch falls outside the rendered image.
bool UpdateTouch(DsInputState *state, const DualLayout &layout, ScreenMode mode,
                 bool on_secondary, float px, float py);

}  // namespace hgport

#endif  // HGPORT_INPUT_H
