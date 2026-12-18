#pragma once

#include <cstdint>
#include <optional>

namespace tab5::settings {

inline constexpr char brightness[] = "brightness";
inline constexpr char volume[]     = "volume";

bool init();
std::optional<uint8_t> read(const char* key, uint8_t minimum);
void write(const char* key, uint8_t value);

}  // namespace tab5::settings
