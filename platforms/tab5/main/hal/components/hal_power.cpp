/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal/hal_esp32.h"
#include <esp_log.h>
#include <driver/gpio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <bsp/m5stack_tab5.h>
#include <esp_sleep.h>
#include <esp_check.h>
#include <esp_pm.h>
#include <input/device.h>

static constexpr char _tag[] = "power";

void HalEsp32::updatePowerMonitorData()
{
    powerMonitorData.busVoltage   = ina226.readBusVoltage();
    powerMonitorData.shuntVoltage = ina226.readShuntVoltage();
    powerMonitorData.busPower     = ina226.readBusPower();
    powerMonitorData.shuntCurrent = ina226.readShuntCurrent();
}

void HalEsp32::setChargeQcEnable(bool enable)
{
    _charge_qc_enable = enable;
    ESP_LOGI(_tag, "set charge qc enable: %s", _charge_qc_enable ? "true" : "false");
    bsp_set_charge_qc_en(_charge_qc_enable);
}

bool HalEsp32::getChargeQcEnable()
{
    return _charge_qc_enable;
}

void HalEsp32::setChargeEnable(bool enable)
{
    _charge_enable = enable;
    ESP_LOGI(_tag, "set charge enable: %s", _charge_enable ? "true" : "false");
    bsp_set_charge_en(_charge_enable);
}

bool HalEsp32::getChargeEnable()
{
    return _charge_enable;
}

void HalEsp32::setUsb5vEnable(bool enable)
{
    _usba_5v_enable = enable;
    ESP_LOGI(_tag, "set usb 5v enable: %s", _usba_5v_enable ? "true" : "false");
    bsp_set_usb_5v_en(_usba_5v_enable);
}

bool HalEsp32::getUsb5vEnable()
{
    return _usba_5v_enable;
}

void HalEsp32::setExt5vEnable(bool enable)
{
    _ext_5v_enable = enable;
    ESP_LOGI(_tag, "set ext 5v enable: %s", _ext_5v_enable ? "true" : "false");
    bsp_set_ext_5v_en(_ext_5v_enable);
}

bool HalEsp32::getExt5vEnable()
{
    return _ext_5v_enable;
}

void HalEsp32::setExtPort1PowerEnable(bool enable)
{
#if TAB5_BOARD_TAB5X
    _ext_port1_power_enable = enable;
    ESP_LOGI(_tag, "set ext port1 power enable: %s", _ext_port1_power_enable ? "true" : "false");
    bsp_set_ext_port1_power_en(_ext_port1_power_enable);
#else
    // Tab5 has no Ext.Port1 power switch; the expander pin is not wired to it.
    (void)enable;
#endif
}

bool HalEsp32::getExtPort1PowerEnable()
{
    return _ext_port1_power_enable;
}

void HalEsp32::powerOff()
{
    ESP_LOGI(_tag, "power off");

    playShutdownSfx();
    setBacklightEnabled(false);

    delay(100);
    const uint32_t audio_wait_start = millis();
    while (1) {
        const auto state = getMusicPlayTestState();
        if (state == hal::HalBase::MUSIC_PLAY_IDLE || state == hal::HalBase::MUSIC_PLAY_ERROR ||
            millis() - audio_wait_start >= 5000) {
            break;
        }
        delay(100);
    }

    bsp_generate_poweroff_signal();
}

void HalEsp32::sleepAndTouchWakeup()
{
    ESP_LOGI(_tag, "sleep and touch wakeup");

    setBacklightEnabled(false);
    tab5::input().waitForWake();
    delay(500);
    setBacklightEnabled(true);
}

void HalEsp32::sleepAndRtcWakeup()
{
    ESP_LOGI(_tag, "start sleep and rtc wakeup");

    clearRtcIrq();
    clearImuIrq();

    delay(200);

    ESP_LOGI(_tag, "set rtc alarm");
    struct tm time;
    rx8130.getTime(&time);
    time.tm_hour = 0;
    time.tm_min  = 1;
    time.tm_sec  = 49;
    rx8130.setTime(&time);
    time.tm_hour = 0;
    time.tm_min  = 2;
    time.tm_sec  = 0;
    rx8130.setAlarmIrq(&time);

    // delay(800);
    powerOff();
    while (1) {
        delay(100);
    }
}
