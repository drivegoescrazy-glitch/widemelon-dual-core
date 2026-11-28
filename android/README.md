# SoulSilver Thor — native Android shell

Native Android front-end for the `pokeheartgold` decompilation, targeting the
AYN Thor's two displays (Snapdragon 8 Gen 2 / Adreno 740).

**Status.** The platform layer is complete, builds into an arm64 APK, and its
math/data paths are covered by 144 host tests. The game engine itself is *not*
linked in this build: running the game still requires the NitroSDK replacement
described in [`../docs/INTEGRATION.md`](../docs/INTEGRATION.md). Until then the
app verifies and installs a ROM, drives both panels, and renders the
bring-up scene through the real widescreen camera, layout solver and
compositor. The status overlay states this explicitly.

---

## Requirements

* JDK 17
* Android SDK: platform 34, build-tools 34.0.0, cmake 3.22.1, NDK 26.1.10909125
* Gradle 8.7 (wrapper included)

## Build

```bash
cd android
echo "sdk.dir=/path/to/Android/Sdk" > local.properties
./gradlew assembleDebug
# app/build/outputs/apk/debug/app-debug.apk
```

The native layer is built by CMake into `libhgport.so` for `arm64-v8a` only.

## Install

```bash
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

## First launch and ROM verification

The app ships no game data. On first launch it asks for your own, legally
obtained Pokémon SoulSilver (or HeartGold) ROM:

1. The file is copied into app-private storage.
2. Its Nitro header is parsed (title, game code, ARM9/ARM7, FNT/FAT/overlay
   bounds) and rejected if truncated or malformed.
3. The game code and header title must be `IPGE`/`POKEMON SS` or
   `IPKE`/`POKEMON HG`.
4. The whole file is hashed (SHA-256 for the installation record, SHA-1 against
   the dump the decompilation itself pins — see `soulsilver.us/rom.sha1`).
5. The Nitro filesystem is extracted and every NARC is unpacked into private
   storage; each asset is recorded with its size and SHA-256 in
   `install-manifest.txt`.
6. Later launches validate the manifest without the ROM.

`Settings → Repair assets` deletes the install and asks for the ROM again;
save data is untouched.

**What a hash proves.** A matching hash identifies a known release dump. It
cannot prove that you own the cartridge, and the app does not claim it does.
The ROM is never uploaded and the app requests no network permission.
SHA-256 pins are supported in `hgport::kReleases` (`src/main/cpp/src/rom.cpp`);
the shipped entries pin the authoritative SHA-1 from the decompilation and
record SHA-256 at install time.

## Display modes

* **Expanded** (default): one logical canvas as wide as both panels. The camera
  keeps its vertical field of view and widens horizontally, so real additional
  scenery is rendered at correct proportions — nothing is stretched or cropped.
  The lower panel shows the corresponding slice of the same scene; adapted UI
  is anchored to the canvas edges.
* **Classic DS**: the original arrangement, 4:3 top screen and 4:3 touch panel,
  integer-scaled and letterboxed as needed.

* **Bottom screen fullscreen** (Settings, off by default): the lower panel is
  filled by its own view, rendered at the panel's aspect ratio. The camera
  keeps the DS 4:3 extent — opening vertically on a panel narrower than 4:3,
  widening horizontally on a wider one — so the whole bottom screen stays
  visible and additional scenery fills the rest. The panel-sized target is
  copied 1:1, so nothing is stretched, cropped or resampled. The top screen
  keeps its native proportions.

Switch with the on-screen **Mode** button or in Settings. The hinge gap
(millimetres) and "dead band for the hinge" option compensate for the physical
space between the panels. Whole-number scaling keeps pixel art crisp.

## On-device diagnostics

`Settings → Diagnostics` reports SHA-256/SHA-1 self-check, presentation aspect,
camera horizontal FOV, panel scale, renderer state, engine-link state and the
install state. The status overlay shows mode, canvas aspect, panel sizes,
frame rate and culling counts.

## Tests

Host tests (no SDK needed):

```bash
cd android
g++ -std=c++17 -Iapp/src/main/cpp/include -Iapp/src/main/cpp/src \
    -o /tmp/hgport_tests tests/tests.cpp \
    app/src/main/cpp/src/{hash,rom,layout,widescreen,timing,input,game_core}.cpp
