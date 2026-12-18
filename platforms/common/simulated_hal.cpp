/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "simulated_hal.h"
#include <algorithm>
#include <cmath>
#include <diagnostics.h>
#include <random>

static constexpr char _tag[] = "hal";

void SimulatedHal::init()
{
    // The second board starts when selected, possibly long after the page loads.
    _boot_ms = millis();
}

hal::HalBase::ChipInfo SimulatedHal::getChipInfo()
{
    return {.revision   = TAB5_BOARD_TAB5X ? 302 : 103,
            .cores      = 2,
            .cpuMHz     = TAB5_BOARD_TAB5X ? 400 : 360,
            .psramMHz   = TAB5_BOARD_TAB5X ? 250 : 200,
            .psramBytes = 32 * 1024 * 1024,
            .flashBytes = 16 * 1024 * 1024};
}

hal::HalBase::SystemStatus SimulatedHal::getSystemStatus()
{
    // Model an idle board. Host or Wasm heap sizes have no relation to the P4.
    return {.uptimeSeconds = (millis() - _boot_ms) / 1000,
            .psramFree     = 11264 * 1024,
            .internalTotal = 416 * 1024,
            .internalFree  = (TAB5_BOARD_TAB5X ? 136u : 104u) * 1024};
}

int SimulatedHal::getCpuTemp()
{
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_real_distribution<> dis(0.99, 1.01);

    return dis(gen) * 45.0f;
}

/* -------------------------------------------------------------------------- */
/*                                   Display                                  */
/* -------------------------------------------------------------------------- */
void SimulatedHal::setDisplayBrightness(uint8_t brightness)
{
    _current_lcd_brightness = std::clamp((int)brightness, 0, 100);
    APP_LOGI(_tag, "set display brightness: %d%%", _current_lcd_brightness);
}

uint8_t SimulatedHal::getDisplayBrightness()
{
    return _current_lcd_brightness;
}

/* -------------------------------------------------------------------------- */
/*                                Power monitor                               */
/* -------------------------------------------------------------------------- */
void SimulatedHal::updatePowerMonitorData()
{
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_real_distribution<> dis(0.95, 1.0);

    powerMonitorData.busVoltage   = dis(gen) * 8.0f;
    powerMonitorData.shuntCurrent = -dis(gen) * 0.5f;
}

/* -------------------------------------------------------------------------- */
/*                                     IMU                                    */
/* -------------------------------------------------------------------------- */
std::time_t SimulatedHal::wallTime()
{
    return std::time(nullptr) + _rtc_offset;
}

void SimulatedHal::setRtcTime(tm time)
{
    time.tm_isdst = -1;
    auto target   = std::mktime(&time);
    if (target != -1) _rtc_offset = target - std::time(nullptr);
}

void SimulatedHal::updateImuData()
{
    // Desktop rests face up. The Web app overrides this with its live pose.
    imuData = {.accelZ = 1.f};
}

/* -------------------------------------------------------------------------- */
/*                                    Power                                   */
/* -------------------------------------------------------------------------- */
void SimulatedHal::setChargeQcEnable(bool enable)
{
    _charge_qc_enable = enable;
    APP_LOGI(_tag, "set charge qc enable: %s", _charge_qc_enable ? "true" : "false");
}

bool SimulatedHal::getChargeQcEnable()
{
    return _charge_qc_enable;
}

void SimulatedHal::setChargeEnable(bool enable)
{
    _charge_enable = enable;
    APP_LOGI(_tag, "set charge enable: %s", _charge_enable ? "true" : "false");
}

bool SimulatedHal::getChargeEnable()
{
    return _charge_enable;
}

void SimulatedHal::setUsb5vEnable(bool enable)
{
    _usba_5v_enable = enable;
    APP_LOGI(_tag, "set usb5v enable: %s", _usba_5v_enable ? "true" : "false");
}

bool SimulatedHal::getUsb5vEnable()
{
    return _usba_5v_enable;
}

void SimulatedHal::setExt5vEnable(bool enable)
{
    _ext_5v_enable = enable;
    APP_LOGI(_tag, "set ext5v enable: %s", _ext_5v_enable ? "true" : "false");
}

bool SimulatedHal::getExt5vEnable()
{
    return _ext_5v_enable;
}

void SimulatedHal::setExtPort1PowerEnable(bool enable)
{
#if TAB5_BOARD_TAB5X
    _ext_port1_power_enable = enable;
    APP_LOGI(_tag, "set ext port1 power enable: %s", _ext_port1_power_enable ? "true" : "false");
#else
    (void)enable;
#endif
}

