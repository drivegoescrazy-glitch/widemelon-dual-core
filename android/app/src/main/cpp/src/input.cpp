#include "hgport/input.h"

namespace hgport {

namespace {
// Android KeyEvent key codes (android.view.KeyEvent).
enum : int {
    kKeyDpadUp = 19,
    kKeyDpadDown = 20,
    kKeyDpadLeft = 21,
    kKeyDpadRight = 22,
    kKeyDpadCenter = 23,
    kKeyButtonA = 96,
    kKeyButtonB = 97,
    kKeyButtonC = 98,
    kKeyButtonX = 99,
    kKeyButtonY = 100,
    kKeyButtonZ = 101,
    kKeyButtonL1 = 102,
    kKeyButtonR1 = 103,
    kKeyButtonL2 = 104,
    kKeyButtonR2 = 105,
    kKeyButtonStart = 108,
    kKeyButtonSelect = 109,
};
}  // namespace

bool MapAndroidKeycode(int keycode, DsButton *button) {
    switch (keycode) {
        case kKeyButtonA:
        case kKeyButtonC:
        case kKeyDpadCenter:
            *button = kButtonA;
            return true;
        case kKeyButtonB:
        case kKeyButtonZ:
            *button = kButtonB;
            return true;
        case kKeyButtonX:
            *button = kButtonX;
            return true;
        case kKeyButtonY:
            *button = kButtonY;
            return true;
        case kKeyButtonL1:
        case kKeyButtonL2:
            *button = kButtonL;
            return true;
        case kKeyButtonR1:
        case kKeyButtonR2:
            *button = kButtonR;
            return true;
        case kKeyButtonStart:
            *button = kButtonStart;
            return true;
        case kKeyButtonSelect:
            *button = kButtonSelect;
            return true;
        case kKeyDpadUp:
            *button = kButtonUp;
            return true;
        case kKeyDpadDown:
            *button = kButtonDown;
            return true;
        case kKeyDpadLeft:
            *button = kButtonLeft;
            return true;
        case kKeyDpadRight:
            *button = kButtonRight;
            return true;
        default:
            return false;
    }
}

bool UpdateTouch(DsInputState *state, const DualLayout &layout, ScreenMode mode,
                 bool on_secondary, float px, float py) {
    float x = 0.0f, y = 0.0f;
    bool sub = false;
    if (!MapTouchToDs(layout, mode, on_secondary, px, py, &x, &y, &sub)) {
        state->touch_down = false;
        return false;
    }
    state->touch_down = true;
    state->touch_x = static_cast<int>(x);
    state->touch_y = static_cast<int>(y);
    return true;
}

}  // namespace hgport
