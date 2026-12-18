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

void HalDesktop::openAudio()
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
        spec.samples  = 512;
        _audio_device = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
        if (!_audio_device) {
            APP_LOGE(_tag, "Open audio: %s", SDL_GetError());
            return;
        }
        SDL_PauseAudioDevice(_audio_device, 0);
    }
}

void HalDesktop::audioPlay(std::vector<int16_t>& data, bool)
{
    openAudio();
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

bool HalDesktop::startMagicMusic()
{
    openAudio();
    _track_start = millis();
    if (!_audio_device) return true;
    SDL_ClearQueuedAudio(_audio_device);
    char* base      = SDL_GetBasePath();
    const auto file = std::string(base ? base : "") + "canon_in_d.wav";
    SDL_free(base);
    SDL_AudioSpec spec{};
    Uint8* pcm  = nullptr;
    Uint32 size = 0;
    if (SDL_LoadWAV(file.c_str(), &spec, &pcm, &size)) {
        std::vector<Uint8> mix(size);
        SDL_MixAudioFormat(mix.data(), pcm, spec.format, size, getSpeakerVolume() * SDL_MIX_MAXVOLUME / 100);
        SDL_FreeWAV(pcm);
        if (SDL_QueueAudio(_audio_device, mix.data(), size) == 0) _track_bytes = size;
    }
    if (!_track_bytes) APP_LOGE(_tag, "Silent playback: %s", SDL_GetError());
    return true;
}

int HalDesktop::magicMusicMs()
{
    if (!_track_bytes) return (_paused_at ? _paused_at : millis()) - _track_start;
    return (_track_bytes - SDL_GetQueuedAudioSize(_audio_device)) / 192;
}

void HalDesktop::pauseMagicMusic(bool paused)
{
    if (paused)
        _paused_at = millis();
    else
        _track_start += millis() - _paused_at;
    if (!paused) _paused_at = 0;
    if (_audio_device) SDL_PauseAudioDevice(_audio_device, paused);
}

void HalDesktop::stopMagicMusic()
{
    if (_audio_device) {
        SDL_ClearQueuedAudio(_audio_device);
        SDL_PauseAudioDevice(_audio_device, 0);
    }
    _paused_at = _track_bytes = 0;
}
