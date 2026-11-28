#ifndef HGPORT_SHIM_NITRO_FX_H
#define HGPORT_SHIM_NITRO_FX_H

// Fixed-point and vector API used by the decompiled game modules.
#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VecFx32 {
    fx32 x;
    fx32 y;
    fx32 z;
} VecFx32;

typedef struct VecFx16 {
    fx16 x;
    fx16 y;
    fx16 z;
} VecFx16;

typedef struct VecFx32x2 {
    VecFx32 a;
    VecFx32 b;
} VecFx32x2;

typedef struct MtxFx22 {
    fx32 _00, _01, _10, _11;
} MtxFx22;

typedef struct MtxFx33 {
    fx32 _00, _01, _02;
    fx32 _10, _11, _12;
    fx32 _20, _21, _22;
} MtxFx33;

typedef struct MtxFx43 {
    fx32 _00, _01, _02, _03;
    fx32 _10, _11, _12, _13;
    fx32 _20, _21, _22, _23;
} MtxFx43;

typedef struct Mtx33 {
    fx32 _00, _01, _02;
    fx32 _10, _11, _12;
    fx32 _20, _21, _22;
} Mtx33;

typedef struct Mtx43 {
    fx32 _00, _01, _02, _03;
    fx32 _10, _11, _12, _13;
    fx32 _20, _21, _22, _23;
} Mtx43;

#define FX32_SHIFT 12
#define FX32_ONE (1 << FX32_SHIFT)
#define FX32_HALF (FX32_ONE / 2)
#define FX32_CONST(x) ((fx32)((x) * FX32_ONE))
#define FX16_SHIFT 12
#define FX16_ONE (1 << FX16_SHIFT)
#define FX16_CONST(x) ((fx16)((x) * FX16_ONE))
#define FX32_INT(x) ((x) >> FX32_SHIFT)
#define FX32_FRAC(x) ((x) & (FX32_ONE - 1))
#define FX_FX32_TO_F32(x) ((float)(x) / FX32_ONE)
#define FX_F32_TO_FX32(x) ((fx32)((x) * FX32_ONE))
#define FX_FX16_TO_F32(x) ((float)(x) / FX16_ONE)

fx32 FX_Mul(fx32 a, fx32 b);
fx32 FX_Div(fx32 a, fx32 b);
fx32 FX_Sqrt(fx32 v);
fx16 FX_SinIdx(u16 index);
fx16 FX_CosIdx(u16 index);
u16 FX_Atan2Idx(fx32 y, fx32 x);
u16 FX_Atan2IdxU16(fx32 y, fx32 x);

// Degrees (fx32) to Nitro's 16-bit angle index, 65536 per turn.
#define FX_DEG_TO_IDX(deg) \
    ((u16)(((s64)(deg) * 65536) / ((s64)360 << FX32_SHIFT)))

VecFx32 *VEC_Add(const VecFx32 *a, const VecFx32 *b, VecFx32 *out);
VecFx32 *VEC_Subtract(const VecFx32 *a, const VecFx32 *b, VecFx32 *out);
VecFx32 *VEC_Scale(const VecFx32 *a, fx32 s, VecFx32 *out);
VecFx32 *VEC_MultAdd(fx32 t, const VecFx32 *a, const VecFx32 *b, VecFx32 *out);
VecFx32 *VEC_Normalize(const VecFx32 *src, VecFx32 *dst);
fx32 VEC_DotProduct(const VecFx32 *a, const VecFx32 *b);
fx32 VEC_Mag(const VecFx32 *a);

// Rotation helpers from Nitro's matrix library.
void MTX_RotX33(MtxFx33 *dst, fx32 sin, fx32 cos);
void MTX_RotY33(MtxFx33 *dst, fx32 sin, fx32 cos);
void MTX_RotZ33(MtxFx33 *dst, fx32 sin, fx32 cos);
void MTX_Concat33(const MtxFx33 *a, const MtxFx33 *b, MtxFx33 *out);

#ifdef __cplusplus
}
#endif

#endif  // HGPORT_SHIM_NITRO_FX_H
