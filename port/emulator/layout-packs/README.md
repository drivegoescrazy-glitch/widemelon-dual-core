# Layout packs

Data-only packs that tell the app how a game is placed on a dual-screen handheld
and what goes on the bottom display. Format: [`FORMAT.md`](FORMAT.md).

| Path | What it is |
| --- | --- |
| `FORMAT.md` | Pack format v1: matching, widescreen modes, bottom-screen content, layouts |
| `index.json` | What the app fetches to discover repository packs |
| `packs/super-mario-world.json` | Super Mario World (SNES) — widescreen modes and a status bottom screen |
| `tools/validate-packs.mjs` | Validator, no dependencies: `node tools/validate-packs.mjs` |

## Status — read this

The packs are consumed by the **SNES fork** in [`../fork`](../fork): that patch
adds the SNES core (bsnes-hd), the repository/local pack loader, the widescreen
mode picker and the bottom screen. The APK published in [`..`](../README.md) is
still the DS-only one, so a pack changes nothing until you build the fork.

What is implemented and tested here: the format, the Super Mario World pack, and
the validator. What the fork adds: the Android loader, the repository-pack
browser, the local-pack importer and the SNES rendering. The fork has **not been
compiled or run** yet — see its README for exactly what is verified and what is
not.

## How the app is meant to use a pack

1. **Repository packs** — fetch
   `https://raw.githubusercontent.com/drivegoescrazy-glitch/widemelon-dual-core/master/port/emulator/layout-packs/index.json`,
   then each pack's `url`. Verify `sha256` and `bytes` before use; a mismatch is
   dropped silently, not shown as a partial pack. Cache the last good index so
   the list works offline. `LayoutPackRepository.INDEX_URL` is that address.
2. **Local packs** — the user imports a `.json` file (or a `.zip` of them) from
   device storage. Validate with the same rules; accept a pack only if it
   validates. Local packs win over repository packs with the same `id` and are
   never overwritten by an update.
3. **Applying** — on game open, pick local > repository pack whose `match` block
   fits the ROM, else the built-in generic layout. Offer its `widescreen.modes`
   in the video settings, its `layouts` in the screen layout editor, and draw
   `screens.bottom.content` on the second display.

A pack must never be trusted for anything but drawing: it cannot execute code,
load assets from the network, or name file paths.

## Adding a pack

Copy an existing pack, change `id` (and the file name), `match`, `modes` and
`layouts`, then run the validator. `index.json` must list the pack with its real
`bytes` and `sha256` — regenerate those fields rather than typing them:

```bash
cd port/emulator/layout-packs
node tools/validate-packs.mjs    # exits non-zero and names the offending field
```

Rules the validator enforces on purpose:

* a mode with `extraColumns: 0` may only claim 4:3 — no pack can advertise
  widescreen by stretching a 4:3 picture;
* `unlock.bundled` must be `false`: packs never carry ROMs or ROM patches;
* an SNES pack cannot claim a second game screen, and a single-panel layout
  cannot reference the second display.

## Super Mario World specifics

SMW draws 256x224 and has no second screen. Its wide modes are not a stretch:
the game has to draw extra columns of level, which the original code never does
and an emulator cannot invent by scaling. The fork's SNES core, bsnes-hd, can
make the game draw them: its PPU widescreen hack extends every background layer,
not only Mode 7, so the pack's `widescreen.unlock` is `kind: "core"` with
`requires: "bsnes-hd"`. The widths (352, 400, 448, 528) are what that core
produces at 224 lines.

[wide-snes](https://github.com/VitorVilela7/wide-snes/releases) BPS patches are
still the alternative for a core that can only widen Mode 7; the pack's `note`
says so. The bottom display mirrors the status bar the game already draws (lives,
coins, timer, power-up, read from work RAM addresses the pack names), so the
widened view stays clear. No game data is included here.
