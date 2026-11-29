# SoulSilver in true widescreen — WideMelon mirror

This repository hosts two things: a **byte-identical mirror of WideMelon
v1.1.0**, a widescreen Nintendo DS emulator for the AYN Thor, and our own
**v1.1.1-60fps build** of it. It plays your own SoulSilver (or HeartGold) ROM
with the top screen's 3D view rendered wider than 256x192 — real extra scenery,
not a stretched 4:3 image — and puts the bottom screen on the Thor's second
display by itself. No widescreen cheat codes.

The 60fps build adds **Smooth 60 fps 3D** for SoulSilver: the game's world still
advances 30 times a second at exactly the original speed, but the frames it
repeats are replaced with real in-between frames, so movement and animations are
shown 60 times a second. See [`port/emulator/60fps`](port/emulator/60fps).

## SNES support — started

The same app is getting a **second core** so it also plays Super Nintendo games,
with the same idea of real widescreen instead of a stretched 4:3 picture. That
work lives in [`port/emulator/fork`](port/emulator/fork): a patch against
upstream v1.1.0 that adds bsnes-hd (the SNES core whose PPU hack draws extra
columns), core selection, and a **layout-pack system** that fetches packs from
this repository or imports local ones to fill the bottom screen.

It is source only — **no SNES APK or release yet**. The patch applies cleanly and
the pack data validates, but nobody has compiled or run it; see
[`port/emulator/fork/README.md`](port/emulator/fork/README.md) for the exact
state and the build steps.

The native port of the pokeheartgold decompilation that used to live in this
repository (`android/`, its preview releases and its design docs) has been
removed. This repository is now only the emulator.

## Download

**[widemelon-v1.1.1-60fps.apk](port/emulator/widemelon-v1.1.1-60fps.apk)** — our
build, 27,722,260 bytes, arm64 + armv7 + x86_64, Android 8+, smooth 60 fps 3D on
by default

SHA-256: `9d1089710dea0aeb40574e279c31f6963e1722be9d525b0238256e71adf64b9f`

**[widemelon-v1.1.0.apk](port/emulator/widemelon-v1.1.0.apk)** — the unmodified
upstream release, 27,768,404 bytes, arm64 + armv7, Android 8+

SHA-256: `706c898173dd4384b05e7f041b0aa2564b051d34cf41163cbda2ce72af894c06`

```bash
adb install -r widemelon-v1.1.1-60fps.apk
```

The 60fps build is signed with a local key, so uninstall any installed official
WideMelon first — it cannot update over it. Saves are kept.

The same file is linked from the
[widescreen-emulator-v1.1.0](https://github.com/drivegoescrazy-glitch/widemelon-dual-core/releases/tag/widescreen-emulator-v1.1.0)
release page. Details and caveats: [`port/emulator/README.md`](port/emulator/README.md).

## Set up on the Thor

1. Point it at your own SoulSilver `.nds`, and let it scan the folder once so
   saves land in `Android/data/io.github.pruefsumme.widemelon/files/saves`.
2. Leave **Renderer = OpenGL**; widescreen only works on that path.
3. Widescreen is on by default. Options: **Settings > WideMelon**, and in game
   **Widescreen & Screens**. Width **Auto** matches the panel.
4. Map a controller button to *Toggle Bottom Screen* if you want it on the main
   display.
5. Thin black lines at map edges: **Settings > Video > Conservative coverage
   fix**.

## Upstream, and what we changed

`widemelon-v1.1.0.apk` is a byte-identical copy of **WideMelon v1.1.0** by
pruefsumme, a fork of melonDS / WatermelonDS, distributed under **GPL-3.0**.
`widemelon-v1.1.1-60fps.apk` is that same v1.1.0 source plus one renderer
feature, published here under the same licence; its source changes are the two
patches in [`port/emulator/60fps`](port/emulator/60fps). We are not WideMelon's
authors, offer no upstream support, and include no game data.

* Upstream: <https://github.com/pruefsumme/widemelon-android>
* Upstream release: <https://github.com/pruefsumme/widemelon-android/releases/tag/v1.1.0>
* Corresponding source for this exact version:
  <https://github.com/pruefsumme/widemelon-android/tree/v1.1.0>
  (emulator core changes: <https://github.com/pruefsumme/melonDS-android-lib>,
  branch `widemelon`)
* License text: <https://github.com/pruefsumme/widemelon-android/blob/main/LICENSE>

The checksum above matches the digest GitHub publishes for the upstream asset,
so this copy is unmodified. Prefer upstream for updates; if the upstream author
objects to this mirror, it will be removed.

## Caveats

* 60 fps smoothing covers the 3D view only: 2D layers (text, menus, the bottom
  screen) and the one extra frame of latency are documented in
  [`port/emulator/60fps`](port/emulator/60fps). It is built and signed, but has
  not been run on a Thor yet.
* 2D-only scenes (title, some menus) stay 4:3 — there is no 3D viewport to widen.
* Some objects pop in at the new edges, and a few games flicker. Flicker is a
  photosensitivity risk.
* The bottom screen is 2D, so filling the lower panel there is a horizontal
  stretch of 256 px tile maps: fine for the map, visible on text-heavy menus.
* Use a cartridge dump you are entitled to use. A matching hash cannot prove
  ownership, and no game data is bundled or uploaded.

Pokémon and Pokémon character names are trademarks of Nintendo. Not affiliated
with or endorsed by Nintendo, Game Freak or Creatures Inc.
