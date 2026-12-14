#pragma once
#include "field_scene.h"
#include <DirectXMath.h>
#include <memory>

namespace field {
// In the captured RW interpolators almost-parallel keys take a linear branch
// without normalizing. The transition is between dot .998912 and .999010.
inline DirectX::XMVECTOR blend_rotation(DirectX::FXMVECTOR a,DirectX::XMVECTOR b,float t) {
    using namespace DirectX;
    float dot=XMVectorGetX(XMVector4Dot(a,b));
    if (dot<0) { b=XMVectorNegate(b); dot=-dot; }
    return dot>=.999f?XMVectorLerp(a,b,t):XMQuaternionSlerp(a,b,t);
}
struct Cue { int id, start, end; };
struct Cinema {
    struct Data;
    std::shared_ptr<Data> data;
    Room room;
    std::vector<Cue> cues;
    struct Screen {
        int start,end,id;
        std::array<uint8_t,16> colors{};
        bool additive=false;
    };
    struct Sound { uint16_t id,frame,type,from,to,duration; };
    struct Layer {
        int x,y;
        Atlas bitmap;
        std::vector<std::pair<int,int>> keys;
    };
    std::vector<Layer> layers;
    std::vector<Screen> screens;
    std::vector<Sound> sounds;
    int currentFrame{};
    int frames{}, sound{};
    float nearClip{};
    DirectX::XMMATRIX cameraLocal, cameraWorld;
    std::vector<DirectX::XMMATRIX> pose;
    Cinema(const std::filesystem::path& archive,const std::filesystem::path& mods,int scene,int preset=-1,int motion=0,
           const uint16_t* lead=nullptr,const uint16_t* gavenger=nullptr,const Story* story=nullptr,
           const std::array<SuitBuild,3>* courtyard=nullptr,
           int monitorPilot=-1,int monitorBody=-1);
    Cinema(const std::filesystem::path&,const std::filesystem::path&,const Room&,int marker);
    struct BattleScene { bool shining=false, salute=false; };
    static constexpr std::array<int,4> ravenBursts{73,89,105,116};
    Cinema(const std::filesystem::path&,const std::filesystem::path&,BattleScene);
    void stageActor(const std::filesystem::path&,const std::filesystem::path&,int motion,float dt,std::vector<DirectX::XMMATRIX>&);
    void expression(const std::filesystem::path&,const std::filesystem::path&,int code,float dt);
    void townPilot(Point position,float angle,int motion,float phase,float dt,std::vector<DirectX::XMMATRIX>&);
    void packPalette(size_t prefix);
    void sample(float frame);
};
}
