/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <hal/hal.h>
#include <optional>

class SimulatedHal : public hal::HalBase {
public:
    void init() override;
    int getCpuTemp() override;
    ChipInfo getChipInfo() override;
    SystemStatus getSystemStatus() override;

    void setDisplayBrightness(uint8_t brightness) override;
    uint8_t getDisplayBrightness() override;

    void setSpeakerVolume(uint8_t volume) override;
    uint8_t getSpeakerVolume() override;
    void audioRecord(std::vector<int16_t>& data, uint16_t durationMs, float gain = 80.0f) override;
    void startDualMicRecordTest() override;
    MicTestState_t getDualMicRecordTestState() override;
    void startHeadphoneMicRecordTest() override;
    MicTestState_t getHeadphoneMicRecordTestState() override;
    void startPlayMusicTest() override;
    MusicPlayState_t getMusicPlayTestState() override;
    void stopPlayMusicTest() override;

    void updatePowerMonitorData() override;
    void setChargeQcEnable(bool enable) override;
    bool getChargeQcEnable() override;
    void setChargeEnable(bool enable) override;
    bool getChargeEnable() override;
    void setUsb5vEnable(bool enable) override;
    bool getUsb5vEnable() override;
    void setExt5vEnable(bool enable) override;
    bool getExt5vEnable() override;
    void setExtPort1PowerEnable(bool enable) override;
    bool getExtPort1PowerEnable() override;

    std::time_t wallTime() override;
    void setRtcTime(tm time) override;
    void updateImuData() override;

    void setExtAntennaEnable(bool enable) override;
    bool getExtAntennaEnable() override;

    bool usbCDetect() override;
    bool usbADetect() override;
    bool headPhoneDetect() override;
    std::vector<uint8_t> i2cScan(bool isInternal) override;

    std::string uartMonitorRead() override;
    void uartMonitorSend(std::string msg, bool newLine = true) override;

private:
    uint32_t _boot_ms       = 0;
    std::time_t _rtc_offset = 0;
    std::optional<uint32_t> _record_started;
    std::optional<uint32_t> _music_started;
    uint32_t _uart_tick             = 0;
    int _uart_remaining             = 0;
    uint8_t _current_lcd_brightness = 100;
    uint8_t _current_speaker_volume = 60;
    bool _charge_qc_enable          = false;
    bool _charge_enable             = true;
    bool _ext_5v_enable             = true;
    bool _ext_port1_power_enable    = false;
    bool _usba_5v_enable            = true;
    bool _ext_antenna_enable        = false;
};
