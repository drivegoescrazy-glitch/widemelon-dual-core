// Host test: the decompiled camera module, compiled as C against the port's
// NitroSDK replacement, and the widescreen substitution the port applies.
#include <cmath>
#include <cstdio>

extern "C" {
#include "camera.h"
}

#include "hgport/port_engine.h"

static int sChecks = 0;
static int sFailures = 0;

static void Check(bool ok, const char *what) {
    ++sChecks;
    if (!ok) {
        ++sFailures;
        std::printf("FAIL: %s\n", what);
    }
}

static bool Near(double a, double b, double eps) { return std::fabs(a - b) <= eps; }

int main() {
    using hgport::engine::LastLookAt;
    using hgport::engine::LastProjection;
    using hgport::engine::SetPresentationAspect;
    using hgport::engine::ShimCallCount;

    Camera *camera = Camera_New(HEAP_ID_DEFAULT);
    Check(camera != nullptr, "the shim heap allocates the game's Camera struct");
    if (camera == nullptr) return 1;

    VecFx32 target = {0, 0, 0};
    CameraAngle angle = {0, 0, 0, 0};

    // Classic DS mode: the game's own 4:3 projection must pass through untouched.
    SetPresentationAspect(0.0);
    Camera_Init_FromTargetDistanceAndAngle(&target, FX32_CONST(400), &angle, 0x2000,
                                           CAMERA_PERSPECTIVE_TYPE_PERSPECTIVE, TRUE, camera);
    hgport::engine::CameraProjection p = LastProjection();
    Check(p.valid, "the game's perspective call reaches the port");
    Check(!p.orthographic, "a perspective camera is reported as perspective");
    Check(Near(p.aspect, 4.0 / 3.0, 1e-3), "classic mode keeps the game's 4:3 aspect");
    // NNS_G3dGlbPerspective takes sin/cos of the half angle, so the game's
    // 0x2000 (45 degrees) half angle is a 90 degree vertical field of view.
    Check(Near(p.fov_y_radians, 3.14159265358979 / 2.0, 0.02),
          "the game's 0x2000 half angle yields a 90 degree vertical field of view");
    Check(Near(p.z_near, 150.0, 0.01) && Near(p.z_far, 900.0, 0.01),
          "clipping planes come from the game, not the port");
    Check(Near(camera->distance / 4096.0, 400.0, 0.001), "distance survives camera init");

    Camera_SetStaticPtr(camera);
    Camera_PushLookAtToNNSGlb();
    hgport::engine::CameraLookAt look = LastLookAt();
    Check(look.valid, "the game pushes a look-at to the port");
    double eye_len = std::sqrt(look.eye[0] * look.eye[0] + look.eye[1] * look.eye[1] +
                              look.eye[2] * look.eye[2]);
    Check(Near(eye_len, 400.0, 2.0),
          "angle zero places the camera at the requested distance on the Z axis");
    Check(Near(look.up[1], 1.0, 1e-3), "camera up vector is +Y");

    // Expanded widescreen mode: same vertical FOV, wider horizontal extent.
    const double kThorAspect = 2.94;
    SetPresentationAspect(kThorAspect);
    Camera_ApplyPerspectiveType(CAMERA_PERSPECTIVE_TYPE_PERSPECTIVE, camera);
    hgport::engine::CameraProjection wide = LastProjection();
    Check(Near(wide.aspect, kThorAspect, 1e-6),
          "expanded mode substitutes the panel aspect without patching game code");
    Check(Near(wide.fov_y_radians, p.fov_y_radians, 1e-9),
          "widening never changes the vertical field of view");
    Check(Near(wide.z_near, p.z_near, 1e-9) && Near(wide.z_far, p.z_far, 1e-9),
          "widening never changes the clipping planes");

    // The orthographic (2D UI) path must widen by exactly the aspect ratio.
    Camera_ApplyPerspectiveType(CAMERA_PERSPECTIVE_TYPE_ORTHOGRAPHIC, camera);
    hgport::engine::CameraProjection ortho_wide = LastProjection();
    Check(ortho_wide.orthographic, "UI projection is reported as orthographic");
    Check(Near(ortho_wide.aspect, kThorAspect, 1e-6), "UI projection widens in expanded mode");
    double wide_height = ortho_wide.ortho_top - ortho_wide.ortho_bottom;
    double wide_width = ortho_wide.ortho_right - ortho_wide.ortho_left;
    Check(wide_height > 0.0 && Near(wide_width / wide_height, kThorAspect, 1e-3),
          "orthographic extents match the presented aspect");

    SetPresentationAspect(0.0);
    Camera_ApplyPerspectiveType(CAMERA_PERSPECTIVE_TYPE_ORTHOGRAPHIC, camera);
    hgport::engine::CameraProjection ortho_classic = LastProjection();
    double classic_height = ortho_classic.ortho_top - ortho_classic.ortho_bottom;
    double classic_width = ortho_classic.ortho_right - ortho_classic.ortho_left;
    Check(Near(classic_width / classic_height, 4.0 / 3.0, 1e-3),
          "classic UI projection stays 4:3");
    Check(Near(classic_height, wide_height, 1e-9),
          "widening keeps the UI's vertical extent and adds width only");

    // The game's own look-at math still drives the port.
    VecFx32 pos = {FX32_CONST(0), FX32_CONST(100), FX32_CONST(0)};
    VecFx32 look_target = {FX32_CONST(100), FX32_CONST(0), FX32_CONST(0)};
    Camera_Init_FromTargetAndPos(&look_target, &pos, 0x2000, CAMERA_PERSPECTIVE_TYPE_PERSPECTIVE,
                                 TRUE, camera);
    Check(Near(camera->distance / 4096.0, std::sqrt(100.0 * 100.0 + 100.0 * 100.0), 0.01),
          "distance is derived from the game's own vector math");

    Check(ShimCallCount() >= 4, "game modules really call through the shim");

    Camera_Delete(camera);
    std::printf("%d engine checks, %d failure(s)\n", sChecks, sFailures);
    return sFailures == 0 ? 0 : 1;
}
