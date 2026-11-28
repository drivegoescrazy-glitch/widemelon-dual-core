#ifndef HGPORT_SHIM_NNSYS_H
#define HGPORT_SHIM_NNSYS_H

// NitroSystem surface used by ported modules. G3D camera calls are captured by
// the port so the platform layer can apply the widened projection; the rest of
// NitroSystem (G2D/G3D resource handling) is still to be implemented.
#include "nitro.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum NNS_G2D_VRAM_TYPE {
    NNS_G2D_VRAM_TYPE_2DMAIN = 1,
    NNS_G2D_VRAM_TYPE_2DSUB = 2,
    NNS_G2D_VRAM_TYPE_3DMAIN = 4,
} NNS_G2D_VRAM_TYPE;

typedef struct NNSFndAllocator {
    void *heap;
    void *allocFunc;
    void *freeFunc;
} NNSFndAllocator;

typedef struct NNSG3dResTex NNSG3dResTex;
typedef struct NNSG3dResMdl NNSG3dResMdl;
typedef struct NNSG3dResFileHeader NNSG3dResFileHeader;
typedef struct NNSG3dRenderObj NNSG3dRenderObj;

void NNS_G3dGlbLookAt(const VecFx32 *camPos, const VecFx32 *camUp, const VecFx32 *target);
void NNS_G3dGlbPerspective(fx32 fovySin, fx32 fovyCos, fx32 aspect, fx32 near, fx32 far);
void NNS_G3dGlbOrtho(fx32 top, fx32 bottom, fx32 left, fx32 right, fx32 near, fx32 far);

#ifdef __cplusplus
}
#endif

#endif  // HGPORT_SHIM_NNSYS_H
