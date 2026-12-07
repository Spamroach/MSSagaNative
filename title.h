#pragma once
#include <filesystem>
struct SDL_Renderer;
int run_title(SDL_Renderer* renderer, const std::filesystem::path& disc,
              const std::filesystem::path& mods, bool smoke);
