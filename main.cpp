#include "preferences.h"
#include "app_icon.h"
#include "assets.h"
#include "title.h"
#include "developer.h"
#include "portable.h"
#include "game_config.h"
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <SDL3/SDL.h>
#include <array>
#include <algorithm>
#include <format>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

static void check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

int wmain(int argc, wchar_t** argv) {
    bool smoke = false, fonts_only = false;
    try {
        fs::path disc, mods, config;
        for (int i = 1; i < argc; ++i) {
            std::wstring_view arg = argv[i];
            if (arg == L"--dev" && i+4<argc) {
                auto number=[&]() {
                    std::wstring s=argv[++i];
                    if(s.empty() || s.size()>5 || s.find_first_not_of(L"0123456789")!=s.npos)
                        throw std::runtime_error("Invalid developer argument");
                    return std::stoi(s);
                };
                dev::request={number(),number(),number(),number(),SDL_getenv("MSSAGA_DEV_PROBE")!=nullptr};
                if(!dev::request.mode) throw std::runtime_error("Select a developer tool");
            } else if (arg == L"--smoke") smoke = true;
            else if (arg == L"--fonts") fonts_only = true;
            else if (arg == L"--data" && i + 1 < argc) disc = argv[++i];
            else if (arg == L"--settings" && i + 1 < argc) config = argv[++i];
            else if (arg == L"--mods" && i + 1 < argc) mods = argv[++i];
            else throw std::runtime_error("Usage: MSSagaPC --data <disc folder> [--mods <folder>] [--smoke] [--fonts]");
        }
        SDL_SetMainReady();
        check(SDL_Init(SDL_INIT_VIDEO));
        struct Shutdown { ~Shutdown() { SDL_Quit(); } } shutdown;
        if (!config.empty() || (!smoke && mods.empty()))
            prefs::current = prefs::load(config.empty() ? prefs::file() : config);
        if(disc.empty()) {
            auto base=SDL_GetBasePath();
            check(base!=nullptr);
            disc=portable::findDisc(fs::path(std::u8string(reinterpret_cast<const char8_t*>(base))),prefs::current.disc);
        }
        if (mods.empty()) {
            auto base = SDL_GetBasePath();
            check(base != nullptr);
            mods = fs::path(std::u8string(reinterpret_cast<const char8_t*>(base))) / "mods";
        }
        if(!portable::disc(disc)) throw std::runtime_error(portable::help);

        if(dev::request.mode) {
            if(smoke || fonts_only) throw std::runtime_error("Developer tests run separately");
            prefs::current.loose=false;
            prefs::current.packs.clear();
            dev::validate(disc/"AFSLIST0.AFS");
        }
        gamecfg::load(load_asset(disc/"AFSLIST0.AFS",mods,5).bytes,
            smoke || dev::request.mode || fonts_only ? fs::path{} :
            (config.empty()?prefs::file():config).parent_path()/"game.cfg");
        // The recorded smoke inputs navigate from Fight on every round.
        // Interactive runs and the shortcut probes use the disc default.
        if(smoke) gamecfg::values[4]=0;
        const int aspectX = fonts_only ? 4 : 16, aspectY = fonts_only ? 3 : 9;
        int units = fonts_only ? 240 : prefs::current.height / 9;
        SDL_Rect desktop{};
        if (!smoke && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &desktop))
            units = std::max(1, std::min({units, (desktop.w - 48) / aspectX, (desktop.h - 80) / aspectY}));
        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow(fonts_only ? "MS Saga | Native font preview" : "MS Saga: A New Dawn", units * aspectX, units * aspectY, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (smoke || dev::request.probe ? SDL_WINDOW_HIDDEN : 0)), SDL_DestroyWindow);
        check(bool(window));
        if (!smoke && !dev::request.probe && prefs::current.fullscreen) check(SDL_SetWindowFullscreen(window.get(),true));
        if (auto hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(window.get()),
                                                SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))
            set_app_icon(static_cast<HWND>(hwnd));
        // The field renderer records a D3D11 command list for each room.
        SDL_SetHint(SDL_HINT_RENDER_DIRECT3D_THREADSAFE, "1");
        std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
            SDL_CreateRenderer(window.get(), SDL_getenv("MSSAGA_CPU_RENDERER") ? "vulkan" : "direct3d11"),
            SDL_DestroyRenderer);
        if (!renderer) renderer.reset(SDL_CreateRenderer(window.get(), "vulkan"));
        check(bool(renderer));
        auto* r = renderer.get();
        check(SDL_SetRenderLogicalPresentation(r, 800, 640, SDL_LOGICAL_PRESENTATION_LETTERBOX));
        const bool vsync = SDL_SetRenderVSync(r, smoke ? 0 : 1);
        std::cout << "Renderer: " << SDL_GetRendererName(r) << '\n';

        if (!fonts_only) return run_title(r, disc, mods, smoke);

        using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
        std::array<std::vector<Texture>, 2> fonts;
        std::array<bool, 2> modded{};
        for (unsigned font = 0; font < fonts.size(); ++font) {
            auto asset = load_asset(disc / "AFSLIST0.AFS", mods, font + 12);
            modded[font] = asset.modded;
            for (auto& page : read_font(asset.bytes)) {
                Texture texture(SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                                  page.width, page.height), SDL_DestroyTexture);
                check(bool(texture));
                check(SDL_UpdateTexture(texture.get(), nullptr, page.rgba.data(), page.width * 4));
                check(SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND));
                check(SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST));
                fonts[font].push_back(std::move(texture));
            }
            std::cout << "AFS " << font + 12 << (asset.modded ? " (mod)" : " (disc)") << ": "
                      << asset.bytes.size() << " decoded bytes, " << fonts[font].size() << " pages\n";
        }
        size_t font = 0, page = 0;
        for (;;) {
            SDL_Event ev;
            while (prefs::poll(&ev)) {
                if (ev.type == SDL_EVENT_QUIT) return 0;
                if (ev.type != SDL_EVENT_KEY_DOWN) continue;
                switch (ev.key.key) {
                case SDLK_ESCAPE: return 0;
                case SDLK_TAB: font ^= 1; page = 0; break;
                case SDLK_RIGHT: page = (page + 1) % fonts[font].size(); break;
                case SDLK_LEFT: page = (page + fonts[font].size() - 1) % fonts[font].size(); break;
                }
            }
            check(SDL_SetRenderDrawColor(r, 22, 28, 39, 255));
            check(SDL_RenderClear(r));
            SDL_FRect dest{144, 64, 512, 512};
            check(SDL_RenderTexture(r, fonts[font][page].get(), nullptr, &dest));
            check(SDL_SetRenderDrawColor(r, 228, 233, 242, 255));
            auto label = std::format("font_g{}   |   page {}/{}   |   {}", font ? 22 : 16,
                                     page + 1, fonts[font].size(), modded[font] ? "Mod override" : "Disc archive");
            check(SDL_RenderDebugText(r, 32, 26, label.c_str()));
            check(SDL_RenderDebugText(r, 32, 602, "Left / Right: change page     Tab: switch font     Esc: close"));
            check(SDL_RenderPresent(r));
            if (smoke) {
                std::cout << "Presented native frame\n";
                return 0;
            }
            if (!vsync) SDL_Delay(16);
        }
    } catch (const std::exception& error) {
        if (!smoke && !dev::request.probe) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "MS Saga PC", error.what(), nullptr);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
