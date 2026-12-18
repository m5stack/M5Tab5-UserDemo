#pragma once

#include <hal/input.h>
#include <graphics/renderer.h>
#include <SDL2/SDL.h>
#include <vector>

class SdlDisplay final : public tab5::Display, public hal::InputSource {
public:
    SdlDisplay() = default;
    ~SdlDisplay() override;
    SdlDisplay(const SdlDisplay&)            = delete;
    SdlDisplay& operator=(const SdlDisplay&) = delete;

    bool open();
    tab5::render::Surface surface();
    bool poll(hal::Input& input) override;
    void BeginFrame(const tab5::render::Rect&) override;
    void Present(const tab5::render::Rect& area, const tab5::render::Surface& src) override;
    void EndFrame() override;

    bool presented() const override
    {
        return _frame_ok;
    }

private:
    SDL_Window* _window     = nullptr;
    SDL_Renderer* _renderer = nullptr;
    SDL_Texture* _texture   = nullptr;
    std::vector<uint16_t> _pixels;
    bool _initialized = false;
    bool _frame_ok    = false;
};