bool SimulatedHal::getExtPort1PowerEnable()
{
    return _ext_port1_power_enable;
}

void SimulatedHal::setExtAntennaEnable(bool enable)
{
    _ext_antenna_enable = enable;
    APP_LOGI(_tag, "set ext antenna enable: %s", _ext_antenna_enable ? "true" : "false");
}

bool SimulatedHal::getExtAntennaEnable()
{
    return _ext_antenna_enable;
}

/* -------------------------------------------------------------------------- */
/*                                  Interface                                 */
/* -------------------------------------------------------------------------- */
bool SimulatedHal::usbCDetect()
{
    // return rand() % 2 == 0;
    return false;
}

bool SimulatedHal::usbADetect()
{
    // return rand() % 2 == 0;
    return false;
}

bool SimulatedHal::headPhoneDetect()
{
    // return rand() % 2 == 0;
    return false;
}

std::vector<uint8_t> SimulatedHal::i2cScan(bool isInternal)
{
    // Random 6 addrs
    std::vector<uint8_t> addrs;
    for (int i = 0; i < 6; i++) {
        addrs.push_back(rand() % 128);
    }
    return addrs;
}

/* -------------------------------------------------------------------------- */
/*                                UART monitor                                */
/* -------------------------------------------------------------------------- */
void SimulatedHal::uartMonitorSend(std::string, bool)
{
    if (_uart_remaining) return;
    _uart_tick      = millis();
    _uart_remaining = 6;
}

std::string SimulatedHal::uartMonitorRead()
{
    std::string data;
    const auto now = millis();
    while (_uart_remaining && now - _uart_tick >= 1000) {
        data += "[2025-04-24 14:32:38.111] [info] [panel-com] recv msg: 32\n";
        _uart_tick += 1000;
        --_uart_remaining;
    }
    return data;
}

/* -------------------------------------------------------------------------- */
/*                                    Audio                                   */
/* -------------------------------------------------------------------------- */
void SimulatedHal::setSpeakerVolume(uint8_t volume)
{
    _current_speaker_volume = std::clamp((int)volume, 0, 100);
    APP_LOGI("audio", "set speaker volume: %d%%", _current_speaker_volume);
}

uint8_t SimulatedHal::getSpeakerVolume()
{
    return _current_speaker_volume;
}

void SimulatedHal::audioRecord(std::vector<int16_t>& data, uint16_t durationMs, float gain)
{
    const uint32_t sampleRate   = 48000;
    const uint32_t channels     = 4;
    const float frequency       = 500.0f;
    const uint32_t totalSamples = (sampleRate * durationMs) / 1000;

    data.clear();
    data.reserve(totalSamples * channels);

    for (uint32_t i = 0; i < totalSamples; ++i) {
        float t             = static_cast<float>(i) / sampleRate;
        float sample        = std::sin(2.0f * M_PI * frequency * t);
        int16_t sampleInt16 = static_cast<int16_t>(sample * 32767);
        for (int ch = 0; ch < channels; ++ch) {
            data.push_back(sampleInt16);
        }
    }
}

void SimulatedHal::startDualMicRecordTest()
{
    if (getDualMicRecordTestState() == MIC_TEST_IDLE) _record_started = millis();
}

hal::HalBase::MicTestState_t SimulatedHal::getDualMicRecordTestState()
{
    if (!_record_started) return MIC_TEST_IDLE;
    const auto elapsed = millis() - *_record_started;
    if (elapsed < 3000) return MIC_TEST_RECORDING;
    if (elapsed < 6000) return MIC_TEST_PLAYING;
    _record_started.reset();
    return MIC_TEST_IDLE;
}

void SimulatedHal::startHeadphoneMicRecordTest()
{
    startDualMicRecordTest();
}

hal::HalBase::MicTestState_t SimulatedHal::getHeadphoneMicRecordTestState()
{
    return getDualMicRecordTestState();
}

void SimulatedHal::startPlayMusicTest()
{
    if (getMusicPlayTestState() == MUSIC_PLAY_IDLE) _music_started = millis();
}

hal::HalBase::MusicPlayState_t SimulatedHal::getMusicPlayTestState()
{
    if (_music_started && millis() - *_music_started >= 5000) _music_started.reset();
    return _music_started ? MUSIC_PLAY_PLAYING : MUSIC_PLAY_IDLE;
}

void SimulatedHal::stopPlayMusicTest()
{
    _music_started.reset();
}
