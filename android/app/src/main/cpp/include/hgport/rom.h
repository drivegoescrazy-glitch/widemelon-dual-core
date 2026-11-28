// Mandatory original-ROM bootstrap.
//
// The port ships no game data. On first launch the user selects their own
// legally obtained Pokémon SoulSilver (or HeartGold) ROM. This module parses
// the Nitro ROM header, matches the release against a pinned manifest,
// verifies the SHA-256 (and the SHA-1 pinned by the decompilation), then
// extracts the Nitro filesystem and its NARC archives into private app
// storage and writes an installation manifest used to validate later launches.
#ifndef HGPORT_ROM_H
#define HGPORT_ROM_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace hgport {

struct RomRelease {
    const char *id;          // "soulsilver-us"
    const char *title;       // "Pokémon SoulSilver (US)"
    const char *game_code;   // 4 ASCII chars, e.g. "IPGE"
    const char *header_title;  // 12-byte ROM title, e.g. "POKEMON SS"
    uint32_t rom_size;       // expected image size in bytes
    const char *sha1;        // pinned by the decompilation (soulsilver.us/rom.sha1)
    const char *sha256;      // optional additional pin; empty = record-only
};

const RomRelease *AllReleases(size_t *count);
const RomRelease *FindRelease(const std::string &id);

struct NdsHeader {
    char title[13] = {0};
    char game_code[5] = {0};
    char maker_code[3] = {0};
    uint8_t unit_code = 0;
    uint8_t rom_version = 0;
    uint32_t arm9_offset = 0;
    uint32_t arm9_entry = 0;
    uint32_t arm9_ram = 0;
    uint32_t arm9_size = 0;
    uint32_t arm7_offset = 0;
    uint32_t arm7_entry = 0;
    uint32_t arm7_ram = 0;
    uint32_t arm7_size = 0;
    uint32_t fnt_offset = 0;
    uint32_t fnt_size = 0;
    uint32_t fat_offset = 0;
    uint32_t fat_size = 0;
    uint32_t overlay_offset = 0;
    uint32_t overlay_size = 0;
    uint32_t header_rom_size = 0;  // 0x80, total image size per header
    bool valid = false;
};

bool ParseNdsHeader(const uint8_t *data, size_t size, NdsHeader &out, std::string *error);

struct RomInspection {
    bool supported = false;
    std::string error;
    std::string path;
    uint64_t size = 0;
    std::string sha1;
    std::string sha256;
    NdsHeader header;
    const RomRelease *release = nullptr;
};

// Full-file read + header parse + hash + release match. Safe to call on a
// large file: the file is streamed, only the header is kept in memory.
RomInspection InspectRom(const std::string &path);

struct InstallProgress {
    // 0..100, plus a short human-readable phase ("verifying", "extracting a/0/1/2").
    std::function<void(int, const std::string &)> report;
    std::function<bool()> cancelled;
};

struct InstallResult {
    bool ok = false;
    std::string error;
    std::string install_dir;
    std::string release_id;
    uint32_t assets = 0;
    uint32_t narcs = 0;
    uint64_t extracted_bytes = 0;
    bool already_installed = false;
};

struct InstallStatus {
    bool present = false;
    bool intact = false;
    std::string error;
    std::string release_id;
    uint32_t assets = 0;
    std::string rom_sha256;
};

// Where extracted data lives. Layout:
//   <root>/install-manifest.txt
//   <root>/rom/base.nds              (user's own ROM, copied for streaming)
//   <root>/assets/<nitro path>       (files from the ROM's FNT)
//   <root>/assets/<path>.narc/...    (members of each NARC)
class RomBootstrap {
public:
    // Verifies the ROM and (re)installs assets under install_root. The install
    // is staged in a sibling directory and renamed into place, so an
    // interrupted install never leaves a half-valid tree behind.
    static InstallResult Install(const std::string &rom_path, const std::string &install_root,
                                 const InstallProgress &progress);

    // Cheap check used at every launch: manifest present, file sizes recorded
    // in it still match. `deep` re-hashes every asset (used by Repair).
    static InstallStatus Validate(const std::string &install_root, bool deep);

    // Deletes a damaged install so Install() can rebuild it.
    static bool Reset(const std::string &install_root, std::string *error);

    static std::string ManifestPath(const std::string &install_root);
    static std::string AssetsPath(const std::string &install_root);
    static std::string RomCopyPath(const std::string &install_root);
};

}  // namespace hgport

#endif  // HGPORT_ROM_H
