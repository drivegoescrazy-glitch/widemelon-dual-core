# Pokémon SoulSilver — native Android port analysis

Scope: what the supplied repository is, how the game actually renders and runs,
every place the DS screen geometry is baked in, and exactly which systems a
native Android port has to replace. Everything below was read out of this
checkout; file references are to this repository.

---

## 1. What this repository is

`pokeheartgold` is a **matching decompilation** of Pokémon HeartGold and
SoulSilver for the Nintendo DS. It is not an engine and not a portable game
library: it is the game's own code, rebuilt into the original ROM.

| Fact | Value |
| --- | --- |
| C sources | 416 files under `src/` |
| Hand-written / disassembled ARM assembly | 280 `.s` files under `asm/`, `lib/` |
| Build system | Meson (`meson.build`, `Makefile` wrapper) |
| Compiler | MetroWerks-compatible `mwccarm` via `metroskrew` (`tools/devtools/get_metroskrew.sh`), flags `-proc arm946e`, `-O4,p`, C99 |
| SDK | NitroSDK `2.0/sp1p2` (subproject wraps), NitroSystem (NNS G2D/G3D), MSL C library, NitroDWC/WiFi |
| Output | `pokeheartgold.us.nds` / `pokesoulsilver.us.nds` |
| Supported releases | US English only (see `Makefile`: `GAME_LANGUAGE=ENGLISH`), SoulSilver serial `IPGE` (`soulsilver.us/rom.ini`), HeartGold `IPKE` (`heartgold.us/rom.ini`) |
| Target ROM SHA-1 | SoulSilver `f8dc38ea20c17541a43b58c5e6d18c1732c7e582`, HeartGold `4fcded0e2713dc03929845de631d0932ea2b5a37` (`*.us/rom.sha1`, `README.md`) |

Two consequences matter for a port:

1. **The code is ARM9 bare-metal.** There is no platform abstraction layer.
   Every subsystem talks to DS hardware registers and NitroSDK functions
   directly (`GX_*`, `GXS_*`, `G2_*`, `OS_*`, `CARD_*`, `SND_*`).
2. **It is byte-matching.** `make check` compares the rebuilt ROM against
   `*.us/rom.sha1`. Any edit that changes code generation breaks that check,
   which is why the integration change in `port/decomp/` is shipped as a patch
   and not applied to this tree.

The repository therefore contains the *game logic* needed by a port (maps,
scripts, battle engine, menus, save layout), but the *hardware layer* that a
port must supply does not exist here — it lives inside NitroSDK/NitroSystem,
which are ARM9 objects built by the same CodeWarrior-compatible toolchain.

---

## 2. Runtime architecture

```
ARM9 (main CPU)                          ARM7 (sound CPU)
├── game application layer (src/)        └── NitroSDK SND driver + ARM7 firmware
├── GF framework (gf_*.c)                    ▲
├── NNS G3D / G2D (NitroSystem)              │ FIFO / shared memory
├── NitroSDK (GX, G2, OS, FS, CARD, RTC)─────┘
└── hardware: 2 LCD engines, VRAM banks, DMA, timers, touch, keys
```

Game entry is `src/main.c`; the per-frame driver is the GF system task loop
(`src/system.c`, `src/sys_task.c`), fed by VBlank at 59.8261 Hz
(33.513982 MHz / 560190 cycles per frame). All animation, RNG ticks, sound
sequencing and script timing hang off that rate.

Application screens are state machines launched through
`src/launch_application.c` and `src/application/` (main menu, bag, Pokégear,
Pokédex, party, options, …). Battles live in `src/battle/`, the overworld in
`src/field/` plus `src/field_system.c`, `src/map_matrix.c`,
`src/map_object.c`.

---

## 3. Rendering

The DS has **two independent 2D/3D engines** and nine VRAM banks. The game
configures them in `src/gf_gfx_planes.c`:

* `GfGfx_SetBanks()` maps `GraphicsBanks` (see `include/gf_gfx_planes.h`) onto
  `GX_SetBankForBG`, `GX_SetBankForOBJ`, `GX_SetBankForTex`,
  `GX_SetBankForSubBG`, `GX_SetBankForSubOBJ`, the extended-palette banks and
  their sub-engine counterparts.
