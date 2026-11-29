#!/usr/bin/env node
// Validates layout packs and index.json. No dependencies: node tools/validate-packs.mjs
import { readFileSync, readdirSync } from "node:fs";
import { createHash } from "node:crypto";
import { join, dirname, basename } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const packsDir = join(root, "packs");
const indexPath = join(root, "index.json");

const errors = [];
const fail = (where, message) => errors.push(`${where}: ${message}`);
const isNum = (v) => typeof v === "number" && Number.isFinite(v);
const isStr = (v) => typeof v === "string" && v.length > 0;

const SOURCES = new Set(["game", "hudMirror", "minimap", "saveState", "none"]);
const UNLOCK_KINDS = new Set(["core", "romPatch", "none"]);
const WS_MODE_OPTIONS = new Set(["all", "Mode 7", "none"]);
const CORE_OPTION_VALUES = new Set(["none", "4:3", "16:10", "16:9", "2:1", "21:9"]);
const ENCODINGS = new Set(["uint8", "uint16le", "bcd", "digits"]);

function readSourceOk(read) {
  if (!read || typeof read !== "object") return false;
  const addressOk =
    (Number.isInteger(read.address) && read.address >= 0) ||
    (typeof read.address === "string" && /^0x[0-9a-fA-F]+$/.test(read.address));
  if (!addressOk) return false;
  if (!Number.isInteger(read.length) || read.length < 1 || read.length > 4) return false;
  if (!ENCODINGS.has(read.encoding)) return false;
  if (read.values !== undefined) {
    if (!Array.isArray(read.values) || read.values.some((v) => !isStr(v))) return false;
  }
  if (read.pad !== undefined && (!Number.isInteger(read.pad) || read.pad < 0 || read.pad > 8)) return false;
  return true;
}

function rectOk(rect) {
  return (
    Array.isArray(rect) &&
    rect.length === 4 &&
    rect.every(isNum) &&
    rect[0] >= 0 &&
    rect[1] >= 0 &&
    rect[2] > 0 &&
    rect[3] > 0 &&
    rect[0] + rect[2] <= 1.0000001 &&
    rect[1] + rect[3] <= 1.0000001
  );
}

