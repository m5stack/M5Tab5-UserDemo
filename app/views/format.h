#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

namespace tab5 {

inline std::string format_time(const std::tm& time)
{
    char text[40];
    std::snprintf(text, sizeof(text), "%d:%02d:%02d", time.tm_hour, time.tm_min, time.tm_sec);
    return text;
}

inline std::string format_date(const std::tm& time)
{
    char text[40];
    std::snprintf(text, sizeof(text), "%d/%d/%d", time.tm_year + 1900, time.tm_mon + 1, time.tm_mday);
    return text;
}

inline std::string format_power(float value, char unit)
{
    char text[48];
    std::snprintf(text, sizeof(text), "%.2f%c", static_cast<double>(value), unit);
    return text;
}

inline std::string format_axis(char axis, float value)
{
    char text[48];
    // Suppress the flickering sign of readings that round to zero.
    if (std::abs(value) < 0.05f) value = 0.f;
    // The IMU font gives a leading space the same advance as a minus sign.
    std::snprintf(text, sizeof(text), "%c:% .1f", axis, static_cast<double>(value));
    return text;
}

inline std::string format_address(uint8_t address)
{
    char text[3];
    std::snprintf(text, sizeof(text), "%02X", static_cast<unsigned>(address));
    return text;
}

}  // namespace tab5
