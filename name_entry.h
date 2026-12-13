#pragma once
#include "assets.h"
#include <SDL3/SDL.h>
#include <array>
#include <memory>
#include <string>

// Draw the retail single-byte glyphs, including the name editor's symbol page.
void draw_font_g22(SDL_Renderer* renderer, SDL_Texture* atlas, SDL_FRect cell, std::string_view text);

// US FIG 12 contains single-byte and full-width 16-pixel cells.
void draw_garage_font(SDL_Renderer*, SDL_Texture* narrow, SDL_Texture* wide,
                       SDL_FRect cell, std::string_view text, bool full, SDL_Color color);

// Result 1 accepts the name, 2 cancels, and 0 keeps the editor active.
class NameEntry {
public:
    NameEntry(SDL_Renderer* renderer, const std::filesystem::path& archive,
              const std::filesystem::path& mods);
    void reset();
    void resetSuit(std::string_view current);
    int tick(uint16_t pressed, uint16_t repeat);
    void draw(SDL_Texture* suitFace=nullptr) const;
    void draw_background() const;
    std::string accepted;
    SDL_Texture* font_atlas() const { return font.get(); }
private:
    using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
    Texture small{nullptr, SDL_DestroyTexture}, wide{nullptr, SDL_DestroyTexture};
    struct Editor {
        char name[17]{};
        int state = 6, result = 0, cursor = 0, row = 0, col = 0, tab = 0, mode = 0;
    } editor;
    SDL_Renderer* r;
    Texture background{nullptr, SDL_DestroyTexture}, face{nullptr, SDL_DestroyTexture}, font{nullptr, SDL_DestroyTexture};
    std::array<std::array<char,45>,3> keys{};
    int exit_result = 0, fade_frame = 0;
    bool confirm = false, yes = true;
    void text(float x, float y, std::string_view s) const;
    void box(float x, float y, float w, float h, SDL_Color color) const;
};
