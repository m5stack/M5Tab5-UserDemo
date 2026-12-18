#pragma once

#include <cstdint>

namespace hal {

// Coordinates are always in the 1280 x 720 landscape space, including on the device.
struct Input {
    enum Kind { Down, Move, Up, Cancel, Expose, Quit, Cursor, HideCursor };

    Kind kind;
    uint32_t timeMs;
    int16_t x       = 0;
    int16_t y       = 0;
    uint8_t contact = 0;
};

class InputSource {
public:
    virtual ~InputSource()          = default;
    virtual bool poll(Input& event) = 0;
    virtual void setMultiTouch(bool enabled)
    {
    }
};

}  // namespace hal
