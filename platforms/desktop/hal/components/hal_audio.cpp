/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "../hal_desktop.h"
#include <algorithm>
#include <diagnostics.h>
#include <SDL2/SDL.h>

static constexpr char _tag[] = "audio";

HalDesktop::~HalDesktop()
{
    if (_audio_device) SDL_CloseAudioDevice(_audio_device);
    if (_audio_initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void HalDesktop::audioPlay(std::vector<int16_t>& data, bool)
{
    if (!_audio_initialized) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            APP_LOGE(_tag, "Initialize audio: %s", SDL_GetError());
            return;
        }
        _audio_initialized = true;
        SDL_AudioSpec spec{};
        spec.freq     = 48000;
        spec.format   = AUDIO_S16SYS;
        spec.channels = 2;
        spec.samples  = 4096;
        _audio_device = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
        if (!_audio_device) {
            APP_LOGE(_tag, "Open audio: %s", SDL_GetError());
            return;
        }
        SDL_PauseAudioDevice(_audio_device, 0);
    }
    if (!_audio_device || data.empty()) return;

    // SDL copies the samples before returning and plays its own queue asynchronously.
    std::vector<int16_t> adjusted(data.size());
    const float scale = getSpeakerVolume() / 100.f;
    std::transform(data.begin(), data.end(), adjusted.begin(),
                   [scale](int16_t v) { return static_cast<int16_t>(v * scale); });
    if (SDL_QueueAudio(_audio_device, adjusted.data(), adjusted.size() * sizeof(int16_t)) < 0) {
        APP_LOGE(_tag, "Queue audio: %s", SDL_GetError());
    }
}
