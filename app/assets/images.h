#pragma once
#include <hal/board_variant.h>
#include <mooncake_ui/render/surface.h>

namespace assets {

extern const mcui::render::SurfaceView internal_i2c_dev_chart;
extern const mcui::render::SurfaceView mouse_cursor;
extern const mcui::render::SurfaceView porta_i2c_dev_chart;
extern const mcui::render::SurfaceView porta_i2c_ext5v_on;
extern const mcui::render::SurfaceView arrow_state_on;
extern const mcui::render::SurfaceView chg_arrow_down;
extern const mcui::render::SurfaceView chg_arrow_up;
extern const mcui::render::SurfaceView launcher_bg;
extern const mcui::render::SurfaceView logo_suffix;
extern const mcui::render::SurfaceView logo_tab;
extern const mcui::render::SurfaceView sw_chg_off;
extern const mcui::render::SurfaceView sw_chg_on;
extern const mcui::render::SurfaceView sw_off;
extern const mcui::render::SurfaceView sw_on;
extern const mcui::render::SurfaceView sw_qc_off;
extern const mcui::render::SurfaceView sw_qc_on;
extern const mcui::render::SurfaceView sw_rf_h;
extern const mcui::render::SurfaceView sw_rf_l;
#if TAB5_BOARD_TAB5X
extern const mcui::render::SurfaceView sw_s_off;
extern const mcui::render::SurfaceView sw_s_on;
#endif

}  // namespace assets
