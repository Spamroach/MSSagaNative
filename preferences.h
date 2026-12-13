#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace prefs {
namespace fs = std::filesystem;
struct Binding { const wchar_t* label; SDL_Scancode original; SDL_Keycode key; };
#define B(label, k) {L##label, SDL_SCANCODE_##k, SDLK_##k}
inline constexpr Binding actions[] = {
    B("Up / forward",UP), B("Down / back",DOWN), B("Left",LEFT), B("Right",RIGHT),
    B("Confirm / skip scene",RETURN), B("Cancel / leave / skip",ESCAPE),
    B("Battle back / delete",Z), B("Camera mode / cancel",C),
    B("Run",LSHIFT), B("Turn camera left",Q), B("Turn camera right",E),
    B("Look up",I), B("Look down",K), B("Zoom in",EQUALS), B("Zoom out",MINUS),
    B("Center camera",R), B("Save checkpoint",F5), B("Toggle fullscreen",F11),
    B("Name cursor left",LEFTBRACKET), B("Name cursor right",RIGHTBRACKET),
    B("Delete character",BACKSPACE), B("Cycle letters / item sort",TAB), B("Finish name",F2),
    B("Forward / up (alternate)",W), B("Back / down (alternate)",S),
    B("Move left (alternate)",A), B("Move right (alternate)",D),
    B("Run (alternate)",RSHIFT), B("Confirm (alternate 1)",SPACE), B("Confirm (alternate 2)",X),
    B("Party / inventory",M), B("Rotate MS left",J), B("Rotate MS right",L)
};
#undef B
inline constexpr int heights[]{540,720,900,1080,1440,2160};
struct Settings {
    int height = 1080, samples = 1;
    bool linear = false, fullscreen = false, loose = true;
    fs::path disc;
    std::vector<fs::path> packs;
    std::array<SDL_Scancode, std::size(actions)> keys{};
    Settings() { for (size_t i=0;i<keys.size();++i) keys[i]=actions[i].original; }
    void bind(size_t row, SDL_Scancode key);
};
inline Settings current;
fs::path file();
Settings load(const fs::path&);
void save(const fs::path&, const Settings&);
fs::path asset(const fs::path& root, unsigned index);
bool poll(SDL_Event*);
std::array<bool, SDL_SCANCODE_COUNT> held(const bool* physical);
}
