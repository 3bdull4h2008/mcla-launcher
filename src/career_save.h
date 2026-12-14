#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

namespace career_save {

inline constexpr uint32_t kXboxVersion = 14;
inline constexpr uint32_t kPlayStationVersion = 15;
inline constexpr size_t kMaxBytes = 2 * 1024 * 1024;
inline constexpr std::array<std::pair<std::string_view, size_t>, 9> kSections{{
    {"Stats", 16908}, {"LocalOptions", 254032}, {"EditorData", 42256},
    {"ColorData", 160}, {"UserVinylData", 17292}, {"RubberbandMgr", 200},
    {"Career", 200000}, {"RaceFavorites", 6400}, {"enableGps", 1}
}};

inline uint32_t readBe32(std::string_view bytes, size_t at) {
    uint32_t word = 0;
    for (size_t i = 0; i < 4; ++i) word = (word << 8) | static_cast<uint8_t>(bytes[at + i]);
    return word;
}

inline bool isXboxSave(std::string_view bytes) {
    if (bytes.size() < 8 || bytes.size() > kMaxBytes ||
        readBe32(bytes, 0) != kXboxVersion || readBe32(bytes, 4) != kSections.size()) return false;
    std::array<bool, kSections.size()> seen{};
    size_t offset = 8;
    for (size_t i = 0; i < kSections.size(); ++i) {
        if (bytes.size() - offset < 9) return false;
        const size_t nameSize = readBe32(bytes, offset);
        if (nameSize > bytes.size() - offset - 9) return false;
        const auto name = bytes.substr(offset + 4, nameSize);
        const size_t size = readBe32(bytes, offset + 5 + nameSize);
        offset += 9 + nameSize;
        if (size > bytes.size() - offset) return false;
        size_t entry = 0;
        while (entry < kSections.size() && kSections[entry].first != name) ++entry;
        if (entry == kSections.size() || seen[entry] || size != kSections[entry].second) return false;
        seen[entry] = true;
        offset += size;
    }
    return offset == bytes.size();
}

}
