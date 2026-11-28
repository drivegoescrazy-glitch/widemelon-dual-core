#ifndef HGPORT_SHIM_NITRO_TYPES_H
#define HGPORT_SHIM_NITRO_TYPES_H

// Minimal NitroSDK type set for building decompiled game modules on Android.
// Only what the ported modules actually use is declared; the full SDK remains
// NDS-specific and is replaced by this layer.
#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

typedef volatile u8 vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef volatile s8 vs8;
typedef volatile s16 vs16;
typedef volatile s32 vs32;

// Fixed point: 19.12 (same as Nitro's fx32/fx16).
typedef s32 fx32;
typedef s16 fx16;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef BOOL
typedef int BOOL;
#endif

#ifndef NULL
#define NULL ((void *)0)
#endif

typedef enum { OS_ARENA_MAIN = 0, OS_ARENA_MAINEX = 1 } OSArenaId;

#endif  // HGPORT_SHIM_NITRO_TYPES_H
