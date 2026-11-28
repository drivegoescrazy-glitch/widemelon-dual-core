# Integration: decompilation ⇄ Android platform layer

This document describes what was built, how it attaches to the game, and what
still has to be implemented inside the engine. It is deliberately explicit
about the last part.

---

## 1. Layers

```
┌──────────────────────────────────────────────────────────────┐
│ Kotlin shell  (android/app/src/main/java/...)                │
│ MainActivity · DualDisplayController · RomInstaller ·        │
│ SettingsActivity · SettingsStore                             │
├──────────────────────────────────────────────────────────────┤
│ JNI  (app/src/main/cpp/src/jni.cpp, 17 exports)              │
├──────────────────────────────────────────────────────────────┤
│ Native platform layer  (libhgport.so, C++17, no game logic)  │
│  rom.cpp        ROM header/FNT/FAT/NARC, hashes, install     │
│  layout.cpp     anchor-based UI solver + HG/SS tables        │
│  widescreen.cpp camera, frustum, dual layout, touch mapping  │
│  timing.cpp     59.8261 Hz fixed-step pacer                  │
│  input.cpp      DS buttons + touch → DS coordinates          │
│  renderer.cpp   EGL context, 2 surfaces, scene FBO, compositor│
│  game_core.cpp  engine boundary (weak factory)               │
├──────────────────────────────────────────────────────────────┤
│ Game engine  (GameCore) — the decompilation built for arm64  │
│ against a NitroSDK replacement. Not linked in this build.     │
└──────────────────────────────────────────────────────────────┘
```

The platform layer never reads game state and the engine never sees physical
displays: the engine receives a `CameraLens` and a `DualLayout`, and everything
about panels, hinges, scaling and anchoring stays in the platform layer.

## 2. Implemented and verified in this change

| Area | Implementation | Verification |
| --- | --- | --- |
| ROM header parsing | `ParseNdsHeader` (all Nitro header fields, bounds, truncation/overlay validation) | host tests: valid, truncated, non-ROM, bad overlay |
| Release identification | `IPGE`/`IPKE`, header title, size, SHA-1 pins from the decompilation; optional SHA-256 pins | host tests exercise rejection path |
| Hashing | self-contained SHA-256 + SHA-1, streaming | FIPS vectors + streaming == one-shot |
| Nitro filesystem | FNT directory walk, FAT entries, path rebuild, unsafe-name rejection | synthetic FNT test |
| NARC archives | `NARC`/`BTAF`/`BTNF`/`GMIF`, named members, bounds checks | synthetic NARC test |
| Install | staged `install.tmp` → atomic rename, per-asset SHA-256 manifest, ROM copy, progress + cancel | manifest validate (quick + deep), corruption detection, reset |
| UI layout | anchor/pivot/offset/scale/stretch solver, per-mode HG/SS tables, override text format | solved rects for expanded and classic, UI scale, malformed input rejection |
| Widescreen camera | vertical FOV preserved, horizontal widened; perspective + ortho matrices; frustum + AABB culling; dual-slice layout with hinge band; touch mapping | aspect invariants, extra-scenery visibility, slice continuity, integer scale, touch round-trip |
| Frame pacing | fixed 59.8261 Hz accumulator, catch-up clamp, no speed-up | 120 Hz simulation over 10 s, stall handling, alpha range |
| Dual displays | `DisplayManager` discovery, `Presentation` per panel, hot-plug handling, independent EGL surfaces from one context, slice compositor with `GL_NEAREST` | APK build + code review; **not** run on a Thor |
| Android build | Gradle 8.7 + AGP 8.4 + NDK 26.1, arm64-v8a, minSdk 29 | `assembleDebug` succeeds, APK contains `lib/arm64-v8a/libhgport.so` (AArch64, 17 JNI exports) |

Host tests: 128 checks, all passing (`android/tests`, run with g++ or CTest).

## 3. What the engine must provide

The engine is the decompilation compiled for `arm64-v8a`. That requires a
NitroSDK-compatible layer. Concretely, these are the modules to write, in
dependency order, with the game files they unblock:

1. **Boot / memory / OS** — heap, task scheduler, VBlank/IRQ dispatcher,
   timers, DMA. Unblocks `src/system.c`, `src/sys_task.c`, `src/task.c`,
   `src/heap.c`, `src/timer3.c`, `src/igt.c`.
2. **Filesystem** — Nitro FS, NARC reader, overlay loading. The platform layer
   already extracted the tree to `assets/`; map `/data/...` paths onto it.
   Unblocks `src/filesystem.c`, `src/poke_overlay.c`, `src/overlay_manager.c`.
3. **GX 3D + NNS G3D** — command translation, NSBMD/NSBTX decoding, matrix
   stack, fog, toon shading, polygon attributes. Unblocks
   `src/gf_3d_render.c`, `src/gf_3d_vramman.c`, `src/gf_3d_loader.c`,
   `src/camera.c`, all battle/field 3D.
4. **GX 2D** — BG tilemap renderer, OAM sprite renderer with the 256×384
   sub-screen convention, VRAM bank mapping, palette handling, transfer queue.
   Unblocks `src/bg_window.c`, `src/sprite.c`, `src/sprite_system.c`,
   `src/vram_transfer_manager.c`, `src/gf_gfx_planes.c`, all UI.
5. **ARM7 sound** — SSEQ/SBNK/SWAR/STRM playback via AAudio. Unblocks
   `src/sound.c`, `src/sound_radio_sys.c`, `src/field_bgm.c`.
