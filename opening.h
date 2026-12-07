#pragma once
#include <filesystem>
#include <memory>
#include <cstdint>
#include <vector>
std::vector<int16_t> music_pcm(const std::filesystem::path&, const std::filesystem::path&, int);
struct SDL_AudioStream;
std::shared_ptr<SDL_AudioStream> scene_audio(const std::filesystem::path& archive,
    const std::filesystem::path& mods, int index, bool smoke);
struct SDL_Renderer;
struct SDL_Texture;
// Returns false when the window is closed. Smoke playback decodes without real-time waits.
bool play_opening(SDL_Renderer* renderer, const std::filesystem::path& archive,
                  const std::filesystem::path& mods, bool smoke, SDL_Texture* plate);
