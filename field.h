#pragma once
#include "checkpoint.h"
enum class FieldExit { Quit, Title, InvalidSave };
#include <filesystem>
#include <string>
struct SDL_Renderer;
struct SDL_Texture;
FieldExit explore_starting_room(SDL_Renderer* renderer, const std::filesystem::path& archive,
                           const std::filesystem::path& mods, const std::string& pilot, SDL_Texture* font,
                           bool smoke, const SaveSlot& slot, const Checkpoint* resume);
