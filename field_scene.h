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
// TN08A16-A18 are scripted elevator cabins without walkable floors.
inline bool unicorn(unsigned id) { return id>=17829 && id<=17891 && (id&1) && (id<17859 || id>17863); }
inline bool village(unsigned id) { return id>=17919 && id<=17925 && (id&1); }
inline bool falldust(unsigned id) { return id>=17803 && id<=17823 && (id&1); }
inline bool tohai(unsigned id) { return id>=17719 && id<=17769 && (id&1); }
inline bool blackMarket(unsigned id) { return id>=17771 && id<=17793 && (id&1); }
inline bool diggins(unsigned id) { return id>=17893 && id<=17917 && (id&1); }
inline bool townInterior(unsigned id) {
    return diggins(id) || id==17945 || unicorn(id) || village(id) || falldust(id) || tohai(id) || blackMarket(id) || portMarley(id) || eisengrad(id) || angelia(id) || ((id&1) && ((id>=17671 && id<=17717) || (id>=17939 && id<=17943)));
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
    bool transparentBackground=false;
    FieldFog fog{};
    std::array<uint8_t,3> background{16,16,21};
    std::array<SceneLight,3> lights{};
    int worldCell=-1;
    Point gawPosition{};
    bool gawLanded=false, gawFlight=false;
    static constexpr Point digginsGaw{6328.f,1.3f,1066.f};
    Point angeliaCenter{};
    Bytes encounters;
    Minimap minimap;
    DungeonCamera camera;
    BattleStage stage;
    Contact contact;
    Contact allianceApproach,allianceReturn,unicornBoundary,akterFollowup,fortressBarrier;
    Marker unicornReturn{};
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
    std::vector<Face> floor,solid,airspace,landing;
    Point start{};
    float yaw{};
};
void read_camera(Room&, const Bytes&);
BattleShot test_camera(const std::filesystem::path& archive,const Bytes& module,unsigned id);
Arrival opening_transfer(const std::filesystem::path& archive, const std::filesystem::path& mods);
struct SuitExtras;
Room load_village_snow(const std::filesystem::path& archive,const std::filesystem::path& mods,
                       const SuitBuild& build,const Story::Paint& paint,const SuitExtras& extras);
Room load_garage(const std::filesystem::path&,const std::filesystem::path&,const SuitBuild&,const Story::Paint&,const SuitExtras&);
struct BattleSetup;
Room load_first_arena(const std::filesystem::path& archive, const std::filesystem::path& mods,const BattleSetup* encounter=nullptr);
void placeDigginsGaw(Room&,const std::filesystem::path&,const std::filesystem::path&,bool flight=false,Point berth=Room::digginsGaw);
Room load_overworld(const std::filesystem::path&,const std::filesystem::path&,int cell=14,unsigned marker=3523,const SuitBuild* lead=nullptr,const Story::Paint* paint=nullptr,const SuitExtras* extra=nullptr,bool flying=false);
Room farewell_room(const std::filesystem::path& archive,const std::filesystem::path& mods,unsigned area=18855);
Room load_room(const std::filesystem::path& archive, const std::filesystem::path& mods, Arrival arrival,bool cleared=false,unsigned verdeWins=0,unsigned defeated=0,unsigned stage=0,bool siegeCutaway=false,const SuitBuild* lead=nullptr,const Story::Paint* paint=nullptr,const SuitExtras* extra=nullptr,const Story* party=nullptr);
} // namespace field
