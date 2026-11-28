# Preview artifacts

`SoulSilverThor-v0.1.1-arm64.apk` is the debug build of the Android platform
layer (`android/`), arm64-v8a, minSdk 29, targetSdk 34.

* SHA-256: `c4cf40c431f7645d5725a71f6f91ec1f47f71a6b1e011e6484efb6cad7234504`
* Built from the v0.1.1 tree with Gradle 8.7 / AGP 8.4 / NDK 26.1.10909125.
* Debug-signed; install with `adb install -r`.

This is a **platform preview**. It verifies and installs your own ROM, drives
both Thor panels and renders through the real widescreen camera, UI layout and
compositor paths, but the game engine is not linked yet — there is no gameplay,
only the render-pipeline self-test described below. See
[`docs/INTEGRATION.md`](../../docs/INTEGRATION.md) for what remains.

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

* `v0.1.1` — EGL configuration fallback chain (alpha-less configs first),
  opaque panel surfaces, per-step EGL/GL logging, visible presentation proof,
  rendering starts before a ROM is installed, in-app explanation that this is a
  platform build, Settings reachable from onboarding, diagnostics report frame
  and EGL state.
* `v0.1.0` — initial platform layer and ROM bootstrap.

Binaries are committed here because the release-asset upload API is not
reachable from the build environment; rebuild with
`cd android && ./gradlew assembleDebug` if you prefer a local artifact.
