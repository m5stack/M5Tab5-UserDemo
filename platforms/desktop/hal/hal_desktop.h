/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <common/simulated_hal.h>

class HalDesktop : public SimulatedHal {
public:
    ~HalDesktop() override;

    std::string type() override
    {
        return "Desktop";
    }

    void delay(uint32_t ms) override;
    uint32_t millis() override;
    void audioPlay(std::vector<int16_t>& data, bool async = true) override;

    bool mountSdCard() override;
    std::vector<FileEntry_t> scanSdCard(const std::string& dirPath) override;

private:
    uint32_t _audio_device  = 0;
    bool _audio_initialized = false;
};
