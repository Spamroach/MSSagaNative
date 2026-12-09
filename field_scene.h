#pragma once
#include "assets.h"
#include "checkpoint.h"
#include <array>

namespace field {
struct Point {
    float x, y, z;
};
struct Vertex {
    Point p;
    float u, v;
    uint8_t r, g, b;
    uint16_t joint{};
    uint8_t alpha=255;
    std::array<int8_t,4> normal{};
};
struct Triangle {
    Vertex a, b, c;
    unsigned texture;
};
struct Face {
    unsigned terrain{};
    std::array<std::array<float, 2>, 3> vertices;
    std::array<float, 4> plane;
    bool placementOnly{};
};
struct GlowKey {
    Point scale{1,1,1};
    float alpha=1;
};
struct Bone {
    int parent, track;
    bool beaconPulse=false;
    bool scrollV=false;
    std::vector<GlowKey> glow;
    // The original geometry scroll accumulates across the 60-frame loop.
    float vOffset(unsigned tick) const { return scrollV ? -.016383333f*(tick+1) : 0.f; }
    float opacity(unsigned tick) const { return glow.empty()?1.f:glow[tick%60].alpha; }
};
struct Key {
    float time;
    std::array<float, 4> q;
    Point p;
};
struct Clip {
    float duration;
    std::vector<std::vector<Key>> tracks;
};
// B3D render state belongs to each RenderWare atomic, not the whole clump.
struct MaterialPass {
    bool vertexColor=false, alpha=false, additive=false, noDepthWrite=false;
    bool operator==(const MaterialPass&) const = default;
};
struct Part {
    int bone;
    std::vector<Triangle> triangles;
    MaterialPass pass{};
};
struct Arrival {
    unsigned area, marker;
};
struct Trigger {
    Face face;
    unsigned id, type;
};
struct Route {
    unsigned id;
    Arrival destination;
};
struct Marker {
    unsigned id;
    Point pos;
    float yaw;
};
struct Contact {
    Point center{};
    float reach{};
    unsigned id{};
};
struct BattleShot {
    Clip path;
    Point origin;
    std::array<float,4> rotation;
    float focal,nearClip,farClip,frames;
};
struct BattleStage {
    std::array<BattleShot,4> shots;
    size_t secondRig{},partnerRig{},thirdRig{};
    Point partner{},third{};
    std::array<size_t,5> roots{};
    std::array<Point,5> positions{};
    std::array<uint8_t,4> filter{}, filterBottom{};
    Point ally{}, enemy{};
    float heading{}, pitch{}, nearClip{};
};
inline bool angelia(unsigned id) {
    return (id&1) && ((id>=17489 && id<=17505) || (id>=17519 && id<=17529));
}
inline bool portMarley(unsigned id) { return id>=17531 && id<=17567 && (id&1); }
inline bool eisengrad(unsigned id) { return id>=17569 && id<=17663 && (id&1); }
inline bool falldust(unsigned id) { return id>=17803 && id<=17823 && (id&1); }
inline bool tohai(unsigned id) { return id>=17719 && id<=17769 && (id&1); }
inline bool blackMarket(unsigned id) { return id>=17771 && id<=17793 && (id&1); }
inline bool townInterior(unsigned id) {
    return falldust(id) || tohai(id) || blackMarket(id) || portMarley(id) || eisengrad(id) || angelia(id) || ((id&1) && ((id>=17671 && id<=17717) || (id>=17939 && id<=17943)));
}
inline bool isTown(unsigned area) { return area==18855 || area==5 || area==6 || area==17515 || townInterior(area); }
struct FieldObject {
    unsigned id;
    Point pos, center;
    float reach, yaw, radius;
    unsigned item{}, quantity{}, message{};
    std::string name;
    unsigned modelFile{}, idleFile{}, shop=0xffff, key{};
    int garage=-1;
    bool fullSuit=false;
    bool chest() const { return id>=2000 && id<2690; }
};
struct EncounterModel {
    size_t first{}, end{};
    Point origin{};
    Clip clip;
    int delay=-1;
    int object=-1;
    unsigned doorFlag{};
};
struct DungeonCamera {
    int type{}, mode{};
    float nearPlane{}, farPlane{}, zoomStart{}, zoomRate{};
    std::array<float,4> a{}, b{};
};
struct Minimap {
    std::vector<Triangle> floor, arrow, entrance;
    float rotation{};
    Point entry{};
};
struct SceneLight {
    Point color{},direction{};
};
struct FieldFog {
    float start{},end{};
    std::array<uint8_t,3> color{};
    bool enabled() const { return end>start; }
};
struct Room {
    FieldFog fog{};
    std::array<uint8_t,3> background{16,16,21};
    std::array<SceneLight,3> lights{};
    int worldCell=-1;
    Point angeliaCenter{};
    Bytes encounters;
    Minimap minimap;
    DungeonCamera camera;
    BattleStage stage;
    Contact contact;
    Contact allianceApproach;
    std::vector<Contact> defenders;
    std::vector<EncounterModel> effects;
    std::vector<FieldObject> objects;
    Point eye{};
    float fov{};
    std::vector<Marker> markers;
    unsigned area{};
    std::vector<Trigger> triggers;
    std::vector<Route> routes;
    std::vector<Bone> rig;
    std::vector<Part> suit;
    std::array<Clip, 3> clips;
    std::array<Clip,8> turnClips;
    std::vector<Atlas> textures;
    std::vector<Triangle> triangles;
    unsigned system02Flags{}, movingDoor{};
    float doorTime{};
    std::vector<Part> flares;
    std::vector<float> sceneOpacity,sceneUOffset;
    std::vector<Face> floor,solid;
    Point start{};
    float yaw{};
};
void read_camera(Room&, const Bytes&);
BattleShot test_camera(const std::filesystem::path& archive,const Bytes& module,unsigned id);
Arrival opening_transfer(const std::filesystem::path& archive, const std::filesystem::path& mods);
struct BattleSetup;
Room load_first_arena(const std::filesystem::path& archive, const std::filesystem::path& mods,const BattleSetup* encounter=nullptr);
Room load_overworld(const std::filesystem::path&,const std::filesystem::path&,int cell=14,unsigned marker=3523,const SuitBuild* lead=nullptr);
Room farewell_room(const std::filesystem::path& archive,const std::filesystem::path& mods);
Room load_room(const std::filesystem::path& archive, const std::filesystem::path& mods, Arrival arrival,bool cleared=false,unsigned verdeWins=0,unsigned defeated=0,unsigned stage=0,bool siegeCutaway=false,const SuitBuild* lead=nullptr);
} // namespace field
