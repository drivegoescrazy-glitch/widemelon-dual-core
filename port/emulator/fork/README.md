# SNES support — the fork, started

This directory starts the fork of WideMelon that plays **both** Nintendo DS and
Super Nintendo games, with real widescreen for both and with layout packs driving
the second display.

It is a patch against upstream WideMelon v1.1.0, not a mirrored build:

| File | Applies to | What it does |
| --- | --- | --- |
| [`0001-snes-core-and-layout-packs.patch`](0001-snes-core-and-layout-packs.patch) | [`pruefsumme/widemelon-android@v1.1.0`](https://github.com/pruefsumme/widemelon-android/tree/v1.1.0) | Adds a second emulation core (SNES), core selection, the layout-pack loader with repository/local import, and the SNES screen |

```bash
git clone --branch v1.1.0 https://github.com/pruefsumme/widemelon-android.git widemelon-snes
cd widemelon-snes
git submodule update --init --recursive        # upstream needs these; oboe is one of them
git apply /path/to/0001-snes-core-and-layout-packs.patch
```

The patch applies cleanly to a fresh clone of that tag (`git apply --check`, see
[Status](#status)).

## What changed

### DS stays exactly as it was

melonDS is untouched: same core library, same widescreen renderer, same settings,
same saves. Nothing in this patch edits `melonDS-android-lib` or the DS renderer.
`MelonEmulator`, `AndroidEmulatorManager` and the DS layout code are unchanged
apart from one new menu entry in `RomListActivity`.

### A second core, behind its own library

SNES games are not something melonDS can run — a DS core cannot decode 65816
code. The fork adds a second core instead of patching the first:

* `app/src/main/cpp/snes/` builds **`libsnescore.so`**, a small libretro host that
  bundles **bsnes-hd** (`DerKoun/bsnes-hd`, pinned commit) and drives it through
  the stable libretro API. bsnes-hd is the one SNES core with a PPU widescreen
  hack that draws real extra columns, including for non-Mode-7 games.
* bsnes-hd is fetched with CMake `FetchContent` at configure time, the same way
  the app already fetches libadrenotools. No third-party source is vendored here.
* The host implements the environment, video, audio, input and save-state calls
  the core makes, converts its frames to `ARGB_8888`, and exposes it all to
  Kotlin through `me.magnum.melonds.snes.SnesEmulator`.
* `NativeCoreLoader.loadSnes()` loads that library only when a SNES game starts,
  so a build or device problem in the SNES core cannot stop DS games from
  running. `-DSNES_CORE_ENABLED=0` builds the DS-only app without fetching
  bsnes-hd at all; the SNES entry then reports that the core is missing instead
  of crashing.

The SNES core is handed the same kind of widescreen control the DS renderer has,
through the core's own options:

| Layout pack | bsnes-hd option | Picture |
| --- | --- | --- |
| `native` | `bsnes_mode7_widescreen = none` | 256×224, 8:7 pixels |
| `wide-16-10` | `16:10` | 352×224 |
| `wide-16-9` | `16:9` | 400×224 |
| `wide-2-1` | `2:1` | 448×224 |
| `wide-21-9` | `21:9` | 528×224 |

Those widths are what the core actually produces at 224 lines with square
pixels, computed from `HdToolkit::determineWsExt`, and the pack's
`width = native.width + extraColumns` matches them.

### Layout packs are now consumed

`me.magnum.melonds.layoutpacks` implements what
[`../layout-packs/FORMAT.md`](../layout-packs/FORMAT.md) specifies:

* **Repository packs** — the app fetches
  `.../port/emulator/layout-packs/index.json`, then each pack, verifies `bytes`
  and `sha256`, and caches it. A pack that fails verification is dropped, never
  shown half-installed.
* **Local packs** — the user imports a `.json` pack or a `.zip` of packs from
  device storage. They are validated with the same parser and stored in app
  storage; a local pack wins over a repository pack with the same id.
* **Matching** — a pack is applied when its `match.headerTitle` equals the ROM's
  own SNES header title (LoROM/HiROM offsets are both tried) and its `regions`
  contains the ROM's region. No hash is required, so an unpatched and a
  wide-snes-patched copy of the same game match the same pack.
* **Widescreen modes** — the pack list in game offers its `widescreen.modes`;
  the chosen one is pushed into the core.
* **Bottom screen** — `screens.bottom` is drawn in a pane under the picture, with
  each `content` entry placed by its normalised rect and filled from the RAM
  address the pack names (`read`). A field the pack does not name, or one whose
  address cannot be read, is blank.

The Super Mario World pack in this repository was updated for the fork: its wide
modes are now `unlock.kind = "core"` (bsnes-hd widens the level, no ROM patch
needed) and its bottom fields read lives, coins, timer and power-up from work
RAM.

### Entry points

* **SNES games** — *rom list → ⋮ → "SNES games"*, or open a `.sfc`/`.smc`/`.swc`/`.fig`
  file from any file manager. Picking a ROM starts `SnesEmulatorActivity`.
* **Layout packs** — *⋮* in the SNES screen → "Layout packs"
  (`LayoutPacksActivity`): refresh from the repository, import a local pack, pick
  a pack, long-press a local pack to delete it.
* **In game** — *⋮* → widescreen mode, screen layout, reset, save/load state,
  layout packs, exit.

## Status

**It builds.** The patch applies cleanly to upstream v1.1.0 (`git apply --check`
passes), the layout pack validator passes on the updated pack, and the fork now
compiles to a signed 1.2.0 (45) APK, [`../widemelon-snes-v1.2.0.apk`](../widemelon-snes-v1.2.0.apk)
(SHA-256 `dc1acd63b6079d8272e85fd21cf1c47aa0833a4d695288f5eb2b47ff2cfc941e`), with
`libsnescore.so` for arm64-v8a, armeabi-v7a and x86_64.

It has still **never been installed or run on a device.** So, honestly:

| | State |
| --- | --- |
| DS path | Unchanged, expected to behave exactly like upstream v1.1.0 |
| SNES core | **Compiled** for all three ABIs; never run |
| Widescreen mapping | Written against the real bsnes-hd option names; **never rendered** |
| Pack loader | Runs through resource merge and R8; **never exercised** in the app (the pack *data* is validated by the Node validator) |
| APK / release | Built and signed; **untested** |

The build was done with JDK 21, Android SDK 36, NDK 28.0.13004108, CMake 3.22.1
and Rust with the three Android targets. Two things had to be fixed while
building and are part of the source, not local hacks:

* `strings_snes.xml` used a straight apostrophe in `snes_packs_automatic_detail`,
  which AAPT rejects after escaping it (`Invalid unicode escape sequence`); it is
  now a typographic `’`.
* If the checkout folder is itself called `app`, Gradle's type-safe accessors
  clash with `:app` (`getApp() is already defined`); rename the folder, or set
  `rootProject.name` in `settings.gradle.kts`.

To build it yourself, on a machine with that toolchain:

```bash
./gradlew :app:assembleGitHubProdDebug     # first check: does libsnescore.so build?
./gradlew :app:assembleGitHubProdRelease   # signed release, needs the MELONDS_* keystore vars
```

Then verify on the Thor, in this order: a DS game still boots and stays wide; a
SNES game boots and has sound; switching widescreen mode changes the picture
width (not the stretch); the bottom pane shows live lives/coins/timer; importing
a local pack works offline.

## Not done yet

These are deliberately out of this patch, and none of them is hidden in the code:

* **Second physical display.** The bottom screen is drawn in a pane inside the
  window. Routing it to the Thor's real second panel still has to go through the
  app's existing `SecondaryDisplaySelector` / `UILayoutProvider` plumbing, which
  is built for the DS two-screen layout.
* **On-screen touch controls for SNES.** Only physical controls and a keyboard
  are mapped today; the DS on-screen overlay is DS-shaped and is not reused.
* **RetroAchievements, cheats, rewind, shaders and per-ROM settings for SNES.**
  The DS features are untouched; SNES has save states and SRAM only.
* **SNES games in the ROM library.** SNES ROMs are opened, not scanned into the
  DS library database, whose schema and header parsing are DS-specific.
* **Pack mode/layout validation against the core at runtime.** The pack validator
  checks the values; the app falls back to native if a value is unknown.

## Licensing

The fork is GPL-3.0, like upstream WideMelon and melonDS. bsnes-hd is GPL-3.0 and
is fetched, not copied; its licence is in the fetched tree. No ROMs, ROM patches
or game data are included anywhere in this repository.
