/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "view.h"
#include <algorithm>
#include <lvgl.h>
#include <hal/hal.h>
#include <mooncake_log.h>
#include <smooth_ui_toolkit.hpp>
#include <smooth_lvgl.hpp>
#include <apps/utils/audio/audio.h>

using namespace launcher_view;
using namespace smooth_ui_toolkit;
using namespace smooth_ui_toolkit::lvgl_cpp;

static const std::string _tag = "panel-spk-vol";

// LV_ALIGN_CENTER offsets matching the button artwork of each background.
#if TAB5_BOARD_TAB5X
static constexpr int16_t _label_pos_x    = 601;
static constexpr int16_t _label_pos_y    = 242;
static constexpr int16_t _btn_up_pos_x   = 501;
static constexpr int16_t _btn_up_pos_y   = 313;
static constexpr int16_t _btn_down_pos_x = 592;
static constexpr int16_t _btn_down_pos_y = 313;
static constexpr int16_t _btn_w          = 86;
static constexpr int16_t _btn_h          = 86;
#else
static constexpr int16_t _label_pos_x    = 606;
static constexpr int16_t _label_pos_y    = 247;
static constexpr int16_t _btn_up_pos_x   = 505;
static constexpr int16_t _btn_up_pos_y   = 314;
static constexpr int16_t _btn_down_pos_x = 599;
static constexpr int16_t _btn_down_pos_y = 314;
static constexpr int16_t _btn_w          = 81;
static constexpr int16_t _btn_h          = 85;
#endif

static constexpr int16_t _midi_up   = 64 + 24;
static constexpr int16_t _midi_down = 60 + 24;
static constexpr int16_t _midi_top  = 64 + 8 + 24;

void PanelSpeakerVolume::init()
{
    _label_volume = std::make_unique<Label>(lv_screen_active());
    _label_volume->align(LV_ALIGN_CENTER, _label_pos_x, _label_pos_y);
    _label_volume->setTextFont(&lv_font_montserrat_24);
    _label_volume->setTextColor(lv_color_hex(0xFEFEFE));
    _label_volume->setText(fmt::format("{}", GetHAL()->getSpeakerVolume()));

    _btn_up = std::make_unique<Container>(lv_screen_active());
    _btn_up->align(LV_ALIGN_CENTER, _btn_up_pos_x, _btn_up_pos_y);
    _btn_up->setSize(_btn_w, _btn_h);
    _btn_up->setOpa(0);
    _btn_up->onClick().connect([&]() {
        // Animation
        _label_y_anim.teleport(_label_pos_y - 8);
        _label_y_anim = _label_pos_y;

        // SFX
        if (GetHAL()->getSpeakerVolume() >= 100) {
            audio::play_tone_from_midi(_midi_top);
            return;
        }

        // Update volume
        int target = GetHAL()->getSpeakerVolume();
        target     = std::clamp(target + 20, 0, 100);
        GetHAL()->setSpeakerVolume(target);
        _label_volume->setText(fmt::format("{}", GetHAL()->getSpeakerVolume()));

        audio::play_tone_from_midi(_midi_up);
    });

    _btn_down = std::make_unique<Container>(lv_screen_active());
    _btn_down->align(LV_ALIGN_CENTER, _btn_down_pos_x, _btn_down_pos_y);
    _btn_down->setSize(_btn_w, _btn_h);
    _btn_down->setOpa(0);
    _btn_down->onClick().connect([&]() {
        // Animation
        _label_y_anim.teleport(_label_pos_y + 8);
        _label_y_anim = _label_pos_y;

        // SFX
        if (GetHAL()->getSpeakerVolume() <= 0) {
            return;
        }
        audio::play_tone_from_midi(_midi_down);

        // Update volume
        int target = GetHAL()->getSpeakerVolume();
        target     = std::clamp(target - 20, 0, 100);
        GetHAL()->setSpeakerVolume(target);
        _label_volume->setText(fmt::format("{}", GetHAL()->getSpeakerVolume()));
    });

    _label_y_anim.easingOptions().duration = 0.2;
    _label_y_anim.teleport(_label_pos_y);
}

void PanelSpeakerVolume::update(bool isStacked)
{
    if (!_label_y_anim.done()) {
        _label_volume->setY(_label_y_anim);
    }
}
