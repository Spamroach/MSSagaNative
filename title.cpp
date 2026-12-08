#include "sound.h"
#include "developer.h"
#include "preferences.h"
#include "title.h"
#include "menu_layout.h"
#include "smoke_capture.h"
#include "assets.h"
#include "name_entry.h"
#include "opening.h"
#include "field.h"
#include <optional>
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
using s32 = int;
struct B3d2DDrawPrim {
    int unk8, unkC, unkD, unkE, unkF, unk28, unk2A, unk2C, unk2E, unk30, unk32, unk34;
    float unk38, unk3C, x, y, unk48;
    struct { int r, g, b, a; } color;
};
struct TitleWork { int step = 10, unkC = 0, unk10 = 0; };
struct TitleBlinkWork { int alpha = 0x60, dir = 0; };
struct Task { TitleBlinkWork* state; };

void check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

// Only the visible properties of title-overlay primitives cross into SDL.
struct Title {
    Title(SDL_Renderer* r, std::filesystem::path source, std::filesystem::path overrides, bool smoke)
        : renderer(r), archive(std::move(source)), mods(std::move(overrides)), slot(smoke) {}
    std::array<B3d2DDrawPrim, 14> pictures{};
    SDL_Renderer* renderer;
    std::filesystem::path archive, mods;
    std::optional<NameEntry> name;
    SaveSlot slot;
    std::optional<Checkpoint> saved;
    std::string status;
    TitleWork state;
    TitleBlinkWork blink;
    Task blink_task{&blink};
    uint16_t sys_padTrig[1]{}, sys_padRepeat[1]{};
    int fade = 255, fade_delta = -15;

    B3d2DDrawPrim* B3D_Get2DDrawPrim(int id) { return &pictures.at(id - 0x5E5); }
    void B3D_Link2DDrawPrim(int) {} // All title pictures live in the fixed display list.
    void func_0052C950(int id, int show) {
        auto& flags = B3D_Get2DDrawPrim(id)->unk8;
        flags = (flags & ~1) | show;
    }
    void func_0052CA50(int fade_in) {
        fade = fade_in ? 255 : 0;
        fade_delta = fade_in ? -15 : 15;
    }
    int func_0052CBF8() const { return fade_delta == 0; }
    void SNDDRV_StartSound(int id) { sound::play(id); }
    void SL_StartGameDataLoad() {
        saved = slot.read(status);
        if (!name) name.emplace(renderer,archive,mods);
    }
    void SL_GameDataLoadPadOn() {}
    void INPUTCHARANAME_Start(int) {
        if (name) name->reset();
        else name.emplace(renderer,archive,mods);
    }

#include "title_recovered.inl"

    void show_prompt() {
        sound::music(41);
        state = {};
        setup_pictures();
        for (int id = 0x5E8; id <= 0x5EA; ++id) func_0052C950(id, 1);
        func_0052CA50(1);
    }
    bool handoff() const { return state.step == 18; }

    void tick(uint16_t pressed, uint16_t repeat, bool back) {
        fade = std::clamp(fade + fade_delta, 0, 255);
        if (fade == 0 || fade == 255) fade_delta = 0;
        func_0052C998(&blink_task);
        if (state.step == 12) {
            // Resume the prompt at the attract-movie boundary.
            if (!fade_delta) show_prompt();
        } else if (state.step == 19) {
            int result = name->tick(pressed | (back ? 0x20 : 0), repeat);
            if (result == 1) state.step = 20;
            if (result == 2) {
                state.step = 16;
                func_0052C950(0x5E8, 1);
                func_0052CA50(1);
                sys_padTrig[0] = sys_padRepeat[0] = 0;
                interactive_step(&state);
            }
        } else if (handoff()) {
            if (!back && saved && (pressed & 0x40)) {
                state.step = 21;
            } else if (back || (pressed & 0x840)) {
                state.step = 16;
                func_0052C950(0x5E8, 1);
                func_0052CA50(1);
                sys_padTrig[0] = sys_padRepeat[0] = 0;
                interactive_step(&state);
            }
        } else {
            sys_padTrig[0] = pressed;
            sys_padRepeat[0] = repeat;
            interactive_step(&state);
        }
    }
};

