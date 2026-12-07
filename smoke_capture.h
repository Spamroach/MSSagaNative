#pragma once
#include <stdexcept>
#include <SDL3/SDL.h>

// Read the entire back buffer, including the bars outside the logical viewport.
inline void capture_presentation(SDL_Renderer* r, const char* file) {
    if (!file || !SDL_getenv("MSSAGA_SMOKE_SHOTS")) return;
    auto check = [](bool ok) { if (!ok) throw std::runtime_error(SDL_GetError()); };
    int w, h;
    SDL_RendererLogicalPresentation mode;
    check(SDL_GetRenderLogicalPresentation(r, &w, &h, &mode));
    check(SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
    auto* surface = SDL_RenderReadPixels(r, nullptr);
    check(surface != nullptr);
    bool saved = SDL_SaveBMP(surface, file);
    SDL_DestroySurface(surface);
    check(saved);
    check(SDL_SetRenderLogicalPresentation(r, w, h, mode));
}
