// Boundary between the Android platform layer and the game engine.
//
// The platform layer (dual displays, ROM bootstrap, layout, input, timing,
// audio routing) is complete and independent. The game engine is the
// decompilation built for the target ABI against the port's NitroSDK
// reimplementation; it plugs in here. Keeping this interface narrow is what
// allows the game logic to stay untouched while presentation changes.
#ifndef HGPORT_GAME_CORE_H
#define HGPORT_GAME_CORE_H

#include <string>

#include "hgport/common.h"
#include "hgport/input.h"
#include "hgport/layout.h"
#include "hgport/widescreen.h"

namespace hgport {

struct CorePaths {
    std::string assets;      // <install>/assets (extracted Nitro filesystem)
    std::string rom_copy;    // <install>/rom/base.nds
    std::string save_dir;    // private save storage
    std::string release_id;  // "soulsilver-us" / "heartgold-us"
};

// Per-frame view of the world the platform layer needs for presentation.
struct FrameInfo {
    CameraLens lens;          // already adjusted for the current presentation
    DualLayout layout;
    ScreenMode mode = ScreenMode::Expanded;
    double time_seconds = 0.0;
    float ui_scale = 1.0f;
};

class GameCore {
public:
    virtual ~GameCore() = default;

    // Loads the game, restores the save if present. Must not touch displays.
    virtual bool Initialize(const CorePaths &paths, std::string *error) = 0;

    // One fixed logic step at 59.8261 Hz, exactly like the DS VBlank.
    virtual void AdvanceFrame(const DsInputState &input) = 0;

    // Draws the current frame into the platform renderer's scene target.
    // `lens` and `layout` come from the platform layer, so the engine never
    // needs to know about physical panels.
    virtual void RenderFrame(const FrameInfo &frame) = 0;

    virtual void Shutdown() = 0;

    // Human-readable engine/build identification for the status screen.
    virtual std::string Describe() const = 0;
};

// Returns the linked game engine, or nullptr when this build ships only the
// platform layer. The app reports the latter honestly instead of pretending
// to run the game.
GameCore *CreateGameCore();

}  // namespace hgport

#endif  // HGPORT_GAME_CORE_H
