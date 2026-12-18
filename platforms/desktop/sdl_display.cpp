#include "sdl_display.h"
#include <hal/board_variant.h>
#include <diagnostics.h>

using namespace mcui::render;

SdlDisplay::~SdlDisplay()
{
    if (_texture) {
        SDL_DestroyTexture(_texture);
    }
    if (_renderer) {
        SDL_DestroyRenderer(_renderer);
    }
    if (_window) {
        SDL_DestroyWindow(_window);
    }
    if (_initialized) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
}

bool SdlDisplay::open()
{
    if (_initialized) {
        return _texture != nullptr;
    }
    constexpr int width  = tab5::screen.width;
    constexpr int height = tab5::screen.height;
    _initialized         = SDL_InitSubSystem(SDL_INIT_VIDEO) == 0;
    if (_initialized) {
        _window = SDL_CreateWindow(TAB5_BOARD_NAME, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, 0);
    }
    if (_window) {
        _renderer = SDL_CreateRenderer(_window, -1, 0);
    }
    if (_renderer) {
        _texture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, width, height);
    }
    if (!_texture) {
        APP_LOGE("sdl", "Open display: %s", SDL_GetError());
        return false;
    }
    _pixels.resize(width * height);
    return true;
}

Surface SdlDisplay::surface()
{
    return Surface::FromBytes(_pixels.data(), tab5::screen.width, tab5::screen.height, tab5::screen.width * 2,
                              PixelFormat::kRgb565);
}

bool SdlDisplay::poll(hal::Input& input)
{
    using Event = hal::Input;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        const auto time = event.common.timestamp;
        switch (event.type) {
            case SDL_QUIT:
                input = {Event::Quit, time};
                return true;
            case SDL_WINDOWEVENT:
                switch (event.window.event) {
                    case SDL_WINDOWEVENT_CLOSE:
                        input = {Event::Quit, time};
                        return true;
                    case SDL_WINDOWEVENT_FOCUS_LOST:
                        input = {Event::Cancel, time};
                        return true;
                    case SDL_WINDOWEVENT_EXPOSED:
                        input = {Event::Expose, time};
                        return true;
                }
                break;
            case SDL_RENDER_DEVICE_RESET:
                if (_texture) {
                    SDL_DestroyTexture(_texture);
                }
                _texture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                                             tab5::screen.width, tab5::screen.height);
                input    = {_texture ? Event::Expose : Event::Quit, time};
                return true;
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                if (event.button.button != SDL_BUTTON_LEFT) {
                    break;
                }
                input = {event.type == SDL_MOUSEBUTTONDOWN ? Event::Down : Event::Up, time, int16_t(event.button.x),
                         int16_t(event.button.y)};
                return true;
            case SDL_MOUSEMOTION:
                if (!(event.motion.state & SDL_BUTTON_LMASK)) {
                    break;
                }
                input = {Event::Move, time, int16_t(event.motion.x), int16_t(event.motion.y)};
                return true;
        }
    }
    return false;
}

void SdlDisplay::BeginFrame(const Rect&)
{
    _frame_ok = true;
}

void SdlDisplay::Present(const Rect& area, const Surface& src)
{
    SDL_Rect region{area.x, area.y, area.width, area.height};
    if (SDL_UpdateTexture(_texture, &region, src.pixels, src.stride_bytes) != 0) {
        _frame_ok = false;
    }
}

void SdlDisplay::EndFrame()
{
    if (_frame_ok && SDL_RenderCopy(_renderer, _texture, nullptr, nullptr) == 0) {
        SDL_RenderPresent(_renderer);
    } else {
        APP_LOGE("sdl", "Present frame: %s", SDL_GetError());
        _frame_ok = false;
    }
}
