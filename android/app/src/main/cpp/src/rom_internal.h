// Internal Nitro filesystem parsers, shared with the host test suite.
// Not part of the public JNI surface.
#ifndef HGPORT_ROM_INTERNAL_H
#define HGPORT_ROM_INTERNAL_H

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace hgport {
namespace detail {

struct FatEntry {
    uint32_t start = 0;
    uint32_t end = 0;
};

struct FntDir {
    uint32_t contents_offset = 0;
    uint16_t first_file = 0;
    uint16_t parent = 0;
};

struct RomFile {
    uint32_t id = 0;
    std::string path;
    uint32_t start = 0;
    uint32_t end = 0;
};

// Parses the FNT blob (as at header->fnt_offset) and rebuilds every path.
bool ParseFnt(const std::vector<uint8_t> &fnt, std::vector<RomFile> *out, std::string *error);

struct NarcMember {
    std::string name;
    uint32_t start = 0;  // relative to the GMIF payload
    uint32_t end = 0;
};

struct NarcIndex {
    uint64_t data_start = 0;  // absolute file offset of the GMIF payload
    std::vector<NarcMember> members;
    bool named = false;
};

// Parses the NARC container at `base` inside an already-open ROM file.
bool ParseNarc(FILE *rom, uint64_t base, uint64_t rom_size, NarcIndex *out, std::string *error);

}  // namespace detail
}  // namespace hgport

#endif  // HGPORT_ROM_INTERNAL_H
