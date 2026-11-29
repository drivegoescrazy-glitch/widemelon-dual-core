# Widescreen emulator (unofficial mirror) and the 60fps build

This folder holds two APKs:

| File | What it is |
| --- | --- |
| `widemelon-v1.1.0.apk` | Verbatim upstream release, byte-identical |
| `widemelon-v1.1.1-60fps.apk` | Our build: v1.1.0 source plus smooth 60 fps 3D, see [`60fps/README.md`](60fps/README.md) |

The 60fps build is signed with a different key, so the official app must be
uninstalled before installing it. Saves survive the uninstall.

## SNES support — the fork, started

[`fork/`](fork) is the beginning of the fork that adds a **second emulation
core** so the same app also plays Super Nintendo games: bsnes-hd behind a small
libretro host, with its real widescreen modes, plus the layout-pack loader that
fills the bottom display. The DS path is untouched.

It is a patch against upstream v1.1.0, not an APK. It applies cleanly and its
pack data validates, but it has **not been compiled or run** here, because this
workspace has no JDK/Android SDK/NDK. Details, build steps and what is still
missing: [`fork/README.md`](fork/README.md).

The Super Mario World pack in [`layout-packs/`](layout-packs) is ready for it,
including bottom-screen values read from work RAM.


`widemelon-v1.1.0.apk` is a **verbatim, unmodified copy** of the WideMelon
Android v1.1.0 release, mirrored here so it can be downloaded from this
repository. It is not our build and we are not its authors.
`widemelon-v1.1.1-60fps.apk` is our build from the same source plus the 60 fps
renderer change; see [`60fps/README.md`](60fps/README.md) for what it does, its
limits and its verification status.

* Upstream: <https://github.com/pruefsumme/widemelon-android>
* Upstream release: <https://github.com/pruefsumme/widemelon-android/releases/tag/v1.1.0>
* Corresponding source for this exact version:
  <https://github.com/pruefsumme/widemelon-android/tree/v1.1.0>
  (emulator core changes: <https://github.com/pruefsumme/melonDS-android-lib>, branch `widemelon`)
* License: **GNU GPL v3.0** — see <https://github.com/pruefsumme/widemelon-android/blob/main/LICENSE>
* SHA-256: `706c898173dd4384b05e7f041b0aa2564b051d34cf41163cbda2ce72af894c06`
* Size: 27,768,404 bytes
* Package: `io.github.pruefsumme.widemelon`

The checksum above matches the digest GitHub publishes for the upstream asset,
so this copy is byte-identical.

## What it is

WideMelon is a fork of melonDS / WatermelonDS that renders the Nintendo DS 3D
view **wider than 256x192** instead of stretching a 4:3 image, while keeping
menus, sprites, HUD and the touchscreen at native proportions. On a dual-screen
handheld such as the AYN Thor it puts the bottom screen on the second display by
itself. It needs no widescreen cheat codes.

## Install and set up (AYN Thor)

```bash
adb install -r widemelon-v1.1.0.apk
```

1. Point it at your own SoulSilver `.nds`, and let it scan the folder once so
   saves land in `Android/data/io.github.pruefsumme.widemelon/files/saves`.
2. Keep **Renderer = OpenGL**; widescreen only works on that path.
3. Widescreen is on by default. Options are under **Settings > WideMelon** and,
   in game, **Widescreen & Screens**. Width **Auto** matches the panel.
4. Map a controller button to *Toggle Bottom Screen* if you want it on the main
   display.
5. Thin black lines at map edges: enable **Settings > Video > Conservative
   coverage fix**.

## Caveats

* 2D-only scenes (title, some menus) stay 4:3 — there is no 3D viewport to widen.
* Some objects pop in at the new edges; a few games flicker. Flicker is a
  photosensitivity risk.
* This is emulation of your ROM, not the decompilation in this repository, and
  no game data is included.

Please prefer the upstream release for updates; this mirror is a convenience and
carries no support. If the upstream project asks for its removal, delete this
directory and the release.

## Bottom screen width

Only the 3D view is widened, and DS 3D is engine A — the screen SoulSilver draws
its world on. The bottom screen is 2D (map, menus, battle commands), so there is
no 3D viewport to expand there and no extra content to reveal; its backgrounds
are 256 px tile maps that wrap.

* **Default:** native 4:3 on the second display, bars at the sides, correct
  proportions.
* **Fill the lower panel:** in game open **Widescreen & Screens** (or the layout
  editor), set the bottom screen to a 16:9 slot and drag it to the panel edges.
  That stretches 2D horizontally — acceptable for the map, visible on text.

This is a display-layout setting, not a build difference: the mirrored APK
already has it, so no new binary is needed.
