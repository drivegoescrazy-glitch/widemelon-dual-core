#include "hgport/rom.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#include "hgport/common.h"
#include "hgport/hash.h"

#include "rom_internal.h"

namespace fs = std::filesystem;

namespace hgport {
namespace {

constexpr uint32_t kHeaderSize = 0x200;
constexpr uint32_t kNarcHeaderSize = 0x10;
constexpr uint64_t kCopyChunk = 1u << 20;

uint16_t Le16(const uint8_t *p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t Le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// Release pins. SHA-1 values are the ones the decompilation itself pins for a
// byte-identical rebuild (heartgold.us/rom.sha1, soulsilver.us/rom.sha1), which
// makes them authoritative for "is this the exact supported dump".
const RomRelease kReleases[] = {
    {"soulsilver-us", "Pokémon SoulSilver (US)", "IPGE", "POKEMON SS", 128u * 1024u * 1024u,
     "f8dc38ea20c17541a43b58c5e6d18c1732c7e582", ""},
    {"heartgold-us", "Pokémon HeartGold (US)", "IPKE", "POKEMON HG", 128u * 1024u * 1024u,
     "4fcded0e2713dc03929845de631d0932ea2b5a37", ""},
};

bool ReadAt(FILE *f, uint64_t offset, void *dst, size_t len) {
    if (std::fseek(f, static_cast<long>(offset), SEEK_SET) != 0) return false;
    return std::fread(dst, 1, len, f) == len;
}

using detail::FatEntry;
using detail::FntDir;
using detail::NarcIndex;
using detail::NarcMember;
using detail::RomFile;

}  // namespace

namespace detail {

bool ParseFnt(const std::vector<uint8_t> &fnt, std::vector<RomFile> *out, std::string *error) {
    if (fnt.size() < 8) {
        *error = "FNT too small";
        return false;
    }
    const uint16_t ndirs = static_cast<uint16_t>(Le16(&fnt[6]) & 0x0FFF);
    if (ndirs == 0 || static_cast<size_t>(ndirs) * 8 > fnt.size()) {
        *error = "FNT directory count invalid";
        return false;
    }
    std::vector<FntDir> dirs(ndirs);
    for (uint16_t i = 0; i < ndirs; ++i) {
        dirs[i].contents_offset = Le32(&fnt[i * 8]);
        dirs[i].first_file = Le16(&fnt[i * 8 + 4]);
        dirs[i].parent = Le16(&fnt[i * 8 + 6]);
    }

    struct Pending {
        uint16_t dir;
        std::string prefix;
    };
    std::vector<Pending> stack;
    stack.push_back({0, ""});
    if (dirs[0].contents_offset >= fnt.size()) {
        *error = "FNT root contents out of range";
        return false;
    }
    while (!stack.empty()) {
        const Pending cur = stack.back();
        stack.pop_back();
        size_t p = dirs[cur.dir].contents_offset;
        uint16_t file_id = dirs[cur.dir].first_file;
        for (;;) {
            if (p >= fnt.size()) {
                *error = "FNT entry ran past end of table";
                return false;
            }
            const uint8_t name_len_byte = fnt[p];
            if (name_len_byte == 0x00) break;  // end of this directory
            const size_t name_len = name_len_byte & 0x7F;
            const bool is_dir = (name_len_byte & 0x80) != 0;
            if (name_len == 0 || name_len > 0x7F || p + 1 + name_len > fnt.size()) {
                *error = "FNT entry name invalid";
                return false;
            }
            const std::string name(reinterpret_cast<const char *>(&fnt[p + 1]), name_len);
            p += 1 + name_len;
            if (is_dir) {
                if (p + 2 > fnt.size()) {
                    *error = "FNT subdirectory id truncated";
                    return false;
                }
                const uint16_t sub_id = static_cast<uint16_t>(Le16(&fnt[p]) & 0x0FFF);
                p += 2;
                if (sub_id >= ndirs) {
                    *error = "FNT subdirectory id out of range";
                    return false;
                }
                stack.push_back({sub_id, cur.prefix + name + "/"});
            } else {
                RomFile f;
                f.id = file_id++;
                f.path = cur.prefix + name;
                out->push_back(f);
            }
        }
    }
    return true;
}

}  // namespace detail

namespace {

// Keeps extraction inside the staging directory even if a name is hostile.
bool SafeRelativePath(const std::string &path, std::string *safe) {
    std::string out;
    for (const char c : path) {
        if (c == '\\' || c == ':' || static_cast<unsigned char>(c) < 0x20) return false;
        out.push_back(c);
    }
    if (out.empty() || out[0] == '/') return false;
    // Reject "." / ".." components.
    std::stringstream ss(out);
    std::string part;
    while (std::getline(ss, part, '/')) {
        if (part.empty() || part == "." || part == "..") return false;
    }
    *safe = out;
    return true;
}

}  // namespace

namespace detail {

// Parses the NARC container that starts at `base` inside the ROM.
bool ParseNarc(FILE *rom, uint64_t base, uint64_t rom_size, NarcIndex *out, std::string *error) {
    uint8_t head[kNarcHeaderSize];
    if (base + kNarcHeaderSize > rom_size || !ReadAt(rom, base, head, sizeof(head))) {
        *error = "NARC header unreadable";
        return false;
    }
    if (std::memcmp(head, "NARC", 4) != 0) {
        *error = "not a NARC container";
        return false;
    }
    if (Le16(&head[4]) != 0xFFFE || Le16(&head[6]) != 0x0100) {
        *error = "unsupported NARC version";
        return false;
    }
    const uint32_t narc_size = Le32(&head[8]);
    if (base + narc_size > rom_size) {
        *error = "NARC size exceeds ROM";
        return false;
    }

    uint8_t btaf[0x0C];
    if (!ReadAt(rom, base + 0x10, btaf, sizeof(btaf)) || std::memcmp(btaf, "BTAF", 4) != 0) {
        *error = "NARC BTAF missing";
        return false;
    }
    const uint32_t btaf_size = Le32(&btaf[4]);
    const uint16_t nfiles = Le16(&btaf[8]);
    if (btaf_size != 0x0C + static_cast<uint32_t>(nfiles) * 8u) {
        *error = "NARC BTAF size mismatch";
        return false;
    }
    std::vector<FatEntry> fat(nfiles);
    {
        std::vector<uint8_t> raw(static_cast<size_t>(nfiles) * 8);
        if (nfiles > 0 && !ReadAt(rom, base + 0x1C, raw.data(), raw.size())) {
            *error = "NARC BTAF unreadable";
            return false;
        }
        for (uint16_t i = 0; i < nfiles; ++i) {
            fat[i].start = Le32(&raw[i * 8]);
            fat[i].end = Le32(&raw[i * 8 + 4]);
        }
    }

    const uint64_t btnf_base = base + 0x10 + btaf_size;
    uint8_t btnf[8];
    if (!ReadAt(rom, btnf_base, btnf, sizeof(btnf)) || std::memcmp(btnf, "BTNF", 4) != 0) {
        *error = "NARC BTNF missing";
        return false;
    }
    const uint32_t btnf_size = Le32(&btnf[4]);
    if (btnf_size < 8 || btnf_base + btnf_size > base + narc_size) {
        *error = "NARC BTNF size invalid";
        return false;
    }
    uint64_t gmif_base = btnf_base + btnf_size;
    uint8_t gmif[8];
    if (!ReadAt(rom, gmif_base, gmif, sizeof(gmif)) || std::memcmp(gmif, "GMIF", 4) != 0) {
        *error = "NARC GMIF missing";
        return false;
    }
    const uint32_t gmif_size = Le32(&gmif[4]);
    out->data_start = gmif_base + 8;
    if (gmif_size < 8 || out->data_start + (gmif_size - 8) > base + narc_size) {
        *error = "NARC data outside container";
        return false;
    }
    const uint32_t payload_size = gmif_size - 8;

    // Directory names: the BTNF directory table starts 8 bytes after the
    // chunk header, and the root entry's parent field holds the dir count.
    std::vector<std::string> names(nfiles);
    uint8_t root_entry[8];
    if (!ReadAt(rom, btnf_base + 8, root_entry, sizeof(root_entry))) {
        *error = "NARC BTNF directory table unreadable";
        return false;
    }
    const uint32_t ndirs = Le16(&root_entry[6]) & 0x0FFF;
    if (btnf_size >= 8 + 8 && ndirs > 0) {
        std::vector<FntDir> dirs(ndirs);
        std::vector<uint8_t> table(btnf_size);
        if (!ReadAt(rom, btnf_base, table.data(), table.size())) {
            *error = "NARC BTNF unreadable";
            return false;
        }
        for (uint32_t i = 0; i < ndirs; ++i) {
            dirs[i].contents_offset = Le32(&table[8 + i * 8]);
            dirs[i].first_file = Le16(&table[8 + i * 8 + 4]);
            dirs[i].parent = Le16(&table[8 + i * 8 + 6]);
        }
        struct Pending {
            uint32_t dir;
            std::string prefix;
        };
        std::vector<Pending> stack;
        stack.push_back({0, ""});
        while (!stack.empty()) {
            const Pending cur = stack.back();
            stack.pop_back();
            size_t p = dirs[cur.dir].contents_offset;
            uint16_t id = dirs[cur.dir].first_file;
            for (;;) {
                if (p >= table.size()) break;
                const uint8_t len_byte = table[p];
                if (len_byte == 0) break;
                const size_t len = len_byte & 0x7F;
                const bool is_dir = (len_byte & 0x80) != 0;
                if (len == 0 || p + 1 + len > table.size()) break;
                const std::string n(reinterpret_cast<const char *>(&table[p + 1]), len);
                p += 1 + len;
                if (is_dir) {
                    if (p + 2 > table.size()) break;
                    const uint32_t sub = Le16(&table[p]) & 0x0FFF;
                    p += 2;
                    if (sub < ndirs) stack.push_back({sub, cur.prefix + n + "/"});
                } else {
                    if (id < nfiles) names[id] = cur.prefix + n;
                    ++id;
                }
            }
        }
    }
    for (uint16_t i = 0; i < nfiles; ++i) {
        NarcMember m;
        char fallback[32];
        std::snprintf(fallback, sizeof(fallback), "%04u.bin", static_cast<unsigned>(i));
        m.name = names[i].empty() ? std::string(fallback) : names[i];
        m.start = fat[i].start;
        m.end = fat[i].end;
        if (m.end < m.start || m.end > payload_size) {
            *error = "NARC FAT entry outside the archive payload";
            return false;
        }
        out->members.push_back(m);
    }
    out->named = !names.empty() && !names[0].empty();
    return true;
}

}  // namespace detail

namespace {

bool CopyRange(FILE *src, FILE *dst, uint64_t start, uint64_t end, Sha256 *hash,
               std::string *error) {
    if (end < start) {
        *error = "invalid range";
        return false;
    }
    std::vector<uint8_t> buf(kCopyChunk);
    uint64_t remaining = end - start;
    if (std::fseek(src, static_cast<long>(start), SEEK_SET) != 0) {
        *error = "seek failed";
        return false;
    }
    while (remaining > 0) {
        const size_t want = static_cast<size_t>(std::min<uint64_t>(remaining, buf.size()));
        const size_t got = std::fread(buf.data(), 1, want, src);
        if (got != want) {
            *error = "unexpected end of ROM while extracting";
            return false;
        }
        if (std::fwrite(buf.data(), 1, got, dst) != got) {
            *error = "write failed (device storage full?)";
            return false;
        }
        if (hash) hash->Update(buf.data(), got);
        remaining -= got;
    }
    return true;
}

struct ManifestEntry {
    std::string kind;  // "asset" or "narc"
    std::string path;
    uint64_t size = 0;
    std::string sha256;
    uint32_t members = 0;
};

struct Manifest {
    std::string release_id;
    std::string rom_sha1;
    std::string rom_sha256;
    uint64_t rom_size = 0;
    uint32_t asset_count = 0;
    uint32_t narc_count = 0;
    std::vector<ManifestEntry> entries;
};

bool WriteManifest(const std::string &path, const Manifest &m) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "HGPORT-INSTALL 1\n";
    out << "release " << m.release_id << "\n";
    out << "rom_sha1 " << m.rom_sha1 << "\n";
    out << "rom_sha256 " << m.rom_sha256 << "\n";
    out << "rom_size " << m.rom_size << "\n";
    out << "asset_count " << m.asset_count << "\n";
    out << "narc_count " << m.narc_count << "\n";
    for (const ManifestEntry &e : m.entries) {
        out << e.kind << ' ' << e.size << ' ' << (e.members) << ' ' << e.sha256 << ' ' << e.path
            << "\n";
    }
    out << "end\n";
    return out.good();
}

bool ReadManifest(const std::string &path, Manifest *m, std::string *error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        *error = "installation manifest missing";
        return false;
    }
    std::string line;
    if (!std::getline(in, line) || line != "HGPORT-INSTALL 1") {
        *error = "installation manifest is not a HGPORT manifest";
        return false;
    }
    while (std::getline(in, line)) {
        if (line == "end") return true;
        std::istringstream ss(line);
        std::string key;
        ss >> key;
        if (key == "release") {
            ss >> m->release_id;
        } else if (key == "rom_sha1") {
            ss >> m->rom_sha1;
        } else if (key == "rom_sha256") {
            ss >> m->rom_sha256;
        } else if (key == "rom_size") {
            ss >> m->rom_size;
        } else if (key == "asset_count") {
            ss >> m->asset_count;
        } else if (key == "narc_count") {
            ss >> m->narc_count;
        } else if (key == "asset" || key == "narc") {
            ManifestEntry e;
            e.kind = key;
            ss >> e.size >> e.members >> e.sha256;
            std::getline(ss, e.path);
            if (!e.path.empty() && e.path[0] == ' ') e.path.erase(0, 1);
            if (e.path.empty() || e.sha256.size() != 64) {
                *error = "installation manifest has a malformed entry";
                return false;
            }
            m->entries.push_back(e);
        }
    }
    *error = "installation manifest truncated";
    return false;
}

void Report(const InstallProgress &p, int percent, const std::string &phase) {
    if (p.report) p.report(percent, phase);
}

bool Cancelled(const InstallProgress &p) { return p.cancelled && p.cancelled(); }

}  // namespace