* `GfGfx_EngineATogglePlanes` / `EngineBTogglePlanes` drive
  `GX_SetVisiblePlane` / `GXS_SetVisiblePlane`; `GfGfx_BothDispOn()` enables
  both engines and `GfGfx_SwapDisplay()` flips which engine drives which LCD
  (`GX_SetDispSelect`).
* 3D is only available on engine A (main screen), which is why the 3D camera
  is a single object shared by all 3D scenes.

**3D pipeline.** `src/gf_3d_render.c` wraps NitroSystem G3D:
`GF3dRender_InitObjFromHeader`, `GF3dRender_BindModelSet`,
`GF3dRender_AllocAndLoadTexResources`, `GF3dRender_DrawModel`. Models are
NSBMD/NSBTX resource sets loaded from NARC archives; textures/palettes go
through `GF3dRender_LoadTexture` / `LoadPalette`. The GPU state toggles are all
`GX_*` register writes; there is no shader stage.

**2D backgrounds.** `src/bg_window.c` manages BG layers, tilemaps, scroll
registers (`GX_SetBGScrOffset`, BGxHOFS/VOFS), tile/palette uploads and the
VRAM transfer queue (`src/vram_transfer_manager.c`). Tile graphics come from
NCGR/NCLR/NSCR resources.

**Sprites (OAM).** `src/sprite.c` and `src/sprite_system.c` implement an
affine OAM sprite layer over NNS G2D (`NNSG2dRendererInstance`,
`NNSG2dImageProxy`, `NNSG2dImagePaletteProxy`). Notably, GF treats the two
screens as **one 256×384 sprite space**: a sprite created with
`NNS_G2D_VRAM_TYPE_2DSUB` gets `GX_LCD_SIZE_Y` (192) added to its Y
(`src/sprite_system.c:255`), and `Sprite_GetPositionXY` subtracts it again
(`:799`). The sub-surface origin is configured with
`G2dRenderer_SetSubSurfaceCoords` (e.g. `src/oaks_speech_obj.c:126`).
This existing "two screens as one tall canvas" convention is what the port's
layout engine builds on.

---

## 4. Camera — the single place that decides the field of view

`src/camera.h` / `src/camera.c` own all 3D projection:

* `Camera_InitInternal()` sets the **hardcoded 4:3 aspect**:
  `camera->perspective.aspect = FX32_CONST(1.33333333); // 4x3`
  (`src/camera.c:44`), `near = 150`, `far = 900`, and the vertical FOV from a
  16-bit Nitro angle index (`FX_SinIdx`/`FX_CosIdx`, 0x10000 = 360°).
* `Camera_ApplyPerspectiveType()` feeds it to
  `NNS_G3dGlbPerspective(fovySin, fovyCos, aspect, near, far)`
  (`src/camera.c:272`) or, for orthographic scenes, computes
  `y = tan(fov/2) * distance; x = y * aspect` and calls `NNS_G3dGlbOrtho`
  (`:277`) — so the ortho path *also* consumes the aspect.
* `Camera_SetPerspectiveAngle` / `Camera_AdjustPerspectiveAngle` change the
  vertical FOV and re-apply; `Camera_History_*` smooths the target over frames;
  `Camera_OffsetLookAtPosAndTarget` and the offset enables handle shake.

Because the aspect is a single value consumed in one function, widening the
horizontal field of view is a one-line change (see
`port/decomp/0001-widescreen-camera.patch`): the vertical FOV, camera position,
distance, near/far and every camera animation stay exactly as authored.

Scene-specific cameras call into this subsystem from
`src/field/legend_cutscene_camera.c`, `src/field_take_photo.c`,
`src/title_screen.c`, `src/intro_movie_scene_3.c`,
`src/choose_starter_app.c`, `src/application/bag/bag_app_main.c`, and the
battle code, so a widened aspect immediately applies to overworld, towns,
routes, caves, interiors, battles and cutscenes.

**Culling.** NitroSystem G3D culls against the projection it was given, so a
wider frustum also fixes the "scenery pops in at the old 4:3 edge" problem
without touching map geometry — provided the port keeps the frustum it builds
consistent with the widened aspect (the platform layer does; see
`include/hgport/widescreen.h`).

---

## 5. Interface / UI

The UI is 2D-tile based, drawn into windows and sprites:

* `include/render_window.h` defines the chrome: standard 3×3-tile frames, the
  6×3-tile dialogue frame, the **27×4-tile message area** (216×32 px at 8×8
  tiles), scroll cursors and signpost frames. `src/render_window.c` draws them.
