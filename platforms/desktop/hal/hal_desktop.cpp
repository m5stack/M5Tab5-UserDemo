/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal_desktop.h"
#include <SDL2/SDL.h>
#include <filesystem>

void HalDesktop::delay(uint32_t ms)
{
    SDL_Delay(ms);
}

uint32_t HalDesktop::millis()
{
    return SDL_GetTicks();
}

bool HalDesktop::mountSdCard()
{
    return true;
}

std::vector<hal::HalBase::FileEntry_t> HalDesktop::scanSdCard(const std::string& dirPath)
{
    std::filesystem::path path(dirPath);
    std::vector<hal::HalBase::FileEntry_t> file_entries;
    for (const auto& entry : std::filesystem::directory_iterator(path)) {
        file_entries.push_back({entry.path().filename().string(), entry.is_directory()});
    }
    return file_entries;
}
