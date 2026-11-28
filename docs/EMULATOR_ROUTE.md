# Playing SoulSilver in true widescreen on the AYN Thor

**This is the route to play now.** The native port in this repository
([`ENGINE_PORT_PLAN.md`](ENGINE_PORT_PLAN.md)) is the only route to a true
native build, and it is months from playable. For actually playing today, use
an emulator that already expands the DS 3D viewport.

## Why not write an emulator here

A Nintendo DS emulator is two ARM CPUs (ARM946E-S and ARM7TDMI, interpreter and
JIT), a dual 2D engine with VRAM banking and priority/blending rules, the GX 3D
rasteriser with its fixed-function quirks, ARM7 sound, DMA, timers, cartridge
protocols and flash saves. melonDS is ~15 years of work by many people. Writing
a new one would be slower and worse than using it, and "true widescreen" is the
hard part: it is not stretching the output, it is rendering a wider 3D viewport
than the hardware's 256x192 while leaving 2D layers at native proportions.

## Recommended: WideMelon (Android)

WideMelon is a GPLv3 fork of melonDS / WatermelonDS that does exactly this: it
widens the DS 3D view instead of stretching it, keeps menus, sprites, HUD and
the touchscreen unstretched, and places the bottom screen on a handheld's
second display — the AYN Thor is called out by name in its documentation.

* Release: **v1.1.0** (published 2026-10-26)
* Download: <https://github.com/pruefsumme/widemelon-android/releases/download/v1.1.0/widemelon-v1.1.0.apk>
* Size: 27,768,404 bytes
* SHA-256: `706c898173dd4384b05e7f041b0aa2564b051d34cf41163cbda2ce72af894c06`
* Source: <https://github.com/pruefsumme/widemelon-android> (GPLv3)

### Setup on the Thor

1. Install the APK (`adb install -r widemelon-v1.1.0.apk`).
2. Point it at your own SoulSilver ROM (`.nds`) and let it scan the folder once,
   so saves go to `Android/data/io.github.pruefsumme.widemelon/files/saves`.
3. Leave **Renderer = OpenGL**. Widescreen only works on the OpenGL path;
   Vulkan and the software paths fall back to 4:3 or a stretched image.
4. Widescreen is on by default. Options live in **Settings > WideMelon** and, in
   game, under **Widescreen & Screens**. Width **Auto** matches the panel; 16:9
   and custom widths are also available.
5. The bottom screen goes to the Thor's second display on its own. A controller
   button can be mapped to *Toggle Bottom Screen* if you want it on the main
   panel.
6. In Pokémon maps, enable **Settings > Video > Conservative coverage fix** if
   you see thin black lines at the edges of the widened view.

### Honest caveats

* Scenes with no 3D (some menus, the title screen) stay 4:3 — there is no 3D
  viewport to widen, so the emulator keeps native proportions rather than
  stretching.
* DS games were authored for 4:3. Some objects pop in at the new edges, and a
  few games flicker in widescreen. Flicker is a photosensitivity risk.
* This plays the ROM through emulation, not the decompilation. Save files are
  ordinary `.sav` files and portable between emulators.

## Fallback: stock melonDS + a widescreen cheat

Stock melonDS can widen the field of view for supported games via an Action
Replay code, but it still renders into 256x192 and then stretches, so the result
is a wider world with a softer, horizontally stretched image. For SoulSilver
(US) the community code is:

```
52022F80 00001555
02022F80 00001C72
D2000000 00000000
```

`0x1555` is 4:3 in 19.12 fixed point (1.3333 * 4096); `0x1C72` is 16:9. This is
the same constant the decompilation writes in `Camera_InitInternal`
(`src/camera.c`), which is why the code works: it changes the game's own
projection aspect. WideMelon is still the better experience because it also
widens the rendered viewport.

## What this means for this repository

* To play now: WideMelon, as above.
* To own the widescreen rendering: the native port continues in
  `android/app/src/main/cpp/engine/`, where the decompiled camera already runs
  and the panel aspect is applied inside the NitroSDK shim.

No game data is included here, and WideMelon ships no ROMs either — use a
cartridge dump you are entitled to use.

## Bottom screen: what "widescreen" can and cannot mean

WideMelon widens the **3D render target**, and on DS hardware 3D is drawn by
engine A. In SoulSilver the bottom screen is 2D — the map, menus, bag and the
battle command strip — so there is no 3D viewport on it to expand. Nothing in
the emulator can reveal extra world there, because the game never draws any:
2D backgrounds are 256 px wide tile maps that wrap, so pixels past column 255
are repeated tiles, not new content.

So the bottom screen has two honest options on the Thor's lower panel:

1. **Native proportions (default).** 4:3 in the middle of the panel, with bars
   at the sides. Geometry and text are correct; this is what a real DS looks
   like.
2. **Fill the panel.** In game, open **Widescreen & Screens**, or the layout
   editor, and give the bottom screen a 16:9 slot stretched across the panel
   width. This is a horizontal stretch: the map and text get wider, circles
   become ovals. Fine for a map, noticeable on text-heavy menus.

Combining 2 with the widened top screen gives both panels full, at the cost of
some 2D distortion below. Keeping the bottom native and the top wide is the
combination WideMelon is designed around.

The native port goes further than option 2 and skips the 2D distortion. In
**Settings → Fill the bottom panel with the bottom screen's own fullscreen
view**, the lower panel renders the bottom screen as its own view at the
panel's aspect ratio: the camera keeps the DS 4:3 extent (opening vertically on
a panel narrower than 4:3, widening on a wider one), so the whole bottom screen
stays visible and additional scenery fills the rest. The panel-sized target is
copied 1:1, so the image is neither stretched, cropped nor resampled. Off by
default.
