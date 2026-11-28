# Native engine port plan

Status: **started, not playable.** This document is the engineering plan for
running the decompiled HeartGold/SoulSilver game natively on Android (arm64),
what exists today, and what each remaining phase costs.

## Why this is a port, not a build

The repository is a byte-matching decompilation of a Nintendo DS ROM. It builds
an NDS binary with `mwccarm` and the original NitroSDK/NitroSystem runtime,
which do not exist for arm64/Android. Two things block a native build:

1. **The SDK.** Graphics (`GX`, `NNS_G2D`, `NNS_G3D`), sound (ARM7 `SND`),
   card/FLASH, task scheduling and heap all come from NitroSDK. None of it can
   be linked on Android; it has to be reimplemented against EGL/GLES3, AAudio
   and Android storage.
2. **The ARM assembly.** ~280 `.s` files implement SDK/library routines and
   some game routines in ARMv5TE assembly. They cannot be assembled for arm64
   and are replaced by C in the shim (or, where they are game logic, rewritten
   in C).

The game's C sources themselves are portable once the shim exists, which is why
the port compiles them **unmodified**.

## Approach: shim at the SDK boundary

```
game modules (unmodified C)  ->  port shim (NitroSDK replacement)  ->  Android
    src/camera.c                    engine/shim/nitro*.h              EGL/GLES3
    src/fx_util.c                   engine/src/port_engine.cpp        AAudio
    src/*.c (as ported)             platform layer (hgport::*)        files
```

The port never edits game source. Where the NDS hardware differs from the
panel (aspect ratio, resolution, frame pacing, dual-screen layout), the shim
substitutes behaviour, for example turning the game's 4:3 perspective call into
the panel's aspect while leaving the vertical field of view untouched.

## What already works

| Area | State |
| --- | --- |
| Android shell, dual-display `Presentation` compositor | done |
| ROM bootstrap: header, `IPGE`/`IPKE` pins, SHA-256 + SHA-1, FNT/FAT/NARC extraction, manifest, repair | done |
| Layout solver (Expanded / Classic), integer scaling, hinge dead-band | done |
| Widescreen camera math (horizontal widening, culling) | done |
| Fixed 59.8261 Hz pacer, input mapping | done |
| EGL/GLES3 renderer, bring-up scene | done |
| **Ported game modules: `src/camera.c`, `src/fx_util.c`** | **done** (compiled for arm64, self-tested in-app) |
| Shim: fixed point, vectors, matrices, arena heap, G3D camera sink | done |
| Everything below | not started |

## Remaining phases

Estimates assume one experienced engine programmer full time. They are order of
magnitude, not promises; the 3D phase is the dominant risk.

### Phase 1 — SDK core (~3–5 weeks)

* `OS_*`: thread/IRQ model reduced to a single frame loop, `OS_GetTick`,
  alarms, `OS_VBlank`/`OS_HBlank` callbacks mapped to the pacer.
* `FS_*`: open/read/seek over the extracted Nitro filesystem, with the game's
  `FSFile` handles and overlays (`FS_LoadOverlay`) resolved to static tables.
* `CARD_*`/`FLASH` save backend against private app storage.
* `MI_*` heap arenas, `SND_*` stubs, RTC, touch/keypad registers.
* Task scheduler (`SysTask`) and GF heap on top of the arena.
* Expected result: the game's init sequence runs until it asks for graphics.

### Phase 2 — 2D pipeline (~6–10 weeks)

* `GX` VRAM banks, BG layers (text/affine/256-colour/16-colour, extended
  palettes, mosaic), OAM sprites with affine and priority, windows, blending,
  brightness, master/subscreen split.
* `NNS_G2D` cell/animation/VRAM-transfer layer used by menus, text and the
  bag/party screens, driven by the game's own resource files.
* Text/font path (`pm_string`, charcode) to verify rendering against known
  strings.
* Expected result: title screen and menus draw; field still missing.

### Phase 3 — 3D pipeline (~10–16 weeks)

* `NNS_G3D` resource loading: NSBMD/NSBTX, materials, palettes, texture formats
  including 4x4 block-compressed and 3-colour, toon table, edge marking, fog,
  polygon attributes (decal, translucent, shadow), skinning, matrix stack.
* `GX` command stream interpretation into GLES3 draw calls, depth ordering,
  polygon/vertex RAM.
* Field maps, player/NPC models, battle scenes.
* Expected result: the overworld renders with the widened camera.

### Phase 4 — audio (~4–6 weeks)

* ARM7 `SND`: SSEQ sequences, SBNK banks, SWAR wave archives, STRM streams,
  ADPCM decoding, channel mixing, AAudio output at the right latency.

### Phase 5 — boot and correctness (~4–6 weeks)

* Game init through to new-game/continue, save round-trip on real hardware,
  timing verification (no speed-up), Expanded/Classic switching at runtime,
  culling and UI verification on both panels.

## Realistic expectations

* A playable build is a **multi-month project** (roughly 6–9 months of focused
  work by one experienced engine programmer), not a patch to the current app.
* The fastest route to actually playing on a Thor today is an NDS emulator
  front-end (the ROM you already have), not this port.
* No part of the port is faked. `Settings → Diagnostics` reports exactly which
  game modules are linked and self-tested, so the state is always checkable.

## Next milestone

Wire Phase 1 (FS + OS + boot) and drive the game's init up to its first BG/OAM
frame, then start Phase 2 with the title screen. That yields the first visibly
game-driven frame.