uint16_t key_mask(SDL_Keycode key) {
    switch (key) {
    case SDLK_UP: case SDLK_W: return 0x1000;
    case SDLK_DOWN: case SDLK_S: return 0x4000;
    case SDLK_RETURN: case SDLK_SPACE: case SDLK_X: return 0x40;
    case SDLK_Z: return 0x80;
    case SDLK_C: return 0x20;
    case SDLK_TAB: return 0x100;
    default: return 0;
    }
}

using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
void draw(SDL_Renderer* r, const Title& title, const std::vector<Texture>& textures, const char* shot = nullptr) {
    check(SDL_SetRenderDrawColor(r, 0, 0, 0, 255));
    check(SDL_RenderClear(r));
    if (title.state.step == 19) {
        title.name->draw();
    } else if (title.handoff()) {
        title.name->draw_background();
        const char* name = "Load Game";
        check(SDL_SetRenderDrawColor(r, 13, 30, 49, 255));
        SDL_FRect panel{56, 150, menu::width - 112, 180};
        check(SDL_RenderFillRect(r, &panel));
        check(SDL_SetRenderDrawColor(r, 88, 189, 222, 255));
        check(SDL_RenderRect(r, &panel));
        check(SDL_SetRenderDrawColor(r, 255, 255, 255, 255));
        check(SDL_RenderDebugText(r, menu::inset + 80, 190, name));
        check(SDL_RenderDebugText(r, menu::inset + 80, 220, title.status.c_str()));
        if (title.saved) draw_font_g22(r, title.name->font_atlas(), {menu::inset + 210, 213, 9, 22}, title.saved->pilot);
        check(SDL_RenderDebugText(r, menu::inset + 80, 280, title.saved ?
            "Enter  Resume     Esc  Back" : "Enter or Esc  Back"));
    } else {
        // Priority order is stable for primitives sharing a layer.
        for (int priority : {5, 6, 7, 10, 15, 20}) {
            for (const auto& p : title.pictures) {
                if (!(p.unk8 & 1) || p.unkE != priority) continue;
                auto* tex = textures.at(p.unk28 - 0xA5).get();
                SDL_FRect src{float(p.unk2A), float(p.unk2C), float(p.unk2E), float(p.unk30)};
                // 512x448 retail display viewed on a 4:3 screen.
                SDL_FRect dst{menu::inset + p.x * 1.25f, p.y * (480.f/448), src.w * 1.25f, src.h * (480.f/448)};
                if (p.unk28 == 0xA8) {
                    src = tex->w == 1920 ? SDL_FRect{0,0,1920,1080} : menu::backgroundSource;
                    dst = menu::canvas;
                }
                check(SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(p.color.a)));
                check(SDL_RenderTexture(r, tex, &src, &dst));
            }
        }
        if (title.fade) {
            check(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND));
            check(SDL_SetRenderDrawColor(r, 0, 0, 0, static_cast<Uint8>(title.fade)));
            check(SDL_RenderFillRect(r, nullptr));
        }
    }
    capture_presentation(r, shot);
    check(SDL_RenderPresent(r));
}
}