const RomRelease *AllReleases(size_t *count) {
    if (count) *count = sizeof(kReleases) / sizeof(kReleases[0]);
    return kReleases;
}

const RomRelease *FindRelease(const std::string &id) {
    for (const RomRelease &r : kReleases) {
        if (id == r.id) return &r;
    }
    return nullptr;
}

const char *ScreenModeName(ScreenMode mode) {
    return mode == ScreenMode::Expanded ? "expanded" : "classic";
}

bool ParseNdsHeader(const uint8_t *data, size_t size, NdsHeader &out, std::string *error) {
    if (size < kHeaderSize) {
        if (error) *error = "file is smaller than a Nitro ROM header";
        return false;
    }
    std::memcpy(out.title, data, 12);
    out.title[12] = 0;
    std::memcpy(out.game_code, data + 12, 4);
    out.game_code[4] = 0;
    std::memcpy(out.maker_code, data + 16, 2);
    out.maker_code[2] = 0;
    out.unit_code = data[18];
    out.rom_version = data[28];
    out.arm9_offset = Le32(data + 0x20);
    out.arm9_entry = Le32(data + 0x24);
    out.arm9_ram = Le32(data + 0x28);
    out.arm9_size = Le32(data + 0x2C);
    out.arm7_offset = Le32(data + 0x30);
    out.arm7_entry = Le32(data + 0x34);
    out.arm7_ram = Le32(data + 0x38);
    out.arm7_size = Le32(data + 0x3C);
    out.fnt_offset = Le32(data + 0x40);
    out.fnt_size = Le32(data + 0x44);
    out.fat_offset = Le32(data + 0x48);
    out.fat_size = Le32(data + 0x4C);
    out.overlay_offset = Le32(data + 0x50);
    out.overlay_size = Le32(data + 0x54);
    out.header_rom_size = Le32(data + 0x80);

    auto bad = [&](const char *why) {
        if (error) *error = why;
        return false;
    };
    if (out.arm9_size == 0 || out.arm7_size == 0) return bad("ROM header has empty ARM binaries");
    if (out.fnt_size == 0 || out.fat_size == 0) return bad("ROM header has no filesystem");
    if (out.fat_size % 8 != 0) return bad("ROM FAT size is not a multiple of 8");
    const uint64_t sz = size;
    auto in_range = [&](uint64_t off, uint64_t len) { return off + len <= sz; };
    if (!in_range(out.arm9_offset, out.arm9_size) || !in_range(out.arm7_offset, out.arm7_size) ||
        !in_range(out.fnt_offset, out.fnt_size) || !in_range(out.fat_offset, out.fat_size)) {
        return bad("ROM header points outside the file (truncated or corrupted dump)");
    }
    if (out.overlay_size > 0 && !in_range(out.overlay_offset, out.overlay_size)) {
        return bad("ROM overlay table points outside the file");
    }
    out.valid = true;
    return true;
}

