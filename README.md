# SoulSilver in true widescreen — WideMelon mirror

This repository hosts exactly one thing: a **byte-identical mirror of WideMelon
v1.1.0**, a widescreen Nintendo DS emulator for the AYN Thor. It plays your own
SoulSilver (or HeartGold) ROM with the top screen's 3D view rendered wider than
256x192 — real extra scenery, not a stretched 4:3 image — and puts the bottom
screen on the Thor's second display by itself. No widescreen cheat codes.

The native port of the pokeheartgold decompilation that used to live in this
repository (`android/`, its preview releases and its design docs) has been
removed. This repository is now only the emulator.

## Download

**[widemelon-v1.1.0.apk](port/emulator/widemelon-v1.1.0.apk)** — 27,768,404
bytes, arm64 + armv7, Android 8+

SHA-256: `706c898173dd4384b05e7f041b0aa2564b051d34cf41163cbda2ce72af894c06`

```bash
adb install -r widemelon-v1.1.0.apk
```

The same file is linked from the
[widescreen-emulator-v1.1.0](https://github.com/drivegoescrazy-glitch/pokeheartgold-soulsilver/releases/tag/widescreen-emulator-v1.1.0)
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

## This is a mirror, not our build

Byte-identical copy of **WideMelon v1.1.0** by pruefsumme, a fork of melonDS /
WatermelonDS, distributed under **GPL-3.0**. We are not its authors, offer no
support here, and include no game data.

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

* 2D-only scenes (title, some menus) stay 4:3 — there is no 3D viewport to widen.
* Some objects pop in at the new edges, and a few games flicker. Flicker is a
  photosensitivity risk.
* The bottom screen is 2D, so filling the lower panel there is a horizontal
  stretch of 256 px tile maps: fine for the map, visible on text-heavy menus.
* Use a cartridge dump you are entitled to use. A matching hash cannot prove
  ownership, and no game data is bundled or uploaded.

Pokémon and Pokémon character names are trademarks of Nintendo. Not affiliated
with or endorsed by Nintendo, Game Freak or Creatures Inc.
