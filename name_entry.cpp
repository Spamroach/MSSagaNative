#include "sound.h"
#include "name_entry.h"
#include "menu_layout.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace {
void check(bool ok) { if (!ok) throw std::runtime_error(SDL_GetError()); }
void SNDDRV_StartSound(int id) { sound::play(id); }
constexpr int D_0052EE40[]{15,15,15}, D_0052EE48[]{3,3,3}, D_0052EE50[]{12};
SDL_FRect rect(float x, float y, float w, float h) {
    return {menu::inset + x * 1.25f, y * (480.f/448), w * 1.25f, h * (480.f/448)};
}
}

NameEntry::NameEntry(SDL_Renderer* renderer, const std::filesystem::path& archive,
                     const std::filesystem::path& mods) : r(renderer) {
    auto texture = [&](const Atlas& page) {
        Texture tex(SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                      page.width, page.height), SDL_DestroyTexture);
        check(bool(tex));
        check(SDL_UpdateTexture(tex.get(), nullptr, page.rgba.data(), page.width * 4));
        check(SDL_SetTextureBlendMode(tex.get(), SDL_BLENDMODE_BLEND));
        return tex;
    };
    background = texture(menu::extend(read_picture(load_asset(archive, mods, 0x1C2).bytes, false), false));
    face = texture(read_picture(load_asset(archive, mods, 0x1EA).bytes, true));
    font = texture(read_font(load_asset(archive, mods, 13).bytes).front());
    // Offsets in the decoded US title overlay (load address 0x516a80).
    auto overlay = load_asset(archive, mods, 0).bytes;
    constexpr unsigned offsets[]{0x52F8D8-0x516A80, 0x52F990-0x516A80, 0x52FA48-0x516A80};
    for (int tab = 0; tab < 3; ++tab) {
        if (offsets[tab] + keys[tab].size() > overlay.size()) throw std::runtime_error("Title keyboard table is truncated");
        std::memcpy(keys[tab].data(), overlay.data()+offsets[tab], keys[tab].size());
    }
    reset();
}

void NameEntry::reset() {
    editor = {};
    exit_result = fade_frame = 0;
    std::memcpy(editor.name, "Tristan     ", 12);
    confirm = false;
    yes = true;
    accepted.clear();
}

int NameEntry::tick(uint16_t pressed, uint16_t repeat) {
    if (exit_result) return ++fade_frame >= 6 ? exit_result : 0;
    if (confirm) {
        if (pressed & 0x5000) yes = !yes;
        if (pressed & 0x20 || ((pressed & 0x40) && !yes)) {
            confirm = false;
            editor.state = 6;
            editor.result = 0;
        } else if (pressed & 0x40) {
            accepted.assign(editor.name, 12);
            accepted.erase(accepted.find_last_not_of(' ') + 1);
            exit_result = 1;
        }
        return 0;
    }
    Editor* work = &editor;
    uint16_t sys_padTrig[]{pressed}, sys_padRepeat[]{repeat};
    const auto& [D_0052F8D8, D_0052F990, D_0052FA48] = keys;
    int old, found, i, idx;
    switch (work->state) {
#include "name_keys.inl"
    }
    if (editor.result == 10) { confirm = true; yes = true; }
    if (editor.result == 2) exit_result = 2;
    return 0;
}

void NameEntry::box(float x, float y, float w, float h, SDL_Color color) const {
    auto dst = rect(x,y,w,h);
    if (x == 0 && w == 512) { dst.x = 0; dst.w = menu::width; }
    check(SDL_SetRenderDrawColor(r,color.r,color.g,color.b,color.a));
    check(SDL_RenderFillRect(r,&dst));
}

void draw_font_g22(SDL_Renderer* renderer, SDL_Texture* atlas, SDL_FRect cell, std::string_view s) {
    // FSF's single-byte character mapping for font_g22's 9x22 atlas cells.
    for (unsigned char c : s) {
        if (c >= 32) {
            int index = c < 128 ? c-32 : c-64;
            SDL_FRect src{float(index % 28 * 9),float(index / 28 * 22),9,22};
            check(SDL_RenderTexture(renderer,atlas,&src,&cell));
        }
        cell.x += cell.w;
    }
}

void NameEntry::text(float x, float y, std::string_view s) const {
    draw_font_g22(r,font.get(),rect(x,y,9,22),s);
}

void NameEntry::draw_background() const {
    check(SDL_RenderTexture(r,background.get(),&menu::backgroundSource,&menu::canvas));
}

void NameEntry::draw() const {
    // Stretch just the original artwork. Load Game still uses the extended plate.
    constexpr SDL_FRect original{float(menu::margin), 0, 512, 448};
    check(SDL_RenderTexture(r,background.get(),&original,&menu::canvas));
    check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
    box(0,6,512,36,{8,14,27,210});
    text(16,13,"Enter a name for the main character");
    auto portrait = rect(80,52,64,64);
    check(SDL_RenderTexture(r,face.get(),nullptr,&portrait));
    box(160,72,230,46,{13,22,38,220});
    for (int i = 0; i < 12; ++i) {
        float x = 185.f + i*12;
        text(x,85,{editor.name+i,1});
        box(x,108,10,2,i == editor.cursor ? SDL_Color{255,215,85,255} : SDL_Color{124,155,176,255});
    }
    for (int row = 0; row < 3; ++row) for (int col = 0; col < 15; ++col) {
        float x = float(27+24*col+8*(col/5)), y = float(171+row*28);
        box(x-5,y-1,22,24,col == editor.col && row == editor.row ?
            SDL_Color{60,99,198,255} : SDL_Color{18,27,41,204});
        text(x,y,{&keys[editor.tab][row*15+col],1});
    }
    constexpr const char* commands[]{"Upr Case","Lwr Case","#/Symbol","Delete","Enter"};
    for (int row = 0; row < 5; ++row) {
        float y = float(175+row*32);
        box(412,y-2,87,25,editor.col == 15 && row == editor.row ?
            SDL_Color{60,99,198,255} : SDL_Color{18,27,41,204});
        text(418,y,commands[row]);
    }
    box(0,370,512,78,{8,14,27,220});
    text(14,379,"Arrows: select   Enter: input   Backspace: delete");
    text(14,407,"[ / ]: cursor   Tab: keys   F2: done   Esc: back");
    if (confirm) {
        box(0,0,512,448,{0,0,0,150});
        box(110,90,292,180,{9,25,55,248});
        text(125,108,"Begin the game with this name?");
        text(125,145,editor.name);
        box(118,yes ? 194.f : 222.f,275,24,{49,77,161,255});
        text(126,194,"Yes");
        text(126,222,"No");
    }
    if (exit_result) box(0,0,512,448,{0,0,0,static_cast<Uint8>(fade_frame * 255 / 5)});
}