RomInspection InspectRom(const std::string &path) {
    RomInspection info;
    info.path = path;
    FILE *f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        info.error = "cannot open the selected file";
        return info;
    }
    std::fseek(f, 0, SEEK_END);
    const long len = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (len < 0) {
        std::fclose(f);
        info.error = "cannot determine file size";
        return info;
    }
    info.size = static_cast<uint64_t>(len);
    uint8_t header[kHeaderSize];
    if (info.size < kHeaderSize || std::fread(header, 1, sizeof(header), f) != sizeof(header)) {
        std::fclose(f);
        info.error = "file is too small to be a Nintendo DS ROM";
        return info;
    }
    std::fclose(f);
    std::string herr;
    if (!ParseNdsHeader(header, static_cast<size_t>(info.size), info.header, &herr)) {
        info.error = herr;
        return info;
    }
    std::string hash_err;
    if (!HashFile(path, &info.sha1, &info.sha256, &hash_err)) {
        info.error = hash_err;
        return info;
    }
    for (const RomRelease &rel : kReleases) {
        if (std::strncmp(info.header.game_code, rel.game_code, 4) != 0) continue;
        if (std::strncmp(info.header.title, rel.header_title, std::strlen(rel.header_title)) != 0) {
            continue;
        }
        info.release = &rel;
        break;
    }
    if (info.release == nullptr) {
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                      "unsupported release (game code '%s', title '%.12s'). Only the US "
                      "SoulSilver and HeartGold dumps are supported.",
                      info.header.game_code, info.header.title);
        info.error = buf;
        return info;
    }
    const bool sha1_ok = info.sha1 == info.release->sha1;
    const bool sha256_pinned = info.release->sha256[0] != '\0';
    const bool sha256_ok =
        !sha256_pinned ? true : (info.sha256 == info.release->sha256);
    if (!sha1_ok || !sha256_ok) {
        info.error =
            "this is a " + std::string(info.release->title) +
            " dump, but it does not match the verified release hash. It may be a different "
            "region/version, patched, trimmed, or corrupted. Use a clean unmodified dump.";
        info.release = nullptr;
        return info;
    }
    info.supported = true;
    return info;
}

