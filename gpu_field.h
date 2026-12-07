#pragma once
#include "field_scene.h"
#include <DirectXMath.h>
#include <memory>
#include <span>

struct SDL_Renderer;
struct SDL_Texture;
namespace field {
class GpuField {
    struct State;
    std::unique_ptr<State> state;
public:
    GpuField(SDL_Renderer* renderer, SDL_Texture* target);
    ~GpuField();
    void waitForBenchmark();
    void draw(SDL_Renderer* renderer, const Room& room, Point eye, float angle, float pitch,
              float focal, float nearClip, float farClip, std::span<const DirectX::XMMATRIX> bones,unsigned tick,bool cinematic);
};
}