* Dialogue text layout is `src/dialog_box.c` + `src/message_printer.c` +
  `src/render_text.c` (`DIALOG_BOX_X` and friends).
* Menus: `src/start_menu.c`, `src/party_menu.c`, `src/bag*.c`,
  `src/pokedex.c`, `src/application/pokegear/*`, `src/options_app.c`,
  `src/save*.c`, `src/trainer_card*`, `src/pokemon_storage_system.c`.
* Battle HUD: `src/battle/battle_hp_bar.c`, `battle_hp_bar_data.h`,
  `battle_command.c`, `battle_cursor.c`, `battle_input.c`.
* Touch hitboxes are **absolute DS pixels**: `union TouchscreenHitbox`
  (`include/touchscreen.h`) stores `top/bottom` 0…192 and `left/right` 0…256
  (right encoded as 0), plus circle hitboxes. Every menu hardcodes rectangles
  in that space, e.g. `src/application/main_menu/main_menu.c:188` uses
  `{ .top = 112, .bottom = 136, .left = 32, .right = GX_LCD_SIZE_X - 32 }`.
* The menu code also uses `GX_LCD_SIZE_Y` arithmetic to decide which screen a
  row belongs to (`main_menu.c:333`, `:1144`), and scrolls panels between the
  two screens by translating by exactly one screen height.

This is why the port adapts UI with **anchor rules** rather than by editing
hundreds of literals: every element keeps its DS-pixel size and is re-anchored
to the correct panel edge (`include/hgport/layout.h`,
`src/main/cpp/src/layout.cpp`).

---

## 6. Maps and the overworld

* `src/map_matrix.c` — loaded map matrix; `src/map_header.c`,
  `src/map_object.c`, `src/map_events.c`, `src/terrain_attributes.c` — tiles,
  collision and behaviour data.
* `src/fieldmap.c`, `src/field/fieldmap.c`, `src/field/field_control.c` —
  streaming and player control; `src/field/fog.c` for fog.
* `src/field_system.c` + `src/field/field_sprite_manager.c` +
  `src/follow_mon.c` — field actors, the following Pokémon, props
  (`map_prop_manager.c`), map-name banners, apricorn trees, headbutt, etc.
* Data lives in `files/fielddata`, `files/a`, `files/application`,
  `files/graphic` (165 MB of source assets, converted to NARC at build time
  by `files/meson.build` generators).

Map geometry is *not* changed by widening the camera: the world already
extends beyond the old 4:3 view, and the DS simply never displayed it.

## 7. Battles

`src/battle/battle_system.c`, `battle_controller*.c`, `battle_setup.c`,
`battle_command.c`, `battle_hp_bar.c`, `trainer_ai.c` and the overlay battle
code implement the full battle engine. Battles re-use the same camera and the
same 3D renderer, with their own backgrounds, platforms, models and move
animations (`src/billboard_gfx_sequence.c`, `src/fx_util.c`,
`src/poke_overlay.c`). HP bars and command menus are ordinary window/sprites,
so they move with the layout anchors.

## 8. Audio

`src/sound.c` owns `SND_WORK` (`NNSSndHandle` pool, heap, mic) built on
NitroSDK's ARM7 sound driver: sequences (SSEQ), banks (SBNK), wave archives
(SWAR) and streamed audio (STRM) packed into `.sdat` archives in the ROM.
Music/SFX cues are ids from `include/constants/sndseq.h`. Timing is locked to
frame ticks, so the port must keep the original frame rate (it does).

## 9. Input

`src/touchscreen.c` reads panel coordinates and tests hitboxes;
`src/system.c` exposes key state; `src/touch_hitbox_controller.c` and
`touchscreen_list_menu.c` provide reusable touch list widgets. Physical buttons
come from the ARM9 key register; the DS has A/B/X/Y/L/R/Start/Select plus the
lid. There is no analog input in the game logic.

## 10. Save data and RTC

`src/save.c` detects and talks to **4 Mbit FLASH backup memory**
(`CARD_IdentifyBackup(CARD_BACKUP_TYPE_FLASH_4MBITS[_EX])`), with the save
layout in `src/save_arrays.c`, `sav_*.c` and `include/save.h`. RTC-backed
events (day/night, Honey trees, Pal Park clock) use `src/gf_rtc.c` and
`src/field_system_rtc_weather.c`. A port must map this to files + real time,
and must not alter the save format if saves are to stay compatible.

