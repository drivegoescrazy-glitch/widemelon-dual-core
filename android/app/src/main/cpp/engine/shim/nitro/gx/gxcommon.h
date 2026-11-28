#ifndef HGPORT_SHIM_NITRO_GXCOMMON_H
#define HGPORT_SHIM_NITRO_GXCOMMON_H

// The handful of GX definitions the ported modules reference. The actual GX
// pipeline is replaced by the port's GLES renderer.
#include "nitro/types.h"

#define GX_RGB(r, g, b) ((u16)(((r) & 0x1F) | (((g) & 0x1F) << 5) | (((b) & 0x1F) << 10)))

typedef enum GXBufferMode {
    GX_BUFFERMODE_Z = 0,
    GX_BUFFERMODE_W = 1,
} GXBufferMode;

#endif  // HGPORT_SHIM_NITRO_GXCOMMON_H
