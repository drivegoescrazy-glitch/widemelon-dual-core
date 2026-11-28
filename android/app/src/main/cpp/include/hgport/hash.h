// SHA-256 / SHA-1 used by the ROM bootstrap and install manifest.
// Self-contained so the native core has no external crypto dependency.
#ifndef HGPORT_HASH_H
#define HGPORT_HASH_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace hgport {

class Sha256 {
public:
    Sha256();
    void Update(const void *data, size_t len);
    // Finalizes and returns the lowercase hex digest.
    std::string HexFinal();
    void RawFinal(uint8_t out[32]);

private:
    void Block(const uint8_t *p);
    uint32_t h_[8];
    uint64_t bits_;
    uint8_t buf_[64];
    size_t buf_len_;
    bool finalized_;
};

class Sha1 {
public:
    Sha1();
    void Update(const void *data, size_t len);
    std::string HexFinal();

private:
    void Block(const uint8_t *p);
    uint32_t h_[5];
    uint64_t bits_;
    uint8_t buf_[64];
    size_t buf_len_;
    bool finalized_;
};

std::string Sha256Hex(const void *data, size_t len);
std::string Sha1Hex(const void *data, size_t len);
// Streams a file (or a byte range of it) through both hashes.
bool HashFile(const std::string &path, std::string *sha1_hex, std::string *sha256_hex,
              std::string *error);

}  // namespace hgport

#endif  // HGPORT_HASH_H