## 11. Hardcoded DS dimensions — inventory

| Location | Constant / value | Meaning |
| --- | --- | --- |
| NitroSDK `GX_LCD_SIZE_X/Y` (subproject `NitroSDK.wrap`) | 256 / 192 | panel size, used throughout `src/` |
| `src/camera.c:44` | `FX32_CONST(1.33333333)` | projection aspect 4:3 |
| `src/camera.c:272,277` | `NNS_G3dGlbPerspective` / `NNS_G3dGlbOrtho` | the only projection emitters |
| `include/touchscreen.h` | `bottom` ≤192, `right` ≤256 | touch hitbox space |
| `src/sprite_system.c:255,401,769,799` | `GX_LCD_SIZE_Y` offsets | sub-screen sprite space (256×384) |
| `src/oaks_speech_obj.c:126` | `SetSubSurfaceCoords(0, 192)` | 2D sub-surface origin |
| `include/render_window.h` | 27×4 tiles message area | dialogue geometry |
| `src/application/main_menu/main_menu.c:188` | pixel rects | menu hitboxes |
| `src/gf_gfx_planes.c` | VRAM bank mapping | engine A/B VRAM split |
| `src/gf_gfx_planes.c` `GfGfx_SwapDisplay` | `GX_SetDispSelect` | which engine drives which LCD |

NitroSDK itself (not vendored in this repo) holds the register-level
definitions: `GX_LCD_SIZE_X/Y`, `HW_LCD_WIDTH/HEIGHT`, VRAM bank sizes, OAM
limits, the 256×192 tile/BG coordinate space, and the DISPCNT/DISPSTAT bits.

## 12. Systems that must be replaced for a native port

| System | Original | Port replacement | Difficulty |
| --- | --- | --- | --- |
| 3D rendering | NitroSDK GX fixed-function, NNS G3D | GLES 3.1 renderer: command-list translation, MDL0/SBC/NSBMD decoding, TEX0/PLTT0 upload, fog, toon table, polygon attributes | very high |
| 2D backgrounds | GX BG layers + VRAM | tilemap atlas renderer, VRAM bank emulation, scroll/affine registries | high |
| Sprites | GX OAM + NNS G2D | sprite batcher with the same 256×384 coordinate convention | high |
| Display/compositor | 2 engines → 2 LCDs | EGL surfaces per panel + slice compositor (implemented) | done |
| Camera/projection | fixed 4:3 GX matrix | widened aspect + frustum (implemented) | done |
| Timing | VBlank/IRQ | fixed-step pacer at 59.8261 Hz (implemented) | done |
| Sound | ARM7 SND driver + .sdat | decode SSEQ/SBNK/SWAR/STRM, AAudio mixer | high |
| Save | 4 Mbit FLASH | file-backed backup device with the same layout | medium |
| Filesystem | Nitro FS + NARC | extracted assets + NARC reader (implemented) | done |
| Input | keys + touch panel | gamepad keycodes + touch mapping (implemented) | done |
| RTC | DS RTC registers | device clock | low |
| Wireless/DWC, mic, IR | NitroDWC / ARM7 | out of scope for single-player | n/a |

The uncompromising item is the first row: the game's 3D content is NNS G3D
resource data consumed by NitroSDK's fixed-function pipeline. A native renderer
must decode those resources itself (or a NitroSDK-compatible GX translation
layer must be written). That is the core of the remaining engine work; it is
not something the Android shell can fake.

## 13. Conclusion

* The decompilation is a complete, buildable source tree for the **DS target**,
  with 416 C files and 280 assembly files, and a CodeWarrior-compatible
  toolchain requirement.
* The game's presentation geometry is centralised enough that true widescreen
  is realistic: one camera aspect value, one sprite-space offset convention,
  and a UI made of DS-pixel rectangles that can be re-anchored.
* A native Android build needs a NitroSDK/NitroSystem replacement (a "DS
  platform layer"): GX 3D/2D/OAM → GLES, ARM7 sound, FLASH saves, filesystem,
  input, timers. The Android shell, dual-display compositor, ROM bootstrap,
  layout engine, camera maths and frame pacer delivered here cover everything
  outside that hardware layer, and are the contract the engine plugs into.
