# Layout pack format — version 1

A **layout pack** is a single JSON file that describes how one game is shown on a
dual-screen handheld: where its picture sits, how wide its widescreen mode is,
and what the second (bottom) display is filled with when the game itself has no
second screen to offer.

Packs are data only. They never contain ROMs, ROM patches or copyrighted game
assets; where a game needs a ROM patch to be widescreen at all, the pack says so
in `widescreen.unlock` and the user supplies the patch themselves.

## Where packs live

* **Repository packs** — `packs/<id>.json` in this directory, listed in
  [`index.json`](index.json). The app fetches
  `https://raw.githubusercontent.com/drivegoescrazy-glitch/widemelon-dual-core/master/port/emulator/layout-packs/index.json`
  (the `master` branch, `port/emulator/layout-packs/` path) and then each
  `packs[].url`. Offline or restricted networks simply see no repository packs.
* **Local packs** — the user imports a single `.json` file or a `.zip` of packs
  from device storage. Local packs are validated with the same rules and are
  never overwritten by a repository update.

Resolution order for a freshly opened game: local pack > repository pack with a
matching `match` block > built-in generic layout.

## Top-level fields

| Field | Type | Required | Meaning |
| --- | --- | --- | --- |
| `formatVersion` | integer | yes | `1`. Unknown versions are rejected, not guessed. |
| `id` | string | yes | Lowercase slug, `[a-z0-9-]`, unique. Must equal the file name. |
| `name` | string | yes | Shown in the pack list. |
| `system` | string | yes | `snes` or `nds`. |
| `version` | string | yes | Pack's own version, semver. |
| `author` | string | yes | Who made the pack. |
| `licence` | string | yes | SPDX identifier for the pack data. |
| `match` | object | yes | Which ROM this pack applies to — see below. |
| `widescreen` | object | yes | Aspect modes and how to obtain them. |
| `screens` | object | yes | `main` and `bottom` screen descriptions. |
| `layouts` | array | yes | Named presets placing those screens on the panel(s). |

A pack with an unrecognised field is accepted (forward compatible); a pack
missing a required field fails validation and is not loaded.

## `match` — identifying the game

Matching is deliberately conservative: a pack is only applied when it cannot be
confused with another game.

```json
"match": {
  "headerTitle": "SUPER MARIOWORLD",
  "regions": ["ntsc", "pal"],
  "crc32": [],
  "sha256": []
}
```

* `headerTitle` — the ROM's internal title from its cartridge header. Compared
  after stripping spaces and NULs, case-insensitively.
* `regions` — subset of `ntsc`, `pal`.
* `crc32` / `sha256` — optional exact hashes, lowercase hex. Empty means "title
  match is enough". A non-empty list is an *extra* requirement, never a way to
  widen a match.

## `widescreen`

```json
"widescreen": {
  "native":   { "width": 256, "height": 224, "pixelAspect": "8:7" },
  "defaultMode": "wide-16-9",
  "wsMode": "all",
  "modes": [ ... ],
  "unlock": { ... }
}
```

`wsMode` is optional and only meaningful for a core that can choose what the
extra columns extend: `all` (every background layer, what side scrollers such
as Super Mario World need), `Mode 7` (only Mode 7), or `none`. A pack that omits
it gets `all`.

Each mode:

| Field | Meaning |
| --- | --- |
| `id` | Stable id used in settings and layouts. |
| `label` | Shown to the user. |
| `aspect` | Display aspect of the mode, e.g. `4:3`, `16:9`. |
| `width` / `height` | Rendered pixels, not panel pixels. |
| `extraColumns` | Pixels of *new* world visible left+right compared with native. |
| `pixelStretch` | `none` for square pixels, or `8:7` to reproduce CRT geometry. |
| `option` | Value passed to the core named in `unlock.requires`, e.g. `16:9`. Required for a wide mode on SNES. |

`width` must equal `native.width + extraColumns` in every mode: the picture is
wider because there is more world, not because the same picture is scaled. A
mode may not name an `option` the core does not publish; the app falls back to
native rather than guessing.

Every width in a pack is measured with the full 224 line picture. When a core
implements `pixelAspect: "8:7"` by letterboxing rather than by stretching, that
is the renderer's choice and does not change the numbers here.

`extraColumns: 0` means there is no extra world content: such a mode may only
letterbox or crop, it must never stretch native content sideways. An emulator
implementing this format must refuse to advertise a mode whose `extraColumns`
is above what the core can actually produce for that game.

`unlock` describes how the wide modes are obtained:

```json
"unlock": {
  "kind": "romPatch",
  "bundled": false,
  "requires": "wide-snes",
  "url": "https://github.com/VitorVilela7/wide-snes/releases",
  "note": "..."
}
```

* `kind: "core"` — the emulator core widens the picture by itself; nothing extra
  is needed, and `requires` must name that core (for example `bsnes-hd`, whose
  PPU widescreen hack can extend every background layer).
