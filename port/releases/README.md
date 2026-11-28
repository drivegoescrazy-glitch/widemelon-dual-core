# Preview artifacts

`SoulSilverThor-v0.1.3-arm64.apk` is the debug build of the Android port
(`android/`), arm64-v8a, minSdk 29, targetSdk 34.

* SHA-256: `8b750548f9b1b6dd4bc143549c284807cac75de5c2c852168d0ef9e682a434e2`
* 3,585,230 bytes.
* Built from the v0.1.3 tree with Gradle 8.7 / AGP 8.4 / NDK 26.1.10909125.
* Debug-signed; install with `adb install -r`.

## What this build is

The native port has started. The decompiled `src/camera.c` and
`src/fx_util.c` are compiled **unmodified** for arm64 against the port's
NitroSDK replacement (`android/app/src/main/cpp/engine/`), and the app runs
their self-test on every status refresh — visible in
`Settings → Diagnostics` as *ported game modules* with the classic and
expanded aspects the real camera produced.

**The game is not playable yet.** The GX 2D/3D graphics replacement, the OS
task/FS layer, audio and the boot flow do not exist, so the screen still shows
the render-pipeline self-test: colour bars, a gold border, a lit grid and the
adapted UI anchor boxes. See
[`docs/ENGINE_PORT_PLAN.md`](../../docs/ENGINE_PORT_PLAN.md) for the phases and
their cost.

## What the screen should show

* colour bars across the top and a thin gold border around the canvas,
* a lit 3D grid scene (widened in Expanded mode, 4:3 in Classic DS mode),
* translucent anchored UI rectangles for the HG/SS interface elements,
* a status block in the top-left: mode, canvas aspect, panel sizes, frame rate,
  culling counts, `renderer: N frames (EGL config)`, and the engine state.

If the panels are black, the status line reports `renderer: NO FRAMES` together
with the EGL error, and `adb logcat -s hgport:V hgport/gl:V hgport/display:V`
shows the failing step. Deliberate fallbacks exist so a failure is visible:
cyan means the scene framebuffer could not be allocated, magenta means the
panel blit failed.

## History

* `v0.1.3` — the bottom screen can fill its panel. A new Settings option,
  *Stretch the bottom screen to fill its panel (fullscreen)*, gives the DS
  bottom screen the whole lower panel (up to its top edge) instead of fitting
  4:3 with bars, in both Expanded and Classic DS modes; touch mapping follows
  the new rectangle. Off by default, and the top screen keeps its native
  proportions. `v0.1.2` remains available at its own commit.
* `v0.1.2` — first ported game code: camera and fixed-point/vector modules
  compiled for arm64, with the widescreen substitution moved into the SDK shim
  so game source stays untouched; engine self-test surfaced in diagnostics.
* `v0.1.1` — EGL configuration fallback chain (alpha-less configs first),
  opaque panel surfaces, per-step EGL/GL logging, visible presentation proof,
  rendering starts before a ROM is installed, in-app status explanation.
* `v0.1.0` — initial platform layer and ROM bootstrap.

Binaries are committed here because the release-asset upload API is not
reachable from the build environment; rebuild with
`cd android && ./gradlew assembleDebug` if you prefer a local artifact.
