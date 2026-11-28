#ifndef HGPORT_ENGINE_PORT_ENGINE_H
#define HGPORT_ENGINE_PORT_ENGINE_H

// Boundary between the decompiled game modules and the Android platform layer.
//
// The game modules are compiled unmodified. This shim stands in for NitroSDK:
// it provides fixed point math, the arena allocator, and a projection sink that
// captures the camera state the game asks G3D for, so the platform layer can
// apply the widened (Thor) aspect without patching game source.
#include <cstddef>

namespace hgport {
namespace engine {

struct CameraProjection {
    bool valid;
    bool orthographic;
    double fov_y_radians;  // vertical field of view, unaffected by widening
    double aspect;         // presented aspect used for the projection
    double z_near;
    double z_far;
    // Orthographic extents in world units, after widening.
    double ortho_top;
    double ortho_bottom;
    double ortho_left;
    double ortho_right;
};

struct CameraLookAt {
    bool valid;
    double eye[3];
    double up[3];
    double target[3];
};

// Set the aspect the port should present. 0 keeps the game's own 4:3 value, so
// Classic DS mode behaves exactly like hardware.
void SetPresentationAspect(double aspect);

CameraProjection LastProjection();
CameraLookAt LastLookAt();

// Number of real game module calls the shim has serviced, used by diagnostics
// to prove game code (not a stand-in) is running.
unsigned long long ShimCallCount();
const char *LinkedModuleNames();

double PresentationAspect();

// Runs the decompiled camera module once against the shim and reports what it
// produced. Used by the app's status and diagnostics screens so the build
// proves which real game code is executing, instead of claiming an engine.
struct ModuleSelfTest {
    bool ran;
    double classic_aspect;
    double expanded_aspect;
    double fov_y_radians;
    unsigned long long shim_calls;
};

ModuleSelfTest RunCameraModuleSelfTest();

}  // namespace engine
}  // namespace hgport

#endif  // HGPORT_ENGINE_PORT_ENGINE_H
