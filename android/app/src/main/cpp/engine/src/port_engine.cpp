// NitroSDK replacement, first slice: fixed point math, the arena allocator, and
// the G3D camera entry points. Compiling the game's own modules against this
// layer is what lets the decompilation run on ARM64 without being rewritten.
//
// The projection sink is the important part: the game asks G3D for a 4:3
// projection, and the port substitutes the presentation aspect (or keeps 4:3 in
// Classic DS mode) without editing game source.
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "hgport/port_engine.h"

// NitroSDK types for the C entry points implemented below.
#include "nitro/fx/fx.h"
#include "constants/heap.h"

// The decompiled module itself. Everything below it in this file is the shim it
// builds against.
extern "C" {
#include "camera.h"
}

namespace {

using hgport::engine::CameraLookAt;
using hgport::engine::CameraProjection;

constexpr double kPi = 3.14159265358979323846;
constexpr double kFxOne = 4096.0;

CameraProjection g_projection = {false, false, 0.0, 4.0 / 3.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
CameraLookAt g_look_at = {false, {0, 0, 0}, {0, 1, 0}, {0, 0, 0}};
double g_presentation_aspect = 0.0;
unsigned long long g_calls = 0;

double FxToDouble(int fx) { return static_cast<double>(fx) / kFxOne; }

int DoubleToFx(double v) {
    double scaled = v * kFxOne;
    if (scaled > 2147483647.0) return 2147483647;
    if (scaled < -2147483647.0) return -2147483647;
    return static_cast<int>(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

}  // namespace

namespace hgport {
namespace engine {

void SetPresentationAspect(double aspect) { g_presentation_aspect = aspect > 0.0 ? aspect : 0.0; }

CameraProjection LastProjection() { return g_projection; }

CameraLookAt LastLookAt() { return g_look_at; }

unsigned long long ShimCallCount() { return g_calls; }

double PresentationAspect() { return g_presentation_aspect; }

const char *LinkedModuleNames() { return "camera,fx_util"; }

ModuleSelfTest RunCameraModuleSelfTest() {
    ModuleSelfTest result = {false, 0.0, 0.0, 0.0, 0};
    Camera *camera = Camera_New(HEAP_ID_DEFAULT);
    if (camera == nullptr) return result;

    const double saved_aspect = g_presentation_aspect;
    VecFx32 target = {0, 0, 0};
    CameraAngle angle = {0, 0, 0, 0};

    SetPresentationAspect(0.0);
    Camera_Init_FromTargetDistanceAndAngle(&target, 400 << 12, &angle, 0x2000,
                                           CAMERA_PERSPECTIVE_TYPE_PERSPECTIVE, TRUE, camera);
    result.classic_aspect = g_projection.aspect;

    SetPresentationAspect(2.94);
    Camera_ApplyPerspectiveType(CAMERA_PERSPECTIVE_TYPE_PERSPECTIVE, camera);
    result.expanded_aspect = g_projection.aspect;
    result.fov_y_radians = g_projection.fov_y_radians;

    SetPresentationAspect(saved_aspect);
    Camera_Delete(camera);

    result.ran = true;
    result.shim_calls = g_calls;
    return result;
}

}  // namespace engine
}  // namespace hgport

extern "C" {

// ---------------------------------------------------------------- fixed point

fx32 FX_Mul(fx32 a, fx32 b) {
    return static_cast<fx32>((static_cast<s64>(a) * static_cast<s64>(b)) >> FX32_SHIFT);
}

fx32 FX_Div(fx32 a, fx32 b) {
    if (b == 0) return 0;
    return static_cast<fx32>((static_cast<s64>(a) << FX32_SHIFT) / b);
}

fx32 FX_Sqrt(fx32 v) {
    if (v <= 0) return 0;
    return hgport::engine::ShimCallCount(), static_cast<fx32>(std::sqrt(FxToDouble(v)) * kFxOne);
}

fx16 FX_SinIdx(u16 index) {
    double angle = (static_cast<double>(index) / 65536.0) * 2.0 * kPi;
    return static_cast<fx16>(std::lround(std::sin(angle) * kFxOne));
}

fx16 FX_CosIdx(u16 index) {
    double angle = (static_cast<double>(index) / 65536.0) * 2.0 * kPi;
    return static_cast<fx16>(std::lround(std::cos(angle) * kFxOne));
}

u16 FX_Atan2Idx(fx32 y, fx32 x) {
    double angle = std::atan2(FxToDouble(y), FxToDouble(x));
    if (angle < 0.0) angle += 2.0 * kPi;
    return static_cast<u16>(std::lround(angle * 65536.0 / (2.0 * kPi))) & 0xFFFF;
}

// Trivial wrappers from the game's math module; moved into the shim until
// math_util.c compiles (it references an undefined MATHCRC16Table type).
fx32 GF_SinDegNoWrap(u16 deg) {
    if (deg >= 360) return 0;
    return static_cast<fx32>(FX_SinIdx(static_cast<u16>(deg * 65536u / 360u))) * 16;
}

fx32 GF_CosDegNoWrap(u16 deg) {
    if (deg >= 360) return 0;
    return static_cast<fx32>(FX_CosIdx(static_cast<u16>(deg * 65536u / 360u))) * 16;
}

u16 FX_Atan2IdxU16(fx32 y, fx32 x) {
    double angle = std::atan2(FxToDouble(y), FxToDouble(x));
    if (angle < 0.0) angle += 2.0 * kPi;
    return static_cast<u16>(std::lround(angle * 65536.0 / (2.0 * kPi))) & 0xFFFF;
}

VecFx32 *VEC_Add(const VecFx32 *a, const VecFx32 *b, VecFx32 *out) {
    out->x = a->x + b->x;
    out->y = a->y + b->y;
    out->z = a->z + b->z;
    return out;
}

VecFx32 *VEC_Subtract(const VecFx32 *a, const VecFx32 *b, VecFx32 *out) {
    out->x = a->x - b->x;
    out->y = a->y - b->y;
    out->z = a->z - b->z;
    return out;
}

VecFx32 *VEC_Scale(const VecFx32 *a, fx32 s, VecFx32 *out) {
    out->x = FX_Mul(a->x, s);
    out->y = FX_Mul(a->y, s);
    out->z = FX_Mul(a->z, s);
    return out;
}

fx32 VEC_DotProduct(const VecFx32 *a, const VecFx32 *b) {
    double dot = FxToDouble(a->x) * FxToDouble(b->x) + FxToDouble(a->y) * FxToDouble(b->y) +
                 FxToDouble(a->z) * FxToDouble(b->z);
    return DoubleToFx(dot);
}

fx32 VEC_Mag(const VecFx32 *a) {
    double len = std::sqrt(FxToDouble(a->x) * FxToDouble(a->x) +
                           FxToDouble(a->y) * FxToDouble(a->y) +
                           FxToDouble(a->z) * FxToDouble(a->z));
    return DoubleToFx(len);
}

VecFx32 *VEC_MultAdd(fx32 t, const VecFx32 *a, const VecFx32 *b, VecFx32 *out) {
    out->x = a->x + FX_Mul(t, b->x);
    out->y = a->y + FX_Mul(t, b->y);
    out->z = a->z + FX_Mul(t, b->z);
    return out;
}

VecFx32 *VEC_Normalize(const VecFx32 *src, VecFx32 *dst) {
    fx32 mag = VEC_Mag(src);
    if (mag == 0) {
        *dst = *src;
        return dst;
    }
    dst->x = FX_Div(src->x, mag);
    dst->y = FX_Div(src->y, mag);
    dst->z = FX_Div(src->z, mag);
    return dst;
}

// --------------------------------------------------------- matrix rotations

void MTX_RotX33(MtxFx33 *dst, fx32 sin, fx32 cos) {
    dst->_00 = FX32_ONE;
    dst->_01 = 0;
    dst->_02 = 0;
    dst->_10 = 0;
    dst->_11 = cos;
    dst->_12 = -sin;
    dst->_20 = 0;
    dst->_21 = sin;
    dst->_22 = cos;
}

void MTX_RotY33(MtxFx33 *dst, fx32 sin, fx32 cos) {
    dst->_00 = cos;
    dst->_01 = 0;
    dst->_02 = sin;
    dst->_10 = 0;
    dst->_11 = FX32_ONE;
    dst->_12 = 0;
    dst->_20 = -sin;
    dst->_21 = 0;
    dst->_22 = cos;
}

void MTX_RotZ33(MtxFx33 *dst, fx32 sin, fx32 cos) {
    dst->_00 = cos;
    dst->_01 = -sin;
    dst->_02 = 0;
    dst->_10 = sin;
    dst->_11 = cos;
    dst->_12 = 0;
    dst->_20 = 0;
    dst->_21 = 0;
    dst->_22 = FX32_ONE;
}

void MTX_Concat33(const MtxFx33 *a, const MtxFx33 *b, MtxFx33 *out) {
    MtxFx33 r;
    r._00 = FX_Mul(a->_00, b->_00) + FX_Mul(a->_01, b->_10) + FX_Mul(a->_02, b->_20);
    r._01 = FX_Mul(a->_00, b->_01) + FX_Mul(a->_01, b->_11) + FX_Mul(a->_02, b->_21);
    r._02 = FX_Mul(a->_00, b->_02) + FX_Mul(a->_01, b->_12) + FX_Mul(a->_02, b->_22);
    r._10 = FX_Mul(a->_10, b->_00) + FX_Mul(a->_11, b->_10) + FX_Mul(a->_12, b->_20);
    r._11 = FX_Mul(a->_10, b->_01) + FX_Mul(a->_11, b->_11) + FX_Mul(a->_12, b->_21);
    r._12 = FX_Mul(a->_10, b->_02) + FX_Mul(a->_11, b->_12) + FX_Mul(a->_12, b->_22);
    r._20 = FX_Mul(a->_20, b->_00) + FX_Mul(a->_21, b->_10) + FX_Mul(a->_22, b->_20);
    r._21 = FX_Mul(a->_20, b->_01) + FX_Mul(a->_21, b->_11) + FX_Mul(a->_22, b->_21);
    r._22 = FX_Mul(a->_20, b->_02) + FX_Mul(a->_21, b->_12) + FX_Mul(a->_22, b->_22);
    *out = r;
}

// ---------------------------------------------------------------------- heap

void *Heap_Alloc(enum HeapID heapID, u32 size) {
    (void)heapID;
    void *ptr = nullptr;
    if (posix_memalign(&ptr, 16, size < 16 ? 16 : size) != 0) return nullptr;
    std::memset(ptr, 0, size < 16 ? 16 : size);
    return ptr;
}

void *Heap_AllocAtEnd(enum HeapID heapID, u32 size) { return Heap_Alloc(heapID, size); }

void Heap_Free(void *ptr) { std::free(ptr); }

void Heap_FreeExplicit(enum HeapID heapID, void *ptr) {
    (void)heapID;
    std::free(ptr);
}

void GF_AssertFail(void) { std::abort(); }

// ------------------------------------------------------------------- G3D shim

void NNS_G3dGlbLookAt(const VecFx32 *camPos, const VecFx32 *camUp, const VecFx32 *target) {
    ++g_calls;
    g_look_at.valid = true;
    g_look_at.eye[0] = FxToDouble(camPos->x);
    g_look_at.eye[1] = FxToDouble(camPos->y);
    g_look_at.eye[2] = FxToDouble(camPos->z);
    g_look_at.up[0] = FxToDouble(camUp->x);
    g_look_at.up[1] = FxToDouble(camUp->y);
    g_look_at.up[2] = FxToDouble(camUp->z);
    g_look_at.target[0] = FxToDouble(target->x);
    g_look_at.target[1] = FxToDouble(target->y);
    g_look_at.target[2] = FxToDouble(target->z);
}

void NNS_G3dGlbPerspective(fx32 fovySin, fx32 fovyCos, fx32 aspect, fx32 near, fx32 far) {
    ++g_calls;
    double sin_half = FxToDouble(fovySin);
    double cos_half = FxToDouble(fovyCos);
    double half_fov = std::atan2(sin_half, cos_half);

    g_projection.valid = true;
    g_projection.orthographic = false;
    g_projection.fov_y_radians = half_fov * 2.0;
    g_projection.aspect = g_presentation_aspect > 0.0 ? g_presentation_aspect : FxToDouble(aspect);
    g_projection.z_near = FxToDouble(near);
    g_projection.z_far = FxToDouble(far);
}

void NNS_G3dGlbOrtho(fx32 top, fx32 bottom, fx32 left, fx32 right, fx32 near, fx32 far) {
    ++g_calls;
    double t = FxToDouble(top);
    double b = FxToDouble(bottom);
    double l = FxToDouble(left);
    double r = FxToDouble(right);
    double height = t - b;
    double game_aspect = height > 0.0 ? (r - l) / height : 4.0 / 3.0;
    double aspect = g_presentation_aspect > 0.0 ? g_presentation_aspect : game_aspect;
    // Widen horizontally only; vertical extent stays identical to hardware.
    double widen = game_aspect > 0.0 ? aspect / game_aspect : 1.0;

    g_projection.valid = true;
    g_projection.orthographic = true;
    g_projection.fov_y_radians = 0.0;
    g_projection.aspect = aspect;
    g_projection.z_near = FxToDouble(near);
    g_projection.z_far = FxToDouble(far);
    g_projection.ortho_top = t;
    g_projection.ortho_bottom = b;
    g_projection.ortho_left = l * widen;
    g_projection.ortho_right = r * widen;
}

}  // extern "C"
