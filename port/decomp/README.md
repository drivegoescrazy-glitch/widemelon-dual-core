# Decompilation-side changes

The Android platform layer lives in `android/` and `docs/`. This directory
holds the (small) changes that belong in the game source itself.

## `0001-widescreen-camera.patch`

Widens the 3D projection horizontally without touching the vertical field of
view, camera position, distance or clip planes:

* adds `fx32 gHGPortCameraAspect` (default `FX32_CONST(1.33333333)`) to
  `src/camera.c` and declares it in `include/camera.h`;
* `Camera_InitInternal` uses it instead of the hardcoded 4:3 constant.

Because `Camera_ApplyPerspectiveType` already passes
`camera->perspective.aspect` to both `NNS_G3dGlbPerspective` and
`NNS_G3dGlbOrtho`, this one value covers perspective and orthographic scenes.
On DS hardware nothing sets the variable, so behaviour is unchanged.

```bash
git apply -p1 port/decomp/0001-widescreen-camera.patch
```

`git apply --check` passes against this checkout.

## Why it is not applied here

The repository is a byte-matching decompilation: `make check` compares the
rebuilt ROM against `*.us/rom.sha1` (`README.md`). Any code change deliberately
breaks that guarantee, and rebuilding it needs the CodeWarrior-compatible
`mwccarm` toolchain installed by `tools/devtools/get_metroskrew.sh`, which is
not available in this environment. Applying the patch unreviewed would leave the
tree in a state nobody could verify.

When the engine is ported, this patch is applied together with the NitroSDK
replacement, and the port sets `gHGPortCameraAspect` from
`FrameInfo::lens.aspect` before the frame's `Camera_ApplyPerspectiveType` call.
