#pragma once

#include <mooncake_ui/kit/number_flow.h>
#include <mooncake_ui/render/canvas.h>
#include <ctime>
#include <string>

namespace tab5 {

class HomeClock {
public:
    bool update(uint32_t now, std::time_t wallTime, bool snap);
    bool draw(mcui::render::Canvas& canvas) const;

private:
    mcui::kit::NumberFlowState _flow;
    std::string _date;
    std::time_t _second = 0;
    uint32_t _last_step = 0;
    int _previous       = 0;
};

}  // namespace tab5