std::string RomBootstrap::ManifestPath(const std::string &root) {
    return (fs::path(root) / "install-manifest.txt").string();
}
std::string RomBootstrap::AssetsPath(const std::string &root) {
    return (fs::path(root) / "assets").string();
}
std::string RomBootstrap::RomCopyPath(const std::string &root) {
    return (fs::path(root) / "rom" / "base.nds").string();
}

namespace {

// Extracts one NARC (already located at rom offset base) into `dest_dir`.
bool ExtractNarc(FILE *rom, uint64_t base, uint64_t rom_size, const fs::path &dest_dir,
                 const std::string &label, Manifest *manifest, const InstallProgress &prog,
                 uint64_t *bytes_out, std::string *error) {
    NarcIndex idx;
    if (!detail::ParseNarc(rom, base, rom_size, &idx, error)) return false;
    std::error_code ec;
    fs::create_directories(dest_dir, ec);
    Sha256 container;
    const uint64_t end_of_narc = base;  // container hash is accumulated below instead
    (void)end_of_narc;
    for (size_t i = 0; i < idx.members.size(); ++i) {
        const NarcMember &m = idx.members[i];
        std::string safe;
        if (!SafeRelativePath(m.name, &safe)) {
            *error = "NARC member has an unsafe name";
            return false;
        }
        const fs::path out_path = dest_dir / safe;
        fs::create_directories(out_path.parent_path(), ec);
        FILE *dst = std::fopen(out_path.string().c_str(), "wb");
        if (dst == nullptr) {
            *error = "cannot create extracted asset";
            return false;
        }
        Sha256 member_hash;
        std::string copy_err;
        const bool ok = CopyRange(rom, dst, idx.data_start + m.start, idx.data_start + m.end,
                                  &member_hash, &copy_err);
        std::fclose(dst);
        if (!ok) {
            *error = copy_err;
            return false;
        }
        *bytes_out += (m.end - m.start);
        ManifestEntry e;
        e.kind = "asset";
        e.path = (fs::path(label) / safe).generic_string();
        e.size = m.end - m.start;
        e.sha256 = member_hash.HexFinal();
        manifest->entries.push_back(e);
        manifest->asset_count++;
        if ((i & 0x3F) == 0 && Cancelled(prog)) {
            *error = "cancelled";
            return false;
        }
    }
    ManifestEntry narc_entry;
    narc_entry.kind = "narc";
    narc_entry.path = label;
    narc_entry.size = 0;
    narc_entry.members = static_cast<uint32_t>(idx.members.size());
    narc_entry.sha256 = std::string(64, '0');
    manifest->entries.push_back(narc_entry);
    manifest->narc_count++;
    return true;
}

}  // namespace

