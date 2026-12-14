/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <lvgl.h>
#include <hal/board_variant.h>

// Shared by both board variants.
LV_IMG_DECLARE(mouse_cursor);
LV_IMG_DECLARE(internal_i2c_dev_chart);
LV_IMG_DECLARE(porta_i2c_dev_chart);
LV_IMG_DECLARE(porta_i2c_ext5v_on);

// Launcher artwork per board variant. Only one set is referenced by a build, so the other set is
// dropped by the linker. The *_tab5x overlays are cut for the Tab5X background color; do not mix
// them with the Tab5 background or the other way round.
#if TAB5_BOARD_TAB5X
LV_IMG_DECLARE(launcher_bg_tab5x);
LV_IMG_DECLARE(sw_chg_off_tab5x);
LV_IMG_DECLARE(sw_chg_on_tab5x);
LV_IMG_DECLARE(sw_off_tab5x);
LV_IMG_DECLARE(sw_on_tab5x);
LV_IMG_DECLARE(sw_qc_off_tab5x);
LV_IMG_DECLARE(sw_qc_on_tab5x);
LV_IMG_DECLARE(sw_rf_h_tab5x);
LV_IMG_DECLARE(sw_rf_l_tab5x);
LV_IMG_DECLARE(sw_s_off_tab5x);
LV_IMG_DECLARE(sw_s_on_tab5x);
LV_IMG_DECLARE(arrow_state_on_tab5x);
LV_IMG_DECLARE(chg_arrow_down_tab5x);
LV_IMG_DECLARE(chg_arrow_up_tab5x);
LV_IMG_DECLARE(logo_tab_tab5x);
LV_IMG_DECLARE(logo_5x_tab5x);
#else
LV_IMG_DECLARE(launcher_bg);
LV_IMG_DECLARE(sw_chg_off);
LV_IMG_DECLARE(sw_chg_on);
LV_IMG_DECLARE(sw_off);
LV_IMG_DECLARE(sw_on);
LV_IMG_DECLARE(sw_qc_off);
LV_IMG_DECLARE(sw_qc_on);
LV_IMG_DECLARE(sw_rf_h);
LV_IMG_DECLARE(sw_rf_l);
LV_IMG_DECLARE(arrow_state_on);
LV_IMG_DECLARE(chg_arrow_down);
LV_IMG_DECLARE(chg_arrow_up);
LV_IMG_DECLARE(logo_tab);
LV_IMG_DECLARE(logo_5);
#endif