6. **CARD backup (FLASH)** — file-backed 4 Mbit device. Unblocks `src/save.c`
   and the `sav_*` family.
7. **Input / touch / RTC / mic** — key register, touch panel, clock. Unblocks
   `src/system.c`, `src/touchscreen.c`, `src/gf_rtc.c`.

Then replace `GameCore`'s factory: define
`hgport::hgport_linked_core()` (the weak default in `src/game_core.cpp` returns
nullptr) and put the engine target in
`android/app/src/main/cpp/engine/CMakeLists.txt`; the top-level CMake already
links `hgport_engine` when that file exists.

`GameCore` is the only seam:

```cpp
bool Initialize(const CorePaths&, std::string* error);
void AdvanceFrame(const DsInputState&);      // exactly one DS VBlank
void RenderFrame(const FrameInfo&);          // lens + layout + mode
void Shutdown();
std::string Describe();
```

`CorePaths` hands the engine the extracted assets, the private ROM copy, and a
save directory. `AdvanceFrame` is called once per pacer step — never at panel
refresh rate — so game speed cannot drift on a 120 Hz display.

## 4. Widescreen

### 4.1 Camera

`port/decomp/0001-widescreen-camera.patch` (verified to apply with
`git apply --check`) introduces `fx32 gHGPortCameraAspect`, defaulting to
`FX32_CONST(1.33333333)`, and uses it in `Camera_InitInternal`. Nothing else in
the game changes: `Camera_ApplyPerspectiveType` already forwards
`camera->perspective.aspect` to both `NNS_G3dGlbPerspective` and the
orthographic branch, so perspective and ortho scenes widen together.

The platform layer computes the aspect from the physical panels:

* Expanded: `(primary_w + hinge + secondary_w) / 192` DS pixels, with the hinge
  band optional (`gap_is_hole`), and with whole-number scaling optional.
* Classic: 4:3, untouched.

`CameraLens::HorizontalFov()` is
`2·atan(aspect·tan(fovy/2))`; the vertical extent is never modified, which is
the no-crop / no-stretch invariant the host tests assert.

The engine sets `gHGPortCameraAspect` from `FrameInfo::lens.aspect` before
`Camera_ApplyPerspectiveType` runs for the frame.

### 4.2 Culling

NNS G3D culls with the projection it was given, so widening the aspect removes
the old 4:3 clip. The port's `Frustum` (plane extraction from the view-projection
matrix, sphere and AABB tests) is provided both for the engine's own
visibility pass and as the reference the tests use to prove that scenery which
was outside the 4:3 frustum is inside the widened one.

### 4.3 Backgrounds and 2D scenes

Backgrounds are tilemaps with scroll registers; widening reveals additional
tiles of the *existing* map, so no map data changes. 2D-only scenes (menus,
summary screens) keep their 256×192 authoring canvas and are placed by the
layout engine, either centred or anchored to a panel edge.

## 5. UI adaptation

`hgport::LayoutEngine` solves each interface element from a rule:

```
<id> <primary|secondary|span> <screen|combined> <ax> <ay> <px> <py> <ox> <oy> <w> <h> <scale> <stretch> <z>
```

Defaults cover the required set: `dialog_box`, `battle_menu`, `hp_bar`,
`mon_info`, `trainer_info`, `party_screen`, `bag`, `pokedex`, `pokegear`,
`status_screen`, `save_menu`, `notifications`. In Expanded mode the dialogue
box and battle menu are anchored to the bottom of the combined canvas (so they
never cover the centre of the widened view), HP bars and trainer info stay on
their original panel edges, and full-screen menus are centred across the
combined canvas while keeping their original 256×192 geometry.

Overrides can be supplied from settings (`ui_layout.conf` semantics through
`nativeSetLayoutOverride`), and `ui_scale` is applied independently of each
node's own scale, so text and frames stay crisp and readable.

## 6. Timing and performance

* Logic runs at 59.8261 Hz; the renderer may present at panel rate.
* One scene framebuffer per frame (no redundant passes); two `glBlitFramebuffer`
  presentations with `GL_NEAREST`.
* Whole-number scaling keeps pixel art crisp and avoids shimmering.
* Culling is CPU-side and bounded; the bring-up scene reports visible/total
  counts so the culling path can be observed on device.
* Snapdragon 8 Gen 2 / Adreno 740 target: GLES 3.0 baseline, RGBA8 scene
  target, no MRT, no compute, no per-frame allocations in steady state (the
  bring-up scene builds its geometry each frame; the engine path will use
  static buffers).

## 7. Legal and safety

* No game data ships in the APK. The ROM is selected by the user, hashed, and
  extracted into app-private storage only.
* The hash pins prove "this is a known-good dump of this release". They cannot
  prove cartridge ownership; the UI says so, and the code never claims it.
* Nothing is uploaded, and no network permission is requested.

## 8. Remaining work (honest list)

1. NitroSDK replacement (boot, GX 3D, GX 2D, sound, CARD) — the large piece;
   without it the app runs the platform layer's bring-up renderer only.
2. Engine build for arm64 with the decompilation sources, decision on the 280
   assembly files (reimplement in C for ARM64, or keep ARM-only code paths
   unreachable).
3. Audio sequencer and .sdat decoders.
4. Save-file round-trip tests against real saves.
5. On-device verification on the Thor: both panels, gap calibration, 120 Hz
   pacing, controller mapping, thermals.
6. Screenshot comparison against the original game (not possible in this
   environment: no Thor, no emulator with a DS reference).
