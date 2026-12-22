#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace bananads {
inline bool use_dsi(const std::string& want, const uint8_t* rom, size_t length) {
    if (want == "dsi") return true;
    if (want == "ds" || length <= 0x12) return false;
    // Unit 2 includes ordinary DSi-enhanced cartridges. Only the DSiWare title category requires a DSi.
    constexpr uint8_t dsiware[] = {4, 0, 3, 0};  // high word of the title ID, little endian
    return rom[0x12] == 3 || (rom[0x12] == 2 && length >= 0x238 &&
                              std::memcmp(rom + 0x234, dsiware, sizeof dsiware) == 0);
}

inline bool keep_nand_region(bool user_nand, uint8_t region, uint32_t title_mask) {
    return user_nand && region < 32 && (title_mask & (1u << region));
}
}  // namespace bananads