* `kind: "romPatch"` — the game has to be patched before those modes exist. The
  pack documents the patch and the user applies it. `bundled` must be `false` in
  packs published here: no patch data is redistributed.
* `kind: "none"` — widescreen unavailable; `modes` must then contain only the
  native entry.

## `screens` and the dual-screen bottom screen

```json
"screens": {
  "main":   { "source": "game",   "native": true },
  "bottom": {
    "source": "hudMirror",
    "background": "#000000",
    "refreshHz": 60,
    "content": [
      { "id": "lives", "label": "Lives", "rect": [0.02, 0.04, 0.22, 0.18] },
      { "id": "coins", "label": "Coins", "rect": [0.26, 0.04, 0.22, 0.18] },
      { "id": "time",  "label": "Time",  "rect": [0.51, 0.04, 0.22, 0.18] },
      { "id": "powerup", "label": "Power-up", "rect": [0.75, 0.04, 0.22, 0.18] }
    ]
  }
}
```

`source` is one of:

| Value | The bottom display shows |
| --- | --- |
| `game` | The game's own second screen (DS). For single-screen systems this is invalid. |
| `hudMirror` | Live values the emulator reads from the running game's HUD, redrawn on the bottom display. |
| `minimap` | A map view the emulator composes. |
| `saveState` | A still frame of a saved state, refreshed on demand. |
| `none` | Nothing; the slot stays black. |

Each `content` entry has a `rect` of `[x, y, w, h]` in 0..1 of the bottom slot,
so a pack never hard-codes panel pixels: the same pack fits a Thor, a phone in
portrait, or a single-display device. Values a pack cannot read on a given game
must render as a blank field rather than a guess.

### `read` — where a value comes from

A live field says where in the emulated machine's work RAM its value lives, so
no game address is compiled into the app:

```json
{ "id": "lives", "label": "Lives", "rect": [0.03, 0.1, 0.22, 0.6],
  "read": { "address": "0x0DBE", "length": 1, "encoding": "uint8", "pad": 2 } }

{ "id": "time", "label": "Time", "rect": [0.51, 0.1, 0.22, 0.6],
  "read": { "address": "0x0F31", "length": 3, "encoding": "digits" } }

{ "id": "powerup", "label": "Power-up", "rect": [0.75, 0.1, 0.22, 0.6],
  "read": { "address": "0x0019", "length": 1, "encoding": "uint8",
            "values": ["Small", "Big", "Cape", "Fire"] } }
```

| Field | Meaning |
| --- | --- |
| `address` | Offset into work RAM: `0` is `0x7E0000` on SNES. Decimal or `0x` hex. |
| `length` | Bytes to read, 1 to 4. |
| `encoding` | `uint8`, `uint16le`, `bcd`, or `digits`. |
| `values` | Optional labels; the decoded number is used as the index. Out of range renders blank. |
| `pad` | Optional zero padding for the displayed number, 0 to 8. |

`digits` means each byte is one decimal digit, most significant first; a byte
above 9 makes the field blank. A `hudMirror` or `minimap` field without `read`
is drawn as a blank slot, which is how a pack stays honest about a value it
cannot see. Packs cannot name files, run code, or read outside work RAM.

## `layouts` — how screens map onto panels

```json
"layouts": [
  {
    "id": "thor-dual",
    "label": "Dual screen (main panel + lower panel)",
    "panels": "dual",
    "slots": {
      "main":   { "panel": 0, "rect": [0, 0, 1, 1] },
      "bottom": { "panel": 1, "rect": [0, 0.12, 1, 0.76] }
    }
  },
  {
    "id": "single-wide",
    "label": "Single display, wide",
    "panels": "single",
    "slots": { "main": { "panel": 0, "rect": [0, 0, 1, 1] } }
  }
]
```

`panel 0` is the primary display, `panel 1` the secondary. `rect` is
`[x, y, w, h]` normalised to that panel. A `single` layout must not reference
panel 1 — on a one-panel device that slot is dropped, not stretched over the
game.

## Validation rules enforced by `tools/validate-packs.mjs`

1. Required fields present, `formatVersion` understood, `id` matches file name.
2. `modes` non-empty, unique ids, `defaultMode` present in `modes`.
3. `extraColumns: 0` modes have `aspect` `4:3` (no fake widescreen), and every
   mode's `width` is `native.width + extraColumns`.
4. `unlock.kind` valid, `bundled` is `false`, `romPatch` has a `url`, `core`
   names its `requires` core.
5. Screen rects inside 0..1, `source` valid, `game` rejected for `snes`.
6. `read` blocks name an address, a length of 1 to 4, and a known encoding.
7. Wide SNES modes name a `option` the core publishes, and `wsMode` is one of
   `all`, `Mode 7`, `none`.
8. Layout ids unique, `single` layouts do not reference panel 1.
9. `index.json` lists every pack in `packs/`, and every listed `sha256` matches
   the file's actual bytes.

Run it with `node tools/validate-packs.mjs` (no dependencies).
