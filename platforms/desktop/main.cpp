/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal/hal_desktop.h"
#include "sdl_display.h"
#include <app.h>
#include <memory>

int main()
{
    SdlDisplay display;
    if (!display.open()) {
        return 1;
    }
    auto renderer = std::make_unique<tab5::Renderer>(display, display.surface());
    hal::Inject(std::make_unique<HalDesktop>());
    {
        tab5::App app(*GetHAL(), display, *renderer);
        while (app.update()) {
            SDL_Delay(4);
        }
    }
    hal::Destroy();
    return 0;
}