/tmp/hgport_tests
```

or with CMake: `cmake -S tests -B /tmp/hgport-tests && ctest --test-dir /tmp/hgport-tests`.

Coverage: SHA vectors, FNT and NARC parsing, header rejection paths, layout
anchoring (both modes), widescreen aspect/frustum invariants, dual-slice
geometry, touch mapping, frame pacer behaviour at 120 Hz, install manifest
validation and corruption detection.

## Layout override format

`hgport::LayoutEngine` accepts one rule per line:

```
# id        target    ref       ax   ay   px   py   ox  oy   w    h   scale stretch z
dialog_box  span      combined  0.0  1.0  0.0  1.0   0  -12  256  64  1.0   0       90
```

`target` ∈ `primary|secondary|span`, `ref` ∈ `screen|combined`, anchor/pivot are
0..1, offsets and sizes are DS pixels, `stretch` fills the reference width.
Defaults for both modes live in `src/main/cpp/src/layout.cpp`.

## Source map

| Path | Role |
| --- | --- |
| `src/main/java/com/pokeheartgold/thor/MainActivity.kt` | primary surface, render loop, input, ROM onboarding |
| `.../DualDisplayController.kt` | DisplayManager discovery + `Presentation` per panel |
| `.../RomInstaller.kt` | SAF import, install/validate/repair, save dir |
| `.../SettingsActivity.kt`, `SettingsStore.kt` | modes, hinge gap, UI scale, repair, diagnostics |
| `.../NativePort.kt` | JNI surface |
| `src/main/cpp/src/rom.cpp` | ROM header, FNT/FAT/NARC, hashes, install manifest |
| `src/main/cpp/src/widescreen.cpp` | projection, frustum, dual layout, touch mapping |
| `src/main/cpp/src/layout.cpp` | anchor solver + HG/SS tables |
| `src/main/cpp/src/timing.cpp` | 59.8261 Hz fixed-step pacer |
| `src/main/cpp/src/renderer.cpp` | EGL/GLES3, scene target, slice compositor |
| `src/main/cpp/src/jni.cpp` | session and JNI entry points |
| `tests/` | host test suite |

## If the screen is black

The app is a platform preview: with no engine linked there is no gameplay, only
the self-test scene (colour bars, gold border, lit grid, anchored UI boxes).
A black panel means nothing was presented, and the status block in the top-left
says why:

* `renderer: N frames (config)` — presentation is working.
* `renderer: NO FRAMES` with an EGL message — the panel surface or context
  failed; the message is the `eglGetError` value.
* cyan fill — the scene framebuffer could not be allocated.
* magenta fill — the scene rendered but the panel blit failed.

Collect the log with:

```bash
adb logcat -s hgport:V hgport/gl:V hgport/display:V
```

and check `Settings → Diagnostics`, which reports the EGL configuration, the
number of presented frames and any renderer error. Rendering now starts as soon
as a surface exists, even before a ROM is installed, so the scene and these
diagnostics are available on a fresh install.

## Known limitations

* The game is not playable yet. The port has started: the decompiled camera and
  fixed-point/vector modules compile unmodified for arm64 and self-test inside
  the app (`Settings → Diagnostics`), but the GX 2D/3D replacement, OS tasks,
  audio and boot flow are still missing. See
  [`docs/ENGINE_PORT_PLAN.md`](../docs/ENGINE_PORT_PLAN.md).
* An in-app notice explains the state on first launch.
* No audio path yet (the engine owns the ARM7 sound replacement).
* Not run on Thor hardware in this environment; multi-panel behaviour is
  implemented against the public `DisplayManager`/`Presentation` APIs and
  verified by build and code review, not by observation.
* Save files are allocated (`files/saves`) but no engine writes them yet.
