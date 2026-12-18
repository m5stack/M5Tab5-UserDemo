#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace tab5::web {

class Signals {
public:
    explicit Signals(uint32_t seed) : _random(seed)
    {
    }

    struct Power {
        float voltage = 7.86f;
        float current = -0.48f;
    };

    Power power(uint32_t now, uint8_t brightness)
    {
        // Battery operation at the demo's full-backlight reference point.
        // Move towards a new load slowly at the home screen's 100 ms cadence.
        if (now - _last_change >= _interval) {
            _last_change = now;
            _interval    = 2000 + _random() % 1000;
            _load_drift  = 0.018f * noise();
            _cell_drift  = 0.009f * noise();
        }
        const float load = 0.28f + 0.002f * brightness + _load_drift;
        _power.current += 0.12f * (-load - _power.current);
        // Less current drawn from the pack lets its terminal voltage recover.
        const float voltage = 7.86f + 0.18f * (0.48f + _power.current) + _cell_drift;
        _power.voltage += 0.08f * (voltage - _power.voltage);
        return _power;
    }

    void capture(std::vector<int16_t>& data, uint16_t duration_ms, float gain, bool recording, uint8_t playback_volume)
    {
        const float mic     = std::clamp(gain / 80.f, 0.f, 1.f) * (recording ? 0.78f : 0.4f);
        const float speaker = 0.13f + 0.008f * std::min<int>(playback_volume, 100);
        const std::array levels{mic, speaker, mic, mic};  // MIC-L, AEC, MIC-R, headset
        data.resize(48 * duration_ms * levels.size());
        for (std::size_t i = 0; i < data.size(); i += levels.size()) {
            for (std::size_t ch = 0; ch < levels.size(); ++ch) {
                // Band-limit each channel independently and keep its history across capture blocks.
                _filtered[ch] += 0.3f * (noise() - _filtered[ch]);
                data[i + ch] = static_cast<int16_t>(_filtered[ch] * levels[ch] * 32767.f);
            }
        }
    }

private:
    float noise()
    {
        return _noise(_random);
    }

    std::minstd_rand _random;
    std::uniform_real_distribution<float> _noise{-1.f, 1.f};
    Power _power;
    uint32_t _last_change = 0, _interval = 0;
    float _load_drift = 0, _cell_drift = 0;
    std::array<float, 4> _filtered{};
};

}  // namespace tab5::web