int run_title(SDL_Renderer* r, const std::filesystem::path& disc, const std::filesystem::path& mods, bool smoke) {
    auto pack = load_asset(disc / "AFSLIST0.AFS", mods, 0x6498);
    std::vector<Texture> textures;
    auto upload = [&](const Atlas& image) {
        Texture tex(SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                      image.width, image.height), SDL_DestroyTexture);
        check(bool(tex));
        check(SDL_UpdateTexture(tex.get(), nullptr, image.rgba.data(), image.width * 4));
        check(SDL_SetTextureBlendMode(tex.get(), SDL_BLENDMODE_BLEND));
        check(SDL_SetTextureScaleMode(tex.get(), SDL_SCALEMODE_LINEAR));
        return tex;
    };
    for (auto& image : read_title_pack(pack.bytes)) {
        if (textures.size() == 3) image = menu::extend(image, true);
        textures.push_back(upload(image));
    }
    auto* moviePlate = textures.at(3).get();
    std::cout << "Title textures: " << textures.size() << (pack.modded ? " (mod)\n" : " (disc)\n");
    check(SDL_SetRenderLogicalPresentation(r, 1920, 1080, SDL_LOGICAL_PRESENTATION_LETTERBOX));
    check(SDL_SetRenderScale(r, 2.25f, 2.25f));
    sound::Session audio(disc / "AFSLIST0.AFS",mods,smoke);
    if(dev::request.mode) {
        const auto archive=disc/"AFSLIST0.AFS";
        SaveSlot disposable(true);
        NameEntry name(r,archive,mods);
        auto font=name.font_atlas();
        auto& test=dev::request;
        std::cout<<"Developer test "<<test.mode<<" target "<<test.id<<std::endl;
        if(test.mode==dev::Music || test.mode==dev::Effect) {
            auto tracks=dev::choices(test.mode,archive);
            int pos=int(std::find_if(tracks.begin(),tracks.end(),[&](auto& t){return t.id==test.id;})-tracks.begin());
            bool paused=false,change=true;
            for(;;) {
                SDL_Event e;
                while(SDL_PollEvent(&e)) {
                    if(e.type==SDL_EVENT_QUIT) return 0;
                    if(e.type!=SDL_EVENT_KEY_DOWN || e.key.repeat) continue;
                    auto k=e.key.scancode;
                    if(k==SDL_SCANCODE_ESCAPE || k==SDL_SCANCODE_F12) return 0;
                    if(k==SDL_SCANCODE_LEFT || k==SDL_SCANCODE_RIGHT) {
                        int count=int(tracks.size());
                        pos=(pos+count+(k==SDL_SCANCODE_LEFT?-1:1))%count;
                        paused=false; change=true;
                    }
                    if(k==SDL_SCANCODE_SPACE) {
                        if(test.mode==dev::Music) paused=!paused;
                        change=true;
                    }
                }
                auto& t=tracks.at(pos);
                if(change) { sound::testCue(t.id,paused); change=false; }
                SDL_SetRenderDrawColor(r,12,32,51,255); SDL_RenderClear(r);
                draw_font_g22(r,font,{92,129,12,24},"MS Saga   /   Sound test");
                draw_font_g22(r,font,{92,202,12,24},std::string(t.text.begin(),t.text.end()));
                draw_font_g22(r,font,{92,285,10,20},test.mode==dev::Effect?"Left / Right   Change      Space   Replay":paused?"Left / Right   Change      Space   Resume":"Left / Right   Change      Space   Pause");
                draw_font_g22(r,font,{92,322,10,20},"Esc   Exit");
                SDL_RenderPresent(r);
                if(test.probe) { SDL_Delay(150); return 0; }
                SDL_Delay(12);
            }
        }
        auto result=explore_starting_room(r,archive,mods,"Tristan",font,false,disposable,nullptr);
        if(result==FieldExit::InvalidSave) throw std::runtime_error("Test map has no valid spawn");
        return 0;
    }
    Title title{r, disc / "AFSLIST0.AFS", mods, smoke};
    title.show_prompt();
    if (smoke) {
        if (SDL_getenv("MSSAGA_SMOKE_SHOTS")) {
            check(SDL_RenderTexture(r, textures.at(3).get(), &menu::backgroundSource, &menu::canvas));
            capture_presentation(r, "title-art.bmp");
        }
        title.slot.test_storage();
        auto expect = [&](int step, int selected) {
            if (title.state.step != step || title.state.unk10 != selected)
                throw std::runtime_error("Unexpected recovered title menu state");
            draw(r, title, textures, step == 16 ? "menu.bmp" : step == 18 ? "load.bmp" : step == 19 ? "name.bmp" : nullptr);
        };
        auto settle = [&] { for (int i = 0; i < 18; ++i) title.tick(0, 0, false); };
        settle();
        expect(11, 0);
        title.tick(0x40, 0, false);
        expect(16, 0);
        title.tick(0x40, 0, false);
        settle();
        expect(18, 0);
        if (title.saved || !title.status.starts_with("No checkpoint"))
            throw std::runtime_error("Expected empty Load Game slot");
        title.tick(0x40, 0, false);
        settle();
        expect(16, 0);
        title.tick(0x1000, 0x1000, false);
        expect(16, 1);
        title.tick(0x40, 0, false);
        settle();
        expect(19, 1);
        title.tick(0,0,true);
        settle();
        expect(16,1);
        title.tick(0x40,0,false);
        settle();
        expect(19,1);
        // Replace the first letter, reject the first confirmation, then accept.
        title.tick(0x40,0,false);
        title.tick(0x800,0,false);
        title.tick(0x20,0,false);
        title.tick(0x800,0,false);
        title.tick(0x40,0,false);
        settle();
        if (title.state.step != 20 || title.name->accepted != "Aristan")
            throw std::runtime_error("Name confirmation did not preserve edited name");
        sound::music(0);
        play_opening(r,title.archive,mods,true,moviePlate);
        explore_starting_room(r,title.archive,mods,title.name->accepted,title.name->font_atlas(),true,title.slot,nullptr);
        title.name.reset();
        title.show_prompt();
        settle();
        title.tick(0x40,0,false);
        settle();
        expect(16, 0);
        title.tick(0x40, 0, false);
        settle();
        expect(18, 0);
        title.tick(0, 0, true);
        settle();
        expect(16, 0);
        title.tick(0x40, 0, false);
        settle();
        expect(18, 0);
        title.tick(0x40, 0, false);
        if (title.state.step != 21 || !title.saved ||
            explore_starting_room(r,title.archive,mods,title.saved->pilot,title.name->font_atlas(),
                                  true,title.slot,&*title.saved) != FieldExit::Title)
            throw std::runtime_error("Load Game did not resume checkpoint");
        audio.verify();
        std::cout << "Presented title prompt, both selections and both return paths\n";
        return 0;
    }
    constexpr Uint64 frame = 1000000000 / 60;
    Uint64 deadline = SDL_GetTicksNS();
    for (;;) {
        uint16_t pressed = 0, repeat = 0;
        bool back = false;
        SDL_Event event;
        while (prefs::poll(&event)) {
            if (event.type == SDL_EVENT_QUIT) return 0;
            if (event.type != SDL_EVENT_KEY_DOWN) continue;
            if (event.key.key == SDLK_F11 && !event.key.repeat) {
                auto* window = SDL_GetRenderWindow(r);
                check(SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)));
                continue;
            }
            if (event.key.key == SDLK_ESCAPE && !event.key.repeat) {
                if (!title.handoff() && title.state.step != 19) return 0;
                back = true;
            }
            auto mask = key_mask(event.key.key);
            if (title.state.step == 19) {
                switch (event.key.key) {
                case SDLK_LEFT: mask = 0x8000; break;
                case SDLK_RIGHT: mask = 0x2000; break;
                case SDLK_BACKSPACE: mask = 0x80; break;
                case SDLK_TAB: mask = 2; break;
                case SDLK_LEFTBRACKET: mask = 4; break;
                case SDLK_RIGHTBRACKET: mask = 8; break;
                case SDLK_F2: mask = 0x800; break;
                }
            }
            repeat |= mask;
            if (!event.key.repeat) pressed |= mask;
        }
        title.tick(pressed, repeat, back);
        if (title.state.step == 20 || title.state.step == 21) {
            const auto* resume = title.state.step == 21 ? &*title.saved : nullptr;
            sound::music(0);
            if (!resume && !play_opening(r,title.archive,mods,false,moviePlate)) return 0;
            auto result = explore_starting_room(r,title.archive,mods,resume ? resume->pilot : title.name->accepted,
                                                title.name->font_atlas(),false,title.slot,resume);
            if (result == FieldExit::Quit) return 0;
            if (result == FieldExit::InvalidSave) {
                sound::music(41);
                title.saved.reset();
                title.status = "Checkpoint position is outside the room.";
                title.state.step = 18;
            } else title.show_prompt();
            deadline = SDL_GetTicksNS();
        }
        draw(r, title, textures);
        deadline += frame;
        auto now = SDL_GetTicksNS();
        if (deadline > now) SDL_DelayPrecise(deadline - now);
        else if (now - deadline > frame) deadline = now;
    }
}