function validatePack(pack, file) {
  const where = file;
  if (pack.formatVersion !== 1) fail(where, `unsupported formatVersion ${pack.formatVersion}`);
  for (const key of ["id", "name", "system", "version", "author", "licence"]) {
    if (!isStr(pack[key])) fail(where, `missing ${key}`);
  }
  if (pack.id && `${pack.id}.json` !== basename(file)) fail(where, `id "${pack.id}" does not match file name`);
  if (pack.id && !/^[a-z0-9]+(-[a-z0-9]+)*$/.test(pack.id)) fail(where, "id must be a lowercase slug");
  if (!["snes", "nds"].includes(pack.system)) fail(where, `unknown system ${pack.system}`);

  // match
  const m = pack.match;
  if (!m || typeof m !== "object") fail(where, "missing match");
  else {
    if (!isStr(m.headerTitle)) fail(where, "match.headerTitle missing");
    if (!Array.isArray(m.regions) || m.regions.some((r) => !["ntsc", "pal"].includes(r))) {
      fail(where, "match.regions must be a subset of ntsc/pal");
    }
    for (const key of ["crc32", "sha256"]) {
      if (m[key] === undefined) continue;
      if (!Array.isArray(m[key])) fail(where, `match.${key} must be an array`);
      else if (m[key].some((h) => typeof h !== "string" || !/^[0-9a-f]+$/.test(h))) {
        fail(where, `match.${key} hashes must be lowercase hex strings`);
      }
    }
  }

  // widescreen
  const w = pack.widescreen;
  if (!w || typeof w !== "object") fail(where, "missing widescreen");
  else {
    const n = w.native;
    if (!n || !isNum(n.width) || !isNum(n.height) || !isStr(n.pixelAspect)) {
      fail(where, "widescreen.native needs width, height, pixelAspect");
    }
    if (!Array.isArray(w.modes) || w.modes.length === 0) fail(where, "widescreen.modes empty");
    else {
      const ids = new Set();
      for (const mode of w.modes) {
        if (!isStr(mode.id)) fail(where, "mode without id");
        else if (ids.has(mode.id)) fail(where, `duplicate mode id ${mode.id}`);
        else ids.add(mode.id);
        if (!isNum(mode.width) || !isNum(mode.height)) fail(where, `mode ${mode.id} needs width/height`);
        if (!isNum(mode.extraColumns) || mode.extraColumns < 0) fail(where, `mode ${mode.id} needs extraColumns >= 0`);
        if (!isStr(mode.aspect)) fail(where, `mode ${mode.id} needs aspect`);
        if (!["none", "8:7"].includes(mode.pixelStretch)) fail(where, `mode ${mode.id} pixelStretch must be none or 8:7`);
        if (mode.extraColumns === 0 && mode.aspect !== "4:3") {
          fail(where, `mode ${mode.id} shows no extra columns but claims ${mode.aspect} (fake widescreen)`);
        }
        if (mode.option !== undefined && !CORE_OPTION_VALUES.has(mode.option)) {
          fail(where, `mode ${mode.id} option ${mode.option} is not a core value`);
        }
        if (mode.option === undefined && pack.system === "snes" && mode.extraColumns > 0) {
          fail(where, `mode ${mode.id} is wide but has no core option to select it`);
        }
        if (isNum(n.width) && isNum(mode.extraColumns) && mode.width !== n.width + mode.extraColumns) {
          fail(where, `mode ${mode.id} width ${mode.width} != native ${n.width} + extraColumns ${mode.extraColumns}`);
        }
      }
      if (!ids.has(w.defaultMode)) fail(where, `defaultMode ${w.defaultMode} is not one of modes`);
      if (w.wsMode !== undefined && !WS_MODE_OPTIONS.has(w.wsMode)) {
        fail(where, `widescreen.wsMode must be one of all, Mode 7, none`);
      }
    }
    const u = w.unlock;
    if (!u || !UNLOCK_KINDS.has(u.kind)) fail(where, "widescreen.unlock.kind must be core, romPatch or none");
    else {
      if (u.bundled !== false) fail(where, "unlock.bundled must be false: no patch or ROM data ships in a pack");
      if (u.kind === "romPatch" && !isStr(u.url)) fail(where, "romPatch unlock needs a url");
      if (u.kind === "core" && !isStr(u.requires)) fail(where, "core unlock must name the core it needs");
      if (u.kind === "none" && w.modes?.some((m2) => m2.extraColumns > 0)) {
        fail(where, "unlock none but a mode claims extra columns");
      }
    }
  }

  // screens
  const s = pack.screens;
  if (!s || typeof s !== "object") fail(where, "missing screens");
  else {
    if (!s.main || !SOURCES.has(s.main.source)) fail(where, "screens.main.source invalid");
    if (pack.system === "snes" && s.main?.source !== "game") fail(where, "snes main screen must come from the game");
    const b = s.bottom;
    if (!b || !SOURCES.has(b.source)) fail(where, "screens.bottom.source invalid");
    else {
      if (pack.system === "snes" && b.source === "game") fail(where, "snes has no second game screen");
      if (isStr(b.background) && !/^#[0-9a-fA-F]{6}$/.test(b.background)) fail(where, "bottom.background must be #rrggbb");
      if (b.refreshHz !== undefined && (!isNum(b.refreshHz) || b.refreshHz <= 0)) fail(where, "bottom.refreshHz must be > 0");
      if (b.content !== undefined) {
        if (!Array.isArray(b.content)) fail(where, "bottom.content must be an array");
        else {
          const ids = new Set();
          for (const c of b.content) {
            if (!isStr(c.id)) fail(where, "bottom content entry without id");
            else if (ids.has(c.id)) fail(where, `duplicate bottom content id ${c.id}`);
            else ids.add(c.id);
            if (!rectOk(c.rect)) fail(where, `bottom content ${c.id} rect must be [x,y,w,h] within 0..1`);
            if (c.read !== undefined && !readSourceOk(c.read)) {
              fail(where, `bottom content ${c.id} read must name an address, length 1-4 and a known encoding`);
            }
          }
        }
      }
    }
  }

  // layouts
  const l = pack.layouts;
  if (!Array.isArray(l) || l.length === 0) fail(where, "layouts empty");
  else {
    const ids = new Set();
    for (const layout of l) {
      if (!isStr(layout.id)) fail(where, "layout without id");
      else if (ids.has(layout.id)) fail(where, `duplicate layout id ${layout.id}`);
      else ids.add(layout.id);
      if (!["dual", "single"].includes(layout.panels)) fail(where, `layout ${layout.id} panels must be dual or single`);
      const slots = layout.slots ?? {};
      if (!slots.main) fail(where, `layout ${layout.id} needs a main slot`);
      for (const [name, slot] of Object.entries(slots)) {
        if (!slot || !Number.isInteger(slot.panel)) fail(where, `layout ${layout.id} slot ${name} needs a panel index`);
        else if (layout.panels === "single" && slot.panel !== 0) {
          fail(where, `layout ${layout.id} is single-panel but slot ${name} uses panel ${slot.panel}`);
        }
        if (!rectOk(slot?.rect)) fail(where, `layout ${layout.id} slot ${name} rect must be [x,y,w,h] within 0..1`);
      }
      if (layout.panels === "dual" && !slots.bottom) fail(where, `layout ${layout.id} is dual but has no bottom slot`);
    }
  }
}

function sha256(buf) {
  return createHash("sha256").update(buf).digest("hex");
}

const results = [];
for (const file of readdirSync(packsDir).filter((f) => f.endsWith(".json")).sort()) {
  const raw = readFileSync(join(packsDir, file));
  let pack;
  try {
    pack = JSON.parse(raw.toString("utf8"));
  } catch (e) {
    fail(file, `invalid JSON: ${e.message}`);
    continue;
  }
  validatePack(pack, file);
  results.push({ file, pack, hash: sha256(raw), bytes: raw.length });
}

let index;
try {
  index = JSON.parse(readFileSync(indexPath, "utf8"));
} catch (e) {
  fail("index.json", `unreadable: ${e.message}`);
}

if (index) {
  if (index.formatVersion !== 1) fail("index.json", "unsupported formatVersion");
  if (!Array.isArray(index.packs)) fail("index.json", "packs must be an array");
  else {
    const listed = new Map(index.packs.map((p) => [p.id, p]));
    for (const r of results) {
      const entry = listed.get(r.pack.id);
      if (!entry) {
        fail("index.json", `pack ${r.pack.id} is not listed`);
        continue;
      }
      if (entry.sha256 !== r.hash) fail("index.json", `sha256 mismatch for ${r.pack.id}`);
      if (entry.bytes !== r.bytes) fail("index.json", `byte size mismatch for ${r.pack.id}`);
      if (!isStr(entry.url) || !entry.url.endsWith(`${r.pack.id}.json`)) {
        fail("index.json", `url for ${r.pack.id} must end in ${r.pack.id}.json`);
      }
      if (entry.name !== r.pack.name) fail("index.json", `name mismatch for ${r.pack.id}`);
      if (entry.system !== r.pack.system) fail("index.json", `system mismatch for ${r.pack.id}`);
      listed.delete(r.pack.id);
    }
    for (const leftover of listed.keys()) fail("index.json", `lists ${leftover} but no such pack file`);
  }
}

if (errors.length) {
  console.error(`layout packs: ${errors.length} problem(s)`);
  for (const e of errors) console.error(`  - ${e}`);
  process.exit(1);
}

for (const r of results) {
  console.log(
    `ok ${r.pack.id} (${r.pack.system}) ${r.pack.widescreen.modes.length} modes, ` +
      `${r.pack.layouts.length} layouts, ${r.bytes} bytes, sha256 ${r.hash.slice(0, 12)}…`
  );
}
console.log(`layout packs: ${results.length} pack(s) valid`);
