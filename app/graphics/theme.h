#pragma once

#include <assets/fonts/montserrat_16.h>
#include <assets/fonts/montserrat_18.h>
#include <assets/fonts/montserrat_22.h>
#include <assets/fonts/montserrat_24.h>
#include <assets/fonts/montserrat_28.h>
#include <assets/fonts/montserrat_36.h>

namespace tab5::theme {

inline constexpr auto& body   = Montserrat22;
inline constexpr auto panel   = mcui::render::Color::FromHex(0x232323);
inline constexpr auto control = mcui::render::Color::FromHex(0x282b30);
inline constexpr auto text    = mcui::render::Color::FromHex(0xfafafa);
inline constexpr auto title   = mcui::render::Color::FromHex(0xd8d8d8);
inline constexpr auto folder  = mcui::render::Color::FromHex(0xfdbe1a);
inline constexpr auto file    = mcui::render::Color::FromHex(0x43d2ff);

inline constexpr auto viewfinder  = mcui::render::Color::FromHex(0x131313);
inline constexpr uint32_t imuPink = 0xff589d;

}  // namespace tab5::theme