InstallResult RomBootstrap::Install(const std::string &rom_path, const std::string &install_root,
                                   const InstallProgress &progress) {
    InstallResult result;
    Report(progress, 2, "reading ROM header");
    const RomInspection info = InspectRom(rom_path);
    if (!info.supported) {
        result.error = info.error.empty() ? "ROM verification failed" : info.error;
        return result;
    }
    result.release_id = info.release->id;

    // If an intact install of the same release already exists, keep it.
    const InstallStatus existing = Validate(install_root, false);
    if (existing.present && existing.intact && existing.release_id == info.release->id) {
        result.ok = true;
        result.already_installed = true;
        result.install_dir = AssetsPath(install_root);
        result.assets = existing.assets;
        return result;
    }

    const fs::path staging = fs::path(install_root) / "install.tmp";
    const fs::path final_dir = fs::path(install_root) / "install";
    std::error_code ec;
    fs::remove_all(staging, ec);
    fs::create_directories(staging / "assets", ec);
    fs::create_directories(staging / "rom", ec);
    if (ec) {
        result.error = "cannot create application storage: " + ec.message();
        return result;
    }

    Report(progress, 6, "copying your ROM into private storage");
    {
        FILE *src = std::fopen(rom_path.c_str(), "rb");
        FILE *dst = std::fopen((staging / "rom" / "base.nds").c_str(), "wb");
        if (!src || !dst) {
            if (src) std::fclose(src);
            if (dst) std::fclose(dst);
            result.error = "cannot copy the ROM into application storage";
            return result;
        }
        std::string copy_err;
        Sha256 verify;
        const bool ok = CopyRange(src, dst, 0, info.size, &verify, &copy_err);
        std::fclose(src);
        std::fclose(dst);
        if (!ok) {
            result.error = copy_err;
            return result;
        }
        if (verify.HexFinal() != info.sha256) {
            result.error = "the ROM changed while it was being copied; select it again";
            return result;
        }
    }

    Report(progress, 12, "reading filesystem tables");
    FILE *rom = std::fopen(rom_path.c_str(), "rb");
    if (rom == nullptr) {
        result.error = "cannot reopen the ROM";
        return result;
    }

    std::vector<uint8_t> fnt(info.header.fnt_size);
    std::vector<uint8_t> fat_raw(info.header.fat_size);
    if (!ReadAt(rom, info.header.fnt_offset, fnt.data(), fnt.size()) ||
        !ReadAt(rom, info.header.fat_offset, fat_raw.data(), fat_raw.size())) {
        std::fclose(rom);
        result.error = "cannot read the ROM filesystem tables";
        return result;
    }
    std::vector<RomFile> files;
    std::string fnt_err;
    if (!detail::ParseFnt(fnt, &files, &fnt_err)) {
        std::fclose(rom);
        result.error = "corrupted ROM filesystem: " + fnt_err;
        return result;
    }
    const size_t fat_count = fat_raw.size() / 8;
    std::vector<FatEntry> fat(fat_count);
    for (size_t i = 0; i < fat_count; ++i) {
        fat[i].start = Le32(&fat_raw[i * 8]);
        fat[i].end = Le32(&fat_raw[i * 8 + 4]);
    }

    Manifest manifest;
    manifest.release_id = info.release->id;
    manifest.rom_sha1 = info.sha1;
    manifest.rom_sha256 = info.sha256;
    manifest.rom_size = info.size;

    uint64_t total_bytes = 1;
    for (const RomFile &f : files) {
        if (f.id < fat.size() && fat[f.id].end >= fat[f.id].start)
            total_bytes += fat[f.id].end - fat[f.id].start;
    }
    uint64_t done = 0;

    for (const RomFile &f : files) {
        if (f.id >= fat.size()) continue;
        const FatEntry &e = fat[f.id];
        if (e.end < e.start || e.end > info.size) {
            std::fclose(rom);
            result.error = "corrupted FAT entry for " + f.path;
            return result;
        }
        std::string safe;
        if (!SafeRelativePath(f.path, &safe)) {
            std::fclose(rom);
            result.error = "ROM contains an unsafe file name";
            return result;
        }
        const fs::path out_path = staging / "assets" / safe;
        fs::create_directories(out_path.parent_path(), ec);
        Sha256 hash;
        bool ok = true;
        std::string copy_err;
        std::vector<uint8_t> head;
        const uint32_t size = e.end - e.start;
        if (size >= 0x10) {
            head.resize(0x10);
            if (!ReadAt(rom, e.start, head.data(), head.size())) {
                std::fclose(rom);
                result.error = "cannot read " + f.path;
                return result;
            }
        }
        const bool is_narc = size >= 0x10 && std::memcmp(head.data(), "NARC", 4) == 0;
        bool is_sound = false;
        if (size >= 0x10) {
            char ext[8] = {0};
            const size_t dot = safe.rfind('.');
            if (dot != std::string::npos) {
                std::snprintf(ext, sizeof(ext), "%s", safe.c_str() + dot);
                is_sound = std::strcmp(ext, ".sdat") == 0 || std::strcmp(ext, ".swav") == 0;
            }
        }

        if (is_narc) {
            // Keep the container itself as well: the game streams members and
            // some code paths look at the raw archive.
            FILE *dst = std::fopen(out_path.string().c_str(), "wb");
            if (dst == nullptr) {
                std::fclose(rom);
                result.error = "cannot create extracted asset";
                return result;
            }
            ok = CopyRange(rom, dst, e.start, e.end, &hash, &copy_err);
            std::fclose(dst);
            if (!ok) {
                std::fclose(rom);
                result.error = copy_err;
                return result;
            }
            ManifestEntry me;
            me.kind = "asset";
            me.path = safe;
            me.size = size;
            me.sha256 = hash.HexFinal();
            manifest.entries.push_back(me);
            manifest.asset_count++;
            done += size;
            if (!ExtractNarc(rom, e.start, info.size, staging / "assets" / (safe + ".d"), safe + ".d",
                             &manifest, progress, &done, &copy_err)) {
                std::fclose(rom);
                result.error = "NARC " + safe + ": " + copy_err;
                return result;
            }
            result.narcs++;
        } else {
            FILE *dst = std::fopen(out_path.string().c_str(), "wb");
            if (dst == nullptr) {
                std::fclose(rom);
                result.error = "cannot create extracted asset";
                return result;
            }
            ok = CopyRange(rom, dst, e.start, e.end, &hash, &copy_err);
            std::fclose(dst);
            if (!ok) {
                std::fclose(rom);
                result.error = copy_err;
                return result;
            }
            ManifestEntry me;
            me.kind = "asset";
            me.path = safe;
            me.size = size;
            me.sha256 = hash.HexFinal();
            manifest.entries.push_back(me);
            manifest.asset_count++;
            done += size;
        }
        (void)is_sound;

        if ((done * 100) / total_bytes != ((done - size) * 100) / total_bytes) {
            Report(progress, 15 + static_cast<int>((done * 78) / total_bytes), "extracting " + safe);
        }
        if (Cancelled(progress)) {
            std::fclose(rom);
            fs::remove_all(staging, ec);
            result.error = "cancelled";
            return result;
        }
    }
    std::fclose(rom);

    Report(progress, 95, "writing installation manifest");
    if (!WriteManifest((staging / "install-manifest.txt").string(), manifest)) {
        result.error = "cannot write the installation manifest";
        return result;
    }

    // Swap the staged install into place.
    fs::remove_all(final_dir, ec);
    fs::rename(staging, final_dir, ec);
    if (ec) {
        result.error = "cannot finalise installation: " + ec.message();
        return result;
    }

    result.ok = true;
    result.install_dir = (final_dir / "assets").string();
    result.assets = manifest.asset_count;
    result.narcs = manifest.narc_count;
    result.extracted_bytes = done;
    Report(progress, 100, "installed");
    return result;
}

