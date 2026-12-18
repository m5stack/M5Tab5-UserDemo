#pragma once

#include <widgets/overlay.h>

namespace tab5 {

// The device can bake these placeholders before a panel instance exists.
inline constexpr PopupStyle rtcStyle{
    .source        = centered(436, -219, 75, 75),
    .target        = centered(214, 85, 800, 480),
    .skeleton      = Skeleton::Calendar,
    .retainPreview = true,
};

inline constexpr PopupStyle sdCardStyle{centered(-46, 300, 75, 75), centered(-40, 43, 566, 411), Skeleton::List};

inline constexpr PopupStyle powerStyles[] = {
    {.source   = centered(562, -319, 146, 70),
     .target   = centered(123, -200, 703, 291),
     .skeleton = Skeleton::Dialog,
     .fill     = 0xb14948,
     .border   = 0x783a39,
     .accent   = 0x842b2b},
    {.source   = centered(562, -245, 146, 70),
     .target   = centered(123, -200, 703, 291),
     .skeleton = Skeleton::Dialog,
     .fill     = 0x6b6d48,
     .border   = 0x54553d,
     .accent   = 0x414326},
    {.source   = centered(562, -172, 146, 70),
     .target   = centered(123, -163, 703, 291),
     .skeleton = Skeleton::Dialog,
     .fill     = 0xaa8766,
     .border   = 0x896b4d,
     .accent   = 0x694528},
    {.source   = centered(562, -98, 146, 70),
     .target   = centered(123, -116, 703, 291),
     .skeleton = Skeleton::Dialog,
     .fill     = 0x637991,
     .border   = 0x435a73,
     .accent   = 0x2f4865},
};

inline constexpr PopupStyle i2cStyle{
    .source   = TAB5_BOARD_TAB5X ? centered(-598, 180, 75, 75) : centered(-505, 229, 75, 75),
    .target   = centered(-356, -12, 512, 356),
    .skeleton = Skeleton::Grid,
    .fill     = 0x1a1a1a,
};

inline constexpr PopupStyle gpioStyle{
    .source        = centered(413, -115, 75, 75),
    .target        = centered(-438, 68, 273, 380),
    .skeleton      = Skeleton::Pins,
    .retainPreview = true,
    .secondary     = centered(183, -15, 520, 547),
};

inline constexpr PopupStyle serialStyle{centered(497, 5, 75, 75), centered(60, 0, 643, 435), Skeleton::Console};
inline constexpr PopupStyle dualMicStyle{centered(-154, -318, 75, 75), centered(-215, -217, 670, 171),
                                         Skeleton::Stereo};
inline constexpr PopupStyle headphoneStyle{centered(-310, 301, 75, 75), centered(-289, 130, 403, 208), Skeleton::Audio};
inline constexpr PopupStyle musicStyle{centered(225, 279, 75, 75), centered(236, 116, 413, 204), Skeleton::Music};
inline constexpr PopupStyle cameraStyle{centered(598, 0, 74, 74), centered(141, 0, 800, 480), Skeleton::Preview};

inline constexpr PopupStyle chipStyle(mcui::render::Rect source)
{
    return {.source = source, .target = centered(0, -120, 560, 344), .skeleton = Skeleton::Chip};
}
inline constexpr auto p4Style    = chipStyle(centered(0, 163 + TAB5_BOARD_TAB5X, 122, 122));
inline constexpr auto flashStyle = chipStyle(centered(170, 160 + TAB5_BOARD_TAB5X, 52, 36));
inline constexpr auto psramStyle = chipStyle(centered(170, 207 + TAB5_BOARD_TAB5X, 52, 36));
inline constexpr PopupStyle imuStyle{centered(371, 198 + TAB5_BOARD_TAB5X, 140, 140), centered(244, -99, 648, 348),
                                     Skeleton::Imu};

}  // namespace tab5