InstallStatus RomBootstrap::Validate(const std::string &install_root, bool deep) {
    InstallStatus status;
    const fs::path final_dir = fs::path(install_root) / "install";
    const std::string manifest_path = (final_dir / "install-manifest.txt").string();
    Manifest manifest;
    std::string err;
    if (!fs::exists(final_dir)) {
        status.error = "no installation yet";
        return status;
    }
    status.present = true;
    if (!ReadManifest(manifest_path, &manifest, &err)) {
        status.error = err;
        return status;
    }
    status.release_id = manifest.release_id;
    status.rom_sha256 = manifest.rom_sha256;
    status.assets = manifest.asset_count;
    if (!fs::exists(final_dir / "rom" / "base.nds")) {
        status.error = "installed ROM copy is missing";
        return status;
    }
    for (const ManifestEntry &e : manifest.entries) {
        if (e.kind != "asset") continue;
        const fs::path p = final_dir / "assets" / e.path;
        std::error_code ec;
        const auto sz = fs::file_size(p, ec);
        if (ec) {
            status.error = "missing asset: " + e.path;
            return status;
        }
        if (sz != e.size) {
            status.error = "asset size mismatch: " + e.path;
            return status;
        }
        if (deep) {
            std::string sha1, sha256, hash_err;
            if (!HashFile(p.string(), &sha1, &sha256, &hash_err)) {
                status.error = hash_err;
                return status;
            }
            if (sha256 != e.sha256) {
                status.error = "asset checksum mismatch: " + e.path;
                return status;
            }
        }
    }
    status.intact = true;
    return status;
}

bool RomBootstrap::Reset(const std::string &install_root, std::string *error) {
    std::error_code ec;
    fs::remove_all(fs::path(install_root) / "install", ec);
    fs::remove_all(fs::path(install_root) / "install.tmp", ec);
    if (ec) {
        if (error) *error = ec.message();
        return false;
    }
    return true;
}

}  // namespace hgport
