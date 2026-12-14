#include "sound.h"
#include "equipment/grid.h"
#include "save_menu.h"
#include "developer.h"
#include "game_config.h"
#include <fstream>
#include <cstdio>
#include "preferences.h"
#include "field.h"
#include <bit>
#include "cinema.h"
#include "opening.h"
#include "gpu_field.h"
#include "dungeon_events.h"
#include "field_scene.h"
#include "name_entry.h"
#include <SDL3/SDL.h>
#include <DirectXMath.h>
#include <DirectXCollision.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace field {
namespace {
using f32 = float;
using s32 = int;
using s16 = int16_t;
using u16 = uint16_t;
// The recovered hit routines share this prefix. Supply native copies, without
// aliasing the unaligned disc records or retaining any guest addresses.
struct FmapHitFace {
    unsigned terrain{};
    struct {
        float x, z;
    } vtx[3];
    float plane[4];
    bool placementOnly{};
};
using FmapHitTri = FmapHitFace;
struct Controls {
    s16 D_003C9890 = 0, D_003C9898 = 0;
    u16 D_003C98A8 = 0;
    void sceVu0Normalize(float* dst, float* src) {
        float length = std::hypot(src[0], src[2]);
        if (length > 0) {
            dst[0] = src[0] / length;
            dst[2] = src[2] / length;
        }
    }
    void sceVu0CopyVector(float* dst, float* src) { std::copy_n(src, 4, dst); }
#include "field_recovered.inl"
};
void check(bool ok) {
    if (!ok)
        throw std::runtime_error(SDL_GetError());
}

// BMAP 00587780..005877DF. Times are seconds within each HAnim cycle.
static unsigned gaitSound(bool human,int motion,unsigned legs,float before,float after,float duration) {
    if(!motion || after<=before || duration<=0) return 0;
    if(!human && motion==2 && (legs==0x31 || legs==0x37 || (legs>=0x3d && legs<=0x3f))) return 0x10d;
    auto crossed=[&](float seconds) {
        float key=seconds/duration;
        return std::floor(after-key)>std::floor(before-key);
    };
    if(human) return (crossed(.4f) || crossed(motion==1?.9f:.1f))?0x106:0;
    return (motion==1?(crossed(.9f)||crossed(1.9f)):(crossed(1.f/3)||crossed(.8f)))?0x10c:0;
}
struct Player {
    Controls controls;
    unsigned terrain{};
    float risk{},distanceMoved{};
    Point pos;
    float pitch = -.34f, distance = 25.5f;
    float yaw, facing = 3.14159265f, animation_time = 0;
    int motion = 0;
    std::vector<FmapHitFace> faces,solid;
    std::vector<Contact> obstacles;
    const FieldObject* nearby(const Room& room) const {
        const FieldObject* nearest=nullptr;
        float best=1e6f;
        for(auto& obj:room.objects) {
            float dx=obj.center.x-pos.x,dz=obj.center.z-pos.z,dist=dx*dx+dz*dz;
            if(std::abs(obj.center.y-pos.y)>5 || dist>obj.reach*obj.reach || dist>=best) continue;
            if(dx*std::sin(facing)+dz*std::cos(facing)<0) continue;
            best=dist;
            nearest=&obj;
        }
        return nearest;
    }
    unsigned area;
    static FmapHitFace convert(const Face& face) {
            FmapHitFace copy{};
            copy.terrain=face.terrain;
            copy.placementOnly=face.placementOnly;
            for (int i = 0; i < 3; ++i)
                copy.vtx[i] = {face.vertices[i][0], face.vertices[i][1]};
            std::copy(face.plane.begin(), face.plane.end(), copy.plane);
            return copy;
    }
    // FMAP_IventSetOriru moves the suit out along +Z. At a shoreline
    // the end of that move can lie just beyond the last walking triangle.
    // Restrict recovery to the approach back to this verified landing.
    std::optional<Point> shore;
    static bool exitPosition(Point p,Point ship) {
        float dz=p.z-ship.z;
        if(dz<0) dz+=4800;
        return std::abs(p.x-ship.x)<.001f && std::abs(p.y-ship.y)<.01f &&
               dz>=17.3f && dz<=19.001f;
    }
    static bool onShipExit(const Room& room,Point p) {
        auto ship=room.gawPosition;
        if(!room.gawLanded || !exitPosition(p,ship)) return false;
        Controls test{};
        float point[]={ship.x,ship.y,ship.z};
        for(auto& f:room.landing) {
            auto face=convert(f);
            if(test.func_00521B88(point,&face) && test.func_00521B50(point,&face)<=ship.y+.01f) {
                if(std::abs(test.func_00521B50(point,&face)-ship.y)<.01f) return true;
                // Mode 10 may select a higher walking face at the same XZ.
                for(auto& ground:room.floor) {
                    auto walk=convert(ground);
                    if(test.func_00521B88(point,&walk) && std::abs(test.func_00521B50(point,&walk)-ship.y)<.01f)
                        return true;
                }
            }
        }
        return false;
    }
    unsigned defenderTerrain() {
        // FMAP_GetTikeiZokusei ignores doorway surfaces (type 16).
        float point[]{pos.x,pos.y,pos.z},best=-999999.f;
        unsigned attr=1;
        for(auto& face:faces) if(face.terrain && controls.func_00521B88(point,&face)) {
            float height=controls.func_00521B50(point,&face);
            if(height-pos.y<=2 && height>best) { best=height; attr=face.terrain; }
        }
        return attr;
    }
    // FMAP group 10 sets unkC=17 and radius=18. Player NPC 1100 adds .3.
    void addGawObstacle(const Room& room) {
        obstacles.push_back({room.gawPosition,17.f+.3f,741});
    }
    bool facingGaw(const Room& room) const {
        // func_00520288: strict left/right half-planes, inclusive reach.
        if(!room.gawLanded) return false;
        auto p=room.gawPosition;
        float x=p.x-pos.x,z=p.z-pos.z;
        constexpr float reach=18.f+.3f;
        if(std::abs(p.y-pos.y)>5.f || x*x+z*z>reach*reach) return false;
        float l=facing+DirectX::XM_PIDIV2-DirectX::XM_PI/3;
        float r=facing+DirectX::XM_PIDIV2+DirectX::XM_PI/3;
        return x*std::sin(l)+z*std::cos(l)>0 && x*std::sin(r)+z*std::cos(r)<0;
    }
    unsigned trigger(const Room& room) {
        // NPC talk targets take priority over gate HITs. Proximity alone
        // runs Scriptwa member 2 with var 1 set and never boards the ship.
        if(facingGaw(room)) return 0;
        for(auto& defender:room.defenders) {
            float dx=pos.x-defender.center.x,dz=pos.z-defender.center.z;
            if(std::abs(pos.y-defender.center.y)<=5 && dx*dx+dz*dz<=defender.reach*defender.reach)
                return defender.id;
        }
        if(dn11(room.area)) for(const auto& obj:room.objects) if(obj.id==2727) {
            float dx=pos.x-obj.center.x,dz=pos.z-obj.center.z;
            if(std::abs(pos.y-obj.center.y)<=5 && dx*dx+dz*dz<=obj.reach*obj.reach) return obj.id;
        }
        const auto& contact = room.contact;
        if (contact.id && std::abs(pos.y - contact.center.y) <= 5.f) {
            float dx = contact.center.x - pos.x, dz = contact.center.z - pos.z;
            if (dx*dx + dz*dz <= contact.reach*contact.reach) return contact.id;
        }
        float point[]{pos.x, pos.y, pos.z};
        for (const auto& t : room.triggers) {
            auto face = convert(t.face);
            if (controls.func_00521B88(point, &face) &&
                std::abs(controls.func_00521B50(point, &face) - pos.y) <= 2.f)
                return t.id;
        }
        return 0;
    }
    explicit Player(const Room& room) : pos(room.start), yaw(-room.yaw), facing(room.yaw), area(room.area) {
        for(auto& obj:room.objects)
            obstacles.push_back({obj.pos,obj.radius,obj.id});
        if(room.gawLanded) addGawObstacle(room);
        for (const auto& face : room.floor) faces.push_back(convert(face));
        for (const auto& face : room.solid) solid.push_back(convert(face));
        if(step(0,0)) return;
        if(onShipExit(room,pos)) { shore=room.gawPosition; return; }
        // Some TN04 markers sit just beyond the edge of a doorway.
        // Project onto the closest nearby floor edge, slightly inside.
        if(isTown(area)) {
            float best=1.f;
            Point candidate{};
            for(auto& f:room.floor) for(int i=0;i<3;++i) {
                auto a=f.vertices[i], b=f.vertices[(i+1)%3], c=f.vertices[(i+2)%3];
                float x=b[0]-a[0],z=b[1]-a[1],len=x*x+z*z;
                if(len<1e-8f) continue;
                float t=std::clamp(((pos.x-a[0])*x+(pos.z-a[1])*z)/len,.001f,.999f);
                float dx=(a[0]+t*x)*.999f+c[0]*.001f-pos.x;
                float dz=(a[1]+t*z)*.999f+c[1]*.001f-pos.z;
                auto& p=f.plane;
                float y=-(p[0]*(pos.x+dx)+p[2]*(pos.z+dz)+p[3])/p[1];
                if(std::abs(y-pos.y)<.5f && dx*dx+dz*dz<best) {
                    best=dx*dx+dz*dz;
                    candidate={dx,0,dz};
                }
            }
            if(best<1.f && step(candidate.x,candidate.z)) return;
        }
        throw std::runtime_error("Starting marker is outside the room floor");
    }
    bool step(float dx, float dz) {
        float point[]{pos.x + dx, pos.y, pos.z + dz};
        for(auto& obj:obstacles) {
            if(std::abs(obj.center.y-pos.y)>5) continue;
            float x=pos.x-obj.center.x,z=pos.z-obj.center.z;
            float next=(x+dx)*(x+dx)+(z+dz)*(z+dz);
            if(area==4 && obj.id==741) {
                // func_0051D5D8 and func_0051E4B0 ignore a starting overlap.
                if(next<=obj.reach*obj.reach && x*x+z*z>obj.reach*obj.reach) return false;
            } else if(next<obj.reach*obj.reach && next<x*x+z*z) return false;
        }
        // Placement and restores may seek a floor. During a stride never
        // climb from a pedestrian floor to an overlapping furniture surface.
        float stepHeight=isTown(area) && (dx || dz) ? .2f : 2.f;
        float best = -1e6f;
        unsigned material=terrain;
        bool restrictFloor=false;
        if(isTown(area) && (dx || dz)) {
            float old[]{pos.x,pos.y,pos.z};
            // A scripted spawn or an older checkpoint may be off the mesh.
            // Let it reach the floor, then use only retail walking polygons.
            for(auto& face:faces) if(!face.placementOnly && controls.func_00521B88(old,&face)
                && std::abs(controls.func_00521B50(old,&face)-pos.y)<=stepHeight) {
                restrictFloor=true;
                break;
            }
        }
        for (auto& face : faces) {
            if(restrictFloor && face.placementOnly) continue;
            if (!controls.func_00521B88(point, &face))
                continue;
            float y = controls.func_00521B50(point, &face);
            if (std::abs(y - pos.y) <= stepHeight && y>best) {
                best=y; material=face.terrain;
            }
        }
        if (best == -1e6f) {
            if(!shore || dz>0 || !exitPosition({point[0],pos.y,point[2]},*shore)) return false;
            best=pos.y;
        }
        // FMAP func_0051D948 checks kind 0, type 2 independently from
        // the ground. Allow a legacy save already inside a blocker to leave.
        if(dx || dz) for(auto& face:solid) {
            if(!controls.func_00521B88(point,&face)) continue;
            float h=controls.func_00521B50(point,&face);
            float old[]{pos.x,pos.y,pos.z};
            if(std::abs(h-pos.y)<=2.f && !controls.func_00521B88(old,&face)) return false;
        }
        if(shore && !exitPosition({point[0],best,point[2]},*shore)) shore.reset();
        terrain=material;
        pos = {point[0], best, point[2]};
        return true;
    }
    void adjust(float turn, float tilt, float zoom) {
        yaw = std::remainder(yaw + turn, 6.28318531f);
        pitch = std::clamp(pitch + tilt, -1.15f, .08f);
        distance = std::clamp(distance + zoom, 15.f, 44.f);
    }
    void recenter() {
        yaw = -facing;
        pitch = -.34f;
        distance = 25.5f;
    }
    Checkpoint capture(const std::string& pilot) const {
        return {pilot, pos.x, pos.y, pos.z, yaw, facing, area, pitch, distance};
    }
    bool restore(const Checkpoint& c) {
        if (c.area != area) return false;
        Point previous = pos;
        pos = {c.x, c.y, c.z};
        if (!step(0, 0) || std::abs(pos.y - c.y) > .01f) {
            pos = previous;
            return false;
        }
        pitch = c.pitch;
        distance = c.distance;
        yaw = c.yaw;
        facing = c.facing;
        return true;
    }
    void move(uint16_t buttons, float dt) {
        controls.D_003C98A8 = buttons;
        float v[4]{};
        controls.FMAP_getHoukouKeyVector(0, v, 0.14634146f, 1.4811428f, 0.54678184f);
        // Forward is local -Z. The retail spawn yaw faces the corridor at -Z.
        float angle = yaw - 3.14159265f, c = std::cos(angle), s = std::sin(angle);
        float dx = (v[0] * c - v[2] * s) * dt * 30, dz = (v[0] * s + v[2] * c) * dt * 30;
        if(isTown(area)) { dx*=.2f; dz*=.2f; }
        Point previous = pos;
        int steps = std::max(1, int(std::ceil(std::hypot(dx, dz) / (isTown(area)?.05f:.3f))));
        dx /= steps;
        dz /= steps;
        for (int i = 0; i < steps; ++i) {
            if ((dx || dz) && !step(dx, dz)) {
                if(dx) step(dx, 0);
                if(dz) step(0, dz);
            }
        }
        dx = pos.x - previous.x;
        dz = pos.z - previous.z;
        float traveled = std::hypot(dx, dz);
        distanceMoved=traveled;
        int next = traveled < .0001f ? 0 : ((buttons & 0x80) ? 2 : 1);
        if (motion != next)
            animation_time = 0;
        motion = next;
        if (motion)
            facing = std::atan2(dx, dz);
        animation_time += motion ? traveled * (isTown(area)?5.f:1.f) / (motion == 1 ? 6.8f : 22.f) : dt;
    }
};

// BMAP func_00520C78. Keep the chosen formation until terrain or encounter group changes.
struct WorldEncounters {
    uint32_t seed=0x4782bd00;
    int group=-1,kind=-1,team=-1,steps{};
    float travel{},interval=10;
    std::array<uint16_t,5> members{};
    int roll(unsigned n) {
        seed=seed*0x10dcdu+1;
        return n<=256?int(((seed>>8)*n)>>24):int(((seed>>16)*n)>>16);
    }
    bool advance(const Room& room,Player& player,float distance) {
        auto& bytes=room.encounters;
        auto half=[&](size_t p){return int(int16_t(unsigned(bytes.at(p))+(unsigned(bytes.at(p+1))<<8)));};
        auto type=player.terrain;
        if(type<1 || type>12 || distance<=0) return false;
        int x=std::clamp(int(player.pos.x/600),0,13),z=std::clamp(int(player.pos.z/600),0,7);
        int next=half(108+24*(8*x+z)+2*(type-1));
        if(next<0) { group=-1; player.risk=0; return false; }
        int groups=108+24*14*8;
        if(next>=half(26)) throw std::runtime_error("Invalid ENC group");
        if(group!=next || kind!=int(type)) {
            group=next; kind=type;
            auto slot=[&](int n){return half(groups+20*group+2*n);};
            int r=roll(100),rare=slot(8)>=0?5:0,special=slot(9)>=0?2:0;
            if(r<rare) team=slot(8);
            else if(r<rare+special) team=slot(9);
            else {
                int count=0;
                for(int j=0;j<8;++j) if(slot(j)>=0) ++count;
                if(!count) { group=-1; return false; }
                int index=count*(r-rare-special)/(100-rare-special);
                for(int j=0;j<8;++j) if(slot(j)>=0 && !index--) { team=slot(j); break; }
            }
            if(team<0 || team>=half(28)) throw std::runtime_error("Invalid ENC team");
            for(int i=0;i<5;++i) members[i]=uint16_t(half(groups+20*half(26)+12*team+2+2*i));
        }
        int minimum=half(60+4*(type-1)),limit=half(62+4*(type-1));
        if(limit<=0) return false;
        travel+=distance;
        player.risk=steps*100.f/limit;
        if(travel<=minimum) return false;
        interval+=distance;
        while(interval>10) {
            interval-=10;
            ++steps;
            if(roll(limit)<steps) {
                travel=0; interval=10; steps=0; player.risk=0; group=-1;
                return true;
            }
        }
        return false;
    }
};

// Both rendering paths share the same 16:9 projection and field resolution.
int width = 1920, height = 1080;
constexpr float fieldWidth = 480.f * 16 / 9;
constexpr float inset = (fieldWidth - 640.f) * .5f;

struct CamVertex {
    float x, y, z, u, v, r, g, b, alpha=255;
};
struct Screen {
    float x, y, iz, u, v, r, g, b, alpha;
};
CamVertex cut(CamVertex a, CamVertex b, float t) {
    return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), std::lerp(a.z, b.z, t), std::lerp(a.u, b.u, t),
            std::lerp(a.v, b.v, t), std::lerp(a.r, b.r, t), std::lerp(a.g, b.g, t), std::lerp(a.b, b.b, t),std::lerp(a.alpha,b.alpha,t)};
}
Screen project(CamVertex p, float focal) {
    // Camera focal lengths are measured on the original 384-line raster. Preserve vertical framing.
    focal *= height / 384.f;
    float iz = 1.f / p.z;
    return {width * .5f + p.x * focal * iz,
            height * .5f - p.y * focal * iz,
            iz,
            p.u * iz,
            p.v * iz,
            p.r * iz,
            p.g * iz,
            p.b * iz,p.alpha * iz};
}
struct CameraPose {
    Point eye;
    float angle, pitch, focal = 280, nearClip = .3f, farClip = 1e7f;
};

// sceVu0RotMatrixY calls func_001346A8 on a quarter-turn complement.
// These coefficients are the four floats at 0x28AD30 in SLUS_212.70.
// Use the VU sum order and truncate additions toward zero. Near pi the
// sine is reconstructed from the rounded cosine, not from sinf(angle).
struct Turn { float sine, cosine; };
Turn eventTurn(float angle) {
    float x = angle <= 0 ? 1.5707963705f + angle : 1.5707963705f - angle;
    float square = x*x, sum = x;
    int power = 1;
    for (float coefficient : {-.1666665673f, .0083330255f, -.0001980741363f, .000002601887f}) {
        float term = x * coefficient;
        for (int i = 0; i < power; ++i) term *= square;
        ++power;
        double exact = double(sum) + term;
        sum = float(exact);
        if (std::abs(sum) > std::abs(exact)) sum = std::nextafter(sum, 0.f);
    }
    return {std::copysign(std::sqrt(std::abs(1.f-sum*sum)), angle), sum};
}

#include "map_camera.inl"

struct FieldCamera {
    float arm = 44;
    bool fixed = false;
    static float heading(const Room& room, Point pos) {
        return MapView{}.evaluate(room,pos).angle;
    }
    CameraPose pose(const Room& room, const Player& player, const Page* page, float dt) {
        constexpr float pi = 3.14159265f;
        if(room.area==18167 && page && page->camera.mode==1) {
            for(auto& m:room.markers) if(m.id==unsigned(page->camera.marker)) {
                // FMAP_glb_camera +0x60 offsets and +0x20/+0x30 direction
                // from the three Scriptdh cuts (dy-dhambush1, 2 and 7).
                auto shot=[&](Point d,float yaw,float pitch,float focal,float nearPlane) {
                    return CameraPose{{m.pos.x+d.x,m.pos.y+d.y,m.pos.z+d.z},yaw,pitch,focal,nearPlane};
                };
                if(m.id==4754) return shot({2.062542f,-1.08890f,1.69400f},-.883246f,.217873f,585.f,.1f);
                if(m.id==4755) return shot({.459540f,-.171447f,.246194f},-1.079221f,.358328f,585.f,.1f);
                // Clip the cave shell between the elevated camera and the bridge.
                if(m.id==4756) return shot({1.411130f,-.007032f,4.413116f},-.619584f,-.132456f,585.f,86.f);
            }
        }
        if(room.area==18083 && room.worldCell==1377) {
            for(auto m:room.markers) if(m.id==4756) {
                auto p=m.pos;
                float x=player.pos.x-p.x,z=player.pos.z-p.z;
                float pitch=std::atan2(player.pos.y+5.6f-p.y,std::hypot(x,z));
                return {p,std::atan2(x,-z),pitch,790.f,.1f};
            }
        }
        if(page && page->messageId>=2127 && page->messageId<=2141 && room.area==0x10007) {
            auto p=room.eye;
            return {p,std::atan2(player.pos.x-p.x,p.z-player.pos.z),0.f,410.f,.1f};
        }
        if(page && room.area==17939 && page->messageId>=2586 && page->messageId<=2607) {
            // Approximate the two reverse angles from the cabin reference frames.
            Point eye{-5.3f,2.f,3.43f}, target{-2.85f,1.06f,3.72f};
            if(page->camera.marker==4774) {
                for(auto& m:room.markers) if(m.id==4774) eye=m.pos;
                target={-4.15f,1.10f,3.40f};
            } else if(page->camera.marker==4779) {
                eye={-4.85f,2.05f,4.57f}; target={-2.91f,1.08f,3.16f};
            }
            float dx=target.x-eye.x,dz=target.z-eye.z;
            return {eye,std::atan2(dx,-dz),std::atan2(target.y-eye.y,std::hypot(dx,dz)),
                    page->camera.marker==4774?516.f:370.f,
                    // The reverse cameras look through the back of the wall monitor.
                    page->camera.marker==4774?.1f:1.14f};
        }
        if(page && isTown(room.area) && page->camera.mode==1) {
            for(auto m:room.markers) if(m.id==unsigned(page->camera.marker)) {
                Point target=player.pos;
                if(room.area==17905) {
                    // Scriptti uses a reverse cut to Astona's console, then a three-shot.
                    target=page->messageId==2427?Point{1.19f,1.03f,2.84f}:
                           m.id==4754?Point{2.35f,1.25f,-.15f}:Point{.98f,1.f,2.37f};
                }
                else if(room.area==17895 || room.area==17897 || room.area==17917) {
                    auto at=[&](int marker) {
                        for(auto point:room.markers) if(point.id==marker) return point.pos;
                        throw std::runtime_error("Missing Diggins camera target");
                    };
                    auto a=at(room.area==17895?4758:room.area==17897?4761:4763);
                    auto b=at(room.area==17895?4761:4767);
                    if(room.area==17897) a=at(4763);
                    if(room.area==17917 && page->camera.angle==367) {
                        a=b;
                        m.pos=at(4769);
                        m.pos.x=b.x+(m.pos.x-b.x)*.24f;
                        m.pos.y=b.y+1.55f;
                        m.pos.z=b.z+(m.pos.z-b.z)*.24f;
                    }
                    target={(a.x+b.x)*.5f,(a.y+b.y)*.5f+1.1f,(a.z+b.z)*.5f};
                }
                else if(room.area==17893) target.y+=.78f;
                else if(room.area==17945) target.y+=1.40f;
                else if(room.area==17919) target.y+=1.45f;
                else if(room.area==17921) {
                    target.y+=1.2f;
                    if(m.id==4753) target={0,1.15f,2.05f};
                    if(m.id==4761) target={-2.35f,1.02f,-.62f};
                    if(page->messageId>=2112) {
                        m.pos={1.3f,1.55f,.2f};
                        target={-2.f,1.15f,-2.9f};
                    }
                } else if(room.area==17823 && page->messageId>=1818 && page->messageId<=1841) {
                    // Scripttg 601-1275. Actor-relative camera offsets are approximations.
                    if(page->camera.angle==71) {
                        target=room.objects.back().pos;
                        target.y+=1.32f;
                        m.pos={target.x+.56f,target.y+.18f,target.z+1.65f};
                    } else if(page->camera.angle==64) {
                        target.y+=1.15f;
                        m.pos={target.x+1.5f,target.y+.14f,target.z+.52f};
                    } else if(m.id==4761) target={0,1.14f,-1.9f};
                    else {
                        // The native room includes an opaque wall in front of marker 4760.
                        m.pos={1.62f,1.94f,1.58f};
                        target={-.52f,1.02f,-1.36f};
                    }
                } else if(room.area==17765) target={.1f,1.1f,2.05f};
                else if(room.area==17767) {
                    m.pos={2.25f,1.65f,3.2f}; target={0,1.25f,0};
                    if(m.id==49) {m.pos={.65f,1.85f,.25f}; target={0,1.95f,-1.72f};}
                    if(m.id==4756) {m.pos={-.55f,1.68f,.05f}; target={.75f,1.3f,1.3f};}
                } else if(room.area==17733 && page->messageId>=1484) {
                    m.pos={6.2f,10.3f,-27.1f};
                    target={2.8f,9.75f,-29.25f};
                } else if(room.area==17733) {
                    if(m.id==4763) { m.pos.z+=3.2f; m.pos.y+=.55f; }
                    target=page->camera.marker==4763?Point{2.85f,9.8f,-28.63f}:
                           page->messageId<1440?Point{3.0f,6.4f,-22.4f}:Point{2.25f,6.1f,-21.2f};
                } else if(blackMarket(room.area)) {
                    target.y+=1.f;
                    if(room.area==17793 && page->messageId>=1636) {
                        target={.35f,1.1f,1.16f};
                        if(page->camera.marker==11) { m.pos={1.45f,1.65f,1.3f}; target={.04f,1.42f,2.6f}; }
                        else if(page->messageId==1653) { m.pos={2.5f,1.55f,1.12f}; target={1.22f,1.3f,.01f}; }
                        else if(page->camera.angle==42) { m.pos={2.9f,1.95f,-.52f}; target={.04f,1.18f,1.75f}; }
                    } else if(room.area==17793) {m.pos={4.4f,2.5f,-1.1f}; target={-0.7f,1.f,0.f};}
                    else if(room.area==17775 && page->messageId>=1320) target={-42.8f,1.1f,46.9f};
                    else if(room.area==17779) target={-40.9f,16.15f,-42.1f};
                    else if(room.area==17787) {m.pos={2.6f,1.85f,1.85f}; target={0.f,1.f,-1.85f};}
                    else if(room.area==17789) {m.pos={-1.8f,1.8f,0.f}; target={-2.f,1.f,3.6f};}
                    else if(room.area==17773) {m.pos={-16.5f,1.6f,50.5f}; target.x-=.65f;}
                    else {m.pos={-29.f,2.4f,40.5f}; target.z+=1.2f; target.x+=.8f;}
                } else if(room.area==5 && page->messageId>=2576 && page->messageId<=2584) {
                    target={4.06f,1.0258f,18.4881f};
                } else if(room.area==5 && page->messageId>=1056 && page->messageId<=1073) {
                    target={5.1f,1.08f,19.5f};
                } else if(room.area==17939 && page->messageId>=1017 && page->messageId<=1055) {
                    target={-3.6f,1.03f,3.4f};
                    if(page->messageId<1048) { m.pos.x=-1.65f; m.pos.z=6.6f; }
                } else if(room.area==17635 || room.area==17653 || room.area==17581 || room.area==17589) {
                    if(room.area==17635 && page->messageId<=955) {
                        target=room.objects.back().pos;
                        m.pos.x=player.pos.x-1.2f;
                        m.pos.z=player.pos.z+2.2f;
                    } else if(room.area==17653) {
                        target.z+=2.5f;
                        target.y+=.65f;
                    } else if(room.area==17581) target.z-=2.f;
                    target.y+=1.f;
                } else if(room.area==17609 && page->messageId>=1752) {
                    target={-1.3f,1.02f,.05f};
                    // The marker is behind an opaque partition in the native town mesh.
                    m.pos={2.1f,1.65f,-.3f};
                    if(page->messageId==1775) { m.pos={-.8f,1.45f,-1.f}; target={-3.f,1.1f,.05f}; }
                } else if(room.area==17599 && page->messageId>=1777) {
                    target={7.05f,1.04f,-.8f};
                    if(page->messageId<=1779) {
                        m.pos=page->messageId==1779?Point{9.1f,1.55f,-5.5f}:Point{7.9f,1.55f,-1.5f};
                        target={11.12f,.8f,-10.68f};
                    } else if(page->messageId==1780 || page->messageId>=1788) {
                        m.pos={4.1f,1.55f,1.25f};
                        target=player.pos;
                        target.y+=1.1f;
                    } else {
                        m.pos={5.2f,1.45f,3.04f};
                        target={6.85f,1.02f,-.8f};
                    }
                } else if(room.area==17611 && page->messageId>=1736 && page->messageId<=1751) {
                    target={-.35f,1.02f,-.35f};
                    if(page->messageId>=1749) target={-.06f,1.12f,3.12f};
                } else if(room.area==17613) {
                    // Keep the camera inside the quarters, clear of the near partition.
                    m.pos.x=target.x;
                    m.pos.z=target.z+1.9f;
                    target.y+=.85f;
                } else if(room.area==17673) {
                    m.pos={17.0f,4.4f,-14.5f};
                    target={15.f,3.99f,-11.14f};
                } else if(room.area==17701) {
                    target={1.08f,1.12f,-1.82f};
                    if(page->camera.marker==48) m.pos={-.72f,1.24f,-1.88f};
                } else if(room.area==6) {
                    target={33.45f,2.05f,.6f};
                } else if(room.area==17671) {
                    auto guest=room.objects.back().pos;
                    target={(player.pos.x+guest.x)*.5f,guest.y+1.08f,(player.pos.z+guest.z)*.5f};
                    if(page->camera.marker==4758) {
                        m.pos.z-=1.55f;
                        m.pos.y+=.24f;
                    }
                } else if(room.area==17535) {
                    auto aeon=std::find_if(room.objects.begin(),room.objects.end(),[](auto& obj){return obj.id==2;});
                    if(aeon==room.objects.end()) throw std::runtime_error("Missing dock actor");
                    int preset=page->camera.angle;
                    if(preset==228) {
                        target.y+=1.08f; target.z+=.45f;
                    } else {
                        bool hero=page->messageId>=440;
                        target=hero?player.pos:aeon->pos;
                        target.y+=hero?1.2f:1.28f;
                        m.pos={target.x+(preset==225?-.86f:1.08f),target.y+.18f,
                               target.z+(hero || page->messageId==426?1.08f:-1.08f)};
                    }
                }
                else if(room.area==17531) { target.y+=1.1f; target.z+=.7f; }
                else if(room.area==17571 && page->messageId>=1673) {
                    target=page->messageId<1685?Point{-23.7f,6.08f,-12.12f}:Point{-23.74f,6.08f,-10.9f};
                    if(m.id==4763) { m.pos.x-=1.95f; m.pos.z+=.6f; }
                }
                else if(room.area==17607) {
                    auto hal=room.objects.front().pos;
                    int preset=page->camera.angle;
                    bool onHal=(page->messageId>=1703 && preset==17) || preset==1 || preset==73 || preset==53 || preset==9;
                    target=onHal?hal:player.pos;
                    target.y+=onHal?.74f:1.17f;
                    m.pos.x=preset==73 || preset==6?-.82f:.95f;
                    m.pos.z=onHal?player.pos.z+.22f:hal.z-.15f;
                    m.pos.y=onHal?1.12f:preset==29?1.75f:1.4f;
                }
                else if(room.area==17569) { target.y+=1.35f; target.z-=1.f; m.pos.y+=2.7f; }
                else if(room.area==17505) target={0,1.f,-2.2f};
                else if(room.area==17515) {
                    auto other=room.objects.back().pos;
                    target={(player.pos.x+other.x)/2,1.05f,(player.pos.z+other.z)/2};
                } else if(room.area==17941) {
                    target={-.8f,1.f,-.9f};
                    if(page->camera.marker==4756 && room.objects.size()>=2) {
                        // Actor-relative cuts use the opposite speaker's shoulder.
                        auto fritz=room.objects[room.objects.size()-2].pos;
                        bool onFritz=page->camera.offset==3;
                        auto eye=onFritz?player.pos:fritz;
                        target=onFritz?fritz:player.pos;
                        eye.x-=.55f; eye.y+=1.45f; target.y+=1.25f;
                        float x=target.x-eye.x,z=target.z-eye.z;
                        return {eye,std::atan2(x,-z),std::atan2(target.y-eye.y,std::hypot(x,z)),330.f,.1f};
                    }
                }
                else if(room.area==17939) target={-3.7f,.95f,3.45f};
                else target.y+=.9f;
                float dx=target.x-m.pos.x,dz=target.z-m.pos.z;
                return {m.pos,std::atan2(dx,-dz),std::atan2(target.y-m.pos.y,std::hypot(dx,dz)),
                        room.area==17895?640.f:room.area==17897?465.f:room.area==17917?590.f:room.area==17905?(m.id==4754?460.f:660.f):room.area==17893?760.f:room.area==17945?388.f:village(room.area)?405.f:room.area==17823?370.f:tohai(room.area)?345.f:blackMarket(room.area)?365.f:room.area==17635 || room.area==17653 || room.area==17581 || room.area==17589?405.f:room.area==18855?float(page->camera.angle):room.area==17613?420.f:room.area==17611?(page->camera.angle==12?360.f:465.f):room.area==17673?383.f:room.area==17701?(page->camera.marker==48?310.f:572.f):room.area==17671?(page->camera.marker==4758?287.f:840.f):room.area==6?610.f:room.area==17535?(page->camera.angle==228?620.f:355.f):room.area==17531?600.f:room.area==17607?345.f:room.area==17569?480.f:room.area==17505?330.f:room.area==17515?320.f:room.area==17939?440.f:room.area==17941?365.f:700.f,.1f};
            }
        }
        if (page && page->camera.mode == 1 && (page->camera.angle == 20 || page->camera.angle==284)) {
            // FMAP func_0052CC08, type 6, sectors 2 and 11, rotation step 4.
            // The script targets a marker rather than the player model.
            auto cue = page->camera;
            for (auto& m : room.markers) {
                if (m.id != unsigned(cue.marker)) continue;
                auto base = eventTurn(m.yaw), step = eventTurn(3.1415901184f);
                float sx = base.sine*step.cosine + base.cosine*step.sine;
                float cz = base.cosine*step.cosine - base.sine*step.sine;
                float offset = cue.offset * .01f;
                bool back=cue.angle==284;
                float reach=back?2.96903f:2.2363f;
                Point eye{m.pos.x + offset * base.sine + reach * sx,
                          m.pos.y + (back?-1.0889f:.0650482f),
                          m.pos.z + offset * base.cosine + reach * cz};
                return {eye, std::atan2(-sx,cz), -2.f * std::asin(back?-.108721f:.0658355f),
                        256.f * std::max(1, cue.speed) * .01f / std::tan(39.598f * pi / 360)};
            }
        }
        if (fixed) return MapView{}.evaluate(room,player.pos);
        using namespace DirectX;
        float a = player.yaw - pi, cp = std::cos(player.pitch);
        Point pivot{player.pos.x, player.pos.y + 4.5f, player.pos.z};
        auto origin = XMVectorSet(pivot.x,pivot.y,pivot.z,0);
        auto ray = XMVectorSet(-std::sin(a)*cp,-std::sin(player.pitch),std::cos(a)*cp,0);
        float limit = player.distance;
        auto vec = [](Point p) { return XMVectorSet(p.x,p.y,p.z,0); };
        for (const auto& t : room.triangles) {
            float hit;
            if (TriangleTests::Intersects(origin, ray, vec(t.a.p), vec(t.b.p), vec(t.c.p), hit)
                && hit > .05f)
                limit = std::min(limit, std::max(.05f, hit - 1.f));
        }
        // Retract immediately. Ease out when the obstruction clears. In tight
        // spaces clip foreground scenery independently of the suit.
        arm = std::min(limit, std::lerp(arm, limit, 1.f - std::exp(-7.f * dt)));
        float radius = std::max(13.f, arm);
        Point eye{pivot.x + radius*XMVectorGetX(ray), pivot.y + radius*XMVectorGetY(ray),
                  pivot.z + radius*XMVectorGetZ(ray)};
        return {eye, a, player.pitch, 280.f, std::max(.3f, radius - limit)};
    }
};

// SNTZENEIW_Open, WIN_Draw and func_005893F8, first active vanguard slot.
#include "field_hud.inl"
#include "equipment_records.inl"
#include "camp.inl"
#include "town.inl"

// The US sento image supplies
// the gradient, sprite positions, texture IDs and digit UVs.
struct Vanguard {
    using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
    SDL_Renderer* r;
    Bytes overlay;
    static constexpr unsigned portraitBase=80;
    std::array<SDL_Texture*,portraitBase+11> slots{};
    std::vector<Texture> textures;
    int16_t half(size_t p) const {
        return int16_t(overlay.at(p) | (unsigned(overlay.at(p+1)) << 8));
    }
    Vanguard(SDL_Renderer* renderer, const std::filesystem::path& archive, const std::filesystem::path& mods)
        : r(renderer), overlay(load_asset(archive,mods,4).bytes) {
        auto upload = [&](unsigned slot, const Atlas& a) {
            Texture t(SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,a.width,a.height),SDL_DestroyTexture);
            check(bool(t));
            check(SDL_UpdateTexture(t.get(),nullptr,a.rgba.data(),a.width*4));
            check(SDL_SetTextureBlendMode(t.get(),SDL_BLENDMODE_BLEND));
            slots.at(slot) = t.get();
            textures.push_back(std::move(t));
        };
        // SENTO win_texHList loads ch_NNN by pilot ID, independent of party order.
        for(unsigned id=0;id<11;++id)
            upload(portraitBase+id,read_picture(load_asset(archive,mods,0x1ea+id).bytes,true));
        auto win = load_asset(archive,mods,0x2a2);
        for (unsigned i : {1u,2u,3u,4u,5u,6u}) upload(half(0x5c7ff8-0x516a80+i*4),read_merged_picture(win.bytes,i));
        auto effects=load_asset(archive,mods,0x3d6);
        for(unsigned i=2;i<=5;++i) upload(50+i,read_merged_picture(effects.bytes,i));
    }
#include "battle_hud.inl"
    void draw(SDL_Texture* font, const std::string& pilot, Combatant player,int partner=0) {
        if(!partner) rear();
        auto rect = [partner](float x,float y,float w,float h) {
            return SDL_FRect{inset+(5+x+(partner*166))*1.25f,(336+y)*(480.f/448),w*1.25f,h*(480.f/448)};
        };
        constexpr size_t base = 0x516a80;
        for (int i : {1,2,3,4,5,6,7,10,11,12}) {
            size_t p = 0x5c8e70 - base + 30*i;
            auto box = rect(half(p+16),half(p+18),half(p+20),half(p+22));
            SDL_Vertex v[4]{};
            for (int j=0;j<4;++j) {
                auto color = [&](int c) { return overlay.at(p+4*j+c)/255.f; };
                v[j].position = {box.x + (j>=2 ? box.w : 0),box.y + (j%2 ? box.h : 0)};
                v[j].color = {color(0),color(1),color(2),color(3)};
            }
            constexpr int indices[]{0,1,2,2,1,3};
            check(SDL_RenderGeometry(r,nullptr,v,4,indices,6));
        }
        auto sprite = [&](int index,int digit = -1,int dx=0) {
            size_t p = 0x5c9038 - base + 16*index;
            int uv = digit < 0 ? half(p+4) : 17+digit;
            size_t tex = 0x5c8cc8 - base + 10*uv;
            const auto slot=half(tex);
            auto* t=slots.at(slot==0?portraitBase+(partner==2?player.id:partner?2u:0u):slot);
            if (!t) throw std::runtime_error("Missing vanguard sprite");
            SDL_FRect src{float(half(tex+2)),float(half(tex+4)),float(half(tex+6)),float(half(tex+8))};
            auto dst = rect(half(p+6)+dx,half(p+8),src.w,src.h);
            check(SDL_SetTextureColorMod(t,overlay.at(p),overlay.at(p+1),overlay.at(p+2)));
            check(SDL_RenderTexture(r,t,&src,&dst));
        };
        sprite(0); sprite(1); sprite(13); sprite(19); sprite(24);
        for (int i=0;i<std::min(10,int(player.charge));++i) sprite(2+i);
        auto number = [&](int first,int value,int digits) {
            do { sprite(first++,value%10); value/=10; } while (value && --digits);
        };
        number(20,player.hp,4); number(25,player.tp,3); if(player.charge>=10) { sprite(29,1); sprite(28,0,5); }
        else number(28,player.charge,1);
        check(SDL_SetTextureColorMod(font,255,255,255));
        draw_font_g22(r,font,rect(3,2,8,16),pilot);
    }
};

Key joint_at(const std::vector<Key>& keys,float time) {
    using namespace DirectX;
    auto upper = std::upper_bound(keys.begin(), keys.end(), time,
                      [](float sample, const Key& key) { return sample < key.time; });
    const Key& b = upper == keys.end() ? keys.back() : *upper;
    const Key& a = upper == keys.begin() ? keys.front() : *(upper - 1);
    float t = b.time > a.time ? (time - a.time) / (b.time - a.time) : 0;
    auto quat = [](const Key& k) { return XMVectorSet(k.q[0], k.q[1], k.q[2], k.q[3]); };
    auto q = blend_rotation(quat(a), quat(b), t);
    XMFLOAT4 rot;
    XMStoreFloat4(&rot,q);
    return Key{time,{rot.x,rot.y,rot.z,rot.w},{std::lerp(a.p.x, b.p.x, t),
                            std::lerp(a.p.y, b.p.y, t),
                            std::lerp(a.p.z, b.p.z, t)}};
}
// SEC advances the camera by duration / frame count on each 30 Hz tick.
// The first counter continues the same shot at its last key.
CameraPose battleCamera(const BattleStage& stage,const TurnHit& hit,float seconds,const BattleShot* preview=nullptr) {
    using namespace DirectX;
    bool receive=!preview && !hit.melee() && seconds>=.98f;
    bool ally=!hit.melee() && (receive ? hit.target==0 : hit.actor==0);
    auto& shot=preview?*preview:stage.shots[hit.enemyRush()?3:hit.melee()?0:ally?2:1];
    float progress=preview?std::clamp(seconds/shot.frames,0.f,1.f):hit.counter || receive?1.f:std::min(1.f,seconds*30/shot.frames);
    auto key=joint_at(shot.path.tracks.front(),progress*shot.path.duration);
    auto matrix=[](const auto& q,Point p) {
        return XMMatrixRotationQuaternion(XMVectorSet(q[0],q[1],q[2],q[3]))*
               XMMatrixTranslation(p.x,p.y,p.z);
    };
    auto world=matrix(key.q,key.p)*matrix(shot.rotation,shot.origin);
    if(!hit.melee()) {
        auto base=ally?stage.ally:stage.enemy;
        if(ally) world*=XMMatrixRotationY(XM_PI);
        world*=XMMatrixTranslation(base.x,base.y,base.z);
    }
    XMFLOAT4X4 m;
    XMStoreFloat4x4(&m,world);
    return {{m._41,std::max(1.f,m._42),m._43},std::atan2(m._31,-m._33),
            std::atan2(m._32,std::hypot(m._31,m._33)),shot.focal,shot.nearClip,shot.farClip};
}
#include "battle_switch.inl"
struct Viewport {
    std::unique_ptr<BattleSwitch> reveal;
    bool fastSwitch=false;
    FieldCamera rig;
    bool collision=false,fly=false;
    CameraPose inspection{};
    std::optional<BattleShot> preview;
    bool relativeShot=false;
    float previewFrame=0;
    double effectTicks=0;
    FieldInventory inventory;
    std::unique_ptr<Camp> camp;
    unsigned opening{};
    float lidTime{};
    std::unique_ptr<Room> arena;
    int arenaGeneration{};
    std::unique_ptr<Cinema> soldier, pilotSeat;
    std::unique_ptr<Cinema> tristan,fritz,radio;
    int radioActor{},radioMotion{},radioPreset{};
    struct CourtyardSeat {
        std::unique_ptr<Cinema> film;
        int motion{},preset{};
        float frame{};
    };
    std::array<CourtyardSeat,2> courtyardSeats;
    float radioFrame{};
    std::unique_ptr<Cinema> shiningScene;
    float shiningFrame{};
    bool shiningSalute{};
    std::unique_ptr<Cinema> staged;
    std::vector<HudTexture> titleLayers;
    std::unique_ptr<Cinema> monitor;
    int monitorMotion{},monitorPreset{};
    float monitorTime{};
    int tristanPreset=-1,fritzPreset=-1;
    std::unique_ptr<Viewport> splitView;
    std::array<std::unique_ptr<Viewport>,8> villageViews;
    std::array<std::unique_ptr<Cinema>,8> villageSeats;
    Uint64 seatStart{};
    int lastMessage{},roadGuest{};
    float battleTime{};
    bool traceShot=false;
    std::unique_ptr<FieldHud> fieldHud;
    std::unique_ptr<Vanguard> hud;
    std::filesystem::path archive, mods;
    const char* capture = nullptr;
    bool instantText=false;
    const Page* currentText=nullptr;
    std::vector<std::string> displayedLines;
    Uint64 startedText=0;
    bool textPending=false;
    bool finishText(const Page& page) {
        if(!textPending || currentText!=&page || displayedLines!=page.lines) return false;
        startedText=0;
        textPending=false;
        return true;
    }
    std::vector<uint32_t> pixels;
    std::vector<float> depth;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> frame;
    std::unique_ptr<GpuField> gpu;
    SDL_Texture* font;
    void software(SDL_Renderer* r) {
        gpu.reset();
        frame.reset(SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, width, height));
        check(bool(frame));
        check(SDL_SetTextureScaleMode(frame.get(), SDL_SCALEMODE_LINEAR));
        pixels.resize(width*height);
        depth.resize(width*height);
        std::cout << "Field backend: CPU\n";
    }
    Viewport(SDL_Renderer* r, SDL_Texture* atlas)
        : frame(nullptr, SDL_DestroyTexture), font(atlas) {
        height = prefs::current.height;
        width = height * 16 / 9;
        if (std::strcmp(SDL_GetRendererName(r), "direct3d11") == 0) {
            try {
                frame.reset(SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height));
                check(bool(frame));
                gpu = std::make_unique<GpuField>(r, frame.get());
                std::cout << "Field backend: D3D11\n";
            } catch (const std::exception& e) {
                std::cerr << "GPU initialization failed: " << e.what() << "\n";
            }
        }
        if (!gpu) software(r);
        check(SDL_SetTextureScaleMode(frame.get(), SDL_SCALEMODE_LINEAR));
        std::cout << "Field raster: " << frame->w << " x " << frame->h << "\n";
    }

    void triangle(Screen a, Screen b, Screen c, const Atlas& tex, float farClip, MaterialPass pass,const FieldFog& fog) {
        float bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y;
        float area = bx * cy - by * cx;
        if (std::abs(area) < .01f)
            return;
        float left = std::max(0.f, std::min({a.x, b.x, c.x})),
              right = std::min(float(width - 1), std::max({a.x, b.x, c.x}));
        float top = std::max(0.f, std::min({a.y, b.y, c.y})),
              bottom = std::min(float(height - 1), std::max({a.y, b.y, c.y}));
        if (left > right || top > bottom)
            return;
        for (int y = int(top); y <= int(bottom); ++y) {
            float t = y + .5f - a.y;
            for (int x = int(left); x <= int(right); ++x) {
                float s = x + .5f - a.x;
                float wb = (s * cy - t * cx) / area, wc = (t * bx - s * by) / area, wa = 1 - wb - wc;
                if (std::min({wa, wb, wc}) < 0)
                    continue;
                float z = wa * a.iz + wb * b.iz + wc * c.iz;
                auto i = y * width + x;
                if (z <= depth[i] || z < 1.f/farClip)
                    continue;
                float scale = 1 / z;
                float u = (wa * a.u + wb * b.u + wc * c.u) * scale,
                      v = (wa * a.v + wb * b.v + wc * c.v) * scale;
                unsigned tx = std::min(tex.width - 1, unsigned((u - std::floor(u)) * tex.width));
                unsigned ty = std::min(tex.height - 1, unsigned((v - std::floor(v)) * tex.height));
                const auto* rgba = &tex.rgba[4 * (ty * tex.width + tx)];
                if (!pass.alpha && rgba[3] < 80)
                    continue;
                auto channel = [&](unsigned col, float shade) {
                    return unsigned(std::clamp(col * shade * scale / 255.f, 0.f, 255.f));
                };
                auto pixel = 0xff000000u | channel(rgba[0], wa * a.r + wb * b.r + wc * c.r) |
                            (channel(rgba[1], wa * a.g + wb * b.g + wc * c.g) << 8) |
                            (channel(rgba[2], wa * a.b + wb * b.b + wc * c.b) << 16);
                if(fog.enabled() && scale>fog.start) {
                    float amount=std::min(1.f,(scale-fog.start)/(fog.end-fog.start));
                    unsigned rgb=0xff000000u;
                    for(int k=0;k<3;++k)
                        rgb|=unsigned(std::lerp(float((pixel>>(8*k))&255),float(fog.color[k]),amount)+.5f)<<(8*k);
                    pixel=rgb;
                }
                if (pass.alpha) {
                    float alpha=rgba[3]*(wa*a.alpha+wb*b.alpha+wc*c.alpha)*scale/65025.f;
                    if (alpha<.001f) continue;
                    auto blend=[&](int bit){
                        float dst=float((pixels[i]>>bit)&255),src=float((pixel>>bit)&255);
                        float result=pass.additive?std::min(255.f,dst+src*alpha):std::lerp(dst,src,alpha);
                        return unsigned(result+.5f)<<bit;
                    };
                    pixel=0xff000000u|blend(0)|blend(8)|blend(16);
                }
                pixels[i]=pixel;
                if(!pass.noDepthWrite) depth[i] = z;
            }
        }
    }
    void present(SDL_Renderer* r) {
        if (capture) {
            auto surface=SDL_RenderReadPixels(r,nullptr);
            check(surface!=nullptr);
            bool saved=SDL_SaveBMP(surface,capture);
            SDL_DestroySurface(surface);
            check(saved);
            capture=nullptr;
        }
        check(SDL_RenderPresent(r));
    }
    void render(SDL_Renderer* r, const Room& fieldRoom, const Player& player, const std::string& pilot,
                float dt, const char* notice = nullptr, const Page* page = nullptr, Uint8 shade = 0, const Cinema* film = nullptr, bool offscreen = false) {
        using namespace DirectX;
        if(!page || page->menu || film) { currentText=nullptr; textPending=false; }
        if(camp && camp->mode!=Camp::Closed && !film && !camp->engineerOverlay()) {
            if(camp->viewingSuit() && !SDL_getenv("MSSAGA_SMOKE_SHOTS")) camp->rotateViewer(dt);
            camp->draw(fieldRoom.area);
            present(r);
            return;
        }
        bool combat = page && page->inBattle;
        bool storySeat=page && (page->messageId==31 || (page->messageId>=47 && page->messageId<=54));
        bool fortCall=page && fieldRoom.area==4 && page->messageId>=2608 && page->messageId<=2622;
        bool roadCall=page && dn11(fieldRoom.area) && page->messageId>=2705 && page->messageId<=2711;
        bool courtyardCall=page && fieldRoom.area==18187 && page->messageId>=2713 && page->messageId<=2718;
        bool ravenReturn=page && fieldRoom.area==18187 && page->messageId>=2753 && page->messageId<=2761;
        bool astonaCall=page && fieldRoom.area==4 && page->messageId>=2871 && page->messageId<=2890;
        bool intercept=page && fieldRoom.area==4 && page->messageId>=2891 && page->messageId<=2903;
        bool akterCall=page && fieldRoom.area==18195 && page->messageId>=2836 && page->messageId<=2841;
        bool verdeCall=page && fieldRoom.area==18173 && page->messageId>=2642 && page->messageId<=2649;
        bool ambushCall=page && fieldRoom.area==18181 && page->messageId>=2762 && page->messageId<=2770;
        bool verdeHall=page && fieldRoom.area==18175 && ((page->messageId>=2651 && page->messageId<=2658) ||
                       (page->messageId>=2679 && page->messageId<=2683));
        bool verdeMonitor=page && fieldRoom.area==18175 && page->messageId>=2691 && page->messageId<=2694;
        bool verdeDuel=page && fieldRoom.area==18175 && ((page->messageId>=2684 && page->messageId<=2690) ||
                       (page->messageId>=2695 && page->messageId<=2701));
        bool verdeSplit=page && fieldRoom.area==18175 && page->messageId>=2659 && page->messageId<=2678;
        bool flightCall=verdeHall || ambushCall || akterCall || verdeCall || intercept || astonaCall || ravenReturn || courtyardCall || roadCall || fortCall || (page && fieldRoom.gawFlight && page->messageId>=2558 && page->messageId<=2575);
        bool digginsCall=page && fieldRoom.area==4 &&
            ((page->messageId>=2407 && page->messageId<=2411) || (page->messageId>=2414 && page->messageId<=2417) ||
             (page->messageId>=2553 && page->messageId<=2556));
        bool cityCall=page && ((fieldRoom.area==4 && page->messageId>=2457 && page->messageId<=2467) ||
            (fieldRoom.area==18167 && page->messageId>=2468 && page->messageId<=2487) ||
            (fieldRoom.area==18135 && page->messageId>=2488 && page->messageId<=2490));
        bool cityCockpit=cityCall && page->messageId>=2473 && page->messageId<=2481;
        bool tunnelCall=page && (flightCall || cityCall || digginsCall || (page->messageId>=2267 && page->messageId<=2307) || (page->messageId>=2144 && page->messageId<=2148) || (page->messageId>=2151 && page->messageId<=2187) || (page->messageId>=2189 && page->messageId<=2194));
        bool farewell=page && fieldRoom.area==18187 && page->messageId>=2747 && page->messageId<=2752;
        bool soseiCall=verdeMonitor || verdeDuel || verdeSplit || farewell || (page && fieldRoom.area==18187 && page->messageId>=2719 && page->messageId<=2728);
        bool soseiSplit=verdeDuel || (verdeSplit && page->messageId<=2674) || (soseiCall && ((page->messageId>=2721 && page->messageId<=2726) ||
                                      (page->messageId>=2749 && page->messageId<=2751)));
        bool scriptedCall=page && (soseiCall || tunnelCall || (page->messageId>=2026 && page->messageId<=2028) || (page->messageId>=2122 && page->messageId<=2143 && page->messageId!=2126 && page->messageId!=2142) || (page->messageId>=1847 && page->messageId<=1904) || (page->messageId>=1909 && page->messageId<=2025 && page->messageId!=2004 && page->messageId!=2007) || (page->messageId>=1843 && page->messageId<=1845) || (page->messageId>=1808 && page->messageId<=1815) || (page->messageId>=1792 && page->messageId<=1807 && page->messageId!=1797) || (page->messageId>=1533 && page->messageId<=1634 && page->messageId!=1544 && page->messageId!=1630 && (page->messageId<1599 || page->messageId>1602)) || (page->messageId>=1522 && page->messageId<=1527) || (page->messageId>=1506 && page->messageId<=1519) || (page->messageId>=1349 && page->messageId<=1371) || (page->messageId>=1217 && page->messageId<=1306) || (page->messageId>=1191 && page->messageId<=1209) || (page->messageId>=1074 && page->messageId<=1081) || (page->messageId>=1002 && page->messageId<=1016) || (page->messageId>=832 && page->messageId<=905 && page->messageId!=855 && page->messageId!=876) || (page->messageId>=827 && page->messageId<=831) || (page->messageId>=710 && page->messageId<=724) || (page->messageId>=780 && page->messageId<=793) || (page->messageId>=798 && page->messageId<=810) || (page->messageId>=726 && page->messageId<=778 && page->messageId!=755) || (page->messageId>=634 && page->messageId<=660) || (fieldRoom.area==4 && ((page->messageId>=295 && page->messageId<=320) ||
            (page->messageId>=446 && page->messageId<=453) || page->messageId==323 || page->messageId==324 || (page->messageId>=395 && page->messageId<=412 && page->messageId!=409))) ||
            (fieldRoom.area==18197 && page->messageId>=325 && page->messageId<=333) ||
            (dn10(fieldRoom.area) && ((page->messageId>=599 && page->messageId<=602) ||
             (page->messageId>=607 && page->messageId<=633 && page->messageId!=626))) ||
            (dn23(fieldRoom.area) && page->messageId>=545 && page->messageId<=596) ||
            (pirateBase(fieldRoom.area) && page->messageId>=454 && page->messageId<=515 && (page->messageId<=495 || page->messageId>=501)) ||
            (fieldRoom.area==18199 && page->messageId>=334 && page->messageId<=348));
        bool call=page && !film && (scriptedCall || (fortVerde(fieldRoom.area) && page->messageId==244) || (moonArk(fieldRoom.area) && page->messageId>=155 && page->messageId<=170) || (fieldRoom.area==4 && ((page->messageId>=58 && page->messageId<=67) || (page->messageId>=92 && page->messageId<=103) || (page->messageId>=118 && page->messageId<=122) || (page->messageId>=125 && page->messageId<=139))));
        // Scriptwa and Scriptb07 keep earlier CPT windows open as each pilot joins.
        bool villageCall=call && (tunnelCall || (page->messageId>=2122 && page->messageId<=2143));
        int windows[8]={-1,-1,-1,-1,-1,-1,-1,-1};
        if(villageCall) {
            int id=page->messageId;
            int flightModel[4]{}, flightMotion[4]{};
            if(flightCall) {
                // Scriptwa member 2 CPT_OpenMonitor slots 0..3 and their motion changes.
                auto open=[&](int slot,int position,int model,int motion) {
                    windows[slot]=position;
                    flightModel[slot]=model;
                    flightMotion[slot]=motion;
                };
                if(lastMessage!=id) {
                    villageSeats={};
                    if(ravenReturn && (id==2754 || id==2755 || id==2756 || id==2759)) radioFrame=0;
                }
                lastMessage=id;
                if(verdeHall) {
                    if(id<=2658) {
                        open(1,0,29,id==2658?5959:5938);
                        if(id==2652) open(0,8,9,5852);
                        if(id>=2654) open(2,2,1035,8604);
                    } else if(id==2679) open(0,2,11,6024);
                    else if(id==2681) open(0,8,1007,6368);
                    else if(id==2680) open(0,8,1010,6631);
                    else if(id==2682) open(0,8,46,6712);
                    else open(0,4,36,6110);
                } else if(ambushCall) {
                    if(id<=2764) {
                        open(0,2,29,5938);
                        if(id>=2763) open(1,0,9,5852);
                        if(id==2764) open(2,4,36,6118);
                    } else if(id==2765) open(0,4,1007,6368);
                    else if(id==2766 || id==2770) open(0,4,1010,6631);
                    else if(id==2769) open(0,4,46,6712);
                    else {
                        open(0,0,11,6024);
                        if(id==2768) open(1,2,29,5938);
                    }
                } else if(akterCall) {
                    open(2,0,1026,7922);
                    if(id>=2837) open(0,2,9,5852);
                    if(id>=2839) open(1,8,11,6029);
                } else if(verdeCall) {
                    open(1,0,29,id>=2648?5959:5938);
                    if(id>=2643) open(0,2,9,5856);
                } else if(intercept) {
                    if(id==2892 || id==2893) open(0,4,9,5852);
                    if(id>=2894) open(1,0,1007,id>=2896?6379:6368);
                    if(id>=2895) open(0,2,9,id>=2898?5876:5852);
                } else if(astonaCall) {
                    // Scriptwa 13461..13878. Astona is off camera.
                    if(id>=2872 && id<=2887) open(0,0,9,id<2875?5852:5856);
                    if(id>=2879 && id<=2887)
                        open(1,2,46,id<2881?6712:id<2884?6724:id<2886?6726:6720);
                } else if(ravenReturn) {
                    // Scriptdk member 1: each radio replaces the previous caller.
                    if(id==2754) open(1,0,29,5959);
                    if(id==2755) open(2,0,11,6031);
                    if(id>=2756 && id<=2758) open(3,0,36,6114);
                    if(id>=2759) open(0,4,9,5852);
                } else if(courtyardCall) {
                    // Scriptdk 1500, CPT_OpenMonitor positions 0, 2 and 4.
                    if(id==2713) roadGuest=0;
                    if(id==2714 || id==2715) roadGuest=id;
                    open(1,0,36,6110);
                    if(roadGuest==2714) open(2,2,46,6712);
                    if(roadGuest==2715) open(2,2,1010,6632);
                    if(id==2716) open(0,4,29,5942);
                } else if(roadCall) {
                    // Scriptdk 330..357, 465, 520, 628/700 and 741.
                    if(id<=2708) roadGuest=0;
                    if(id==2709 || id==2710) roadGuest=id;
                    open(0,2,9,5852);
                    if(id>=2707) open(1,0,29,5938);
                    if(roadGuest==2709) open(3,6,1007,6368);
                    if(roadGuest==2710) open(3,6,1010,6631);
                    if(id==2711) open(2,8,36,6114);
                } else if(fortCall) {
                    open(0,0,9,id>=2613?5876:5852);
                    open(1,2,46,id>=2611?6720:6712);
                } else if(id<=2559) { open(0,0,46,id==2558?6712:6720); open(1,2,9,5867); }
                else if(id==2560) open(0,0,46,6720);
                else if(id==2561) open(1,2,11,6024);
                else if(id==2562) open(3,6,36,6110);
                else if(id==2563) open(2,8,1010,6631);
                else if(id==2564) open(1,2,29,5962);
                else if(id<=2569) {
                    open(0,0,9,5859);
                    if(id>=2567) open(2,8,11,6028);
                    if(id>=2568) open(3,6,36,6114);
                } else if(id<=2572) {
                    open(2,8,1010,6626);
                    if(id>=2571) open(1,2,29,5959);
                    if(id==2572) open(3,6,11,6047);
                } else {
                    open(0,8,46,6712);
                    if(id>=2574) open(1,0,9,5852);
                }
            } else if(cityCall) {
                if(id==2473 && lastMessage!=id) villageSeats[6].reset();
                if((id>=2488)!=(lastMessage>=2488)) {
                    villageSeats[0].reset();
                    villageSeats[5].reset();
                }
                lastMessage=id;
                if(id<=2467) { windows[0]=0; windows[1]=8; windows[5]=6; windows[2]=2; }
                else if(id<=2470) { windows[3]=2; if(id>=2469) windows[2]=0; }
                else if(id<=2472) windows[6]=2;
                else if(id==2483 || id==2484) { windows[2]=0; if(id==2484) windows[3]=2; }
                else if(id>=2488) { windows[0]=0; windows[5]=2; if(id==2490) windows[7]=4; }
                else if(id>=2486) { windows[0]=2; windows[2]=0; }
            } else if(digginsCall) {
                // Scriptwa member 2, CPT_OpenMonitor slots in command order.
                if(id>=2553) windows[7]=4;
                else if(id<=2411) windows[0]=8;
                else { windows[0]=2; windows[1]=8; windows[2]=0; windows[3]=6; }
            } else if(tunnelCall) {
                // Scriptdy monitor positions (0x1f), close (0x20) and release (0x21).
                if(id>=2301) {
                    if(id>=2302 && id<=2306) windows[3]=0;
                    if(id>=2303 && id<=2306) windows[2]=6;
                    if(id==2306) windows[1]=8;
                } else if(id>=2299) windows[4]=4;
                else if(id>=2294) {
                    windows[1]=2;
                    if(id>=2295) windows[3]=6;
                    if(id>=2296) windows[2]=8;
                    if(id>=2297) windows[0]=0;
                } else if(id>=2279) {
                    windows[1]=2;
                    if(id>=2280) windows[0]=0;
                    if(id>=2284) windows[4]=4;
                } else if(id>=2267) {
                    windows[0]=0;
                    windows[id>=2270?2:1]=2;
                } else if(id>=2189) {
                    windows[2]=2;
                    if(id>=2190) windows[3]=6;
                    if(id>=2191) windows[1]=8;
                    if(id>=2193) windows[0]=0;
                } else if(id<=2148) { windows[2]=0; if(id>=2145) windows[0]=2; }
                else if(id<2165) { windows[2]=8; if(id>=2152) windows[0]=2; if(id>=2154) windows[3]=0; }
                else {
                    windows[3]=0;
                    if(id>=2167) windows[0]=2;
                    if(id>=2173) windows[1]=8;
                    if(id>=2179) windows[2]=6;
                }
            } else if(id<2127) { windows[1]=2; if(id>=2123) windows[0]=0; }
            else if(id==2143) windows[2]=4;
            else {
                windows[2]=8;
                if(id>=2128) windows[0]=0;
                if(id>=2131) windows[1]=2;
            }
            for(int k=0;k<8;++k) if(windows[k]>=0) {
                auto& seat=villageSeats[k];
                auto& pane=villageViews[k];
                // Scriptdh 1417, 1456, 1495: preset 0 at distance 100 for all three.
                if(!seat && ravenReturn) {
                    auto build=camp->pilotBuild(k);
                    seat=std::make_unique<Cinema>(archive,mods,flightModel[k],k?18:0,flightMotion[k],
                                                  nullptr,nullptr,nullptr,nullptr,k,build.parts[0]);
                    auto& fov=seat->room.fov;
                    fov=360.f/XM_PI*std::atan(std::tan(fov*XM_PI/360.f)*100.f/120.f);
                }
                if(!seat && courtyardCall) {
                    int pilotId=k==0?1:k==1?3:roadGuest==2714?10:9;
                    auto build=camp->pilotBuild(pilotId);
                    seat=std::make_unique<Cinema>(archive,mods,flightModel[k],0,flightMotion[k],
                                                  nullptr,nullptr,nullptr,nullptr,pilotId,build.parts[0]);
                }
                if(!seat && verdeHall) {
                    int preset=k==2?9:k==1 && id!=2653?18:0;
                    seat=std::make_unique<Cinema>(archive,mods,flightModel[k],preset,flightMotion[k]);
                    auto& fov=seat->room.fov;
                    fov=360.f/XM_PI*std::atan(std::tan(fov*XM_PI/360.f)*100.f/110.f);
                }
                if(!seat && (akterCall || verdeCall)) {
                    int preset=verdeCall?(k?18:9):k==2?(id>=2838?18:0):9;
                    int who=k==2?-1:k==0?0:verdeCall?1:2;
                    seat=std::make_unique<Cinema>(archive,mods,flightModel[k],preset,flightMotion[k],
                                                  nullptr,nullptr,nullptr,nullptr,who,who<0?0:camp->pilotBuild(who).parts[0]);
                    auto& fov=seat->room.fov;
                    float distance=verdeCall?110.f:k==2 && id>=2838?90.f:100.f;
                    fov=360.f/XM_PI*std::atan(std::tan(fov*XM_PI/360.f)*100.f/distance);
                }
                if(!seat && intercept && id>=2894) {
                    int who=k?6:0;
                    seat=std::make_unique<Cinema>(archive,mods,flightModel[k],k?18:9,flightMotion[k],
                                                  nullptr,nullptr,nullptr,nullptr,who,k?30:camp->pilotBuild(0).parts[0]);
                    auto& fov=seat->room.fov;
                    fov=360.f/XM_PI*std::atan(std::tan(fov*XM_PI/360.f)*100.f/110.f);
                }
                if(!seat && astonaCall && k==1)
                    seat=std::make_unique<Cinema>(archive,mods,46,0,flightMotion[k],
                                                 nullptr,nullptr,nullptr,nullptr,10,camp->pilotBuild(10).parts[0]);
                if(!seat && flightCall) {
                    seat=std::make_unique<Cinema>(archive,mods,flightModel[k],0,flightMotion[k]);
                    if(ambushCall) {
                        auto& fov=seat->room.fov;
                        fov=360.f/XM_PI*std::atan(std::tan(fov*XM_PI/360.f)*100.f/110.f);
                    }
                }
                if(!seat && digginsCall && k==7) seat=std::make_unique<Cinema>(archive,mods,46,0,id<=2554?6736:6720);
                if(!seat && cityCall && id>=2488) {
                    if(k==0) seat=std::make_unique<Cinema>(archive,mods,9,0,5852);
                    if(k==5) seat=std::make_unique<Cinema>(archive,mods,11,0,6024);
                    if(k==7) seat=std::make_unique<Cinema>(archive,mods,46,0,6720);
                }
                if(!seat && k==6) seat=std::make_unique<Cinema>(archive,mods,1037,9,8776);
                if(!seat && k==5) seat=std::make_unique<Cinema>(archive,mods,11,9,6024);
                if(!seat && k==4) seat=std::make_unique<Cinema>(archive,mods,1026,0,7916);
                if(!seat) seat=std::make_unique<Cinema>(archive,mods,k==3?1010:k==2?36:k?29:9,k==3?18:k==1?17:9,k==3?6626:k==2?6110:k?5938:5852);
                if(!pane) pane=std::make_unique<Viewport>(r,font);
                seat->sample(std::fmod(radioFrame,float(seat->frames)));
                pane->render(r,fieldRoom,player,pilot,dt,nullptr,nullptr,0,seat.get(),true);
            }
            radioFrame+=dt*30;
        } else if(std::any_of(villageViews.begin(),villageViews.end(),[](auto& v){return bool(v);})) {
            villageViews={}; villageSeats={};
        }
        bool tristanCall=ravenReturn && page->messageId<=2758;
        if(!soseiCall && !tristanCall && (courtyardSeats[0].film || courtyardSeats[1].film)) courtyardSeats={};
        if(soseiCall || tristanCall) {
            auto seat=[&](int slot,int model,int motion) {
                auto& c=courtyardSeats[slot];
                int preset=page->seats[slot];
                if(!c.film || c.motion!=motion || c.preset!=preset) {
                    c.film=std::make_unique<Cinema>(archive,mods,model,preset,motion);
                    // func_00558DB0 scales viewX by 100 / CPT distance.
                    auto& fov=c.film->room.fov;
                    float distance=slot?page->camera.speed:(farewell || tristanCall || (verdeSplit && page->messageId==2676))?110:100;
                    fov=360.f/XM_PI*std::atan(std::tan(fov*XM_PI/360.f)*100.f/distance);
                    c.motion=motion;
                    c.preset=preset;
                    c.frame=0;
                }
                c.film->expression(archive,mods,page->stage.face[slot],dt);
                c.film->sample(c.frame);
                c.frame=std::fmod(c.frame+dt*30.f,float(c.film->frames));
                return c.film.get();
            };
            film=(verdeMonitor || tristanCall || page->messageId==2748 || (verdeSplit && page->messageId==2676))?seat(0,9,page->stage.pilotMotion):
                 seat(1,verdeDuel?(page->messageId<=2690?11:29):1000+page->stage.marker,page->stage.motion);
            if(soseiSplit) {
                if(!splitView) splitView=std::make_unique<Viewport>(r,font);
                const auto* hero=seat(0,verdeSplit && (page->messageId<=2663 || page->messageId>=2671)?29:9,page->stage.pilotMotion);
                // Scriptdi 0x1d(2,0/1,2) puts the party on the left.
                if(verdeSplit) std::swap(film,hero);
                splitView->render(r,fieldRoom,player,pilot,dt,nullptr,nullptr,0,hero,true);
            }
        } else if(cityCockpit) {
            // Scriptdh CPT_OpenCockpitGamen layout 2 pairs the boy with
            // Tristan, then Tremmie. Layout 0 leaves only the boy on screen.
            auto seat=[&](int k,int model,int motion) {
                auto& chair=villageSeats[k];
                if(!chair) chair=std::make_unique<Cinema>(archive,mods,model,k==6?10:19,motion);
                chair->sample(std::fmod(radioFrame,float(chair->frames)));
                return chair.get();
            };
            auto boy=seat(6,1037,8776);
            int id=page->messageId;
            film=id<=2475?seat(0,9,5852):id<=2480?seat(2,36,6110):boy;
            if(film!=boy) {
                if(!splitView) splitView=std::make_unique<Viewport>(r,font);
                splitView->render(r,fieldRoom,player,pilot,dt,nullptr,nullptr,0,boy,true);
            }
        } else if(villageCall && page->messageId>=2301 && page->messageId<=2307) {
            // Scriptdy 0x1d keeps Tristan in the main view under the three monitors.
            if(!radio || radioActor!=1 || radioPreset!=10 || radioMotion!=5865) {
                radioActor=1; radioPreset=10; radioMotion=5865;
                radio=std::make_unique<Cinema>(archive,mods,9,radioPreset,radioMotion);
            }
            radio->sample(std::fmod(radioFrame,float(radio->frames)));
            film=radio.get();
        } else if(call && !villageCall) {
            int id=page->messageId;
            int actor=scriptedCall?page->actor:id==244?3:id>=163?(id%2?1:39):id==161?3:id>=155?(id==155 || id==157?3:1):id>=125?(id==126 || id==130 || id==132?3:id==129 || id==135 || id==137 || id==139?47:1):
                      id>=100?(id==100 || id==102 || id==119 || id==121?3:1):id>=92?(id==93 || id==94 || id==96 || id==99?3:1):
                      id==58?1:(id&1) && id!=67?3:12;
            int preset=scriptedCall?page->camera.angle:actor==1?18:actor==3?9:actor==39?22:0;
            int motion=scriptedCall?page->stage.motion:actor==1?5852:actor==3?6024:actor==47?9550:actor==39?8948:6803;
            if(!radio || radioActor!=actor || radioMotion!=motion || radioPreset!=preset) {
                radioActor=actor; radioMotion=motion; radioPreset=preset;
                radio=std::make_unique<Cinema>(archive,mods,actor==10 || actor==34?1000+actor:actor==42?1042:actor==7?1007:actor==11?46:actor==25?40:actor==8?39:actor==44?37:actor==4?36:actor==5?35:actor==43?33:actor==9?31:actor==59?30:actor==2?29:actor==1?9:actor==3?11:actor==47?21:actor==39?8:16,
                    preset,motion);
                radioFrame=0;
            }
            radio->sample(radioFrame);
            radioFrame=std::fmod(radioFrame+dt*30.f,float(radio->frames));
            film=radio.get();
        } else radio.reset();
        if(intercept && page->messageId>=2894) {
            bool salute=page->messageId==2903;
            if(!shiningScene || salute!=shiningSalute) {
                shiningScene=std::make_unique<Cinema>(archive,mods,Cinema::BattleScene{true,salute});
                shiningSalute=salute;
                shiningFrame=0;
            }
            shiningScene->sample(shiningFrame);
            shiningFrame+=dt*30;
            float duration=float(shiningScene->frames);
            shiningFrame=salute?std::min(duration-1,shiningFrame):std::fmod(shiningFrame,duration);
            film=shiningScene.get();
        } else shiningScene.reset();
        bool cockpit=call || storySeat || (page && !combat && page->messageId>=24 && page->messageId<=26);
        bool split=cockpit && (soseiSplit || (cityCockpit && page->messageId<=2480) || page->messageId==26 || (page->messageId>=50 && page->messageId<=53));
        bool insetView=page && (!film || verdeMonitor) && !combat && page->stage.monitor>=0;
        if(insetView) {
            bool useFritz=!page->stage.marker;
            int motion=useFritz?page->stage.motion:page->stage.pilotMotion;
            int preset=page->seats.at(page->stage.monitor);
            if(!monitor || monitorPreset!=preset || monitorMotion!=motion) {
                monitor=std::make_unique<Cinema>(archive,mods,verdeMonitor && page->messageId==2694?29:useFritz?11:9,preset,motion);
                if(fieldRoom.area==18175 && page->messageId>=2702 && page->messageId<=2703) {
                    auto& fov=monitor->room.fov;
                    fov=360.f/XM_PI*std::atan(std::tan(fov*XM_PI/360.f)*100.f/110.f);
                }
                monitorMotion=motion; monitorPreset=preset; monitorTime=0;
            }
            monitor->expression(archive,mods,page->stage.face[useFritz],dt);
            monitor->sample(std::min(monitorTime,float(monitor->frames)));
            monitorTime+=dt*30;
            if(!splitView) splitView=std::make_unique<Viewport>(r,font);
            splitView->render(r,fieldRoom,player,pilot,dt,nullptr,nullptr,0,monitor.get(),true);
        } else monitor.reset();
        if(storySeat) {
            auto prepare=[&](auto& model,int& previous,int preset,int id) {
                if(previous!=preset || !model) {
                    model=std::make_unique<Cinema>(archive,mods,id,preset);
                    previous=preset;
                }
            };
            prepare(tristan,tristanPreset,page->seats[0],page->messageId==31?12:9);
            if(page->messageId!=31) prepare(fritz,fritzPreset,page->seats[1],11);
            if(page->messageId!=lastMessage) seatStart=SDL_GetTicksNS();
            lastMessage=page->messageId;
            float t=float(SDL_GetTicksNS()-seatStart)*3e-8f;
            tristan->expression(archive,mods,page->stage.face[0],dt);
            if(fritz) fritz->expression(archive,mods,page->stage.face[1],dt);
            tristan->sample(std::fmod(t,float(tristan->frames)));
            if(fritz) fritz->sample(std::fmod(t,float(fritz->frames)));
            film=page->messageId==48?fritz.get():tristan.get();
            if(split) {
                if(!splitView) splitView=std::make_unique<Viewport>(r,font);
                splitView->render(r,fieldRoom,player,pilot,dt,nullptr,nullptr,0,fritz.get(),true);
            }
        } else if (cockpit && !call) {
            if (!soldier) soldier=std::make_unique<Cinema>(archive,mods,8);
            if (!pilotSeat) pilotSeat=std::make_unique<Cinema>(archive,mods,10);
            if (split && !splitView) splitView=std::make_unique<Viewport>(r,font);
            if (page->messageId!=lastMessage) seatStart=SDL_GetTicksNS();
            lastMessage=page->messageId;
            float t=float(SDL_GetTicksNS()-seatStart)*3e-8f;
            soldier->sample(std::fmod(t,float(soldier->frames)));
            pilotSeat->expression(archive,mods,page->stage.face[0],dt);
            pilotSeat->sample(std::min(t,float(pilotSeat->frames)));
            film=page->messageId==25?pilotSeat.get():soldier.get();
            if (split) splitView->render(r,fieldRoom,player,pilot,dt,nullptr,nullptr,0,pilotSeat.get(),true);
        }
        auto* menu=combat?(page->menu?page->menu:page->dialogueArena):nullptr;
        bool wild=menu && menu->setup.terrain;
        if (combat && !arena) {
            arena = std::make_unique<Room>(load_first_arena(archive,mods,wild?&menu->setup:nullptr));
            // Consecutive encounters on the same map can have entirely different rig layouts.
            arena->worldCell=++arenaGeneration;
        }
        int marker=page && !film && !combat?page->stage.marker:0;
        if(marker && (!staged || staged->room.area!=0x40000u+marker))
            staged=std::make_unique<Cinema>(archive,mods,fieldRoom,marker);
        bool town=!film && !combat && isTown(fieldRoom.area);
        if(town && (!staged || staged->room.area!=fieldRoom.area))
            staged=std::make_unique<Cinema>(archive,mods,fieldRoom,0);
        if(!marker && !town) staged.reset();
        const auto& room = film ? film->room : combat ? *arena : staged?staged->room:fieldRoom;
        std::vector<XMMATRIX> pose;
        auto* hit=menu && menu->step==BattleMenu::Playback?&menu->turn.hits.at(menu->action):nullptr;
        float phase=hit?menu->actionTime:0.f;
        bool closeRange=hit && hit->melee();
        bool paired=wild && menu->setup.paired();
        bool third=wild && menu->setup.recruited();
        int allyFocus=wild?(hit?(hit->target<6?hit->target:hit->actor):menu->actor):0;
        Point gm=allyFocus==2?room.stage.third:allyFocus==1?room.stage.partner:room.stage.ally, foe=wild?room.stage.positions.at(menu->focus()):room.stage.enemy;
        float retreat=-1;
        if (closeRange) {
            // Move to the 15-unit contact distance and stay there for the counter.
            float dx=foe.x-gm.x,dz=foe.z-gm.z;
            // Turn slot 3 is four ticks into the sixteen-tick approach.
            float approach=hit->counter?std::clamp((hit->duration()-phase)/.6f,0.f,1.f):
                std::clamp((phase*30.f-(hit->enemyRush()?5.f:10.f))/16.f,0.f,1.f);
            bool pending=!hit->counter && menu->action+1<menu->turn.hits.size() &&
                         menu->turn.hits[menu->action+1].counter;
            float span=std::hypot(dx,dz);
            if(!pending && (hit->hp || !hit->counter)) {
                // Keep contact during the wind-up and plant the feet before idle.
                float window=hit->counter || !hit->hp?.6f:.4f;
                retreat=std::min(1.f,1.f+(phase-hit->duration())/window);
                if(retreat>=0) {
                    float t=std::clamp((retreat-.16f)/.66f,0.f,1.f);
                    approach=1-t;
                    // Approximate the root trajectory separately from the joint clip.
                    (hit->enemyRush()?foe:gm).y+=std::clamp((span-15.f)*.22f,0.f,6.f)*4*t*(1-t);
                }
            } else if(hit->counter) approach=1;
            float f=approach*(1.f-15.f/std::max(span,15.f));
            if(hit->enemyRush()) { foe.x-=dx*f; foe.z-=dz*f; }
            else { gm.x+=dx*f; gm.z+=dz*f; }
        }
        if (!room.effects.empty()) effectTicks=std::fmod(effectTicks+double(dt)*30,60000.);
        unsigned tick=unsigned(effectTicks);
        if (film) pose=film->pose;
        else {
        auto& baseClip = room.clips[combat ? 0 : player.motion];
        if (combat) battleTime=std::fmod(battleTime+dt,baseClip.duration);
        else battleTime=0;
        float time = combat ? battleTime : std::fmod(player.animation_time, 1.f) * baseClip.duration;
        const Clip* activeClip=&baseClip;
        // The same HAnim channels drive each articulated battle rig. Only
        // use the captured item-specific attack motions for their own items.
        auto actionClip=[&](bool enemy) {
            bool attacking=enemy==(hit->actor>=6) && (hit->actor<6)!=(hit->target<6);
            if(retreat>=0 && enemy==hit->enemyRush()) {
                activeClip=&room.turnClips[7]; time=retreat*activeClip->duration;
            } else if (attacking && closeRange && (!wild || hit->item==609 || hit->item==550)) {
                if(phase<1.6f || hit->hp) {
                    activeClip=&room.turnClips[hit->item==550?(hit->counter?1:5):0];
                    time=std::min(hit->counter?phase:phase*40/41,activeClip->duration);
                }
            } else if (attacking && (hit->item==478 || (!wild && hit->actor==8)) && phase<1.45f) {
                float fire=phase-20.f/30;
                activeClip=&room.turnClips[fire<0?3:4];
                time=fire<0?std::max(0.f,fire+.5f):std::fmod(fire,activeClip->duration);
            } else if (!attacking && !hit->hp && phase>=hit->contact()) {
                activeClip=&room.turnClips[6];
                time=std::min(activeClip->duration,(phase-hit->contact())*50/51);
            } else if (!attacking && hit->delta<0 && phase>=hit->contact() &&
                       phase<hit->contact()+room.turnClips[2].duration) {
                activeClip=&room.turnClips[2]; time=phase-hit->contact();
            }
        };
        pose.resize(room.rig.size());
        auto anchor =
            XMMatrixRotationY(player.facing) * XMMatrixTranslation(player.pos.x, player.pos.y, player.pos.z);
        size_t effect=0;
        if(opening) lidTime=std::min(10.f,lidTime+dt);
        float effectTime=float(tick%120)/30.f;
        for (size_t i = 0; i < room.rig.size(); ++i) {
            if (effect<room.effects.size() && i==room.effects[effect].first) {
                const auto& e=room.effects[effect++];
                auto pos=e.origin;
                anchor=XMMatrixTranslation(pos.x,pos.y,pos.z);
                activeClip=&e.clip;
                time=std::fmod(effectTime,e.clip.duration+1.f/30.f);
                if(e.doorFlag) {
                    anchor=XMMatrixRotationX(-XM_PIDIV2)*anchor;
                    time=room.movingDoor==e.doorFlag?room.doorTime:0.f;
                }
                if(e.object>=0) {
                    auto& obj=room.objects.at(e.object);
                    if(obj.chest()) {
                        anchor=XMMatrixRotationY(obj.yaw)*anchor;
                        time=inventory.opened(obj.id) ? (opening==obj.id ?
                            std::min(lidTime,e.clip.duration):e.clip.duration) : 0;
                    } else time=std::fmod(effectTime,2.f);
                }
                if (e.delay>=0) {
                    time=float((int(tick%60)+60-e.delay)%60)/30.f;
                    if (time>=18.f/30.f) anchor=XMMatrixScaling(0,0,0);
                }
            }
            if(wild && i>=room.stage.secondRig) {
                for(int n=0;n<5;++n) if(room.stage.roots[n]==i) {
                    auto pos=n==menu->focus()?foe:room.stage.positions[n];
                    float facing=std::atan2(gm.x-pos.x,gm.z-pos.z);
                    anchor=XMMatrixRotationY(facing)*XMMatrixTranslation(pos.x,pos.y,pos.z);
                    bool acting=hit && (hit->actor>=6 || hit->target>=6) && !hit->healing() && !hit->selfAction() && n==menu->focus();
                    bool falling=acting && hit->target==6+n && !hit->hp;
                    if(!menu->shownHp(n) && !falling) anchor=XMMatrixTranslation(0,-1000,0);
                    activeClip=&baseClip; time=battleTime;
                    if(acting && menu->setup.units[n].parts[0]<268) actionClip(true);
                }
            } else if (combat && (i==0 || i==room.stage.secondRig || (paired && i==room.stage.partnerRig) || (third && i==room.stage.thirdRig))) {
                bool enemy=i==room.stage.secondRig;
                int partner=third && i==room.stage.thirdRig?2:int(paired && i==room.stage.partnerRig);
                bool active=enemy || partner==allyFocus;
                auto pos=enemy?foe:active?gm:partner==2?room.stage.third:partner?room.stage.partner:room.stage.ally;
                float facing=wild?std::atan2(foe.x-pos.x,foe.z-pos.z):enemy?0.f:XM_PI;
                activeClip=&baseClip;
                time=battleTime;
                if(hit && active && !hit->selfAction() && !hit->healing()) {
                    if(closeRange) facing=std::atan2(foe.x-gm.x,foe.z-gm.z)+(enemy?XM_PI:0.f)-(enemy==hit->enemyRush()?1.f/30:0.f);
                    actionClip(enemy);
                }
                if(traceShot && activeClip!=&baseClip) {
                    // Audit the clip and time actually selected for rendering.
                    auto label=activeClip==&room.turnClips[6]?"down":activeClip==&room.turnClips[5]?"axe":activeClip==&room.turnClips[2]?"flinch":
                        hit->counter?"counter":hit->melee()?"knuckle":"ranged";
                    std::cout<<"REF "<<label;
                    for(const auto& track:activeClip->tracks) {
                        auto k=joint_at(track,time);
                        for(float x:k.q) std::cout<<' '<<x;
                        std::cout<<' '<<k.p.x<<' '<<k.p.y<<' '<<k.p.z;
                    }
                    std::cout<<"\n";
                }
                if(!enemy && (paired || third) && !menu->allyShown(partner).hp && !(hit && active && !hit->hp && hit->target<6))
                    pos.y=-1000;
                anchor=XMMatrixRotationY(facing)*XMMatrixTranslation(pos.x,pos.y,pos.z);
            }
            const auto& bone = room.rig[i];
            auto local = XMMatrixIdentity();
            if (bone.track >= 0) {
                const auto& keys = activeClip->tracks.at(bone.track);
                auto k=joint_at(keys,time);
                if(hit && activeClip!=&baseClip && activeClip!=&room.turnClips[6]) {
                    // Ease out of a held final key before returning to idle.
                    float end=activeClip==&room.turnClips[7]?hit->duration():activeClip==&room.turnClips[2]?hit->contact()+activeClip->duration:
                              closeRange?(!hit->hp?1.6f:hit->duration()):1.45f;
                    float f=std::clamp((phase-end+.1f)*10,0.f,1.f);
                    if(f>0) {
                        auto idle=joint_at(baseClip.tracks.at(bone.track),battleTime);
                        auto q=[](const Key& key){return XMVectorSet(key.q[0],key.q[1],key.q[2],key.q[3]);};
                        XMFLOAT4 rotation;
                        XMStoreFloat4(&rotation,blend_rotation(q(k),q(idle),f));
                        k.q={rotation.x,rotation.y,rotation.z,rotation.w};
                        k.p={std::lerp(k.p.x,idle.p.x,f),std::lerp(k.p.y,idle.p.y,f),std::lerp(k.p.z,idle.p.z,f)};
                    }
                }
                local=XMMatrixRotationQuaternion(XMVectorSet(k.q[0],k.q[1],k.q[2],k.q[3])) *
                      XMMatrixTranslation(k.p.x,k.p.y,k.p.z);
            }
            if(bone.beaconPulse) {
                // BMAP func_00567088, 60-frame pulse on save nodes 2 and 3.
                int frameNo=int(tick%60);
                float t=std::min(frameNo,60-frameNo)/30.f;
                local=XMMatrixScaling(1+.05f*t,1+.05f*t,1+.20f*t)*local;
            }
            if(!bone.glow.empty()) {
                auto s=bone.glow[tick%60].scale;
                local=XMMatrixScaling(s.x,s.y,s.z)*local;
            }
            pose[i] = local * (bone.parent < 0 ? anchor : pose[bone.parent]);
        }
        if(room.gawFlight) pose.at(0)=anchor;
        }
        if(town) staged->townPilot(player.pos,player.facing,player.motion,player.animation_time,dt,pose);
        else if(staged) {
            staged->expression(archive,mods,page->stage.face[1],dt);
            staged->stageActor(archive,mods,page->stage.motion,dt,pose);
        }
        auto poseCamera = film ? CameraPose{{},0,0,256.f/std::tan(room.fov*XM_PI/360.f),film->nearClip} : combat ? CameraPose{room.eye,room.stage.heading,room.stage.pitch,
            256.f/std::tan(room.fov*XM_PI/360.f),room.stage.nearClip} : rig.pose(room, player, page, dt);
        // SNE_WA 40 builds only the original letterboxed camera frame.
        // Fit its horizontal aperture to 16:9 without exposing the ends of the set.
        bool snowScene=film && room.area==0x20000+40;
        if(snowScene) poseCamera.focal*=fieldWidth/640.f;
        if(wild && menu->setup.terrain==16 && menu->setup.opponents[2].id==176) poseCamera={{-23,22,64},.29f,-.215f,396.f,1.f};
        else if(wild) poseCamera={{-20,19,54},.29f,-.26f,420.f,1.f};
        else if(hit) {
            // Cut back wide for the retreat so the GM does not walk out
            // of the close camera while both units reset to their marks.
            if(!hit->counter || phase<hit->duration()-.6f)
                poseCamera=battleCamera(room.stage,*hit,phase);
            if(traceShot) {
                traceShot=false;
                auto& c=poseCamera;
                float cp=std::cos(c.pitch);
                std::cout<<"REF shot"<<(menu->rounds?menu->rounds+2:menu->action)<<' '<<c.eye.x<<' '<<c.eye.y<<' '<<c.eye.z
                         <<' '<<std::sin(c.angle)*cp<<' '<<std::sin(c.pitch)<<' '<<-std::cos(c.angle)*cp
                         <<' '<<gm.x<<' '<<gm.y<<' '<<gm.z<<' '<<foe.x<<' '<<foe.y<<' '<<foe.z<<std::endl;
            }
        }
        if(preview && combat) {
            TurnHit sample{};
            sample.closeAttack=!relativeShot;
            sample.actor=8; sample.target=0;
            poseCamera=battleCamera(room.stage,sample,previewFrame,&*preview);
        }
        if(dev::request.mode && !film) {
            if(fly) poseCamera=inspection;
            else inspection=poseCamera;
        }
        if (gpu) {
            try {
                gpu->draw(r, room, poseCamera.eye, poseCamera.angle, poseCamera.pitch,
                          poseCamera.focal, poseCamera.nearClip, poseCamera.farClip, pose,tick,film!=nullptr);
            } catch (const std::exception& e) {
                std::cerr << "GPU field draw failed: " << e.what() << "\n";
                software(r);
            }
        }
        if (!gpu) {
            auto rgb=room.background;
            std::fill(pixels.begin(), pixels.end(), 0xff000000u|rgb[0]|(rgb[1]<<8)|(rgb[2]<<16));
            std::fill(depth.begin(), depth.end(), 0.f);
            float c = std::cos(poseCamera.angle), s = std::sin(poseCamera.angle),
                  cp = std::cos(poseCamera.pitch), sp = std::sin(poseCamera.pitch);
            auto camera = [&](const Vertex& v) {
                if (film) {
                    auto vec=XMVector3TransformCoord(XMVectorSet(v.p.x,v.p.y,v.p.z,1),pose.at(v.joint-1));
                    return CamVertex{XMVectorGetX(vec),XMVectorGetY(vec),-XMVectorGetZ(vec),v.u+(room.sceneUOffset.empty()?0.f:room.sceneUOffset.at(v.joint-1)),v.v,float(v.r),float(v.g),float(v.b),
                                     v.alpha*(room.sceneOpacity.empty()?1.f:room.sceneOpacity.at(v.joint-1))};
                }
                float dx = v.p.x - poseCamera.eye.x, dz = v.p.z - poseCamera.eye.z, y = v.p.y - poseCamera.eye.y,
                      f = dx * s - dz * c;
                return CamVertex{dx * c + dz * s, y * cp - f * sp, y * sp + f * cp, v.u, v.v,
                                 float(v.r),float(v.g),float(v.b),float(v.alpha)};
            };
            float near_z = poseCamera.nearClip;
            auto draw_triangle = [&](const Triangle& t,MaterialPass pass={}) {
                CamVertex points[]{camera(t.a), camera(t.b), camera(t.c)};
                if (std::max({points[0].z, points[1].z, points[2].z}) < near_z)
                    return;
                CamVertex poly[4];
                int count = 0;
                for (int i = 0; i < 3; ++i) {
                    auto p = points[i], q = points[(i + 1) % 3];
                    if (p.z >= near_z)
                        poly[count++] = p;
                    if ((p.z >= near_z) != (q.z >= near_z))
                        poly[count++] = cut(p, q, (near_z - p.z) / (q.z - p.z));
                }
                for (int i = 2; i < count; ++i)
                    triangle(project(poly[0], poseCamera.focal), project(poly[i - 1], poseCamera.focal),
                             project(poly[i], poseCamera.focal), room.textures[t.texture],poseCamera.farClip,pass,room.fog);
            };
            for (const auto& t : room.triangles) {
                if((!staged && !room.gawFlight) || !t.a.joint) { draw_triangle(t); continue; }
                auto actor=t;
                for(auto* v:{&actor.a,&actor.b,&actor.c}) {
                    auto xyz=XMVector3TransformCoord(XMVectorSet(v->p.x,v->p.y,v->p.z,1),pose.at(v->joint-1));
                    v->p={XMVectorGetX(xyz),XMVectorGetY(xyz),XMVectorGetZ(xyz)};
                }
                draw_triangle(actor);
            }
            for(auto& part:room.flares) for(auto& t:part.triangles) draw_triangle(t,part.pass);
            near_z = .3f;
            for (const auto& part : room.suit) {
                const auto& bone=room.rig.at(part.bone);
                float alpha=bone.opacity(tick),dv=bone.vOffset(tick);
                if(alpha<=0) continue;
                for (auto t : part.triangles) {
                    for (auto* v : {&t.a, &t.b, &t.c}) {
                        auto xyz =
                            XMVector3TransformCoord(XMVectorSet(v->p.x, v->p.y, v->p.z, 1), pose[part.bone]);
                        v->p = {XMVectorGetX(xyz), XMVectorGetY(xyz), XMVectorGetZ(xyz)};
                        if (!part.pass.vertexColor) v->r = v->g = v->b = 225;
                        else {
                            v->v+=dv;
                            v->alpha=uint8_t(v->alpha*alpha+.5f);
                        }
                    }
                    draw_triangle(t,part.pass);
                }
            }
            check(SDL_UpdateTexture(frame.get(), nullptr, pixels.data(), width * 4));
        }
        if (offscreen) return;
        if(reveal && page && (page->menu || (page->dialogueArena && page->messageId==2729))) {
            reveal->play(r,frame.get(),fastSwitch);
            reveal.reset();
        }
        check(SDL_SetRenderDrawColor(r, 0, 0, 0, 255));
        check(SDL_RenderClear(r));
        SDL_FRect dst{0, 0, fieldWidth, 480};
        if (split) {
            // CPT layout 2 uses a slanted divider from x=288 to 224 in a 512-wide raster.
            float slope=verdeDuel?(page->messageId>=2688 && page->messageId<=2690?0.f:40.f):
                        soseiSplit && !verdeSplit?-40.f:40.f;
            float top=fieldWidth/2+slope, bottom=fieldWidth/2-slope;
            auto panel=[&](SDL_Texture* texture,float x0,float x1,float x2,float x3,float cx) {
                auto vertex=[&](float x,float y) {
                    return SDL_Vertex{{x,y},{1,1,1,1},{.5f+(x-cx)/fieldWidth,y/480}};
                };
                SDL_Vertex vertices[]={vertex(x0,0),vertex(x1,0),vertex(x2,480),vertex(x3,480)};
                int indices[]={0,1,2,0,2,3};
                check(SDL_RenderGeometry(r,texture,vertices,4,indices,6));
            };
            // Both diagonal layouts use 288-wide subrasters (D_00596820).
            float span=std::max(top,bottom);
            panel(frame.get(),0,top-1,bottom-1,0,span/2);
            panel(splitView->frame.get(),top+1,fieldWidth,fieldWidth,bottom+1,fieldWidth-span/2);
        } else check(SDL_RenderTexture(r, frame.get(), nullptr, &dst));
        if(collision && !combat && !film) {
            // Display the same HIT faces used for movement, including overlapping event surfaces.
            auto drawFace=[&](const Face& face,Uint8 red,Uint8 green,Uint8 blue) {
                auto& cam=poseCamera;
                float c=std::cos(cam.angle),s=std::sin(cam.angle),cp=std::cos(cam.pitch),sp=std::sin(cam.pitch);
                SDL_FPoint lines[4];
                for(int i=0;i<3;++i) {
                    auto [x,z]=face.vertices[i];
                    auto& p=face.plane;
                    float y=-(p[0]*x+p[2]*z+p[3])/p[1]-cam.eye.y;
                    x-=cam.eye.x; z-=cam.eye.z;
                    float f=x*s-z*c,depth=y*sp+f*cp;
                    if(depth<cam.nearClip || depth>cam.farClip) return;
                    float scale=cam.focal*1.25f/depth;
                    lines[i]={fieldWidth*.5f+(x*c+z*s)*scale,240-(y*cp-f*sp)*scale};
                }
                lines[3]=lines[0];
                SDL_SetRenderDrawColor(r,red,green,blue,255);
                SDL_RenderLines(r,lines,4);
            };
            for(auto& f:room.floor) if(!f.placementOnly) drawFace(f,40,235,165);
            for(auto& f:room.solid) drawFace(f,255,80,72);
            for(auto& t:room.triggers) drawFace(t.face,255,205,50);
            SDL_SetRenderDrawColor(r,0,0,0,255);
        }
        if(villageCall && (room.area==0x10007 || room.area==18819)) {
            // Apply the snowfield LFD before drawing the cockpit monitors.
            auto c=room.stage.filter;
            check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_ADD));
            check(SDL_SetRenderDrawColor(r,c[0],c[1],c[2],c[3]));
            check(SDL_RenderFillRect(r,nullptr));
            check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
        }
        for(int i=-1;i<8;++i) {
            if(i<0?!insetView:windows[i]<0) continue;
            // CPT_OpenMonitor uses a 171 x 145 subraster with a two-pixel frame.
            constexpr int x[]={8,168,329},y[]={16,149,283};
            int k=i<0?page->stage.position:windows[i];
            if(k<0 || k>=9) throw std::runtime_error("Invalid cockpit monitor position");
            // Village monitors occupy a 512 x 448 source raster.
            float scaleY=i<0 && !verdeMonitor && fieldRoom.area!=18175?1.25f:480.f/448.f;
            SDL_FRect border{inset+x[k%3]*1.25f,y[k/3]*scaleY,175*1.25f,149*scaleY};
            check(SDL_SetRenderDrawColor(r,0,64,56,255));
            check(SDL_RenderFillRect(r,&border));
            SDL_FRect dest{border.x+2.5f,border.y+2*scaleY,171*1.25f,145*scaleY};
            float w=height*171.f/145.f;
            SDL_FRect src{(width-w)*.5f,0,w,float(height)};
            check(SDL_RenderTexture(r,(i<0?splitView:villageViews[i])->frame.get(),&src,&dest));
        }
        check(SDL_SetRenderDrawColor(r, 12, 20, 30, 218));
        check(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND));
        if(film && !cockpit) {
            // Scriptb20 DISPON_MAP enables the BT20 mode-2 light filter
            // (func_00582508) beneath the screen fades.
            if(room.area==18855) {
                auto c=room.stage.filter;
                check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_ADD));
                check(SDL_SetRenderDrawColor(r,c[0],c[1],c[2],c[3]));
                check(SDL_RenderFillRect(r,nullptr));
                check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
            }
            // ESEF_ScreenEffectStart: the active letterbox leaves 344 of 448 lines.
            SDL_FRect picture=(snowScene || room.area==18855)?SDL_FRect{0,0,fieldWidth,480}:SDL_FRect{0,56,fieldWidth,368};
            if(!film->layers.empty()) {
                if(titleLayers.empty()) for(auto& layer:film->layers)
                    titleLayers.push_back(hud_texture(r,layer.bitmap));
                for(size_t j=0;j<film->layers.size();++j) {
                    auto& layer=film->layers[j];
                    float alpha=0;
                    for(size_t k=1;k<layer.keys.size();++k) {
                        auto [start,a]=layer.keys[k-1];
                        auto [end,b]=layer.keys[k];
                        if(film->currentFrame>=start && film->currentFrame<=end)
                            alpha=std::lerp(float(a),float(b),float(film->currentFrame-start)/(end-start));
                    }
                    if(alpha<=0) continue;
                    auto tex=titleLayers.at(j).get();
                    check(SDL_SetTextureAlphaMod(tex,Uint8(alpha)));
                    SDL_FRect target{inset+layer.x*hudX,layer.y*hudY,layer.bitmap.width*hudX,layer.bitmap.height*hudY};
                    check(SDL_RenderTexture(r,tex,nullptr,&target));
                }
            }
            for(auto& fx:film->screens) {
                int t=film->currentFrame-fx.start;
                if(t<0 || film->currentFrame>=fx.end) continue;
                auto& c=fx.colors;
                if(fx.id==22) {
                    // Approximate the short blur pulse with shifted samples of this frame.
                    auto* texture=frame.get();
                    SDL_BlendMode saved;
                    check(SDL_GetTextureBlendMode(texture,&saved));
                    check(SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND));
                    check(SDL_SetTextureAlphaMod(texture,64));
                    for(float shift:{-3.f,3.f}) {
                        SDL_FRect rect{shift,0,fieldWidth,480};
                        check(SDL_RenderTexture(r,texture,nullptr,&rect));
                    }
                    check(SDL_SetTextureAlphaMod(texture,255));
                    check(SDL_SetTextureBlendMode(texture,saved));
                } else if(fx.id>=31) {
                    check(SDL_SetRenderDrawBlendMode(r,fx.additive?SDL_BLENDMODE_ADD:SDL_BLENDMODE_BLEND));
                    SDL_Vertex quad[4]{};
                    for(int k=0;k<4;++k) {
                        quad[k].position={k%2?fieldWidth:0.f,picture.y+(k>=2?picture.h:0.f)};
                        quad[k].color={c[4*k]/255.f,c[4*k+1]/255.f,c[4*k+2]/255.f,c[4*k+3]/255.f};
                    }
                    int ix[]{0,1,2,2,1,3};
                    check(SDL_RenderGeometry(r,nullptr,quad,4,ix,6));
                    check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
                }
            }
            for(auto& fx:film->screens) if(fx.id<=19 && film->currentFrame>=fx.start && film->currentFrame<fx.end) {
                auto& c=fx.colors;
                int alpha=std::min(255,(film->currentFrame-fx.start)*c[0]);
                check(SDL_SetRenderDrawColor(r,c[1],c[2],c[3],Uint8(fx.id<11?255-alpha:alpha)));
                check(SDL_RenderFillRect(r,&picture));
            }
        }
        // DN11's LFD uses normal alpha (BMAP func_00582508, primitive
        // blend 1). Draw it behind the field HUD and leave cockpit views clear.
        if (combat || (!film && !cockpit && dn11(room.area))) {
            auto c = room.stage.filter;
            check(SDL_SetRenderDrawBlendMode(r,combat?SDL_BLENDMODE_ADD:SDL_BLENDMODE_BLEND));
            auto bottom=room.stage.filterBottom;
            if(c==bottom) {
                check(SDL_SetRenderDrawColor(r,c[0],c[1],c[2],c[3]));
                check(SDL_RenderFillRect(r,nullptr));
            } else {
                // The LFD corners cover the logical field, independent of window resolution.
                auto vertex=[](float x,float y,const auto& tint) {
                    return SDL_Vertex{{x,y},{tint[0]/255.f,tint[1]/255.f,tint[2]/255.f,tint[3]/255.f},{0,0}};
                };
                SDL_Vertex corners[]{vertex(0,0,c),vertex(fieldWidth,0,c),
                                     vertex(fieldWidth,480,bottom),vertex(0,480,bottom)};
                const int indices[]{0,1,2,0,2,3};
                check(SDL_RenderGeometry(r,nullptr,corners,4,indices,6));
            }
            check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
        }
        if (combat) {
            if(preview) { present(r); return; }
            if (!hud) hud = std::make_unique<Vanguard>(r,archive,mods);
            auto shown=menu?menu->setup.player:page->player;
            if (menu && menu->step==BattleMenu::Pending) shown=menu->turn.player;
            if (hit) {
                for (size_t j=0;j<=menu->action;++j) {
                    auto& event=menu->turn.hits[j];
                    if (!event.actor) shown.charge=event.charge;
                    if (!event.target) shown.hp=j<menu->action ? event.hp :
                        Vanguard::displayedHp(shown.hp,event.hp,phase-hit->damageTime());
                }
            }
            if(!menu || !menu->won()) {
                hud->draw(font,pilot,shown);
                if(paired) hud->draw(font,"Fritz",menu->allyShown(1),1);
                if(third) hud->draw(font,menu->setup.thirdName(),menu->allyShown(2),2);
            }
        } else if (!page && !film && (room.area<=4 || room.area==7 || storyDungeon(room.area))) {
            if (!fieldHud) fieldHud=std::make_unique<FieldHud>(r,archive,mods);
            fieldHud->draw(room,player,dt);
        }
        if (notice) {
            SDL_FRect box{inset + 183, 22, 274, 32};
            check(SDL_SetRenderDrawColor(r, 12, 20, 30, 232));
            check(SDL_RenderFillRect(r, &box));
            check(SDL_SetRenderDrawColor(r, 235, 245, 255, 255));
            check(SDL_RenderDebugText(r, inset + 320.f - 4.f * float(std::strlen(notice)), 34, notice));
        }
        if(!film && camp && camp->engineerOverlay()) { camp->drawEngineer(); present(r); return; }
        if (film && !cockpit) {
            check(SDL_SetRenderDrawColor(r,0,0,0,255));
            SDL_FRect bars[]={{0,0,fieldWidth,56},{0,424,fieldWidth,56}};
            if(!snowScene && film->room.area!=18855) check(SDL_RenderFillRects(r,bars,2));
            if (page) {
                float y=452.f-11.5f*page->lines.size();
                for (size_t j=0;j<page->lines.size();++j) {
                    std::string text=(j==0?page->speaker+" ":"")+page->lines[j];
                    float cell=std::min(11.f,(fieldWidth-12)/float(text.size()));
                    draw_font_g22(r,font,{(fieldWidth-cell*text.size())/2,y,cell,23},text);
                    y+=23;
                }
            }
        } else if (page && page->menu) {
            hud->commands(font,pilot,*page->menu,poseCamera,gm,foe);
            page->menu->tick(dt);
        } else if (page) {
            bool overnight=page->messageId>=2094 && page->messageId<=2109;
            if(overnight) { check(SDL_SetRenderDrawColor(r,0,0,0,255)); check(SDL_RenderClear(r)); }
            if(currentText!=page || displayedLines!=page->lines) {
                currentText=page;
                displayedLines=page->lines;
                startedText=SDL_GetTicks();
            }
            // Choices and timed cinematic subtitles stay fully readable.
            size_t budget=SIZE_MAX;
            if(startedText && !instantText && page->choices.empty() && gamecfg::values[0]<2)
                budget=1+(SDL_GetTicks()-startedText)/(gamecfg::values[0]?16:33);
            textPending=false;
            bool tutorial = page->messageId == 20 || page->messageId == 21;
            float w = page->inBattle ? 504.f : page->messageId == 24 ? 505.f : page->actor == 1 ? 324.f : 460.f;
            float left = inset + (page->inBattle ? 68.f : page->actor == 1 ? 630.f - w : 10.f);
            float top = page->inBattle ? 17.f : tutorial ? 176.f : 327.f;
            bool itemText=page->messageId>=4719 && page->messageId<=4726;
            float panelHeight = tutorial ? 126.f : (itemText?24.f:50.f) + 25.f * float(page->lines.size());
            if(soseiCall) {
                if(soseiSplit) {
                    w=std::min(w,304.f);
                    left=inset+((verdeSplit?page->actor==35:page->actor==1)?630.f-w:10.f);
                } else left=inset+(640.f-w)*.5f;
                top=std::min(327.f,475.f-panelHeight);
            }
            if(tunnelCall && !cityCockpit) { top=190; left=inset+10; w=428; }
            if(verdeMonitor && page->actor!=1) {
                left=inset+10;
                top=190;
            }
            if(fieldRoom.area==18175 && page->messageId>=2702 && page->messageId<=2703)
                left=inset+(640.f-w)*.5f;
            if(verdeHall) {
                int id=page->messageId;
                w=320;
                left=inset+(id==2683?160.f:id==2652 || id==2654 || id==2656 || id>=2679?310.f:10.f);
                top=id==2683?std::min(327.f,475.f-panelHeight):240.f-panelHeight*.5f;
            }
            if(ambushCall) {
                int id=page->messageId;
                bool center=(id>=2764 && id<=2766) || id>=2769;
                w=460;
                left=inset+(center?90.f:id==2762 || id==2768?630.f-w:10.f);
                top=center?std::min(327.f,475.f-panelHeight):240.f-panelHeight*.5f;
            }
            if(akterCall || verdeCall) {
                int id=page->messageId;
                w=akterCall?(id==2836?448.f:320.f):272.f;
                left=inset+((verdeCall?(id%2!=0):(id==2837 || id==2839))?630.f-w:10.f);
                top=240.f-panelHeight*.5f;
            }
            if(intercept) {
                int id=page->messageId;
                bool right=id==2895 || id==2898 || id==2900;
                left=inset+(id<2894 || right?630.f-w:id==2901?(640.f-w)*.5f:10.f);
                top=id<2894?17.f:240.f-panelHeight*.5f;
            }
            if(astonaCall) {
                int id=page->messageId;
                bool radio=id==2871 || id==2873 || id==2874 || id==2876 || id==2877 || id>=2887;
                bool right=id==2879 || id==2881 || id==2883 || id==2884 || id==2886;
                w=radio?480.f:384.f;
                left=inset+(radio?(640.f-w)*.5f:right?630.f-w:10.f);
                top=(radio && id<=2887)?std::min(327.f,475.f-panelHeight):240.f-panelHeight*.5f;
            }
            if(ravenReturn && (page->messageId==2753 || page->messageId>=2757)) {
                top=std::min(327.f,475.f-panelHeight);
                left=inset+(640.f-w)*.5f;
            }
            if(flightCall) {
                int id=page->messageId;
                if((courtyardCall && (id==2714 || id==2715)) || (roadCall && (id==2705 || id==2708 || id==2711)) || (fortCall && id!=2613 && id!=2615) || id==2559 || id==2561 || id==2563 || id==2564 || id==2567 || id==2570 || id==2571 || id==2573 || id==2575)
                    left=inset+630.f-w;
            }
            if(courtyardCall && page->messageId==2716) {
                top=std::min(327.f,475.f-panelHeight);
                left=inset+(640.f-w)*.5f;
            }
            if(page->messageId>=2586 && page->messageId<=2589) { top=17; left=inset+(640.f-w)*.5f; }
            if(page->messageId>=2576 && page->messageId<=2584) { top=17; left=inset+(640.f-w)*.5f; }
            if(cityCall && page->messageId==2488) left=inset+630.f-w;
            if(windows[7]>=0) {
                top=std::min(327.f,475.f-panelHeight);
                left=inset+(640.f-w)*.5f;
            }
            if(cityCall && (page->messageId==2482 || page->messageId==2485)) {
                top=17; left=inset+(640.f-w)*.5f;
            }
            // Keep the central Akter monitor and Tristan's face above dialogue.
            if(windows[4]>=0 || (page->messageId>=2301 && page->messageId<=2307 && page->messageId!=2306))
                top=std::min(327.f,475.f-panelHeight);
            if(villageCall && page->messageId<=2141) {
                if(page->messageId<2127) top=200;
                else { left=inset+10; w=390; top=320; }
            }
            if(diggins(fieldRoom.area) && ((page->messageId>=2491 && page->messageId<=2503) ||
                                          (page->messageId>=2521 && page->messageId<=2543))) {
                // Keep the professor's face clear in the two tight monitor shots.
                top=(page->messageId==2534 || page->messageId==2535)?std::min(327.f,475.f-panelHeight):17.f;
                if(page->messageId==2499) left=inset+(640.f-w)*.5f;
                else if(page->messageId<=2503) left=inset+630.f-w;
                else left=inset+10;
            }
            if((page->messageId>=2421 && page->messageId<=2456) && page->messageId!=2423)
                top=17.f;
            if(overnight || page->messageId==2546 || page->messageId==2438 || page->messageId==2406 || page->messageId==2188 || page->messageId==2116 || page->messageId==2142) { left=inset+(640.f-w)/2; top=(480.f-panelHeight)/2; }
            if(page->choices.size()>4) top=std::min(top,475.f-panelHeight);
            bool lift=page->messageId==3400;
            if(lift) {
                bool small=page->lines.size()==3;
                left=inset+(small?20:100); top=small?60:100; w=small?155:116;
                panelHeight=small?104:156;
            }
            SDL_FRect panel{left, top, w, panelHeight};
            check(SDL_SetRenderDrawColor(r, 17, 26, 66, 245));
            check(SDL_RenderFillRect(r, &panel));
            SDL_FRect inside{left+4, top+4, w-8, panelHeight-8};
            check(SDL_SetRenderDrawColor(r, 3, 12, 28, 225));
            check(SDL_RenderFillRect(r, &inside));
            check(SDL_SetTextureColorMod(font, 100, 191, 230));
            draw_font_g22(r, font, {left+10, top+11, 11.25f, 23.5f}, page->speaker);
            float y = top+(itemText || lift?11:37);
            for (size_t i = 0; i < page->lines.size(); ++i) {
                const auto& line = page->lines[i];
                float cell = std::min(11.25f,(w-38.f)/std::max(1.f,float(line.size())));
                if(line.size()>budget) textPending=true;
                size_t shown=std::min(budget,line.size());
                budget-=shown;
                for (size_t j = 0; j < shown; ++j) {
                    bool color = (!page->choices.empty() && i==page->choices.at(page->selection)) ||
                                 (i < page->yellow.size() && page->yellow[i][j]);
                    if(lift && std::find(page->choices.begin(),page->choices.end(),i)==page->choices.end())
                        check(SDL_SetTextureColorMod(font,112,116,130));
                    else check(SDL_SetTextureColorMod(font, color && page->cyan?0:255, 255, color && !page->cyan?0:255));
                    draw_font_g22(r, font, {left+22+float(j)*cell, y, cell, 23.5f}, std::string_view(line).substr(j,1));
                }
                y += 25.5f;
            }
            check(SDL_SetTextureColorMod(font, 255, 255, 255));
            check(SDL_SetRenderDrawColor(r, 255, 168, 49, 255));
            for (int i = 0; i < 9; ++i) {
                float x = left+w-14, sy = top+panelHeight-25+i;
                check(SDL_RenderLine(r, x-5+i*.55f, sy, x+5-i*.55f, sy));
            }
        }
        if (shade) {
            check(SDL_SetRenderDrawColor(r, 0, 0, 0, shade));
            check(SDL_RenderFillRect(r, nullptr));
        }
        present(r);
    }
};
} // namespace
} // namespace field

FieldExit explore_starting_room(SDL_Renderer* r, const std::filesystem::path& archive,
                           const std::filesystem::path& mods, const std::string& pilot, SDL_Texture* font,
                           bool smoke, const SaveSlot& slot, const Checkpoint* resume) {
    using namespace field;
    if (smoke && !resume) audit_cameras(archive,mods);
    if(dev::request.probe && dev::request.mode==dev::Map && SDL_getenv("MSSAGA_DEV_MAP_AUDIT")) {
        int failures=0, fogMaps=0, skyMaps=0;
        auto targets=dev::choices(dev::Map,archive);
        std::cout<<"Map targets "<<targets.size()<<std::endl;
        for(auto& dest:targets) {
            if(dest.id==4) continue;
            try {
                unsigned id=dest.id;
                auto world=load_room(archive,mods,{id,0},contactCleared(id,6),0,0,6);
                fogMaps+=world.fog.enabled();
                skyMaps+=isTown(id) && world.background!=std::array<uint8_t,3>{16,16,21} && !world.fog.enabled();
                if(id==1 && (world.fog.start!=200 || world.fog.end!=500 ||
                   world.fog.color!=std::array<uint8_t,3>{25,35,45})) throw std::runtime_error("G System 01 fog");
                if(id==5 && (world.fog.enabled() || world.background[2]<100))
                    throw std::runtime_error("Workshop sky");
                Player visitor(world);
                if(isTown(id)) {
                    Cinema cast(archive,mods,world,0);
                    std::vector<DirectX::XMMATRIX> bones;
                    cast.townPilot(visitor.pos,visitor.facing,0,0,0,bones);
                }
            } catch(const std::exception& e) {
                std::cerr<<"Spawn failed "<<dest.id<<" "<<e.what()<<std::endl;
                ++failures;
            }
        }
        std::cout<<"Maps with fog "<<fogMaps<<", sky edge extensions "<<skyMaps<<std::endl;
        if(failures) throw std::runtime_error("Invalid developer map entries");
    }
    const auto& tool=dev::request;
    unsigned stage=tool.mode==dev::StoryTest?tool.option:(tool.mode==dev::Battle || tool.mode==dev::Camera) && tool.party==2?30:6;
    Arrival entry = tool.field()?Arrival{unsigned(tool.id),0}:tool.mode?Arrival{4,3523}:resume ? Arrival{resume->area, 0} : opening_transfer(archive, mods);
    auto cellAt=[](float x,float z) {
        return std::clamp(int(x/600),0,13)+14*std::clamp(int(z/600),0,7);
    };
    DungeonEvents script(archive, mods, pilot, resume != nullptr || tool.mode);
    const Story* activeStory=resume?&resume->story:nullptr;
    auto leadBuild=[&]()->const SuitBuild* {
        return activeStory && activeStory->garage.pilot[0].present()?&activeStory->garage.pilot[0]:nullptr;
    };
    // Build the same model requests on transitions and when resuming.
    EnemyModelFlags modelFlags{};
    EquipmentRules fieldRules{};
    {
        std::ifstream exe(archive.parent_path()/"SLUS_212.70",std::ios::binary);
        exe.seekg(0x2874d8-0xff000);
        if(!exe.read(reinterpret_cast<char*>(modelFlags.data()),sizeof modelFlags))
            throw std::runtime_error("Missing enemy model flags");
        exe.seekg(0x3b8058-0xff000);
        if(!exe.read(reinterpret_cast<char*>(fieldRules.data()),sizeof fieldRules))
            throw std::runtime_error("Missing equipment restrictions");
    }
    SuitExtras attached{};
    auto leadExtras=[&]()->const SuitExtras* {
        auto b=leadBuild();
        if(!b) return nullptr;
        auto& data=script.gameData();
        auto mounted=starter(data,0,b,&activeStory->added[0],&fieldRules,activeStory);
        attached=suitExtras(data,b->parts.data()+6,&mounted);
        return &attached;
    };
    auto load_room=[&](const auto& a,const auto& m,Arrival arrival,bool clear=false,unsigned wins=0,unsigned defeated=0,unsigned stageNo=0,bool cut=false) {
        return field::load_room(a,m,arrival,clear,wins,defeated,stageNo,cut,leadBuild(),activeStory?&activeStory->paint[0]:nullptr,leadExtras(),activeStory);
    };
    auto load_overworld=[&](const auto& a,const auto& m,int cell=14,unsigned marker=3523,bool hideGaw=false) {
        auto result=field::load_overworld(a,m,cell,marker,leadBuild(),activeStory?&activeStory->paint[0]:nullptr,leadExtras(),activeStory && activeStory->fortressCampaign());
        if(activeStory && activeStory->stage==211) placeDigginsGaw(result,a,m);
        if(activeStory && !hideGaw && (activeStory->stage==214 || activeStory->stage==247 || (activeStory->stage==253 && activeStory->clearedForts()<4)))
        {
            auto [x,y,z]=activeStory->gawBerth;
            // Zero is the legacy u/v save with no recorded touchdown.
            auto berth=activeStory->gawBerth==Story{}.gawBerth?Point{290.f,1.3f,1072.f}:Point{x,y,z};
            placeDigginsGaw(result,a,m,false,berth);
        }
        return result;
    };
    if(resume && leadBuild()) {
        try { leadExtras(); } catch(const std::exception&) { return FieldExit::InvalidSave; }
    }
    Room room = tool.mode ? (entry.area==4 ? load_overworld(archive,mods,-1,3523) :
        load_room(archive,mods,entry,contactCleared(entry.area,stage),0,0,stage)) : entry.area==4?load_overworld(archive,mods,cellAt(resume->x,resume->z)):load_room(archive, mods, entry,resume && contactCleared(entry.area,resume->story.stage),resume?resume->story.verdeWins:0,resume && lostCity(entry.area)?resume->story.cityWins:resume && dn25(entry.area)?resume->story.system04Wins:resume && dn13(entry.area)?resume->story.siegeWins:resume && pirateBase(entry.area) && resume->story.stage>=52?128u:0u,resume?resume->story.stage:0);
    if(resume && dn23(room.area)) room.system02Flags=resume->story.system02;
    if(resume && entry.area==4) {
        Controls controls{};
        room.start={resume->x,resume->y,resume->z};
        if(std::none_of(room.floor.begin(),room.floor.end(),[&](const Face& f){
            auto face=Player::convert(f);
            float p[]={resume->x,resume->y,resume->z};
            return controls.func_00521B88(p,&face) && std::abs(controls.func_00521B50(p,&face)-resume->y)<=.01f;
        }) && !Player::onShipExit(room,room.start)) return FieldExit::InvalidSave;
    }
    Player player(room);
    if (resume && !player.restore(*resume)) return FieldExit::InvalidSave;

    Viewport view(r, font);
    view.archive = archive;
    view.mods = mods;
    view.rig.fixed = !resume || resume->mapCamera;
    if(resume) {
        view.inventory=resume->inventory;
        script.durability=resume->durability;
        script.restoreStory(resume->story);
    }
    if(tool.mode) {
        Story s{};
        s.stage=uint16_t(stage);
        s.hp=uint16_t(starter(script.gameData()).maxHp(0));
        if(((tool.mode==dev::Battle || tool.mode==dev::Camera) ? tool.party>0 : stage>=4 && !s.fritzAway())) s.companion=2;
        s.reserve=(tool.mode==dev::Battle || tool.mode==dev::Camera) && !tool.party;
        script.restoreStory(s);
        view.inventory.items[852]=8;
        view.inventory.items[858]=1;
    }
    view.camp=std::make_unique<Camp>(r,font,script.gameData(),view.inventory,script.durability,pilot,
                                    resume && resume->fullStock);
    auto& camp=*view.camp;
    camp.story=&script.story;
    camp.nameArchive=archive; camp.nameMods=mods;
    activeStory=camp.story;
    camp.readRecipes(load_asset(archive,mods,2).bytes);
    camp.readExclusions(archive);
    if(resume) {
        if(!camp.restoreSavedBuilds(archive,mods)) return FieldExit::InvalidSave;
    } else camp.restoreBuilds();
    camp.loadEquipmentQuery();
    camp.events=&script;
    if(smoke && !resume) {
        auto before=script.story;
        auto& data=script.gameData();
        auto p=hud_value<uint32_t>(data,12);
        // FNV-1a over all eleven pilot records after running US SENTO 0x519BD8.
        auto verifyPilots=[&](uint32_t expected) {
            uint32_t hash=2166136261u;
            for(unsigned i=0;i<11*120;++i) hash=(hash^data.at(p+i))*16777619u;
            if(hash!=expected) throw std::runtime_error("SENTO pilot mismatch "+std::to_string(hash));
        };
        script.awardExperience(29,1);
        verifyPilots(0x1447e1dd);
        if(script.nextExp()!=1 || data[p+14]!=1) throw std::runtime_error("EXP threshold");
        script.awardExperience(1,1);
        verifyPilots(0xd3e37b5a);
        if(data[p+14]!=2 || script.nextExp()!=90 || hud_value<uint16_t>(data,p+88)!=0 ||
           script.story.growth[0].gains!=std::array<uint16_t,6>{2,4,4,2,3,6})
            throw std::runtime_error("Level two growth and skill");
        script.story.companion=2;
        script.story.reserve=1;
        script.awardExperience(770,17,1);
        verifyPilots(0xb0bc8b3b);
        if(script.story.experience!=30 || script.story.fritzExp!=770 || script.story.aeonExp)
            throw std::runtime_error("Reserve and KO EXP");
        script.awardExperience(770,17,4);
        verifyPilots(0xeee5e233);
        if(data[p+14]!=5 || hud_value<uint16_t>(data,p+32)!=54 || hud_value<uint16_t>(data,p+34)!=18)
            throw std::runtime_error("Multi-level technique learning");
        auto bagBefore=view.inventory;
        script.story.hp=1;
        script.story.fritzHp=1;
        camp.mode=Camp::Commands;
        camp.cmd=1;
        camp.input(SDLK_RETURN);
        camp.input(SDLK_RETURN);
        if(camp.mode!=Camp::TechPick || script.story.hp!=1) throw std::runtime_error("Repair target");
        camp.input(SDLK_RETURN);
        if(script.story.hp<=1 || script.story.spentTp[0]!=2 || script.story.fritzHp!=1)
            throw std::runtime_error("Field Repair");
        for(unsigned item:{889u,890u}) {
            view.inventory.items[item]=1;
            camp.refresh();
            camp.cursor=int(std::find(camp.order.begin(),camp.order.end(),item)-camp.order.begin());
            camp.mode=Camp::Items;
            camp.input(SDLK_RETURN); camp.input(SDLK_RETURN);
            if(camp.mode!=Camp::Receipt || view.inventory.items[item]) throw std::runtime_error("Tuning item");
        }
        if(script.story.attackLevel[0]!=1 || script.story.mobilityLevel[0]!=1)
            throw std::runtime_error("Tuning levels");
        view.inventory=bagBefore;
        camp.refresh();
        camp.mode=Camp::Closed;
        camp.cmd=camp.cursor=camp.who=0;
        script.awardExperience(6000000,23);
        verifyPilots(0x459ffacf);
        auto capped=script.story;
        auto records=data;
        script.awardExperience(1,45);
        script.restoreStory(capped);
        if(data[p+14]!=50 || hud_value<uint32_t>(data,p+16)!=5000000 || script.nextExp() ||
           data!=records || script.story!=capped) throw std::runtime_error("EXP cap and restore");
        // Carry the earned EXP across the old 16-bit boundary with the
        // Kowloon roster, reload, then switch to the Falldust roster.
        script.story.stage=132;
        script.awardExperience(65535,42);
        verifyPilots(0xde0741c1);
        script.awardExperience(1,81);
        verifyPilots(0xd2c70d32);
        if(script.story.aeonExp || script.story.growth[1].high!=1)
            throw std::runtime_error("Reserve EXP carry");
        script.restoreStory(script.story);
        script.story.stage=151;
        script.awardExperience(5000000,112);
        verifyPilots(0x4d784f3f);
        script.restoreStory(before);
        if(data[p+14]!=1 || hud_value<uint16_t>(data,p+88)!=0xffff) throw std::runtime_error("Pilot reset");
        std::cout<<"Pilot growth 1-50, learned slots, KO, reserve and restore passed"<<std::endl;
    }
    if(smoke && !resume) {
        verifyEnemyLogic(script.gameData(),load_asset(archive,mods,4).bytes,modelFlags);
        std::cout<<"SENTO Repair decision and recovery OK"<<std::endl;
        std::cout<<"SENTO AI 270 enemies, 59 exclusive Boosts, Daze and Shot Burst OK"<<std::endl;
        std::cout<<"SENTO scripted group 6 rounds and 3 unassigned Boost probes OK"<<std::endl;
        verifyBattleTechniques(script.gameData());
        std::cout<<"SENTO 19 techniques, Bomber 55 to 49 TP, 4 to 3 EN, three targets OK"<<std::endl;
        std::cout<<"SENTO 12 Boost attacks, gear gates, EN and targets OK"<<std::endl;
        std::cout<<"SENTO 4 ranged and 6 combination Boost attacks OK"<<std::endl;
        std::cout<<"SENTO status timers, immunity and System Hack 44400 OK"<<std::endl;
        verifyPartyCommands(script.gameData());
        std::cout<<"SENTO party commands 3276 cases 90e05983"<<std::endl;
        // Isolated retail-data garage transactions. Never touch live inventory or saves.
        FieldInventory testBag{};
        uint8_t testLevel=0;
        Camp test(r,font,script.gameData(),testBag,testLevel,pilot,false);
        Story state{4,75,10,0,2};
        state.fritzHp=45;
        test.story=&state;
        test.viewerPanels=camp.viewerPanels;
        test.nameArchive=archive; test.nameMods=mods; test.colorNames=camp.colorNames; test.swatches=camp.swatches;
        test.recipes=camp.recipes; test.steps=camp.steps; test.exclusions=camp.exclusions;
        test.loadEquipmentQuery();
        // Compare every item and both replacement slots against the US SUB
        // vectors generated by verify_equipment.py using TITLE initialization.
        uint32_t queryHash=2166136261u;
        auto mixQuery=[&](uint32_t v){ queryHash=(queryHash^v)*16777619u; };
        for(int id=0;id<11;++id) {
            auto ms=starter(script.gameData(),id);
            SuitBuild original{}; original.source=uint8_t(id);
            for(int j=0;j<10;++j)
                original.parts[j]=test.half(test.global,test.table(1)+124*id+82+2*j);
            test.equipment.select(ms,&original);
            for(int gear=412;gear<=572;++gear) {
                auto answer=test.equipment.query(gear);
                mixQuery(answer.code);
                for(auto value:answer.items) mixQuery(value);
                for(auto value:answer.slots) mixQuery(value);
            }
        }
        if(queryHash!=0x88a99214u) throw std::runtime_error("SUB equipment query mismatch "+std::to_string(queryHash));
        std::cout<<"SUB template query digest "<<std::hex<<queryHash<<std::dec<<std::endl;
        // Same vectors as verify_garage.py, which executes the relocated US BMAP code.
        uint32_t garageHash=2166136261u;
        auto mixGarage=[&](uint32_t v){ garageHash=(garageHash^v)*16777619u; };
        for(int n:{2,-45}) {
            for(auto b:test.recipes) for(int level=0;level<=8;++level) {
                b.hp=b.attack=b.mobility=uint8_t(level);
                test.assign(n,b);
                for(int track=0;track<3;++track) mixGarage(test.price(n,track));
            }
            for(int slotNo=0;slotNo<9;++slotNo) for(int id:{65535,411}) {
                auto b=test.recipes[0];
                b.parts={0,174,221,78,127,39,380,381,382,383};
                test.writePart(b,slotNo,id);
                for(auto part:b.parts) mixGarage(part);
            }
        }
        for(auto ids:{std::array{0,2},std::array{1,2},std::array{3,8}}) {
            state=Story{}; state.stage=151; state.companion=2;
            testBag=FieldInventory{}; test.openGarage();
            for(int i=0;i<2;++i) {
                int id=ids[i];
                if(!test.suit(id).present()) {
                    auto& b=test.suit(id);
                    b.source=uint8_t(id);
                    for(int j=0;j<10;++j) b.parts[j]=test.half(test.global,test.table(1)+124*id+82+2*j);
                }
                test.hitPoints(id)=uint16_t(50+i);
                state.spentTp[id]=uint16_t(10+i);
            }
            if(!test.exchange(ids[0],ids[1])) throw std::runtime_error("Garage differential swap");
            for(auto id:ids) {
                for(auto item:test.suit(id).parts) mixGarage(item);
                mixGarage(state.spentTp[id]); mixGarage(test.hitPoints(id));
            }
        }
        for(int i=0;i<45;++i) {
            state=Story{};
            auto incoming=test.recipes[i%39];
            incoming.attack=3; incoming.mobility=2;
            test.assign(0,test.recipes[(i+1)%39]);
            test.assign(~i,incoming);
            state.hp=50; state.spentTp[0]=10;
            if(!test.exchange(0,~i)) throw std::runtime_error("Garage stock differential swap");
            for(int n:{0,~i}) {
                auto b=test.snapshot(n);
                for(auto part:b.parts) mixGarage(part);
                mixGarage(b.hp); mixGarage(b.attack); mixGarage(b.mobility);
            }
            mixGarage(state.spentTp[0]); mixGarage(state.hp);
        }
        if(garageHash!=0x5ea47a7eu) throw std::runtime_error("BMAP garage mismatch "+std::to_string(garageHash));
        std::cout<<"BMAP garage digest "<<std::hex<<garageHash<<std::dec<<std::endl;
        state=Story{4,75,10,0,2}; state.fritzHp=45;
        testBag=FieldInventory{}; testLevel=0;
        test.restoreBuilds();
        for(auto id:test.unit.parts) if(id!=Camp::vacant) ++testBag.items.at(id);
        test.openGarage();
        {
            auto previous=state;
            auto priorBag=testBag;
            for(int id:{118,168,55,190,239}) testBag.items[id]=1;
            for(int id=270;id<295;++id) testBag.items[id]=1;
            test.openGarage();
            test.input(SDLK_DOWN); test.input(SDLK_RETURN); test.input(SDLK_RETURN); test.input(SDLK_TAB);
            if(test.bay!=Camp::Bay::AutoSet) throw std::runtime_error("Garage Auto Set prompt");
            auto owned=testBag;
            test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            if(state!=previous || testBag!=owned || test.bay!=Camp::Bay::Slots)
                throw std::runtime_error("Garage Auto Set cancel");
            for(int pass=0;pass<2;++pass) {
                test.input(SDLK_TAB); test.input(SDLK_RETURN);
                if(test.suit(0).parts!=std::array<uint16_t,10>{0,190,239,118,168,55,270,271,272,273} ||
                   test.unit.stats!=std::array<int,5>{245,19,105,54,79} || test.unit.cost!=14 ||
                   test.unit.mounts!=std::array<uint16_t,6>{609,598,600,573,65535,65535} ||
                   test.unit.positions!=std::array<uint16_t,6>{0,3,4,5,65535,65535} || state.hp!=153) {
                    for(auto v:test.suit(0).parts) std::cerr<<v<<" ";
                    for(auto v:test.unit.mounts) std::cerr<<v<<" ";
                    for(auto v:test.unit.stats) std::cerr<<v<<" ";
                    std::cerr<<state.hp<<" "<<test.unit.cost<<std::endl;
                    throw std::runtime_error("US BMAP Auto Set");
                }
            }
            std::cout<<"Garage Auto Set cancel and repeat 153/245"<<std::endl;
            state=previous; testBag=priorBag; test.restoreBuilds();
        }
        auto initial=testBag;
        test.openGarage();
        if(initial!=testBag || test.price(0,0)!=40 || test.fits(0,6,0xffff) ||
           test.fits(0,4,221) || test.fits(2,4,174)) throw std::runtime_error("Garage stock rules");
        {
            auto previous=state;
            auto rename=[&]() {
                test.openGarage();
                for(int i=0;i<3;++i) test.input(SDLK_DOWN);
                test.input(SDLK_RETURN); test.input(SDLK_RETURN);
                if(test.bay!=Camp::Bay::Rename) throw std::runtime_error("Garage rename entry");
                test.input(SDLK_RIGHT);
            };
            rename();
            auto garageShot=[&](const char* file) {
                if(!SDL_getenv("MSSAGA_SMOKE_SHOTS")) return;
                test.load(archive,mods); test.draw(1);
                view.capture=file; view.present(r);
            };
            garageShot("garage-name.bmp");
            test.input(SDLK_RETURN); test.input(SDLK_ESCAPE);
            if(state!=previous) throw std::runtime_error("Rename cancel");
            {
                // Isolated PCSX2 slot 04, engineer after pilot exchange.
                auto level=testLevel;
                test.suit(0).parts[1]=180; testLevel=1;
                state.paint[0][0]=1;
                test.bay=Camp::Bay::Slots; test.bayCursor=0;
                auto gm=starter(test.global,0,&test.suit(0));
                if(gm.maxHp(1)!=137 || gm.stats[1]!=31 || gm.stats[2]!=27 || gm.stats[3]!=33 ||
                   gm.stats[4]!=29 || gm.cost!=2) throw std::runtime_error("Engineer reference stats");
                garageShot("garage-reference.bmp");
                auto originalCredits=state.credits;
                state.credits=289;
                test.input(SDLK_DOWN);
                if(test.bayCursor!=4) throw std::runtime_error("Empty option navigation");
                test.input(SDLK_RETURN);
                garageShot("garage-shoulder.bmp");
                test.input(SDLK_Z);
                test.bay=Camp::Bay::Upgrade; test.bayCursor=0;
                garageShot("garage-upgrade-gm.bmp");
                test.input(SDLK_RETURN);
                if(test.bay!=Camp::Bay::Confirm) throw std::runtime_error("Upgrade confirmation");
                garageShot("garage-confirm-gm.bmp");
                test.input(SDLK_DOWN); test.input(SDLK_RETURN);
                if(test.bay!=Camp::Bay::Upgrade || state.credits!=289 || testLevel!=1 ||
                   test.suit(0).parts[1]!=180) throw std::runtime_error("Upgrade exit");
                state.credits=originalCredits;
                test.bay=Camp::Bay::Slots; test.bayCursor=0;
                test.viewerAngle=11*4.f*127/128; garageShot("garage-rotated.bmp");
                state.fritzUpgrade=2; state.owner[0]=Story::ownerCode(2);
                auto zaku=starter(test.global,2,&test.suit(2),&state.added[2],&test.exclusions,&state);
                if(zaku.maxHp(2)!=133 || zaku.tuned(1,2)!=27 || zaku.tuned(2,2)!=29 ||
                   zaku.stats[3]!=24 || zaku.tuned(4,2)!=28 || zaku.cost!=2)
                    throw std::runtime_error("Engineer Zaku reference stats");
                test.input(SDLK_E);
                garageShot("garage-reference-zaku.bmp");
                test.openGarage(); test.input(SDLK_DOWN); test.input(SDLK_DOWN); test.input(SDLK_DOWN);
                test.input(SDLK_RETURN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
                garageShot("garage-name-zaku.bmp");
                test.input(SDLK_ESCAPE);
                // Same GLB records as the isolated PCSX2 equipment comparison.
                for(int pilot:{3,1}) {
                    state=previous; testLevel=level; test.restoreBuilds(); test.openGarage();
                    test.assign(0,test.pilotBuild(pilot));
                    for(int i=0;i<11;++i) state.paint[0][i]=test.global.at(test.table(1)+124*pilot+102+i);
                    test.bay=Camp::Bay::Paint; test.bayUnit=test.bayCursor=0; test.viewerAngle=0;
                    garageShot(pilot==3?"garage-gmcmd.bmp":"garage-zakuii.bmp");
                    if(pilot==3) {
                        test.colorCursor=0;
                        test.input(SDLK_UP); test.input(SDLK_UP); test.input(SDLK_RETURN);
                        test.input(SDLK_DOWN);
                        garageShot("garage-gmcmd-list.bmp");
                        test.input(SDLK_RETURN);
                        if(state.paint[0][9]!=24 || state.paint[0][10]!=1)
                            throw std::runtime_error("Engineer independent arm paint");
                        garageShot("garage-gmcmd-red.bmp");
                        test.colorCursor=0;
                    }
                }
                state=previous; testLevel=level; test.restoreBuilds();
                test.openGarage(); test.input(SDLK_RETURN); test.input(SDLK_RETURN);
                if(test.bay!=Camp::Bay::Upgrade) throw std::runtime_error("Engineer upgrade flow");
                garageShot("garage-upgrade.bmp");
                test.input(SDLK_Z); test.input(SDLK_Z);
                if(test.bay!=Camp::Bay::Engineer || test.bayCursor!=0) throw std::runtime_error("Engineer back");
                test.input(SDLK_UP); test.input(SDLK_RETURN);
                if(test.mode!=Camp::Closed) throw std::runtime_error("Engineer cancel");
                std::cout<<"Garage viewer PCSX2 GM 137 31 27 33 29 2"<<std::endl;
            }
            rename();
            for(int i=0;i<16;++i) test.input(SDLK_BACKSPACE);
            test.input(SDLK_F2);
            if(test.bay!=Camp::Bay::Rename) throw std::runtime_error("Empty suit name");
            for(int i=0;i<15;++i) test.input(SDLK_RETURN);
            test.input(SDLK_TAB); test.input(SDLK_RETURN); test.input(SDLK_F2);
            test.input(SDLK_Z); test.input(SDLK_UP); test.input(SDLK_RETURN); test.input(SDLK_RETURN);
            if(test.bay!=Camp::Bay::Paint || test.colorNames[1]!="Light Red" || test.colorNames[37]!="Deep Black")
                throw std::runtime_error("Garage paint table");
            test.input(SDLK_RETURN); test.input(SDLK_DOWN); test.input(SDLK_ESCAPE);
            if(state.paint[0]!=Story::Paint{}) throw std::runtime_error("Garage paint cancel");
            test.input(SDLK_RETURN); test.input(SDLK_RETURN);
            garageShot("garage-paint.bmp");
            test.viewerAngle=42; garageShot("garage-turn.bmp");
            test.input(SDLK_E);
            if(test.bayUnit!=2 || test.viewerAngle!=42) throw std::runtime_error("Garage viewer next suit");
            garageShot("garage-zaku.bmp");
            test.input(SDLK_Q);
            if(test.bayUnit!=0) throw std::runtime_error("Garage viewer previous suit");
            if(state.paint[0]!=Story::Paint{1}) throw std::runtime_error("Garage torso paint");
            {
                auto plain=field::load_room(archive,mods,{1,0},false,0,0,0,false,&test.suit(0));
                auto red=field::load_room(archive,mods,{1,0},false,0,0,0,false,&test.suit(0),&state.paint[0]);
                if(plain.textures.size()!=red.textures.size() || plain.suit.size()!=red.suit.size() ||
                   std::equal(plain.textures.begin(),plain.textures.end(),red.textures.begin(),
                              [](const auto& a,const auto& b){return a.rgba==b.rgba;}))
                    throw std::runtime_error("Garage color texture load");
            }
            test.input(SDLK_UP); test.input(SDLK_RETURN); test.input(SDLK_RETURN);
            if(state.paint[0]!=Story::Paint{1,1,1,1,1,1}) throw std::runtime_error("Garage paint all slots");
            const std::string expected=std::string(15,'A')+"a";
            if(test.suitLabel(0,0)!=expected || !test.exchange(0,2) || test.suitLabel(2,0)!=expected ||
               test.suitLabel(0,6)==expected || !test.exchange(0,2)) throw std::runtime_error("Suit name pilot exchange");
            state.stage=146; test.openGarage();
            if(!test.exchange(0,-1) || test.suitLabel(-1,0)!=expected || !test.exchange(0,-1) ||
               test.suitLabel(0,0)!=expected) throw std::runtime_error("Suit name storage");
            if(state.paint[0]!=Story::Paint{1,1,1,1,1,1}) throw std::runtime_error("Garage paint storage");
            auto savedPaint=state.paint[0];
            auto savedLabel=state.suitNames[0];
            state=previous;
            state.suitNames[0]=savedLabel; state.paint[0]=savedPaint;
            testBag=initial; test.restoreBuilds(); test.openGarage();
        }
        if(!test.changePart(0,4,0xffff) || !test.changePart(2,4,174) ||
           test.fits(0,4,174) || test.fitted(174)!=1) throw std::runtime_error("Garage armor exchange");
        auto hp=state.hp;
        state.spentTp[0]=1;
        if(!test.improve(0,1) || state.credits!=160 || test.price(0,1)!=60 ||
           !test.exchange(0,2) || state.fritzHp!=hp || state.attackLevel[2]!=1 ||
           state.experience!=10 || state.spentTp[0]!=1 || test.unit.parts[0]!=6 || test.fritz.parts[0]!=0)
            throw std::runtime_error("Garage pilot exchange");
        Checkpoint cp{"Garage",1,2,3,4,5};
        cp.fullStock=true; cp.inventory=testBag; cp.story=state; cp.durability=testLevel;
        auto tempSlot=slot.entry(1,14);
        std::string status;
        for(bool camera:{false,true}) {
            cp.mapCamera=camera;
            if(!tempSlot.write(cp) || tempSlot.read(status)!=cp) throw std::runtime_error("Garage build save");
            auto invalidPaint=cp; invalidPaint.story.paint[2][1]=38;
            if(tempSlot.write(invalidPaint) || tempSlot.read(status)!=cp) throw std::runtime_error("Invalid color accepted");
            auto invalidName=cp; invalidName.story.suitNames[2][0]=1;
            if(tempSlot.write(invalidName) || tempSlot.read(status)!=cp) throw std::runtime_error("Invalid suit name accepted");
            auto corrupt=cp; corrupt.story.garage.pilot[0].parts[3]=0xffff;
            if(tempSlot.write(corrupt) || tempSlot.read(status)!=cp) throw std::runtime_error("Invalid build accepted");
        }
        std::cout<<"Garage name editing, exchange, storage and save passed"<<std::endl;
        state.suitNames={}; cp.story.suitNames={};
        auto party=firstBattle(script.gameData(),{},{0xffff,0xffff,2,0xffff,0xffff},0,1,&state,&camp.exclusions);
        if(party.partnerPaint!=Story::Paint{1,1,1,1,1,1} || party.leadPaint!=Story::Paint{})
            throw std::runtime_error("Garage battle paint");
        std::cout<<"Garage paint, textures, exchange and save passed"<<std::endl;
        if(party.leadParts!=test.unit.parts || party.partnerParts!=test.fritz.parts ||
           party.count[0]!=1 || party.count[1]!=2) throw std::runtime_error("Garage battle loadout");
        state.stage=146;
        test.openGarage();
        if(!test.changePart(-1,8,0xffff) || test.exchange(0,-1) ||
           !test.changePart(-1,8,41) || !test.exchange(0,-1) || test.unit.parts[0]!=2 ||
           state.hp!=test.hp() || test.suit(-1).parts[0]!=6) throw std::runtime_error("Garage stock exchange");
        state.credits=0;
        if(test.improve(-1,1)) throw std::runtime_error("Free garage upgrade");
        state.credits=50000;
        for(int k=test.suit(-1).attack;k<8;++k) if(!test.improve(-1,1)) throw std::runtime_error("Garage upgrade steps");
        if(test.improve(-1,1) || test.price(-1,1)!=-1 || !test.exchange(0,-1) ||
           state.attackLevel[0]!=8) throw std::runtime_error("Garage upgrade cap");
        if(!test.exchange(0,-2) || test.unit.parts[0]!=4) throw std::runtime_error("Garage Gundam");
        testBag.items[902]=49; testBag.items[892]=1;
        if(test.assemble(902)) throw std::runtime_error("G System data minimum");
        testBag.items[902]=99;
        test.openSystem();
        auto rows=test.garageRows();
        auto dataRow=std::find_if(rows.begin(),rows.end(),[](auto& row){return row.first==902;});
        if(dataRow==rows.end()) throw std::runtime_error("G System list");
        test.bayCursor=int(dataRow-rows.begin());
        test.input(SDLK_RETURN); test.input(SDLK_Z);
        if(testBag.items[902]!=99 || !testBag.items[892]) throw std::runtime_error("G System cancel");
        test.input(SDLK_RETURN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
        if(testBag.items[902] || testBag.items[892] || test.suit(-3).parts[0]!=9 ||
           test.suit(-3).hp!=5 || test.suit(-3).attack!=5 || test.suit(-3).mobility!=5)
            throw std::runtime_error("G System Gouf creation");
        for(int i=0;i<39;++i) {
            auto b=test.recipes[i];
            if(!b.complete() || b.parts[0]!=i || starter(script.gameData(),0,&b).parts[0]!=i)
                throw std::runtime_error("Invalid G System recipe "+std::to_string(i));
        }
        if(!test.exchange(0,-3) || test.unit.mounts[0]!=608 || !test.exchange(0,-3))
            throw std::runtime_error("Stored Gouf integrated arm");
        if(!test.changePart(-3,8,Camp::vacant)) throw std::runtime_error("Stored leg removal");
        cp.story.garage.stock[2]=test.suit(-3);
        cp.inventory=testBag;
        // The early checkpoint still owns its original parts after the fixture's later swaps.
        if(!tempSlot.write(cp) || tempSlot.read(status)!=cp) throw std::runtime_error("Incomplete build save");
        for(auto& stock:state.garage.stock) if(!stock.present()) stock=test.recipes[0];
        testBag.items[902]=50; testBag.items[892]=1;
        if(test.assemble(902) || !testBag.items[892] || testBag.items[902]!=50)
            throw std::runtime_error("Full garage payment");
        for(auto gear:Story::weapon) for(unsigned arm=78;arm<174;++arm)
            if(test.armConflict(gear,arm)!=(arm>=117 && arm<=126))
                throw std::runtime_error("SUB arm exclusion mismatch");
        for(auto dismiss:{SDLK_RETURN,SDLK_Z}) {
            state=Story{4,75,10,0,2}; testBag={}; testLevel=0;
            test.restoreBuilds(); test.openGarage();
            testBag.items[117]=1;
            for(auto gear:Story::weapon) testBag.items[gear]=1;
            state.owner={1,1}; test.refresh();
            test.bay=Camp::Bay::Parts; test.baySlot=6;
            auto options=test.garageRows();
            auto pick=std::find_if(options.begin(),options.end(),[](auto& p){return p.first==117;});
            if(pick==options.end()) throw std::runtime_error("Missing conflict fixture");
            test.bayCursor=int(pick-options.begin());
            auto before=state; auto inventory=testBag;
            test.input(SDLK_RETURN);
            if(test.bay!=Camp::Bay::Conflict || test.garageRows().size()!=2 || state!=before ||
               test.changePart(0,6,117)) throw std::runtime_error("Premature equipment change");
            test.input(dismiss);
            if(test.unit.parts[3]!=117 || state.owner[0] || state.owner[1] || inventory!=testBag)
                throw std::runtime_error("Garage equipment removal");
            test.mode=Camp::Equip; test.destination=1; test.slotIndex=0;
            test.input(SDLK_RETURN);
            if(state.owner[0]) throw std::runtime_error("Incompatible re-equip");
        }
        // GM Command: replace the original right 447 with a board copy
        // and add quick 478. Compare removal order with BMAP 0056E1C8.
        {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds(); test.openGarage();
            auto command=test.pilotBuild(3);
            auto original=starter(test.global,3);
            int right=original.positions[2]==3?2:3;
            command.detach(1u<<right);
            state.added[0][0]={447,3,1};
            state.owner[0]=1;
            testBag.items[447]=testBag.items[478]=testBag.items[118]=1;
            test.assign(0,command);
            test.bay=Camp::Bay::Conflict; test.bayUnit=0; test.bayPending=118;
            auto rows=test.garageRows();
            if(rows.size()!=4 || rows[0].first!=2 || rows[1].first!=3 ||
               rows[2].first!=6 || rows[3].first!=0)
                throw std::runtime_error("BMAP mixed removal order");
            {
                auto ms=starter(test.global,0,&command,&state.added[0],&test.exclusions,&state);
                auto withOptions=command;
                withOptions.parts[6]=351; withOptions.parts[7]=355;
                auto extra=suitExtras(test.global,withOptions.parts.data()+6,&ms);
                if(extra.channel[0]!=7 || extra.channel[1]!=6 ||
                   std::count(extra.channel.begin(),extra.channel.end(),9)!=1 ||
                   std::count(extra.channel.begin(),extra.channel.end(),10)!=1)
                    throw std::runtime_error("MakeMS equipment channels");
                auto plain=load_garage(archive,mods,withOptions,{},extra);
                Story::Paint colors{}; colors[9]=2;
                auto right=load_garage(archive,mods,withOptions,colors,extra);
                colors[7]=21;
                auto option=load_garage(archive,mods,withOptions,colors,extra);
                auto same=[](const Room& a,const Room& b){
                    return a.textures.size()==b.textures.size() && std::equal(a.textures.begin(),a.textures.end(),b.textures.begin(),
                        [](auto& x,auto& y){return x.rgba==y.rgba;});
                };
                if(same(plain,right) || same(right,option)) throw std::runtime_error("MakeMS paint channels ignored");
                std::cout<<"MakeMS option and arm texture changes passed"<<std::endl;
            }
            auto plan=test.planPart(0,6,118);
            Starter editable{},mounted{};
            if(plan.detach!=(1|4|8|64) || !test.previewPart(0,plan,editable,mounted))
                throw std::runtime_error("BMAP mixed removal preview");
            // Mirror verify_garage.py: TITLE base status, no tuning, 75 HP.
            // Each transaction begins with the same mixed GM Command.
            auto initial=state; auto inventory=testBag;
            uint32_t forced=2166136261u;
            auto mix=[&](unsigned v){forced=(forced^v)*16777619u;};
            for(int arm:{117,118,168,78}) {
                state=initial; testBag=inventory; testBag.items[arm]=1;
                testLevel=0; state.attackLevel[0]=state.mobilityLevel[0]=0;
                test.restoreBuilds();
                int slot=arm==168?7:6;
                auto swap=test.planPart(0,slot,arm);
                Starter base{},expected{};
                if(!test.previewPart(0,swap,base,expected) || !test.changePart(0,slot,arm,true))
                    throw std::runtime_error("BMAP forced transaction "+std::to_string(arm));
                auto actual=starter(test.global,0,&test.suit(0),&state.added[0],&test.exclusions,&state);
                if(actual.positions!=expected.positions || actual.mounts!=expected.mounts ||
                   actual.stats!=expected.stats || actual.cost!=expected.cost)
                    throw std::runtime_error("BMAP forced preview mismatch");
                mix(actual.parts[slot==7?4:3]); mix(state.hp); mix(actual.cost);
                for(int v:actual.stats) mix(uint16_t(v));
                for(int j=0;j<6;++j){mix(actual.positions[j]);mix(actual.mounts[j]);}
                std::cout<<"BMAP swap "<<arm<<" "<<state.hp<<" "<<actual.cost;
                for(int v:actual.stats) std::cout<<" "<<v;
                for(int j=0;j<6;++j) std::cout<<" "<<actual.positions[j]<<"/"<<actual.mounts[j];
                std::cout<<std::endl;
            }
            if(forced!=0xafbe0b36u) throw std::runtime_error("BMAP forced swap digest "+std::to_string(forced));
            std::cout<<"BMAP forced swap digest afbe0b36"<<std::endl;
            // US BMAP keeps the first integrated arm ahead of the second.
            // Reconstruct every intermediate build from a disposable save.
            test.boardSizes=camp.boardSizes;
            if(test.sub.empty()) test.sub=load_asset(archive,mods,5).bytes;
            uint32_t sequence=2166136261u, transfer=2166136261u;
            auto feed=[&](unsigned v){sequence=(sequence^v)*16777619u;};
            for(auto order:std::array<std::array<int,4>,8>{{
                    {118,168},{168,118},{117,168},{168,117},{78,168},{168,78},
                    {118,168,79,118},{168,118,128,168}}}) {
                state=initial; testBag=inventory; testLevel=0;
                state.attackLevel[0]=state.mobilityLevel[0]=0;
                auto origin=test.table(1)+124*3+58+4*right;
                state.added[0][0].origin=uint8_t(Camp::packedCell(test.half(test.global,origin),
                                                                 test.half(test.global,origin+2)));
                for(auto part:command.parts) if(part!=Camp::vacant) ++testBag.items[part];
                for(int arm:{118,168,117,78}) testBag.items[arm]=1;
                test.restoreBuilds();
                for(int arm:order) {
                    if(!arm) break;
                    if(!test.changePart(0,arm<127?6:7,arm,true))
                        throw std::runtime_error("Consecutive arm change "+std::to_string(arm));
                    cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
                    if(!tempSlot.write(cp)) throw std::runtime_error("Consecutive arm save "+std::to_string(arm));
                    auto loaded=tempSlot.read(status);
                    if(loaded!=cp) throw std::runtime_error("Consecutive arm read");
                    state=loaded->story; testBag=loaded->inventory; testLevel=loaded->durability;
                    if(!test.restoreSavedBuilds(archive,mods))
                        throw std::runtime_error("Consecutive arm restore "+std::to_string(arm));
                    auto ms=starter(test.global,0,&test.suit(0),&state.added[0],&test.exclusions,&state);
                    feed(ms.parts[3]); feed(ms.parts[4]); feed(state.hp); feed(ms.cost);
                    for(int value:ms.stats) feed(uint16_t(value));
                    for(int j=0;j<6;++j){feed(ms.positions[j]);feed(ms.mounts[j]);}
                }
                if((order==std::array<int,4>{118,168} || order==std::array<int,4>{168,118})) {
                    auto verifyTransfer=[&] {
                        cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
                        if(!tempSlot.write(cp) || tempSlot.read(status)!=cp)
                            throw std::runtime_error("Garage transfer save");
                        state=tempSlot.read(status)->story;
                        if(!test.restoreSavedBuilds(archive,mods))
                            throw std::runtime_error("Garage transfer restore");
                        auto ms=starter(test.global,2,&test.suit(2),&state.added[2],&test.exclusions,&state);
                        for(int j=0;j<6;++j) for(auto v:{ms.positions[j],ms.mounts[j]})
                            transfer=(transfer^v)*16777619u;
                    };
                    if(!test.exchange(0,2)) throw std::runtime_error("Garage order pilot transfer");
                    verifyTransfer();
                    auto stock=test.freeStock();
                    if(!stock || !test.storeBuild(test.recipes[0]) ||
                       !test.exchange(2,stock) || !test.exchange(2,stock))
                        throw std::runtime_error("Garage order storage transfer");
                    verifyTransfer();
                }
            }
            if(transfer!=0xd3532835u) throw std::runtime_error("Garage transfer mount order");
            std::cout<<"Garage pilot and storage order d3532835"<<std::endl;
            if(sequence!=0x7da22698u) throw std::runtime_error("Consecutive arm digest "+std::to_string(sequence));
            std::cout<<"BMAP consecutive swaps and reloads 7da22698"<<std::endl;
            state=initial; testBag=inventory; testLevel=command.hp; test.restoreBuilds();
            // A failed retained mount must leave removals and coordinates untouched.
            state.layout[0][4]=9;
            state.added[0][1]={447,4,2};
            auto before=state; auto counts=testBag;
            if(test.changePart(0,6,118,true) || state!=before || testBag!=counts ||
               test.unit.parts[3]!=command.parts[3])
                throw std::runtime_error("BMAP mixed removal rollback");
            state.added[0][1]={};
            if(!test.changePart(0,6,118,true) || test.unit.mounts!=mounted.mounts ||
               test.unit.stats!=mounted.stats || state.owner[0] || state.layout[0][4] ||
               state.added[0]!=Story::Loadout{} || testBag.items[531]!=1 ||
               testBag.items[480]!=1 || testBag.items[447]!=1 || testBag.items[478]!=1)
                throw std::runtime_error("BMAP mixed removal commit");
            std::cout<<"BMAP mixed removal order, rollback and commit passed"<<std::endl;
        }
        // GM Command starts with two copies of 447. Changing one arm must
        // keep the other copy at its original position after a save and swap.
        for(int arm:{168,118}) {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds(); test.openGarage();
            SuitBuild command{}; command.source=3;
            for(int j=0;j<10;++j) {
                auto part=test.half(test.global,test.table(1)+124*3+82+2*j);
                command.parts[j]=part;
                if(part!=Camp::vacant) ++testBag.items[part];
            }
            test.assign(0,command);
            int side=arm==168?7:6, keep=arm==168?3:4;
            int previous=command.parts[Camp::slotMap[side]];
            testBag.items[arm]=1;
            testBag.items[447]=99;
            auto before=state; auto inventory=testBag;
            if(test.changePart(0,side,arm,true) || state!=before || testBag!=inventory)
                throw std::runtime_error("Default equipment overflow");
            testBag.items[447]=0;
            auto plan=test.planPart(0,side,arm);
            auto preview=starter(test.global,0,&plan.build,&plan.added,&test.exclusions);
            if(state!=before || testBag.items[447]!=0 ||
               std::count(preview.mounts.begin(),preview.mounts.end(),447)!=1)
                throw std::runtime_error("Original mount preview");
            if(!test.changePart(0,side,arm,true) || testBag.items[447]!=1 ||
               test.unit.mounts!=preview.mounts || test.unit.positions!=preview.positions ||
               test.unit.stats!=preview.stats ||
               (arm==118 && (testBag.items[531]!=1 || testBag.items[480]!=1)) ||
               !test.changePart(0,side,previous) || !test.exchange(0,2))
                throw std::runtime_error("Default equipment detach");
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            if(!tempSlot.write(cp)) throw std::runtime_error("Default equipment save");
            auto restored=tempSlot.read(status);
            if(restored!=cp) throw std::runtime_error("Default equipment reload");
            auto& saved=restored->story;
            auto ms=starter(script.gameData(),2,&saved.garage.pilot[2]);
            auto pos=std::find(ms.mounts.begin(),ms.mounts.end(),447);
            if(pos==ms.mounts.end() || ms.positions[pos-ms.mounts.begin()]!=keep ||
               std::count(ms.mounts.begin(),ms.mounts.end(),447)!=1)
                throw std::runtime_error("Default equipment hand changed");
            auto battle=firstBattle(script.gameData(),{},{0xffff,0xffff,2,0xffff,0xffff},0,1,&saved,&camp.exclusions);
            int copies=0;
            for(int i=0;i<battle.count[1];++i)
                copies+=battle.gear[battle.equipped[1][i]].item==447;
            if(copies!=1) throw std::runtime_error("Default equipment battle restore");
        }
        test.boardSizes=camp.boardSizes;
        test.sub=load_asset(archive,mods,5).bytes;
        // US SUB setter + removal vectors in verify_equipment.py.
        for(int id:{0,2}) {
            Story mixed{4,75,10,0,2}; mixed.fritzHp=45;
            mixed.owner.fill(uint16_t(Story::ownerCode(id)));
            auto fight=[&] { return firstBattle(script.gameData(),{},{0xffff,0xffff,2,0xffff,0xffff},0,1,&mixed,&camp.exclusions); };
            auto base=fight();
            mixed.added[id][0]={447,3,1};
            auto equipped=fight();
            int who=id?1:0;
            auto stats=[&](const BattleSetup& b){return who?b.partnerStats:b.stats[0];};
            auto a=stats(base),b=stats(equipped);
            if(base.count[who]!=(id?2:3) || equipped.count[who]!=base.count[who]+1 ||
               base.choice(who,0).item!=550 || base.choice(who,1).item!=478 ||
               equipped.choice(who,0).item!=550 || equipped.choice(who,1).item!=447 ||
               equipped.choice(who,2).item!=478 || (!id && (base.choice(0,2).item!=573 || equipped.choice(0,3).item!=573)) ||
               b.armor!=a.armor+3 || b.melee!=a.melee || b.ranged!=a.ranged || b.speed!=a.speed)
                throw std::runtime_error("Mixed battle mount order and stats");
        }
        std::cout<<"Mixed battle mounts and stat deltas passed"<<std::endl;
        // SUB 0x681a98 permits Aeon 478, Tremmie 550 replaces slot 0,
        // and both items are blocked by Li Fang's arm 126.
        {
            state=Story{60,75,10,0,2}; state.fritzHp=45; state.halHp=1;
            state.verdeWins=31; state.aeonHp=100; state.tremmieHp=270;
            testBag={}; testLevel=0; test.restoreBuilds();
            for(auto part:test.unit.parts) if(part!=Camp::vacant) ++testBag.items[part];
            testBag.items[478]=testBag.items[550]=1;
            test.mode=Camp::Equip; test.destination=test.slotIndex=0;
            auto prior=state; auto counts=testBag;
            for(int i=0;i<3;++i) test.input(SDLK_RIGHT);
            if(test.destination!=Story::ownerCode(1) || state!=prior || testBag!=counts)
                throw std::runtime_error("Recruit selection");
            test.input(SDLK_RETURN);
            if(state.owner[0]!=3 || !test.suit(1).present() || test.suit(3).present() ||
               state.aeonUpgrade!=3 || state.attackLevel[1]!=2 || state.mobilityLevel[1]!=2)
                throw std::runtime_error("Recruit direct assignment "+test.feedback);
            test.input(SDLK_DOWN); test.input(SDLK_LEFT);
            prior=state; counts=testBag;
            test.input(SDLK_RETURN);
            if(test.destination!=Story::ownerCode(3) || test.mode!=Camp::ReplaceEquipment ||
               test.replacements.size()!=1 || test.replacements[0].item!=531)
                throw std::runtime_error("Recruit replacement selection "+test.feedback);
            test.input(SDLK_ESCAPE);
            if(state!=prior || counts!=testBag) throw std::runtime_error("Recruit cancel");
            test.input(SDLK_RETURN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            if(state.owner[1]!=5 || test.suit(3).detached()!=1 || testBag.items[531]!=1)
                throw std::runtime_error("Recruit replacement "+test.feedback);
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            if(!tempSlot.write(cp) || tempSlot.read(status)!=cp || !test.restoreSavedBuilds(archive,mods))
                throw std::runtime_error("Recruit equipment reload");
            // A structurally valid save can still have a conflict. Reattach
            // Tremmie's slot 0 while leaving 550 assigned (US SUB query 2).
            auto conflict=cp;
            conflict.story.garage.pilot[3].source=3;
            if(!tempSlot.write(conflict) || tempSlot.read(status)!=conflict)
                throw std::runtime_error("Quick conflict did not reach disc validation");
            state=tempSlot.read(status)->story;
            if(test.restoreSavedBuilds(archive,mods) || state!=conflict.story)
                throw std::runtime_error("Quick replacement conflict accepted");
            state=cp.story;
            if(!test.restoreSavedBuilds(archive,mods) || state!=cp.story)
                throw std::runtime_error("Quick replacement recovery");
            state.stage=132; prior=state; counts=testBag;
            test.mode=Camp::Equip; test.destination=Story::ownerCode(6);
            for(int slot:{0,1}) {
                test.slotIndex=slot; test.input(SDLK_RETURN);
                if(state!=prior || testBag!=counts || test.mode!=Camp::Equip ||
                   test.equipment.query(Story::weapon[slot]).code!=21)
                    throw std::runtime_error("Recruit exclusion");
            }
            std::cout<<"Pre-garage recruit assignments passed"<<std::endl;
        }
        // Open the board before the party has ever visited a garage.
        {
            state=Story{60,75,10,0,2}; state.fritzHp=45; state.halHp=1;
            state.verdeWins=31; state.aeonHp=100; state.tremmieHp=270;
            testBag={}; testLevel=0; test.restoreBuilds();
            for(auto part:test.unit.parts) if(part!=Camp::vacant) ++testBag.items[part];
            testBag.items[531]=1;
            auto prior=state; auto counts=testBag;
            test.mode=Camp::EquipmentBoard;
            if(!test.setupBoard(3)) throw std::runtime_error("Pre-garage board");
            auto pickOriginal=[&] {
                test.input(SDLK_RIGHT); test.input(SDLK_RETURN);
                if(test.targets.size()!=1 || test.targets[0].key!=0)
                    throw std::runtime_error("Pre-garage replacement selection "+test.feedback);
                test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            };
            pickOriginal(); test.input(SDLK_ESCAPE);
            if(state!=prior || counts!=testBag) throw std::runtime_error("Pre-garage replacement rollback");
            pickOriginal(); test.input(SDLK_RETURN);
            if(!test.suit(3).present() || test.suit(3).detached()!=1 || testBag.items[531]!=2 ||
               state.reservedGear(531)!=1 || test.suit(1).present() || test.suit(0).present())
                throw std::runtime_error("Pre-garage template commit "+test.feedback);
            if(!test.setupBoard(1) || test.boardItems[test.piece]!=478)
                throw std::runtime_error("Pre-garage Aeon board");
            auto before=state;
            testBag.items[478]=99; test.input(SDLK_R);
            if(state!=before || testBag.items[478]!=99) throw std::runtime_error("Pre-garage overflow");
            testBag.items[478]=0; test.input(SDLK_R);
            if(state.aeonUpgrade!=3 || state.attackLevel[1]!=2 || state.mobilityLevel[1]!=2 ||
               testBag.items[478]!=1 || test.suit(1).detached()!=2 || testBag.items[378]!=1)
                throw std::runtime_error("Pre-garage original removal");
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            if(!tempSlot.write(cp) || tempSlot.read(status)!=cp || !test.restoreSavedBuilds(archive,mods))
                throw std::runtime_error("Pre-garage save");
            test.openGarage(); test.openGarage();
            if(testBag.items[378]!=1 || testBag.items[531]!=2 || testBag.items[478]!=1 ||
               state.aeonUpgrade!=3 || state.attackLevel[1]!=2 || state.mobilityLevel[1]!=2 ||
               test.suit(3)!=cp.story.garage.pilot[3] || test.suit(1)!=cp.story.garage.pilot[1])
                throw std::runtime_error("Repeated garage migration");
            std::cout<<"Pre-garage equipment transactions passed"<<std::endl;
        }
        // Zero-origin saves predate the equipment grid. Exercise the same
        // pair on a default suit and after moving that suit to Fritz.
        {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds();
            for(auto part:test.unit.parts) if(part!=Camp::vacant) ++testBag.items[part];
            testBag.items[478]=testBag.items[550]=1;
            state.owner={1,1};
            auto reloadMounts=[&](bool valid) {
                cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
                if(!tempSlot.write(cp) || tempSlot.read(status)!=cp)
                    throw std::runtime_error("Mount structural save");
                state=tempSlot.read(status)->story;
                if(test.restoreSavedBuilds(archive,mods)!=valid || state!=cp.story || testBag!=cp.inventory)
                    throw std::runtime_error("Mount compatibility validation");
            };
            reloadMounts(true);
            test.openGarage();
            if(!test.exchange(0,2) || state.owner!=std::array<uint16_t,2>{2,2})
                throw std::runtime_error("Quick-only pilot transfer");
            reloadMounts(true);
            auto saved=state;
            testBag.items[117]=1;
            test.suit(2).parts[3]=117;
            for(auto gear:{0,1}) {
                state.owner={}; state.owner[gear]=2;
                reloadMounts(false);
            }
            // Same inventory and origin in each pair. Only arm 117 changes
            // the SUB result from -1 to 21, even though the setter accepts it.
            for(int gear:{0,1}) {
                state=saved; state.owner={};
                state.added[2][0]={uint16_t(Story::weapon[gear]),uint8_t(1-gear),1};
                reloadMounts(true);
                test.suit(2).parts[3]=117;
                reloadMounts(false);
            }
            std::cout<<"Positioned equipment exclusions passed"<<std::endl;
            state=saved; testBag.items[117]=0;
            reloadMounts(true);
            std::cout<<"Quick-only saves, transfer and exclusions passed"<<std::endl;
        }
        // Quick and inventory copies of 478 share a mount type. Replacing
        // the quick one must leave the other copy and its origin untouched.
        for(int origin:{0,9}) {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds();
            for(auto part:test.unit.parts) if(part!=Camp::vacant) ++testBag.items[part];
            test.openGarage(); testBag.items[478]=2; testBag.items[480]=1;
            state.added[0][0]={478,1,1};
            state.owner[0]=1; state.layout[0][4]=uint8_t(origin);
            test.restoreBuilds(); test.mode=Camp::EquipmentBoard;
            if(!test.setupBoard(0) || test.piece!=4) throw std::runtime_error("Quick grid fixture");
            auto prior=state; auto counts=testBag;
            auto chooseQuick=[&] {
                test.input(SDLK_RIGHT); test.input(SDLK_RETURN);
                if(test.targets.size()!=2 || test.targets[1].key!=4)
                    throw std::runtime_error("Missing quick replacement "+test.feedback);
                test.input(SDLK_DOWN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            };
            chooseQuick(); test.input(SDLK_ESCAPE);
            if(state!=prior || testBag!=counts || test.boardItems[4]!=478)
                throw std::runtime_error("Quick replacement rollback");
            chooseQuick(); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            if(state.owner[0] || state.layout[0][4] || state.added[0][0]!=prior.added[0][0] ||
               state.added[0][1].item!=480 || state.added[0][1].origin!=9 ||
               state.reservedGear(478)!=1 || state.reservedGear(480)!=1 || testBag!=counts)
                throw std::runtime_error("Quick replacement commit "+test.feedback);
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            if(!tempSlot.write(cp) || tempSlot.read(status)!=cp || !test.restoreSavedBuilds(archive,mods))
                throw std::runtime_error("Quick replacement save");
            state=prior; test.restoreBuilds(); test.setupBoard(0); test.input(SDLK_R);
            if(state.owner[0] || state.layout[0][4] || state.reservedGear(478)!=1 ||
               state.added[0]!=prior.added[0] || testBag!=counts)
                throw std::runtime_error("Quick assignment release");
        }
        std::cout<<"Quick assignment grid replacement and release passed"<<std::endl;
        // Two copies share both item and mount type. Resolve the second
        // physical slot even when the first is absent from the selection.
        {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds();
            for(auto part:test.unit.parts) if(part!=Camp::vacant) ++testBag.items[part];
            test.openGarage(); testBag.items[478]=2; testBag.items[480]=1;
            state.added[0][0]={478,1,1}; state.added[0][1]={478,1,9};
            test.restoreBuilds();
            if(!test.setupBoard(0) || !test.selectEquipment(0))
                throw std::runtime_error("Duplicate position fixture");
            auto answer=test.equipment.query(480);
            if(answer.code!=3 || answer.slots[0]<0 || answer.slots[1]<0)
                throw std::runtime_error("Duplicate position query "+std::to_string(answer.code));
            auto secondOnly=answer; secondOnly.slots[0]=-1;
            test.offerGridTargets(secondOnly);
            if(test.targets.size()!=1 || test.targets[0].key!=7)
                throw std::runtime_error("Second physical slot lost");
            test.setupBoard(0); test.mode=Camp::EquipmentBoard;
            test.input(SDLK_RIGHT); test.input(SDLK_RETURN);
            test.input(SDLK_DOWN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            if(state.added[0][0].item!=478 || state.added[0][0].origin!=1 ||
               state.added[0][1].item!=480 || state.added[0][1].origin!=9 ||
               state.reservedGear(478)!=1 || state.reservedGear(480)!=1)
                throw std::runtime_error("Wrong same-position copy replaced "+test.feedback);
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            if(!tempSlot.write(cp) || tempSlot.read(status)!=cp || !test.restoreSavedBuilds(archive,mods) ||
               test.unit.mountKeys[answer.slots[0]]!=6 || test.unit.mountKeys[answer.slots[1]]!=7)
                throw std::runtime_error("Duplicate position save mapping");
            std::cout<<"Duplicate equipment physical slots passed"<<std::endl;
        }
        // SUB states 4 and 9: a free hand passes the initial query, but
        // choosing the occupied one after placement offers a replacement.
        for(int hand:{0,1}) {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds();
            for(auto part:test.unit.parts) if(part!=Camp::vacant) ++testBag.items[part];
            test.openGarage(); testBag.items[447]=testBag.items[448]=1;
            test.mode=Camp::EquipmentBoard;
            if(!test.setupBoard(0)) throw std::runtime_error("Occupied hand board");
            auto placeOnHand=[&](int id,int y) {
                test.input(SDLK_RIGHT); test.input(SDLK_RETURN);
                if(test.held<6 || test.boardItems[test.held]!=id)
                    throw std::runtime_error("Occupied hand item "+std::to_string(id)+" "+test.feedback);
                for(int i=0;i<y;++i) test.input(SDLK_DOWN);
                test.input(SDLK_RETURN);
                if(!test.choosingHand) throw std::runtime_error("Occupied hand placement");
                if(hand) test.input(SDLK_RIGHT);
                test.input(SDLK_RETURN);
            };
            placeOnHand(447,0);
            auto prior=state; auto counts=testBag;
            placeOnHand(448,1);
            if(test.targets.size()!=1 || test.targets[0].key!=6 || test.targets[0].position!=hand+3)
                throw std::runtime_error("Missing occupied hand replacement "+test.feedback);
            test.input(SDLK_ESCAPE);
            if(!test.choosingHand || !test.targets.empty() || state!=prior || testBag!=counts)
                throw std::runtime_error("Occupied hand cancellation");
            test.input(SDLK_RETURN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            auto mount=state.added[0][0];
            if(mount.item!=448 || mount.position!=hand+3 || mount.origin!=9 || testBag!=counts ||
               state.reservedGear(447) || state.reservedGear(448)!=1 || test.board.grid[0][2].item!=Camp::vacant)
                throw std::runtime_error("Occupied hand replacement commit "+test.feedback);
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            if(!tempSlot.write(cp) || tempSlot.read(status)!=cp || !test.restoreSavedBuilds(archive,mods))
                throw std::runtime_error("Occupied hand replacement save");
            auto& ms=test.profile(0);
            auto it=std::find(ms.mounts.begin(),ms.mounts.end(),448);
            if(it==ms.mounts.end() || ms.positions[it-ms.mounts.begin()]!=hand+3 ||
               std::count(ms.mounts.begin(),ms.mounts.end(),447))
                throw std::runtime_error("Occupied hand replacement profile");
        }
        std::cout<<"Both occupied hand replacements passed"<<std::endl;
        // Two identical inventory pieces, distinguished by hand and origin.
        {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds();
            for(auto part:test.unit.parts) if(part!=Camp::vacant) ++testBag.items[part];
            test.openGarage(); testBag.items[447]=2;
            if(!test.setupBoard(0) || test.availableGear!=std::vector<unsigned>{447})
                throw std::runtime_error("Equipment inventory filter");
            test.mode=Camp::EquipmentBoard;
            auto place=[&](bool second) {
                test.input(SDLK_RIGHT); test.input(SDLK_RETURN);
                if(second) test.input(SDLK_DOWN);
                test.input(SDLK_RETURN);
                if(!test.choosingHand) throw std::runtime_error("Equipment hand prompt: "+test.feedback);
                if(second) test.input(SDLK_RIGHT);
            };
            place(false); test.input(SDLK_ESCAPE);
            if(state.reservedGear(447) || test.board.grid[0][2].item!=Camp::vacant)
                throw std::runtime_error("Cancelled equipment placement");
            place(false); test.input(SDLK_RETURN); test.input(SDLK_R);
            if(state.reservedGear(447) || testBag.items[447]!=2)
                throw std::runtime_error("Equipment removal");
            place(false); test.input(SDLK_RETURN);
            place(true); test.input(SDLK_RETURN);
            if(!test.availableGear.empty() || state.added[0][0].position!=3 || state.added[0][1].position!=4)
                throw std::runtime_error("Equipment inventory hands: "+test.feedback);
            std::cout<<"Inventory equipment selection and hand placement passed"<<std::endl;
            if(!test.setupBoard(0) || state.reservedGear(447)!=2 ||
               test.board.grid[0][2].item!=447 || test.board.grid[1][2].item!=447)
                throw std::runtime_error("Additional equipment board");
            test.mode=Camp::EquipmentBoard;
            test.input(SDLK_RETURN); test.input(SDLK_RIGHT); test.input(SDLK_RETURN);
            if(state.added[0][0].origin!=2 || !test.exchange(0,2) ||
               state.added[2][0].origin!=2 || state.added[0]!=Story::Loadout{})
                throw std::runtime_error("Additional equipment pilot swap");
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            for(bool camera:{false,true}) {
                cp.mapCamera=camera;
                if(!tempSlot.write(cp) || tempSlot.read(status)!=cp)
                    throw std::runtime_error("Additional equipment save");
                auto bad=cp; bad.inventory.items[447]=1;
                if(tempSlot.write(bad)) throw std::runtime_error("Unowned copy accepted");
                bad=cp; bad.story.added[2][1].position=3;
                if(tempSlot.write(bad)) throw std::runtime_error("Duplicate hand accepted");
                bad=cp; bad.story.added[2][1].origin=2;
                if(tempSlot.write(bad) || tempSlot.read(status)!=cp)
                    throw std::runtime_error("Duplicate origin accepted");
            }
            // Distinct origins pass structural checks. Their full shapes
            // can still collide or extend beyond the restored body's edge.
            for(int origin:{1,64}) {
                auto broken=cp;
                broken.story.added[2][1].origin=uint8_t(origin);
                if(!tempSlot.write(broken) || tempSlot.read(status)!=broken)
                    throw std::runtime_error("Shape test did not reach disc validation");
                state=tempSlot.read(status)->story;
                if(test.restoreSavedBuilds(archive,mods) || state!=broken.story)
                    throw std::runtime_error("Invalid equipment footprint accepted or changed");
            }
            auto reversed=cp;
            std::swap(reversed.story.added[2][0],reversed.story.added[2][1]);
            if(!tempSlot.write(reversed) || tempSlot.read(status)!=reversed)
                throw std::runtime_error("Reverse hand save");
            state=tempSlot.read(status)->story;
            if(!test.restoreSavedBuilds(archive,mods) || state!=reversed.story)
                throw std::runtime_error("Reverse hand restore");
            if(!tempSlot.write(cp)) throw std::runtime_error("Restore equipment fixture");
            auto saved=tempSlot.read(status)->story;
            state=saved;
            if(!test.restoreSavedBuilds(archive,mods) || state!=saved)
                throw std::runtime_error("Valid saved equipment footprint rejected");
            std::cout<<"Saved equipment footprint validation passed"<<std::endl;
            auto ms=starter(script.gameData(),2,&saved.garage.pilot[2],&saved.added[2],&test.exclusions);
            unsigned hands=0;
            for(int i=0;i<6;++i) if(ms.mounts[i]==447) hands|=1u<<ms.positions[i];
            if(hands!=24) throw std::runtime_error("Additional equipment hands");
            auto battle=firstBattle(script.gameData(),{},{0xffff,0xffff,2,0xffff,0xffff},0,1,&saved,&camp.exclusions);
            int count=0;
            for(int i=0;i<battle.count[1];++i) count+=battle.gear[battle.equipped[1][i]].item==447;
            if(count!=2) throw std::runtime_error("Additional equipment battle");
            testBag.items[168]=1;
            auto inventoryBefore=testBag;
            auto armor=test.planPart(2,4,Camp::vacant);
            auto arm=test.planPart(2,7,168);
            auto preview=starter(test.global,2,&arm.build,&arm.added,&test.exclusions);
            if(armor.added!=saved.added[2] || arm.added[0]!=saved.added[2][0] ||
               arm.added[1].item || state!=saved || testBag!=inventoryBefore ||
               std::count(preview.mounts.begin(),preview.mounts.end(),447)!=1)
                throw std::runtime_error("Inventory mount preview");
            if(test.changePart(2,7,168) || !test.changePart(2,7,168,true) ||
               test.fritz.mounts!=preview.mounts || test.fritz.positions!=preview.positions ||
               test.fritz.stats!=preview.stats ||
               state.added[2][0].item!=447 || state.added[2][1].item || state.reservedGear(447)!=1 ||
               !test.storeBuild(test.recipes[0]) || !test.exchange(2,-1) ||
               state.reservedGear(447) || testBag.items[447]!=2)
                throw std::runtime_error("Additional equipment release");
            std::cout<<"Garage part preview retained compatible mounts"<<std::endl;
            std::cout<<"Additional mount identity, grid, save and battle passed"<<std::endl;
        }
        // SUB query code 2. Move the assigned Iron Axe to GM Command,
        // freeing only the displaced default, even across a save and reload.
        {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds(); test.openGarage();
            SuitBuild command{}; command.source=3;
            for(int j=0;j<10;++j) {
                auto part=test.half(test.global,test.table(1)+124*3+82+2*j);
                command.parts[j]=part;
                if(part!=Camp::vacant) ++testBag.items[part];
            }
            test.assign(0,command);
            {
                auto initialStory=state;
                auto initialBag=testBag;
                testBag.items[531]=1;
                test.mode=Camp::EquipmentBoard;
                if(!test.setupBoard(0)) throw std::runtime_error("Replacement layout");
                auto selectTarget=[&](int key) {
                    test.input(SDLK_RIGHT); test.input(SDLK_RETURN);
                    if(test.targets.size()!=1 || test.targets[0].key!=key)
                        throw std::runtime_error("Grid replacement target "+std::to_string(key)+" "+test.feedback);
                    test.input(SDLK_DOWN); test.input(SDLK_RETURN);
                };
                selectTarget(0); test.input(SDLK_ESCAPE);
                if(state!=initialStory || testBag.items[531]!=1 || test.boardItems[0]!=531)
                    throw std::runtime_error("Grid replacement rollback");
                selectTarget(0); test.input(SDLK_RETURN);
                if(test.suit(0).detached()!=1 || testBag.items[531]!=2 ||
                   state.added[0][0].item!=531 || state.added[0][0].origin!=1 ||
                   state.layout[0][0] || state.reservedGear(531)!=1)
                    throw std::runtime_error("Grid original replacement "+test.feedback);
                auto once=state;
                selectTarget(6); test.input(SDLK_RETURN);
                if(state!=once || testBag.items[531]!=2 || test.held>=0 || test.pendingKey>=0)
                    throw std::runtime_error("Grid inventory replacement");
                cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
                if(!tempSlot.write(cp) || tempSlot.read(status)!=cp || !test.restoreSavedBuilds(archive,mods))
                    throw std::runtime_error("Grid replacement save");
                state=initialStory; testBag=initialBag; test.restoreBuilds(); test.refresh();
                std::cout<<"Grid original and inventory replacement passed"<<std::endl;
            }
            testBag.items[550]=1; state.owner[1]=2;
            state.layout[2][5]=1; state.layout[0]={1,25,33,2,0,0};
            test.mode=Camp::Equip; test.slotIndex=1; test.destination=1;
            auto before=state; auto inv=testBag;
            test.input(SDLK_RETURN);
            if(test.mode!=Camp::ReplaceEquipment || test.replacements.size()!=1 ||
               test.replacements[0].item!=531 || state!=before || testBag!=inv)
                throw std::runtime_error("Equipment replacement candidates");
            test.input(SDLK_DOWN); test.input(SDLK_Z);
            test.input(SDLK_RETURN); test.input(SDLK_RETURN);
            if(test.mode!=Camp::Equip || state!=before || testBag!=inv)
                throw std::runtime_error("Equipment replacement cancel");
            testBag.items[531]=99;
            test.input(SDLK_RETURN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            if(state!=before || testBag.items[531]!=99) throw std::runtime_error("Equipment replacement overflow");
            testBag.items[531]=0;
            test.input(SDLK_RETURN); test.input(SDLK_DOWN); test.input(SDLK_RETURN);
            if(state.owner[1]!=1 || testBag.items[531]!=1 || testBag.items[550]!=1 ||
               state.layout[2][5] || state.layout[0]!=Story::Layout{0,25,33,2,0,0} ||
               test.suit(0).detached()!=1 || std::count(test.unit.mounts.begin(),test.unit.mounts.end(),447)!=2)
                throw std::runtime_error("Equipment replacement commit");
            test.input(SDLK_RETURN);
            if(testBag.items[531]!=1) throw std::runtime_error("Repeated equipment return");
            cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
            if(!tempSlot.write(cp) || tempSlot.read(status)!=cp) throw std::runtime_error("Equipment replacement save");
            auto battle=firstBattle(script.gameData(),{},{0xffff,0xffff,2,0xffff,0xffff},0,1,&cp.story,&camp.exclusions);
            int copies=0;
            for(int i=0;i<battle.count[0];++i) {
                auto id=battle.gear[battle.equipped[0][i]].item;
                if(id==531) throw std::runtime_error("Displaced item in battle");
                copies+=id==550;
            }
            if(copies!=1) throw std::runtime_error("Replacement missing in battle");
            std::cout<<"SUB equipment replacement, cancellation, inventory and reload passed"<<std::endl;
        }
        // The bag counts assigned salvage once, and implicit defaults only
        // when released. Stock can never resurrect an old template loadout.
        for(int source=0;source<11;++source) {
            state=Story{4,75,10,0,2}; state.fritzHp=45;
            testBag={}; testLevel=0; test.restoreBuilds(); test.openGarage();
            SuitBuild original{}; original.source=uint8_t(source);
            for(int j=0;j<10;++j) {
                auto part=test.half(test.global,test.table(1)+124*source+82+2*j);
                original.parts[j]=part;
                if(part!=Camp::vacant) ++testBag.items[part];
            }
            test.assign(0,original);
            if(!test.storeBuild(test.recipes[0])) throw std::runtime_error("Storage fixture");
            test.openGarage();
            if(!test.setupBoard(0)) throw std::runtime_error("Invalid original equipment coordinates");
            if(source==3) {
                test.mode=Camp::EquipmentBoard;
                test.input(SDLK_RETURN); test.input(SDLK_Z);
                if(state.layout[0]!=Story::Layout{} || test.held!=-1)
                    throw std::runtime_error("Equipment grid cancel");
                test.input(SDLK_RETURN); test.input(SDLK_RETURN);
                if(state.layout[0]!=Story::Layout{1,25,33,2,0,0})
                    throw std::runtime_error("Duplicate equipment coordinates");
                if(!test.exchange(0,2) || state.layout[2][2]!=33 || !test.exchange(0,2))
                    throw std::runtime_error("Grid pilot exchange");
                cp.story=state; cp.inventory=testBag; cp.durability=testLevel;
                for(bool camera:{false,true}) {
                    cp.mapCamera=camera;
                    if(!tempSlot.write(cp) || tempSlot.read(status)!=cp)
                        throw std::runtime_error("Equipment grid save");
                    state=tempSlot.read(status)->story;
                    if(!test.restoreSavedBuilds(archive,mods) || state!=cp.story)
                        throw std::runtime_error("Template grid restoration");
                    auto broken=cp; broken.story.layout[0][2]=65;
                    if(tempSlot.write(broken) || tempSlot.read(status)!=cp)
                        throw std::runtime_error("Invalid equipment grid accepted");
                }
                test.mode=Camp::GarageMenu;
            }
            bool prompt=source!=0 && source!=2 && source!=6;
            if(test.storageWarning(0)!=prompt) throw std::runtime_error("Storage warning mismatch");
            if(source==3) {
                testBag.items[447]=98;
                auto old=state; auto inv=testBag;
                if(test.exchange(0,-1) || state!=old || testBag!=inv) throw std::runtime_error("Partial stock return");
                testBag.items[447]=0;
            }
            if(source==1) { testBag.items[478]=1; state.owner[0]=1; }
            auto expected=testBag;
            for(int j=0;j<4;++j) {
                auto gear=test.templateItem(original,j);
                if(gear!=Camp::vacant && gear!=609 && gear!=614) ++expected.items[gear];
            }
            test.bay=Camp::Bay::Exchange; test.bayUnit=0;
            test.bayCursor=int(test.garageRows().size())-1;
            if(prompt) {
                auto old=state; auto inv=testBag;
                test.input(SDLK_RETURN);
                if(test.bay!=Camp::Bay::Confirm) throw std::runtime_error("Missing stock warning");
                test.input(SDLK_Z);
                if(test.bay!=Camp::Bay::Exchange || state!=old || testBag!=inv)
                    throw std::runtime_error("Stock cancel changed equipment");
            }
            test.input(SDLK_RETURN);
            if(prompt) { test.input(SDLK_DOWN); test.input(SDLK_RETURN); }
            if(state.layout[0]!=Story::Layout{} || test.bay!=Camp::Bay::Units || testBag!=expected || state.owner[0] ||
               test.suit(-1).parts!=original.parts || !test.exchange(0,-1) ||
               !test.exchange(0,-1) || testBag!=expected) throw std::runtime_error("Stock equipment accounting");
        }
        std::cout<<"Garage stock, parts, pilots, upgrades, battle and save checks passed"<<std::endl;
    }
    view.instantText=smoke || dev::request.probe;
    TownVisit visit;
    std::optional<Page> prompt;
    SaveMenu saveMenu;
    bool confirmSave=false, pendingCityData=false;
    auto checkpoint = [&] {
        auto c = player.capture(pilot);
        c.mapCamera = view.rig.fixed;
        c.inventory=view.inventory;
        c.fullStock=true;
        c.durability=script.durability;
        c.story=script.story;
        return c;
    };
    constexpr float frame = 1.f / 60;
    bool shots = SDL_getenv("MSSAGA_SMOKE_SHOTS") != nullptr;
    Uint64 until = 0;
    const char* notice = nullptr;
    // A destination can be inside the reciprocal trigger. Rearm only on exit.
    unsigned active = player.trigger(room);
    bool quit=false;
    bool fullIntro=smoke && SDL_getenv("MSSAGA_FULL_INTRO");
    int verifiedCues=0;
    bool departing=false;
    auto interrupted=[&]() {
        SDL_Event e;
        while (prefs::poll(&e)) {
            if (e.type==SDL_EVENT_QUIT || (tool.mode && e.type==SDL_EVENT_KEY_DOWN && e.key.scancode==SDL_SCANCODE_F12)) { quit=true; return true; }
            if (e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                (e.key.key==SDLK_ESCAPE || e.key.key==SDLK_RETURN)) return true;
        }
        return false;
    };
    auto ravenDestruction=[&] {
        Cinema shot(archive,mods,Cinema::BattleScene{});
        auto start=SDL_GetTicksNS();
        size_t soundIndex=0;
        for(int t=0;t<shot.frames;) {
            if(!smoke && interrupted()) return;
            while(soundIndex<Cinema::ravenBursts.size() && t>=Cinema::ravenBursts[soundIndex]) {
                sound::play(287);
                ++soundIndex;
            }
            shot.sample(float(t));
            if(smoke) {
                for(auto& m:shot.pose) if(XMMatrixIsNaN(m) || XMMatrixIsInfinite(m))
                    throw std::runtime_error("Invalid Raven exit matrix");
                if(shots && t==56) view.capture="arrival-raven-arcs.bmp";
                if(shots && t==82) view.capture="arrival-raven-blast.bmp";
                if(shots && t==124) view.capture="arrival-raven-fade.bmp";
            }
            view.render(r,room,player,pilot,frame,nullptr,nullptr,0,&shot);
            if(smoke) { ++t; continue; }
            auto next=start+(t+1)*1000000000ull/30;
            auto now=SDL_GetTicksNS();
            if(now<next) SDL_DelayNS(next-now);
            t=std::max(t+1,int((SDL_GetTicksNS()-start)*30/1000000000ull));
        }
        if(smoke) std::cout<<"Raven BT20 "<<shot.frames<<" frames "<<soundIndex<<" bursts"<<std::endl;
    };
    auto playCard=[&](int id) {
        Bytes source;
        if(id>=123) source=load_asset(archive,mods,id==2916?25641:id==2823?25632:id==2391?25635:id==2068 || id==2108?25619:id==1842?25640:id==906 || id==926?25507:id==358?25587:id==193?25631:25579).bytes;
        auto card=script.card(id,source.empty()?nullptr:&source,pilot);
        if(smoke && id==193) {
            if(card.lines.size()!=4 || !card.lines[2].text.starts_with(pilot)) throw std::runtime_error("Rescue card");
            std::cout<<"Rescue card "<<card.hold<<" "<<card.fadeOut<<std::endl;
        }
        auto start=SDL_GetTicksNS();
        for (int t=0;t<card.hold+card.fadeOut;++t) {
            if (!smoke && interrupted()) return false;
            if (smoke && t!=card.hold-1) continue;
            check(SDL_SetRenderDrawColor(r,0,0,0,255));
            check(SDL_RenderClear(r));
            float y=228.f-24.f*(card.lines.size()-1);
            for (auto& line:card.lines) {
                if (t>=line.start) {
                    float a=line.fade?std::min(1.f,float(t-line.start)/line.fade):1.f;
                    if (t>card.hold) a*=1.f-float(t-card.hold)/card.fadeOut;
                    Uint8 v=Uint8(255*a);
                    check(SDL_SetTextureColorMod(font,card.green?0:v,v,card.green?0:v));
                    draw_font_g22(r,font,{(fieldWidth-11.f*line.text.size())/2,y,11,24},line.text);
                }
                y+=48;
            }
            check(SDL_SetTextureColorMod(font,255,255,255));
            if(shots && (id==2068 || id==2108)) view.capture=id==2068?"village-night.bmp":"village-dawn.bmp";
            if(shots && id==2391) view.capture="gaw-narration.bmp";
            if(shots && id==1842) view.capture="falldust-card.bmp";
            if(shots && id==906) view.capture="hal-rescue-victory.bmp";
            if(shots && id==926) view.capture="hal-rescue-departure.bmp";
            if(shots && id==358) view.capture="hal-card.bmp";
            if(shots && id==193) view.capture="rescue-card.bmp";
            view.present(r);
            if (!smoke) {
                auto next=start+(t+1)*1000000000ull/30, now=SDL_GetTicksNS();
                if (now<next) SDL_DelayNS(next-now);
            }
        }
        return true;
    };
    auto playScene = [&](int i) {
        // EvtScene 49 uses LDMS 0x401..0x403, fixed suit slots 6..8.
        std::array<SuitBuild,3> courtyard{};
        if(i==49) for(int n=0;n<3;++n) courtyard[n]=camp.pilotBuild(n);
        Cinema scene(archive,mods,i>=25?i+16:i==24?38:i==23?34:i==22?32:i>=15?i+7:i>=11?i+6:i>=8?i+5:i,
                     -1,0,camp.unit.parts.data(),camp.gavenger.parts.data(),&script.story,i==49?&courtyard:nullptr);
        Bytes townText;
        if(i>=8) townText=load_asset(archive,mods,i==46?25615:i==45?25499:i>=41?25495:i==39?25483:i==38?25599:i>=31?25567:i>=28?25603:i>=25?25523:i==24?25479:i==23?25563:i==22?25487:i>=20?25507:i>=17?25631:i>=15?25475:i>=11?25579:25631).bytes;
        std::vector<Page> lines;
        for (auto cue:scene.cues) {
            if (cue.start>=cue.end || cue.end>scene.frames) throw std::runtime_error("Invalid scene timing");
            if(i>=8) {
                auto text=DungeonEvents::townMessage(townText,cue.id,pilot);
                if(text.size()!=1 || cue.id!=(i==46?2504:i==38?1437:i==36?1264:i==35?1260:i==34?1258:i==28?1186:i==22?483:i==21?252:i==20?248:i==19?203:i==18?186:i==17?183:i==16?162:i==15?159:i==14?127:i==13?114:i==9?75:80)+int(lines.size()))
                    throw std::runtime_error("Unexpected workshop subtitle");
                lines.push_back(std::move(text.front()));
                continue;
            }
            lines.push_back(script.subtitle(cue.id,pilot));
            if (smoke && (cue.id!=(i==7?35:0)+verifiedCues++ || lines.back().lines.empty() ||
                (lines.back().speaker!="Fritz:" && lines.back().speaker!=pilot+":")))
                throw std::runtime_error("Unexpected intro dialogue");
        }
        bool testAudio=scene.sound && fullIntro && SDL_getenv("MSSAGA_TEST_AUDIO");
        auto audio=scene.sound?scene_audio(archive,mods,scene.sound,smoke && !testAudio):nullptr;
        if (testAudio && (!audio || SDL_GetAudioStreamQueued(audio.get())<=0))
            throw std::runtime_error("Scene audio did not queue");
        for(auto& cue:scene.sounds) sound::preload(cue.id);
        size_t soundIndex=0;
        int drawn=0;
        std::string rescueName;
        std::string name="scene"+std::to_string(i)+".bmp";
        Uint64 start=0;
        SDL_AudioSpec input{};
        int initialBytes=audio?SDL_GetAudioStreamQueued(audio.get()):0;
        if(audio) check(SDL_GetAudioStreamFormat(audio.get(),&input,nullptr));
        for (int t=0;t<scene.frames;) {
            if (!smoke && interrupted()) return false;
            while(soundIndex<scene.sounds.size() && scene.sounds[soundIndex].frame<=t) {
                auto cue=scene.sounds[soundIndex++];
                sound::music(cue.id,cue.from,cue.to,cue.duration);
            }
            scene.sample(float(t));
            const Page* subtitle=nullptr;
            bool first=false;
            for (size_t j=0;j<lines.size();++j) {
                auto cue=scene.cues[j];
                if (t>=cue.start && t<cue.end) {
                    subtitle=&lines[j];
                    first=t==cue.start;
                    break;
                }
            }
            if (smoke) {
                for (auto& m:scene.pose)
                    if (XMMatrixIsNaN(m) || XMMatrixIsInfinite(m)) throw std::runtime_error("Invalid scene matrix");
                if ((i==4 && t==306) || (i==49 && (t==151 || t==316))) {
                    DirectX::XMFLOAT4X4 local;
                    XMStoreFloat4x4(&local,scene.cameraLocal);
                    std::cout.precision(9);
                    std::cout<<(i==49?"DN11 camera ":"REF cinema ")<<scene.frames<<' '<<t;
                    for (auto& row:local.m) for (int k=0;k<3;++k) std::cout<<' '<<row[k];
                    std::cout<<std::endl;
                }
                if(shots && i==20 && t==381) view.capture="verde-threat.bmp";
                bool rescueFrame=(i==49 && (t==80 || t==151 || t==186 || t==268 || t==316 || t==330)) || (i==47 && (t==115 || t==300 || t==540)) || (i==46 && (t==240 || t==350 || t==750 || t==990 || t==1350 || t==2200 || t==2480 || t==2700)) || (i==40 && (t==65 || t==240 || t==610 || t==780)) || (i==39 && (t==60 || t==160 || t==400 || t==550)) || (i==38 && (t==90 || t==160 || t==420 || t==655)) || (i==37 && (t==100 || t==400 || t==850)) || (i>=34 && i<=36 && (t==65 || t==330 || t==480)) || (i==32 && (t==100 || t==410 || t==780)) || (i==33 && (t==70 || t==210)) || (i==31 && (t==100 || t==490)) || ((i==28 || i==29) && (t==100 || t==400 || t==850)) || ((i==25 || i==26) && (t==100 || t==220)) || (i==27 && (t==130 || t==440 || t==740));
                if(shots && rescueFrame) {
                    rescueName=std::string((i==49 || i==47)?"arrival-":i==46?"broadcast-":i==40?"alliance-":i==39?"ravine-":i==38?"tohai-":i==37?"flight-":i>=31?"dn24-":i>=28?"gaw-":"hal-rescue-")+std::to_string(i)+"-"+std::to_string(t)+".bmp";
                    view.capture=rescueName.c_str();
                }
                if(shots && i==24 && t==340) view.capture="xamel-approach.bmp";
                if(shots && i==24 && t==900) view.capture="xamel-reveal.bmp";
                if(shots && i==23 && t==785) view.capture="system02-reveal.bmp";
                if(shots && i==23 && t==640) view.capture="system02-awake.bmp";
                if(shots && i==22 && t==360) view.capture="zock-descent.bmp";
                if(shots && i==22 && t==760) view.capture="zock-call.bmp";
                if(shots && i==21 && t==645) view.capture="verde-arrival.bmp";
                if(shots && i==19 && t==546) view.capture="aeon-wakes.bmp";
                if(shots && i==18 && t==15) view.capture="rescue-arrival.bmp";
                if(shots && i==18 && t==896) view.capture="rescue-departure.bmp";
                if(shots && i==15 && t==265) view.capture="ark-contact.bmp";
                if(shots && i==16 && !t) view.capture="ark-charge.bmp";
                if(i==1 && t==330) {
                    if(shots) view.capture="intro-logo.bmp";
                } else if (t==(i>=5?scene.frames/2:i==4?306:i==1 || i==2?600:390)) {
                    if (shots) view.capture=i==52?"arrival-devil-scene.bmp":i==51?"arrival-akter-scene.bmp":i==50?"arrival-rezner-scene.bmp":i==48?"arrival-verde-scene.bmp":name.c_str();
                } else if (!fullIntro && !first && !rescueFrame && !(i==24 && (t==340 || t==900)) && !(i==22 && t==360) && !(i==23 && (t==640 || t==785)) && t!=0 && t!=scene.frames-1) { ++t; continue; }
            }
            view.render(r,room,player,pilot,frame,nullptr,subtitle,0,&scene);
            ++drawn;
            if (smoke) {
                if (testAudio && t==0) check(SDL_ResumeAudioStreamDevice(audio.get()));
                ++t;
                continue;
            }
            if(tool.probe && tool.mode==dev::Scene) {
                if(t==0) { t=scene.frames/2; continue; }
                std::cout<<"Scene sampled "<<i<<" frame "<<t<<std::endl;
                return true;
            }
            if (!start) {
                start=SDL_GetTicksNS();
                if (audio) check(SDL_ResumeAudioStreamDevice(audio.get()));
            }
            auto next=start+(t+1)*1000000000ull/30;
            auto now=SDL_GetTicksNS();
            if (now<next) SDL_DelayNS(next-now);
            auto elapsed=SDL_GetTicksNS()-start;
            // Use consumed stereo S16 samples to correct sustained drift. Ignore one
            // device buffer of jitter, and retain the wall clock if output stalls.
            if(audio && input.freq>0) {
                int left=SDL_GetAudioStreamQueued(audio.get());
                if(left>0 && left<initialBytes) {
                    Sint64 played=Sint64(initialBytes-left)*1000000000ll/(4*input.freq);
                    Sint64 drift=played-Sint64(elapsed);
                    if(std::abs(drift)>33333333 && std::abs(drift)<150000000)
                        start=Uint64(Sint64(start)-drift/8);
                }
            }
            t=std::max(t+1,int((SDL_GetTicksNS()-start)*30/1000000000ull));
        }
        if (smoke) {
            std::cout<<"Cinema cues "<<i<<" "<<scene.screens.size()<<" "<<soundIndex<<std::endl;
            std::cout<<"Scene draws "<<i<<" "<<drawn<<" audio test "<<testAudio<<std::endl;
            if (fullIntro && drawn!=scene.frames) throw std::runtime_error("Skipped scene draw");
        }
        return true;
    };
    if(tool.mode==dev::Scene) { playScene(tool.id); return FieldExit::Quit; }
    if (!resume && !tool.mode) {
        if (playCard(22) && playCard(23))
            for (int i=0;i<4;++i) if (!playScene(i)) break;
        if (quit) return FieldExit::Quit;
    }
    // Script command 1f c0 35. The PCSX2 references retain AFS 16929
    // through the cockpit dialogue and the first practice turn.
    sound::music(room.area==4?45:script.story.stage>=4?22:0x35);
    struct StopHover { ~StopHover() { sound::hover(false); } } stopHover;
    WorldEncounters encounters;
    auto enterWorld=[&](unsigned gate=3523,bool hideGaw=false) {
        encounters={};
        auto next=load_overworld(archive,mods,-1,gate,hideGaw);
        Player landing(next);
        room=std::move(next);
        player=std::move(landing);
        view.rig.fixed=true;
        view.rig.arm=player.distance;
        active=player.trigger(room);
        notice=nullptr;
        if(script.story.stage<6) script.setStage(6);
        sound::music(45);
    };
    // scriptwa gate 3546 and scripttm entry waits. Keep controls locked
    // during messages, but continue rendering and servicing window events.
    auto worldScript=load_asset(archive,mods,17133).bytes;
    const float angeliaRadius=float(DungeonEvents::angeliaRadius(worldScript));
    int requestedChoice=0,answer=-1;
    auto storyTalk=[&](unsigned file,int first,int last,BattleMenu* aftermath=nullptr) {
        auto text=load_asset(archive,mods,file);
        Bytes broadcastDirectory;
        if(file==25615 && first>=2491 && last<=2552) broadcastDirectory=load_asset(archive,mods,2).bytes;
        auto oldPos=player.pos;
        auto oldCount=room.objects.size();
        auto oldFacing=player.facing;
        bool natalie=file==25579 && first==104;
        bool ox=first==140 || first==281 || (first>=229 && first<=240);
        bool bedroom=first==204;
        Bytes pirateScript,systemScript;
        std::string keyName;
        if(file==25495 || (file==25640 && first>=1888 && first<=2025))
            systemScript=file==25640?worldScript:load_asset(archive,mods,
                first==1897?17258:first==1909 || first==1930?17259:first==1968?17261:17140).bytes;
        if(file==25483) systemScript=load_asset(archive,mods,first==1583?17256:first==1603?17191:17137).bytes;
        if(file==25567) systemScript=load_asset(archive,mods,first==1236?17249:first==1230?17248:17158).bytes;
        if(file==25523 && first>=832) systemScript=load_asset(archive,mods,first==896?17242:first==902?17243:first==879?17195:17147).bytes;
        if(file==25479) systemScript=load_asset(archive,mods,first==798?17187:17136).bytes;
        if(file==25515 && first==2719) systemScript=load_asset(archive,mods,17266).bytes;
        if(file==25511) systemScript=load_asset(archive,mods,17144).bytes;
        if(file==25563) systemScript=load_asset(archive,mods,17157).bytes;
        if(first==4751 || first==4752) {
            auto data=load_asset(archive,mods,14);
            auto offset=uint32_t(data.bytes.at(20)) | uint32_t(data.bytes.at(21))<<8 |
                        uint32_t(data.bytes.at(22))<<16 | uint32_t(data.bytes.at(23))<<24;
            unsigned card=lostCity(room.area)?938:tunnel(room.area)?937:936;
            for(unsigned j=0;j<30 && data.bytes.at(offset+40*card+j);++j)
                keyName+=char(data.bytes.at(offset+40*card+j));
        }
        if(file==25487) pirateScript=load_asset(archive,mods,first>=501?17189:17138).bytes;
        bool supplies=file==25587 && first==523;
        bool office=supplies || (file==25587 && first==353);
        bool portEntry=file==25583 && first==413;
        bool townEntry=file==25587 && first==349;
        bool desertEntry=file==25595 && first==661;
        bool sideTalk=file==25595 && first==700;
        bool elder=file==25595 && first==679;
        bool olivia=file==25595 && first==666;
        bool staged=portEntry || office || townEntry || (file==25631 && first<1017 && !aftermath) || natalie || ox;
        auto cell=room.worldCell;
        if(olivia) {
            auto position=[&](unsigned id) {
                for(auto m:room.markers) if(m.id==id) return m.pos;
                throw std::runtime_error("Missing Olivia marker");
            };
            player.pos=position(4755);
            player.motion=0;
            FieldObject guest{};
            guest.id=19;
            guest.modelFile=19803;
            guest.idleFile=22185;
            guest.pos=position(4754);
            guest.yaw=std::atan2(player.pos.x-guest.pos.x,player.pos.z-guest.pos.z);
            player.facing=std::atan2(guest.pos.x-player.pos.x,guest.pos.z-player.pos.z);
            room.objects.push_back(guest);
        }
        if(desertEntry) {
            // Scripttd member 1, arrival walk destinations 4761,4759,4760,4758.
            auto position=[&](unsigned id) {
                for(auto m:room.markers) if(m.id==id) return m.pos;
                throw std::runtime_error("Missing El Dar Samnia marker");
            };
            player.pos=position(4761);
            player.facing=std::atan2(position(4758).x-player.pos.x,position(4758).z-player.pos.z);
            for(unsigned actor=2;actor<=4;++actor) {
                FieldObject guest{};
                guest.id=actor;
                guest.modelFile=19785+actor;
                guest.idleFile=20802+84*(actor-2);
                guest.pos=position(actor==2?4759:actor==3?4760:4758);
                guest.yaw=std::atan2(player.pos.x-guest.pos.x,player.pos.z-guest.pos.z);
                room.objects.push_back(guest);
            }
            view.staged.reset();
        }
        if(staged) {
            auto marker=[&](unsigned id) {
                for(auto m:room.markers) if(m.id==id) return m;
                throw std::runtime_error("Missing workshop marker");
            };
            auto hero=marker(portEntry?4759:office?4755:townEntry?4758:bedroom?4754:ox?4755:natalie || first==68?4753:4756),friendPos=marker(portEntry?4757:office?9:townEntry?4766:bedroom?4755:ox?4756:natalie?4755:first==68?4754:4757);
            player.pos=hero.pos; player.facing=hero.yaw;
            FieldObject guest{};
            guest.id=natalie?51:3; guest.modelFile=natalie?19833:19788; guest.idleFile=portEntry?20920:townEntry?20917:natalie?24666:first==68?20906:20886;
            guest.pos=friendPos.pos; guest.yaw=friendPos.yaw;
            if(office) {
                if(room.objects.size()!=1 || room.objects.front().id!=9) throw std::runtime_error("Missing Hal");
                room.objects.front().idleFile=21399;
                player.motion=0;
            } else {
                if(townEntry) guest.yaw=std::atan2(hero.pos.x-guest.pos.x,hero.pos.z-guest.pos.z);
                room.objects.push_back(guest);
            }
            if(bedroom || townEntry || portEntry) {
                auto bed=marker(portEntry?4758:townEntry?4767:4753);
                FieldObject aeon{};
                aeon.id=2; aeon.modelFile=19787; aeon.idleFile=(portEntry || townEntry)?20802:20807;
                aeon.pos=bed.pos; aeon.yaw=townEntry?std::atan2(hero.pos.x-bed.pos.x,hero.pos.z-bed.pos.z):bed.yaw;
                room.objects.push_back(aeon);
            }
            room.worldCell=first;
            view.staged.reset();
        }
        for(int id=first;id<=last && !quit;++id) {
            if((id>=1818 && id<=1841) || (id>=1673 && id<=1727) || (id>=1730 && id<=1790) || (id>=1636 && id<=1662) || (id>=1097 && id<=1185) || (id>=1307 && id<=1318) || (id>=1320 && id<=1348) || (id>=1421 && id<=1491)) {
                // AFS 17167 command 0x0d, resolved through the AFS 2 motion table.
                struct Pose { int line; unsigned actor,file; };
                constexpr Pose poses[]={
                    {1097,18,22081},{1099,18,22109},{1100,20,22254},{1100,18,22078},
                    {1101,18,22076},{1109,11,21577},{1111,11,21590},{1113,11,21575},
                    {1115,11,21574},{1117,11,21582},{1120,18,22096},{1124,11,21574},
                    {1128,11,21590},{1129,11,21574},{1130,11,21605},{1131,213,20461},
                    {1133,213,20453},{1134,11,21583},{1136,11,21577},{1140,11,21574},{1144,11,21582},
                    {1148,2,20836},{1150,4,20986},{1151,11,21588},{1152,4,20995},{1153,11,21590},
                    {1158,3,20912},{1159,2,20846},{1160,11,21574},{1163,5,21088},{1164,11,21588},
                    {1166,11,21590},{1171,11,21590},{1172,4,20995},{1173,11,21582},{1174,4,20986},
                    {1176,11,21575},{1177,11,21584},{1307,11,21575},{1310,4,20984},{1312,4,20995},
                    {1320,5,21071},{1325,2,20836},{1334,4,20996},{1335,2,20846},{1338,4,21000},{1340,4,21004},
                    {1422,11,21575},{1424,11,21588},{1426,11,21592},{1428,11,21588},{1429,7,21242},
                    {1431,11,21592},{1432,7,21239},{1433,11,21582},{1434,7,21245},{1435,7,21241},
                    {1436,11,21592},{1440,11,21583},{1442,7,21261},{1443,7,21242},{1444,11,21588},
                    {1446,11,21574},{1447,11,21597},{1449,11,21572},{1454,11,21584},{1456,11,21575},
                    {1458,11,21597},{1461,11,21590},
                    {1465,191,20453},{1467,11,21592},{1468,191,20467},{1470,192,20474},{1471,192,20453},{1472,191,20474},
                    {1474,11,21575},{1475,49,24531},{1476,11,21592},{1477,11,21572},{1478,49,24538},
                    {1479,11,21574},{1481,49,24533},{1482,11,21578},{1483,11,21575},
                    {1636,11,21575},{1637,11,21572},{1638,11,21582},{1641,1,20735},{1642,11,21574},
                    {1643,1,20752},{1646,5,21071},{1648,1,20748},{1649,11,21575},{1651,11,21592},
                    {1652,11,21597},{1653,4,20986},{1654,11,21582},{1655,11,21597},{1656,1,20748},
                    {1657,11,21592},{1659,1,20735},{1660,11,21572},{1662,11,21584},
                    {1674,19,22162},{1678,19,22163},{1685,5,21071},{1688,5,21071},
                    {1705,9,21429},{1709,9,21407},{1712,9,21429},{1713,9,21407},
                    {1717,9,21424},{1718,9,21429},{1725,9,21429},
                    {1737,2,20819},{1739,4,20986},{1741,5,21071},{1743,5,21086},{1745,4,20984},
                    {1746,5,21071},{1747,4,21011},{1752,9,21430},{1754,9,21425},{1756,9,21430},
                    {1759,9,21425},{1765,2,20847},{1773,9,21399},{1781,9,21429},{1784,9,21424},
                    // Scripttg member 1, 815-1395.
                    {1819,25,22693},{1820,25,22685},{1825,8,21345},{1827,8,21323},
                    {1829,8,21342},{1830,8,21345},{1832,8,21342},{1833,9,21433},
                    {1834,8,21345},{1838,25,22659},{1839,2,20811},{1839,4,20979},
                    {1839,9,21399},{1839,25,22684}};
                if(id==1737) for(auto& m:room.markers) if(m.id==4758) {
                    player.pos=m.pos;
                    player.facing=m.yaw;
                }
                for(auto pose:poses) if(pose.line==id)
                    for(auto& obj:room.objects) if(obj.id==pose.actor) obj.idleFile=pose.file;
                room.worldCell=id;
                view.staged.reset();
            }
            if(id>=1082 && id<=1096) {
                for(auto& obj:room.objects) {
                    if(obj.id==219 && id>=1083) obj.idleFile=id<1087?20453:20452;
                    if(obj.id==4 && id>=1089) obj.idleFile=id<1091?20996:20987;
                    if(obj.id==5 && id==1093) obj.idleFile=21071;
                    if(obj.id==3 && id==1094) obj.idleFile=20900;
                }
                room.worldCell=id;
                view.staged.reset();
            }
            if(file==25632 && id>=2586 && id<=2607) {
                // Scripttm member 2. Only replace the pose changed by this line.
                struct Pose { int line,actor,clip; };
                constexpr Pose poses[]={{2586,12,21659},{2589,12,21659},{2593,12,21681},
                    {2594,3,20902},{2595,12,21678},{2596,11,21584},{2599,12,21659},
                    {2601,12,21659},{2602,4,20986},{2603,2,20846},{2605,12,21676},{2607,12,21686}};
                for(auto pose:poses) if(id==pose.line)
                    for(auto& obj:room.objects) if(obj.id==pose.actor) obj.idleFile=pose.clip;
                if(id==2599) sound::music(46);
                room.worldCell=id;
                view.staged.reset();
            }
            if(file==25632 && id>=2576 && id<=2584) {
                // Scripttm 5005..5263. Retain the previous pose across page breaks.
                constexpr unsigned actor[]={2,3,4,3,4,10,11,11,10};
                constexpr unsigned clip[]={20846,20920,20984,20917,21000,21491,21574,21578,21491};
                for(auto& obj:room.objects) {
                    if(obj.id==actor[id-2576]) obj.idleFile=clip[id-2576];
                    if(id==2582 && obj.id==4) obj.yaw=-DirectX::XM_PIDIV2;
                    if((id==2578 && obj.id==4) || (id==2582 && obj.id==11)) {
                        for(auto& target:room.objects) if(target.id==(id==2578?3:10))
                            obj.yaw=std::atan2(target.pos.x-obj.pos.x,target.pos.z-obj.pos.z);
                    }
                }
                room.worldCell=id;
                view.staged.reset();
            }
            if(id>=1017 && id<=1073) {
                // Scripttm member 1 releases the four companions before the private exchange.
                if(id==1048) room.objects.resize(oldCount-4);
                if(id==1043) sound::music(70);
                if(id==1044) sound::music(0);
                struct Pose { unsigned line,actor,file; };
                constexpr Pose poses[]={
                    {1017,12,21659},{1022,12,21667},{1023,3,20932},{1025,5,21086},
                    {1026,12,21672},{1028,5,21071},{1030,5,21088},{1031,4,21016},
                    {1032,12,21676},{1033,12,21667},{1040,12,21674},{1045,12,21659},
                    {1049,12,21676},{1051,12,21662},{1055,12,21659},{1056,3,20903},
                    {1058,3,20910},{1058,4,20984},{1059,3,20902},{1063,5,21100},
                    {1064,4,20990},{1066,3,20914},{1066,4,20995},{1068,4,20987},{1071,5,21095}};
                for(auto [line,actor,clip]:poses) if(line==unsigned(id))
                    for(auto& obj:room.objects) if(obj.id==actor) obj.idleFile=clip;
                room.worldCell=id;
                view.staged.reset();
            }
            if(id>=945 && id<=1000) {
                for(auto& obj:room.objects) {
                    if((id==948 || id==972) && (obj.id==8 || obj.id==26)) {
                        for(auto m:room.markers) if(m.id==unsigned(id==948?4755:4759)) {
                            obj.pos=m.pos; obj.yaw=m.yaw;
                        }
                    }
                    if(obj.id==8) obj.idleFile=id==947?21307:id<950 || id==955?21345:21323;
                    if(obj.id==24) obj.idleFile=id<958?22571:id<968?22583:22600;
                    if(obj.id==26 && id==972) obj.idleFile=22751;
                    if(obj.id==9 && id==989) obj.idleFile=21407;
                }
                if(id==966 || id==998 || id==999) sound::music(70);
                if(id==968 || id==1000) sound::music(0);
                if(id==973) sound::music(55);
                room.worldCell=id;
                view.staged.reset();
            }
            if(id>=931 && id<=944) {
                if(id==940) room.objects.back().idleFile=21090;
                if(id==942) room.objects.back().idleFile=21078;
                room.worldCell=id;
                view.staged.reset();
            }
            if(id>=907 && id<=930) {
                for(auto& actor:room.objects) {
                    if(id==917 && actor.id==4) actor.idleFile=21004;
                    if(id==918 && actor.id==3) actor.idleFile=20910;
                    if(id==921 && actor.id==8) actor.idleFile=21323;
                    if(id==925 && actor.id==25) actor.idleFile=22667;
                }
                room.worldCell=id;
                view.staged.reset();
            }
            // GPU room uploads are keyed by area and worldCell, including the guest cast.
            if(sideTalk) {
                auto& aeon=room.objects.at(room.objects.size()-2);
                auto& tremmie=room.objects.back();
                auto face=[](Point a,Point b){return std::atan2(b.x-a.x,b.z-a.z);};
                player.facing=face(player.pos,id==703 || id==704 || id==705?tremmie.pos:aeon.pos);
                if(id>=701 && id<703) player.facing=face(player.pos,tremmie.pos);
                if(id>=703 && id<708) player.facing=face(player.pos,aeon.pos);
                if(id>=704) aeon.yaw=face(aeon.pos,player.pos);
                room.worldCell=id;
                view.staged.reset();
            }
            if(elder) {
                auto guest=std::find_if(room.objects.begin(),room.objects.end(),[](auto& o){return o.id==48;});
                if(guest==room.objects.end()) throw std::runtime_error("Missing Elder");
                guest->modelFile=19830;
                guest->idleFile=id<681?24419:id<683?24454:id<685?24447:id<687?24451:id<689?24447:
                    id<691?24449:id<693?24454:id<695?24449:id==695?24451:id<699?24447:24454;
                guest->yaw=std::atan2(player.pos.x-guest->pos.x,player.pos.z-guest->pos.z);
                player.facing=std::atan2(guest->pos.x-player.pos.x,guest->pos.z-player.pos.z);
            }
            if(desertEntry || olivia || elder) {
                room.worldCell=id;
                view.staged.reset();
            }
            if(desertEntry && id>=662) {
                auto& aeon=room.objects.at(oldCount);
                auto& tremmie=room.objects.at(oldCount+2);
                if(id==662) tremmie.yaw=std::atan2(aeon.pos.x-tremmie.pos.x,aeon.pos.z-tremmie.pos.z);
                if(id==663) aeon.yaw=std::atan2(tremmie.pos.x-aeon.pos.x,tremmie.pos.z-aeon.pos.z);
                if(id==664) tremmie.idleFile=21000;
                if(id==665) {
                    room.objects.pop_back();
                    room.objects.erase(room.objects.begin()+oldCount);
                }
                view.staged.reset();
            }
            if(office && id==358) {
                if(!playCard(358)) return;
                continue;
            }
            if(supplies) {
                if(id==536) sound::music(70);
                if(id==538) sound::music(0);
                if(id==525 || id==527 || id==530 || id==542) {
                    room.objects.front().idleFile=id==527?21407:id==530?21426:21429;
                }
                if(id==523 || id==524 || id==525 || id==527 || id==530 || id==531 || id==532 || id==540 || id==542) {
                    room.worldCell=id;
                    view.staged.reset();
                }
            }
            if(office && id==365) sound::music(55);
            if(office && (id==361 || id==362 || id==366 || id==372)) {
                room.worldCell=id;
                view.staged.reset();
            }
            if(file==25607 && id==1825) sound::music(54);
            if(file==25523 && id==855) sound::music(71);
            if(file==25523 && id==856) sound::music(63);
            if(file==25479 && id==737) sound::music(50);
            if(file==25479 && id==744) sound::music(49);
            if(file==25511) {
                if(id==609 || id==627 || id==633) sound::music(62);
                if(id==626) sound::music(71);
                if(id==631) sound::music(56);
            }
            if(file==25563 && id==574) sound::music(0);
            if(id==285) sound::music(72);
            if(id==286) sound::music(45);
            if(id==299) sound::music(57);
            if(id==321) sound::music(71);
            if(file==25583 && id>=426 && id<=444) {
                auto aeon=std::find_if(room.objects.begin(),room.objects.end(),[](auto& obj){return obj.id==2;});
                if(aeon==room.objects.end()) throw std::runtime_error("Missing Aeon");
                if(id==427) aeon->yaw=-3.14159265f;
                if(id==429 || id==433) aeon->idleFile=20846;
                if(id==431 || id==436) aeon->idleFile=20819;
                if(id==441) for(auto& mark:room.markers) if(mark.id==4760) {
                    aeon->pos=mark.pos; aeon->yaw=mark.yaw;
                }
                if(id==426 || id==427 || id==428 || id==429 || id==430 || id==431 ||
                   id==433 || id==435 || id==436 || id==441 || id==443) {
                    room.worldCell=id;
                    view.staged.reset();
                }
            }
            if(portEntry) {
                auto& fritz=room.objects[oldCount];
                auto& aeon=room.objects[oldCount+1];
                auto face=[](FieldObject& who,Point at) { who.yaw=std::atan2(at.x-who.pos.x,at.z-who.pos.z); };
                if(id==413 || id==419) face(fritz,player.pos);
                if(id==414) face(aeon,fritz.pos);
                if(id==415) { face(fritz,aeon.pos); fritz.idleFile=20922; }
                if(id==416) aeon.idleFile=20846;
                if(id==417) fritz.idleFile=20912;
                if(id==419) { face(aeon,player.pos); fritz.idleFile=20903; }
                if(id!=418) { room.worldCell=id; view.staged.reset(); }
            }
            if(file==25583 && id>=421 && id<=425) {
                constexpr unsigned poses[]={20453,20476,20461,20469,20453};
                for(auto& actor:room.objects) if(actor.id==97) actor.idleFile=poses[id-421];
                room.worldCell=id;
                view.staged.reset();
            }
            if(townEntry && (id==351 || id==352)) {
                if(id==351) room.objects[room.objects.size()-2].idleFile=20920;
                else {
                    room.objects.erase(room.objects.end()-2); // Fritz leaves before Aeon speaks.
                    room.objects.back().idleFile=20846;
                }
                room.worldCell=id;
                view.staged.reset();
            }
            if(!broadcastDirectory.empty()) {
                // Scriptti and the A13 script set these motions immediately before each message.
                constexpr int motions[][3]={{2491,17,7120},{2495,17,7111},{2497,17,7125},
                    {2500,50,9769},{2502,50,9766},{2503,50,9791},
                    {2522,11,6670},{2523,2,5926},{2524,3,5984},{2526,10,6604},
                    {2529,3,5999},{2530,11,6682},{2531,10,6593},{2532,4,6070},{2533,2,5912},
                    {2534,50,9786},{2535,50,9768},{2536,11,6690},{2537,50,9769},
                    {2539,50,9791},{2541,50,9766},{2543,50,9769},
                    {2544,50,9769},{2545,50,9791},{2547,50,9784},{2549,50,9766},
                    {2550,50,9786},{2552,50,9791}};
                if(id==2527) sound::music(17);
                if(id==2492 || id==2494 || id==2501 || id==2528 || id==2548) {
                    room.worldCell=id;
                    view.staged.reset();
                }
                for(auto [line,actor,motion]:motions) if(id==line) {
                    auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){return o.id==actor;});
                    if(it==room.objects.end()) throw std::runtime_error("Missing broadcast actor");
                    size_t p=0x88224+2*(motion-10670);
                    it->idleFile=broadcastDirectory.at(p)+256*broadcastDirectory.at(p+1);
                    room.worldCell=id;
                    view.staged.reset();
                }
            }
            if(file==25615 && room.area==17905 && id>=2427 && id<=2456) {
                // Scriptti 0x0d actor 50, motion files resolved via the BMAP directory.
                constexpr unsigned clips[][2]={{2428,24601},{2430,24596},{2434,24606},{2435,24621},
                    {2437,24599},{2440,24614},{2442,24621},{2444,24596},{2445,24599},{2446,24598},
                    {2449,24596},{2451,24614},{2453,24623},{2454,24598},{2456,24616}};
                for(auto& obj:room.objects) if(obj.id==50) {
                    for(auto& clip:clips) if(clip[0]==unsigned(id)) {
                        obj.idleFile=clip[1];
                        room.worldCell=id;
                        view.staged.reset();
                    }
                }
            }
            auto pages=DungeonEvents::townMessage(text.bytes,id,pilot,keyName);
            if(pages.empty()) throw std::runtime_error("Missing story dialogue");
            if(file==25615 && id==2546 && pages.size()!=2)
                throw std::runtime_error("Missing Hyaku Shiki receipt");
            for(auto& page:pages) {
                if(file==25508 && id>=2659 && id<=2678) {
                    // Scriptdi CPT_OpenCockpitGamen: model 35 stays on the right.
                    constexpr int speaker[]={35,2,35,2,2,1,35,1,35,1,35,35,2,35,2,35,35,1,35,35};
                    page.actor=speaker[id-2659];
                    page.seats={19,16};
                    page.stage.marker=35;
                    page.stage.motion=id<2667?8604:id<2669?8610:8622;
                    page.stage.pilotMotion=id<=2661?5959:id<=2663?5941:id==2666 || id==2667?5859:
                                           id<=2670 || id==2676?5876:id<=2672?5938:5959;
                    page.stage.face[0]=id<2662?4901:id==2662?4912:id==2663?4916:
                                       id<2671 || id==2676?4907:id<2673?4901:4900;
                    page.stage.face[1]=id<2665?4906:id<2670?4911:id<2672?4900:id<2677?4906:id==2677?4916:4901;
                    page.camera.speed=id>=2675?110:100;
                }
                if(file==25508 && id>=2684 && id<=2690) {
                    constexpr int speaker[]={3,1,3,3,1,3,1};
                    page.actor=speaker[id-2684];
                    if(id<2688) page.seats={10,19};
                    else page.seats={1,1};
                    page.stage.pilotMotion=id==2690?5876:5852;
                    page.stage.motion=id<2686?6032:id<2689?6047:6031;
                    page.stage.face[0]=id==2690?4907:4901;
                    page.stage.face[1]=id==2686?4903:id==2687?4902:id==2689?4909:4900;
                    page.camera.speed=100;
                }
                if(file==25508 && id>=2691 && id<=2694) {
                    page.actor=id==2692?1:id==2694?2:3;
                    page.seats={10,18};
                    page.stage.monitor=1;
                    page.stage.position=id==2694?6:0;
                    page.stage.pilotMotion=5852;
                    page.stage.motion=id==2694?5959:6048;
                    page.stage.face[0]=id==2691?4901:4900;
                    page.stage.face[1]=id==2691?4903:id==2693?4916:4900;
                }
                if(file==25508 && (id==2702 || id==2703)) {
                    page.actor=3;
                    page.seats={0,0};
                    page.stage.monitor=1;
                    page.stage.position=4;
                    page.stage.motion=id==2702?6024:6039;
                    page.stage.face[1]=4901;
                }
                if(file==25508 && id>=2695 && id<=2701) {
                    page.actor=id==2696 || id==2699 || id==2701?2:1;
                    page.seats={10,19};
                    page.stage.pilotMotion=5852;
                    page.stage.motion=5959;
                    page.stage.face[0]=id==2698 || id==2699?4914:4900;
                    page.stage.face[1]=id==2695?4900:id==2701?4906:4910;
                    page.camera.speed=100;
                }
                if(file==25508 && id>=2747 && id<=2752) {
                    // Scriptb20 3769..4079, single / reverse / split / single.
                    page.actor=(id==2748 || id==2750)?1:56;
                    page.seats={10,19};
                    page.stage.marker=56;
                    page.stage.pilotMotion=5852;
                    page.stage.motion=10324;
                    page.stage.face[0]=4910;
                    page.stage.face[1]=id==2752?4916:4906;
                    page.camera.speed=id==2752?120:110;
                }
                if(file==25515 && id>=2753 && id<=2758) {
                    page.seats={10,18};
                    page.stage.pilotMotion=id>=2757?5861:5852;
                    page.stage.face[0]=4910;
                }
                if(file==25483 && id>=1522 && id!=1544 && id!=1630) DungeonEvents::ravineCue(systemScript,page);
                if(file==25515 && id>=2719 && id<=2728) DungeonEvents::soseiCue(systemScript,page);
                if(file==25567) DungeonEvents::dn24Cue(systemScript,page);
                if((id>=1506 && id<=1519) || (id>=1349 && id<=1371) || (id>=1293 && id<=1306) || (id>=1191 && id<=1209) || (id>=1002 && id<=1016) || (id>=1074 && id<=1081)) DungeonEvents::ticketCue(worldScript,page);
                if(id>=832 && id<=905) DungeonEvents::siegeCue(systemScript,page);
                else if((id>=827 && id<=831) || (id>=780 && id<=793) || (id>=798 && id<=810) || (id>=710 && id<=724) || (id>=726 && id<=778 && id!=755)) DungeonEvents::miningCue(id<=724 || id>=827?worldScript:systemScript,page);
                else if(id>=634 && id<=660) DungeonEvents::departureCue(id<=638?systemScript:worldScript,page);
                else if(file==25511 && id>=599 && id<=633 && id!=626) DungeonEvents::tremmieCue(systemScript,page);
                if(file==25563) DungeonEvents::system02Cue(systemScript,page);
                if(id>=295 && id<=320) DungeonEvents::aeonCue(worldScript,page);
                if((id>=446 && id<=453) || (file==25487 && id>=454 && id<=515)) DungeonEvents::pirateCue(id<=453?worldScript:pirateScript,page);
                if(id>=395 && id<=405) DungeonEvents::marleyCue(worldScript,page);
                if(id>=406 && id<=412 && id!=409) {
                    page.actor=id<=407?3:1;
                    page.camera.angle=id<=407?9:id==408?18:21;
                    page.stage.motion=id==406?6024:id==407?6031:answer==0?5864:5852;
                }
                if((id>=2026 && id<=2028) || (id>=2122 && id<=2143 && id!=2126 && id!=2142)) {
                    constexpr int cast[]={2,1,2,1,0,4,1,1,4,2,4,4,4,4,1,4,2,4,4,4,0,4};
                    int actor=id<2122?(id==2026?4:id==2027?1:2):cast[id-2122];
                    page.actor=actor;
                    page.stage.motion=actor==4?6110:actor==2?5938:5852;
                    page.camera.angle=actor==2?17:9;
                }
                if(file==25619) {
                    if(id>=2029 && id<=2041) page.camera={1,4753,28,100,270};
                    if(id>=2042 && id<=2048) page.camera={1,4760,28,100,270};
                    if(id>=2049 && id<=2062) page.camera={1,4753,28,100,270};
                    if(id>=2063 && id<=2067) page.camera={1,4758,28,100,270};
                    if(id>=2112 && id<=2120) page.camera={1,4758,28,100,270};
                    if(id>=2069 && id<=2091) page.camera={1,4761,12,100,200};
                }
                if(id>=1869 && id<=2025 && !aftermath && id!=2004 && id!=2007)
                    DungeonEvents::allianceCue(systemScript,page);
                if(id>=1847 && id<=1868) {
                    // Scriptwa 9260, E1540101 559-884 and Scriptdf 224-335.
                    constexpr int speakers[]{9,8,9,25,25,9,25,25,1,25,1,25,1,25,25,8,25,1,2,9,5,9};
                    page.actor=speakers[id-1847];
                    page.stage.motion=page.actor==9?6540:page.actor==8?6454:page.actor==25?7830:
                                      page.actor==2?5942:page.actor==5?6196:id==1857?5868:id==1859?5867:5852;
                    page.camera.angle=page.actor==9?11:page.actor==8?13:page.actor==25?9:page.actor==2?17:9;
                }
                if(id>=1843 && id<=1845) {
                    page.actor=id==1843?8:id==1844?9:1;
                    page.stage.motion=id==1843?6454:id==1844?6540:5867;
                    page.camera.angle=id==1843?13:id==1844?11:9;
                }
                if(id>=1818 && id<=1841) {
                    if(id==1820 || id==1821 || id==1824) page.camera={1,4753,71,75,20};
                    else if(id==1822 || id==1823) page.camera={1,4756,64,80,10};
                    else if(id>=1833 && id<=1837) page.camera={1,4761,12,70,210};
                    else page.camera={1,4760,4,100,80};
                }
                if(id==1816 || id==1817) page.camera={1,4762,4,100,200};
                if(id>=1809 && id<=1815) {
                    bool hal=id!=1810 && id!=1813 && id!=1815;
                    page.actor=hal?9:1;
                    page.stage.motion=hal?6540:5852;
                    page.camera.angle=hal?11:9;
                }
                if(id==1808) { page.actor=9; page.camera.angle=13; page.stage.motion=6540; }
                if(id>=1792 && id<=1807 && id!=1797) {
                    // Scriptwa 6820-7666, seat actors and motion command 0x0d.
                    static constexpr int actors[]{9,1,9,9,1,0,9,2,4,4,4,5,4,2,9,1};
                    static constexpr int motion[]{6540,5867,6540,6540,5867,0,6540,5938,6122,6122,6118,6196,6116,5959,6540,5859};
                    page.actor=actors[id-1792];
                    page.stage.motion=motion[id-1792];
                    page.camera.angle=page.actor==9?11:page.actor==2?17:page.actor==4?15:9;
                }
                if(id>=323 && id<=333) {
                    // scriptwa and scriptdm cockpit speakers, presets and seat motions.
                    bool guard=id==325 || id==327 || id==329 || id==330 || id==332;
                    page.actor=id<=324?3:guard?59:1;
                    page.camera.angle=id<=324?0:guard?(id<330?18:22):(id<330?9:10);
                    page.stage.motion=id<=324?6024:guard?10582:id==326?5876:id==328?5856:5852;
                }
                if(id>=334 && id<=348) {
                    bool hal=id==334 || id==336 || id==338 || id==340 || id==342 || id==343 || id==345 || id==347;
                    page.actor=hal?9:1;
                    page.camera.angle=hal?(id==334?9:id<=338?16:10):(id==335?18:id==337?22:19);
                    page.stage.motion=hal?6540:id==335?5856:id==337?5864:5868;
                }
                if(aftermath) {
                    page.inBattle=true;
                    page.dialogueArena=aftermath;
                    page.player=aftermath->setup.player;
                }
                if(id==142 && view.inventory.items[932]) {
                    view.inventory.items[932]=0;
                    camp.refresh();
                }
                if(id==87 && !view.inventory.items[932]) {
                    view.inventory.items[932]=1;
                    camp.refresh();
                    sound::play(0x10b);
                }
                std::string name=std::string(lostCity(room.area) && id>=4751 && id<=4760?"city-":tunnel(room.area)?"tunnel-":room.area==18663 && id>=4753?"dn25-":room.area==18651 && id>=4753?"dn24-":"story")+std::to_string(id)+".bmp";
                if(natalie && id>=112) {
                    for(auto& mark:room.markers) if(mark.id==4754) player.pos=mark.pos;
                    player.facing=std::atan2(room.objects.back().pos.x-player.pos.x,room.objects.back().pos.z-player.pos.z);
                }
                if(file==25503 && (id==2469 || id==2470)) page.camera={1,4754,284,100,30};
                if(file==25503 && (id==2471 || id==2472)) page.camera={1,4755,260,100,20};
                if(file==25503 && id==2485) page.camera={1,4756,411,90,-200};
                if(file==25615 && id>=2491 && id<=2498) page.camera={1,4757,4,100,70};
                if(file==25615 && id>=2500 && id<=2503) page.camera={1,4773,316,100,160};
                if(file==25615 && id>=2521 && id<=2543) {
                    page.camera={1,4769,308,100,190};
                    if(id==2534 || id==2535) page.camera={1,4769,367,100,15};
                }
                if(file==25615 && id>=2427 && id<=2456) {
                    if(id==2427) page.camera={1,4753,316,100,270};
                    else if(id<=2430) page.camera={1,4754,4,100,110};
                    else page.camera={1,4753,28,100,270};
                }
                if(file==25615 && id>=2418 && id<=2420) page.camera={1,4759,252,100,220};
                if(file==25635 && id>=2361 && id<=2405) page.camera={1,4760,388,100,140};
                if(id>=1464 && id<=1472) page.camera={1,4762,20,100,-50};
                if(id>=1473 && id<=1483) {
                    int mark=id==1475 || id==1478 || id==1481?49:id>=1476 && id<=1480?4756:4759;
                    page.camera={1,mark,12,80,170};
                }
                if(id>=1484 && id<=1491) page.camera={1,4764,0,100,0};
                if(id>=1421 && id<=1463) {
                    int mark=id==1429 || id==1434 || id==1435?4763:id<1440?4761:id<1448?4762:4766;
                    page.camera={1,mark,0,100,0};
                }
                if(id>=1320 && id<=1342) page.camera={1,id<1324?4770:4771,id<1324?220:196,100,id<1324?150:160};
                if((id>=1307 && id<=1313) || (id>=1344 && id<=1348)) page.camera={1,4763,60,85,240};
                if(id>=1314 && id<=1318) page.camera={1,4757,196,100,150};
                if(id>=1673 && id<=1702) { if(id<1694) page.camera={1,4757,28,100,150}; else page.camera={1,4763,11,70,0}; }
                if(id>=1777 && id<=1790) page.camera={1,id<=1780?4758:4757,92,100,0};
                if(id>=1730 && id<=1735) page.camera={1,4755,44,100,120};
                if(id>=1736 && id<=1751) page.camera={1,4757,12,80,147};
                if(id>=1752 && id<=1775) page.camera={1,4758,4,100,70};
                if(id==1748 && &page==&pages.front()) sound::play(265);
                if(id>=1703 && id<=1727) {
                    page.camera={1,9,17,70,110};
                    if(id>=1716 && id<=1718) page.camera={1,9,73,80,30};
                    if(id>=1719 && id<=1720) page.camera={1,4755,6,80,20};
                }
                if(id>=1636 && id<=1662) {
                    if(id==1653) page.camera={1,4771,47,90,30};
                    else if(id==1651 || id==1652 || id==1654) page.camera={1,11,73,80,30};
                    else if(id>=1640 && id<=1645) page.camera={1,4764,42,90,340};
                    else page.camera={1,4764,58,70,330};
                }
                if(id>=1097 && id<=1185) page.camera={1,4753,0,0,0};
                if(id>=1082 && id<=1096) page.camera={1,id<=1087?4755:4770,0,0,0};
                if(file==25632 && id>=2586 && id<=2607) {
                    if(id<2590) page.camera={1,4774,12,90,20};
                    else if(id<2596 || id>=2601) page.camera={1,4779,48,70,110};
                    else page.camera={1,11,55,70,107};
                }
                if(file==25632 && id>=2576 && id<=2584) page.camera={1,4766,20,100,280};
                if(id>=1017 && id<=1073) page.camera={1,id>=1056?4762:id>=1048?4758:4769,57,85,120};
                if(id>=907 && id<=925) page.camera={1,id<=910 || id>=921?4784:id<=912?4786:4787,id<=910 || id>=921?468:460,100,100};
                if(id>=945 && id<=1000) {
                    int marker=id<=946?4755:id<=955?4756:id<=970?4761:id<=978?4760:id==979?4754:4756;
                    page.camera={1,marker,id>=993 && id<=994?1:29,100,0};
                }
                if(id>=931 && id<=944) page.camera={1,4756,id<940?12:29,70,50};
                if(id>=927 && id<=930) page.camera={1,4755,0,0,0};
                if(staged) page.camera={1,bedroom?4757:ox?4758:natalie?(id>=112?4758:id==107 || id==108?4757:4756):first==68?4755:4758,12,85,0};
                if(file==25583 && id>=426 && id<=444) {
                    int preset=id==426?205:id==427?225:id<=432?228:id<=434?201:id<=438?228:id==439?192:205;
                    page.camera={1,4759,preset,100,0};
                }
                if(sideTalk) page.camera={1,4755,0,0,0};
                if(elder) page.camera=id>=684 && id<=691?CameraCue{1,48,50,70,70}:CameraCue{1,4755,36,90,200};
                if(olivia) page.camera=id>=670 && id<=676?CameraCue{1,4758,84,90,-40}:CameraCue{1,4756,92,100,400};
                if(desertEntry) page.camera={1,4757,92,70,70};
                if(portEntry) page.camera={1,4760,36,100,110};
                if(townEntry) page.camera.marker=4765;
                if(office) {
                    page.camera.marker=4756;
                    page.camera.angle=supplies?(id<=528?21:id==529?6:id<=534?53:id==535?9:29):id<=355 || id==357 || id==361 || id==366?21:id==356 || id==368 || id==371?6:
                        id<=360 || id==363 || id==364 || id==365 || id==374?1:id==362?7:id==367 || id==369?73:id<=373?53:29;
                }
                if(bedroom) {
                    // scripttm member 1, camera commands 1603 through 2209.
                    page.camera.marker=id<208?4757:id<212?4758:id<=214?4756:id<222?4757:id==222?4759:4758;
                    page.camera.offset=id==213?1:3;
                }
                if(shots && id==1327 && &page!=&pages.front())
                    view.capture=&page==&pages.back()?"letter-end.bmp":"letter-middle.bmp";
                if(shots && &page==&pages.front() && (id==58 || id==59 || id==60 || id==68 || id==69 || id==87 || id==94 || id==101 || id==104 || id==107 || id==112 || id==119 || id==129 || id==142 || id==155 || id==176 || id==182 || id==194 || id==201 || id==204 || id==208 || id==212 || id==213 || id==217 || id==219 || id==222 || id==227 || id==229 || id==238 || id==228 || id==240 || id==244 || id==245 || id==249 || id==256 || id==259 || id==262 || id==273 || id==279 || id==280 || id==281 || id==285 || id==294 || id==295 || id==299 || id==300 || id==301 || id==307 || id==318 || id==321 || id==322 || id==324 || id==325 || id==326 || id==330 || id==333 || id==334 || id==335 || id==336 || id==337 || id==339 || id==340 || id==349 || id==351 || id==352 || id==353 || id==356 || id==359 || id==367 || id==374 || id==376 || id==395 || id==398 || id==402 || id==404 || id==405 || id==407 || id==408 || id==409 || id==410 || id==411 || id==413 || id==415 || id==419 || id==421 || id==424 || id==425 || id==426 || id==427 || id==428 || id==433 || id==439 || id==440 || id==444 || id==445 || id==446 || id==448 || id==453 || id==454 || id==455 || id==456 || id==463 || id==465 || id==468 || id==478 || id==479 || id==485 || id==486 || id==496 || id==501 || id==515 || id==518 || id==523 || id==530 || id==535 || id==536 || id==537 || id==544 || id==545 || id==552 || id==553 || id==556 || id==557 || id==561 || id==573 || id==576 || id==587 || id==596 || id==4751 || id==4752 || id==4753 || id==4756 || id==598 || id==599 || id==602 || id==603 || id==607 || id==609 || id==626 || id==631 || id==633 || id==4749 || id==634 || id==635 || id==638 || id==639 || id==640 || id==647 || id==651 || id==656 || id==657 || id==660 || id==661 || id==664 || id==665 || id==666 || id==670 || id==673 || id==678 || id==679 || id==685 || id==697 || id==699 || id==700 || id==704 || id==709 || id==710 || id==715 || id==720 || id==724 || id==725 || id==726 || id==729 || id==731 || id==733 || id==734 || id==736 || id==737 || id==738 || id==739 || id==744 || id==749 || id==755 || id==756 || id==759 || id==765 || id==772 || id==778 || id==779 || id==780 || id==783 || id==784 || id==787 || id==793 || id==794 || id==798 || id==799 || id==804 || id==805 || id==806 || id==809 || id==810 || (id>=827 && id<=834) || id==841 || id==842 || id==853 || id==855 || id==856 || id==857 || id==858 || id==861 || id==862 || id==870 || id==875 || id==876 || id==877 || id==879 || id==883 || id==888 || id==890 || id==891 || id==895 || (id>=896 && id<=1000) || id==1001 || (id>=1002 && id<=1096))) view.capture=name.c_str();
                if(shots && &page==&pages.front() && (id==1098 || id==1101 || id==1104 || id==1108 || id==1109 || id==1146 || id==1148 || id==1155 || id==1165 || id==1178 || id==1181 || id==1185 || id==1191 || id==1192 || id==1193 || id==1195 || id==1209 || (id>=1217 && id<=1371) || (id>=1421 && id<=1868) || id==4750 || id==3952))
                    view.capture=name.c_str();
                if(!page.choices.empty() && smoke) {
                    if(page.choices.size()!=2) throw std::runtime_error("Ox choices");
                    if(requestedChoice) page.moveChoice(1);
                    if(shots) view.capture=id==2423?(requestedChoice?"lyra-leave.bmp":"lyra-accept.bmp"):id==1830?(requestedChoice?"falldust-repeat.bmp":"falldust-accept.bmp"):id==3953?(requestedChoice?"inn-decline.bmp":"inn-accept.bmp"):
                        id==1762?(requestedChoice?"briefing-more.bmp":"briefing-skip.bmp"):id==1636?(requestedChoice?"gaw-pirates.bmp":"gaw-eisengrad.bmp"):id==1494?(requestedChoice?"child-friend.bmp":"child-fight.bmp"):id==1343?(requestedChoice?"flight-wait.bmp":"flight-go.bmp"):id==1179?(requestedChoice?"vargas-decline.bmp":"vargas-join.bmp"):id==1097?(requestedChoice?"prison-second.bmp":"prison-first.bmp"):id==1082?(requestedChoice?"market-leave.bmp":"market-ticket.bmp"):id==997?(requestedChoice?"palace-gyan.bmp":"palace-gelgoog.bmp"):id==851?(requestedChoice?"rezner-refuse.bmp":"rezner-accept.bmp"):id==852?"rezner-reconsider.bmp":id==630?(requestedChoice?"tremmie-objection.bmp":"tremmie-accept.bmp"):id==406?(requestedChoice?"marley-radio.bmp":"marley-charge.bmp"):
                        id==420?(requestedChoice?"constable-no.bmp":"constable-yes.bmp"):id==323?(requestedChoice?"eisengrad-no.bmp":"eisengrad-yes.bmp"):id==268?"hal-choice.bmp":requestedChoice?"ox-refuse.bmp":"ox-accept.bmp";
                }
                if(file==25619 && id==2072) sound::music(56);
                if(shots && id==2029) view.capture="village-graves.bmp";
                if(shots && id==2049) view.capture="village-hall.bmp";
                if(shots && id==2069) view.capture="village-helmsworth.bmp";
                if(shots && id==2094) view.capture="village-aeon.bmp";
                if(shots && id==2116) view.capture="village-key.bmp";
                if(id==2154 && file==25499) sound::music(48);
                if(shots && id==2144) view.capture="tunnel-entry.bmp";
                if(shots && id==2156) view.capture="tunnel-contact.bmp";
                if(id==2198) sound::music(65);
                if(id==2206) sound::music(46);
                if(id==2220) sound::music(55);
                if(id==2235 || id==2265) sound::music(0);
                if(id==2246) sound::music(66);
                if(id==2281) sound::music(48);
                if(id==2294 || id==2310) sound::music(53);
                if(id==2322) sound::music(17);
                if(id==2336) sound::music(62);
                if(shots && id==2284) view.capture="escape-akter.bmp";
                if(shots && id==2302) view.capture="escape-radio.bmp";
                if(shots && id==2307) view.capture="escape-surface.bmp";
                if(id==2386) sound::music(46);
                if(id==2404) sound::music(71);
                if(shots && id==2406) view.capture="diggins-call.bmp";
                if(shots && id==2414) view.capture="diggins-gate.bmp";
                if(shots && id==2457) view.capture="city-radio.bmp";
                if(shots && id==2544) view.capture="hyaku-astona.bmp";
                if(shots && id==2546) view.capture=&page==&pages.front()?"hyaku-receipt.bmp":"hyaku-guide.bmp";
                if(shots && id==2552) view.capture="hyaku-wait.bmp";
                if(shots && id==2609) view.capture="arrival-decision.bmp";
                if(shots && id==2871) view.capture="arrival-astona-open.bmp";
                if(shots && id==2879) view.capture="arrival-astona-vargas.bmp";
                if(shots && id==2888) view.capture="arrival-astona-drive.bmp";
                if(shots && id==2893) view.capture="arrival-intercept.bmp";
                if(shots && id==2895) view.capture="arrival-shining.bmp";
                if(shots && id==2903) view.capture="arrival-salute.bmp";
                if(shots && id==2839) view.capture="arrival-akter.bmp";
                if(shots && id==2643) view.capture="arrival-verde.bmp";
                if(shots && id==2684) view.capture="arrival-verde-duel.bmp";
                if(shots && id==2691) view.capture="arrival-verde-monitor.bmp";
                if(shots && id==2695) view.capture="arrival-verde-aeon.bmp";
                if(shots && id==2702) view.capture="arrival-verde-clear.bmp";
                if(shots && id==2665) view.capture="arrival-verde-split.bmp";
                if(shots && id==2765) view.capture="arrival-ambush.bmp";
                if(shots && id==2621) view.capture="arrival-instructions.bmp";
                if(shots && id==2558) view.capture="arrival-aboard.bmp";
                if(shots && id==2560) view.capture="arrival-barrier.bmp";
                if(shots && id==2568) view.capture="arrival-crew.bmp";
                if(shots && id==2586) view.capture="arrival-brief.bmp";
                if(shots && id==2590) view.capture="arrival-reverse.bmp";
                if(shots && id==2596) view.capture="arrival-forts.bmp";
                if(shots && id==2576) view.capture="arrival-yard.bmp";
                if(shots && id==2553) view.capture="arrival-call.bmp";
                if(shots && id==2555) view.capture="arrival-landed.bmp";
                if(shots && id==2491) view.capture="emergency-lyra.bmp";
                if(shots && id==2501) view.capture="emergency-monitor.bmp";
                if(shots && id==2521) view.capture="emergency-group.bmp";
                if(shots && id==2534) view.capture="emergency-prof.bmp";
                if(shots && id==2490) view.capture="city-data.bmp";
                if(shots && id==2468) view.capture="city-bridge.bmp";
                if(shots && id==2469) view.capture="city-altron.bmp";
                if(shots && id==2471) view.capture="city-boy.bmp";
                if(shots && id==2474) view.capture="city-split.bmp";
                if(shots && id==2485) view.capture="city-wide.bmp";
                if(shots && id==2427) view.capture="lab-door.bmp";
                if(shots && id==2428) view.capture="lab-professor.bmp";
                if(shots && id==2438) view.capture="lab-key.bmp";
                if(shots && id==2456) view.capture="lab-end.bmp";
                if(shots && id==2418) view.capture="diggins-entry.bmp";
                if(shots && id==2361) view.capture="gaw-reunion.bmp";
                if(shots && id==2404) view.capture="gaw-vargas.bmp";
                if(shots && id==2327) view.capture="fritz-return.bmp";
                if(shots && id==2729 && &page==&pages.front()) view.capture="arrival-raven-intro.bmp";
                if(shots && id==2749) view.capture="arrival-raven-farewell.bmp";
                if(shots && id==2755) view.capture="arrival-raven-return.bmp";
                if(shots && id==2761) view.capture="arrival-raven-promise.bmp";
                if(shots && id==2736 && &page==&pages.front()) view.capture="arrival-raven-fritz.bmp";
                if(shots && id==2719) view.capture="arrival-sosei-warning.bmp";
                if(shots && id==2721) view.capture="arrival-sosei-tristan.bmp";
                if(shots && id==2724) view.capture="arrival-sosei-plea.bmp";
                if(shots && id==2728) view.capture="arrival-sosei-change.bmp";
                if(shots && id==2714) view.capture="arrival-courtyard-vargas.bmp";
                if(shots && id==2716) view.capture="arrival-courtyard-aeon.bmp";
                if(shots && id==2332) view.capture="akter-retreat.bmp";
                if(shots && id==2353) view.capture="akter-followup.bmp";
                if(shots && id==2267) view.capture="system04-entry.bmp";
                if(shots && id==2271) view.capture="system04-built.bmp";
                if(shots && id==2207) view.capture="unicorn-entry.bmp";
                if(shots && id==2255) view.capture="unicorn-briefing.bmp";
                if(shots && id==2193) view.capture="america-arrival.bmp";
                if(shots && id==2188) view.capture="tunnel-recruit.bmp";
                if(shots && id==2132) view.capture="village-snow.bmp";
                if(shots && id==2142) view.capture="village-return.bmp";
                bool advance=false;
                do {
                    view.render(r,room,player,pilot,frame,nullptr,&page);
                    if(smoke) break;
                    SDL_Event e;
                    while(prefs::poll(&e)) {
                        if(e.type==SDL_EVENT_QUIT) { quit=true; return; }
                        if(e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat && !page.choices.empty()) {
                            auto k=e.key.key;
                            if(k==SDLK_UP || k==SDLK_W || k==SDLK_DOWN || k==SDLK_S) {
                                page.moveChoice(k==SDLK_UP || k==SDLK_W?-1:1);
                                sound::play(0x105);
                            }
                        }
                        if(e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                           (e.key.key==SDLK_RETURN || e.key.key==SDLK_SPACE || e.key.key==SDLK_X)) advance=!view.finishText(page);
                    }
                    if(!advance) SDL_Delay(16);
                } while(!advance);
                if(file==25615 && id==2546 && &page==&pages.front()) {
                    int slotNo=camp.storeHyaku(broadcastDirectory);
                    script.hyakuAward(load_asset(archive,mods,17170).bytes,slotNo);
                    std::cout<<"Hyaku stored "<<script.story.stage<<" "<<slotNo<<std::endl;
                }
                if(!page.choices.empty()) answer=int(page.selection);
                sound::play(0x13c);
            }
        }
        if(desertEntry || olivia) {
            room.worldCell=cell;
            room.objects.resize(oldCount);
            view.staged.reset();
        }
        if(staged) {
            player.pos=oldPos; player.facing=oldFacing;
            if(office) {
                room.objects.front().idleFile=21395;
                sound::music(0);
            }
            room.objects.resize(oldCount);
            room.worldCell=cell;
            view.staged.reset();
        }
        std::cout<<"Story dialogue "<<first<<" "<<last<<std::endl;
    };
    unsigned fixedContact=0,defenderId=0;
    BattleMenu roaming;
    BattleSetup initialTeam;
    std::array<unsigned,5> battleRoster{};
    bool switching=false;
    uint32_t encounterSeed{};
    bool fortressHalf=false;
    auto restartBattle=[&] {
        if(fortressHalf && fixedContact==912) script.setStage(259);
        if(fortressHalf && fixedContact==910) script.reznerPhase(238);
        fortressHalf=false;
        roaming={};
        roaming.setup=initialTeam;
        roaming.actor=initialTeam.nextActor(0);
        roaming.canSwitch=camp.joined() && !script.story.fritzAway();
        roaming.resetWheel();
        roaming.seed=encounterSeed;
        roaming.previewEnemies();
        roaming.target=4;
        roaming.cycle(1);
    };
    bool guardianBattle=false,verdeBoss=false;
    Bytes battleMap,battleLogic;
    int fieldSong=0,battleSong=0,resultSong=0;
    auto startBattle=[&](const WorldEncounters& roll,unsigned attr,bool directArena=false) {
        constexpr unsigned terrain[]{0,1,2,3,4,5,6,7,1,2,5,6};
        std::array<unsigned,5> roster;
        std::copy(roll.members.begin(),roll.members.end(),roster.begin());
        battleRoster=roster;
        if(battleLogic.empty()) battleLogic=load_asset(archive,mods,4).bytes;
        initialTeam=firstBattle(script.gameData(),battleLogic,roster,script.durability,directArena?attr:attr==41?41:attr>=12?attr-4:terrain[attr],&script.story,&camp.exclusions);
        initialTeam.modelFlags=modelFlags;
        if(battleMap.empty()) battleMap=load_asset(archive,mods,2).bytes;
        // D_00595E60 pairs the switch effect with its sound_dll stream.
        size_t switchRow=0x595e60-0x516a80+4*initialTeam.switchIndex;
        fieldSong=sound::currentMusic();
        battleSong=battleMap.at(switchRow+2)|(battleMap.at(switchRow+3)<<8);
        resultSong=0;
        unsigned type=battleMap.at(switchRow)|(battleMap.at(switchRow+1)<<8);
        BattleSwitch transition;
        transition.prepare(archive,type,roll.seed);
        view.reveal=std::make_unique<BattleSwitch>();
        view.reveal->prepare(archive,5,transition.seed);
        view.fastSwitch=smoke || tool.mode;
        sound::hover(false);
        sound::play(0x105);
        if(!tool.mode) transition.play(r,view.frame.get(),smoke);
        sound::music(battleSong);
        initialTeam.player.hp=std::min(int(script.story.hp),initialTeam.playerMax);
        initialTeam.balance=script.story.credits;
        initialTeam.stock={view.inventory.items[852],view.inventory.items[858]};
        encounterSeed=roll.seed;
        restartBattle();
        Page page{};
        page.inBattle=true; page.menu=&roaming; page.messageId=-2;
        page.player=initialTeam.player;
        script.pages.push_back(std::move(page));
        view.arena.reset();
        notice=nullptr;
    };
    auto startVerdeReturn=[&] {
        storyTalk(25508,2684,2690);
        if(quit) return;
        WorldEncounters fixed;
        fixed.members=script.verdeReturnTeam(load_asset(archive,mods,17143).bytes,
                                              load_asset(archive,mods,18176).bytes);
        fixedContact=908;
        startBattle(fixed,player.defenderTerrain());
    };
    auto startVerdeBoss=[&] {
        if(smoke) {
            // Exercise the same fully cleared courtyard that the previous E/F saves can contain.
            std::string status;
            auto cleared=checkpoint();
            if(!slot.write(cleared) || slot.read(status)!=cleared) throw std::runtime_error("Courtyard reload");
            script.restoreStory(slot.read(status)->story);
        }
        WorldEncounters fixed;
        unsigned arena{};
        fixed.members=script.recruitHal(load_asset(archive,mods,17143).bytes,
                                         load_asset(archive,mods,18176).bytes,arena);
        verdeBoss=true;
        startBattle(fixed,arena,true);
        script.verdeIntro(roaming,pilot);
    };
    // The movement limit is a radial check, not a HIT face. Reject the complete
    // movement before dispatching event 4743, as in func_00526A58 and func_005272D0.
    // FMAP func_00522720, states 1..3. Keep the 30 Hz movement tick
    // independent of the presentation rate, including the one-unit ascent.
    enum class Flight { Ground, Climb, Cruise, Descend };
    Flight flight=Flight::Ground;
    float flightTicks=0;
    Point touchdown{};
    auto shipHeight=[&](const std::vector<Face>& surfaces,Point pos) {
        float p[]={pos.x,pos.y,pos.z};
        std::optional<float> best;
        for(auto& surface:surfaces) {
            auto face=Player::convert(surface);
            if(!player.controls.func_00521B88(p,&face)) continue;
            float y=player.controls.func_00521B50(p,&face);
            if(!best || y>*best) best=y;
        }
        return best;
    };
    auto airCell=[&](Point p) {
        int cell=cellAt(p.x,p.z);
        if(room.gawFlight && room.worldCell==cell) return;
        auto next=field::load_overworld(archive,mods,cell,3546,nullptr,nullptr,nullptr,true);
        placeDigginsGaw(next,archive,mods,true);
        room=std::move(next);
    };
    auto boardShip=[&] {
        script.verifyFreeFlight(worldScript);
        auto p=room.gawPosition;
        airCell(p);
        player.pos=p;
        player.motion=0; player.facing=0; player.distanceMoved=0;
        active=0; encounters={}; notice=nullptr;
        sound::hover(false);
        flightTicks=0;
        flight=Flight::Climb;
    };
    auto flyTick=[&](uint16_t buttons) {
        auto& p=player.pos;
        auto turn=[&](float target,float rate) {
            float delta=std::remainder(target-player.facing,DirectX::XM_2PI);
            player.facing=std::remainder(player.facing+std::clamp(delta,-rate,rate),DirectX::XM_2PI);
        };
        if(flight==Flight::Cruise) {
            player.controls.D_003C98A8=buttons;
            float v[4]{};
            constexpr float speed=2.9622855f;
            float length=player.controls.FMAP_getHoukouKeyVector(0,v,1.4811428f,speed,speed);
            if(length<=0) return;
            float angle=player.yaw-DirectX::XM_PI;
            float dx=v[0]*std::cos(angle)-v[2]*std::sin(angle);
            float dz=v[0]*std::sin(angle)+v[2]*std::cos(angle);
            auto wrap=[](float x,float span) { return x<0?x+span:x>=span?x-span:x; };
            // Preserve the truncated displacement seen in FMAP_glb_player.
            // Nearest rounding adds one extra ULP per eastward tick past 2048.
            auto advance=[](float from,float delta) {
                double sum=double(from)+delta;
                float result=float(sum);
                if((delta>0 && result>sum) || (delta<0 && result<sum))
                    result=std::nextafter(result,from);
                return result;
            };
            Point to{wrap(advance(p.x,dx),8400),p.y,wrap(advance(p.z,dz),4800)};
            airCell(to);
            if(auto height=shipHeight(room.airspace,to)) {
                p={to.x,*height,to.z};
                turn(std::atan2(dx,dz),length/speed*DirectX::XM_PIDIV4);
            } else airCell(p);
            return;
        }
        bool descending=flight==Flight::Descend;
        auto altitude=descending?std::optional<float>(touchdown.y):shipHeight(room.airspace,p);
        if(!altitude) throw std::runtime_error("Missing flight surface");
        if(descending) turn(0,.083f);
        p.y+=std::clamp(*altitude-p.y,-1.f,1.f);
        if(std::abs(p.y-*altitude)>.0001f) return;
        p.y=*altitude;
        if(!descending) { flight=Flight::Cruise; return; }
        // FMAP_IventSetOriru places model 1100 nineteen units south.
        Point exit{p.x,p.y,p.z+19.f};
        if(exit.z>=4800) exit.z-=4800;
        script.story.gawBerth={p.x,p.y,p.z};
        auto next=load_overworld(archive,mods,cellAt(exit.x,exit.z),3546);
        next.start=exit;
        Player walker(next);
        walker.facing=0;
        walker.yaw=player.yaw;
        room=std::move(next);
        player=std::move(walker);
        flight=Flight::Ground;
        active=player.trigger(room);
    };
    auto moveField=[&](uint16_t buttons,float dt) {
        if(flight!=Flight::Ground) {
            flightTicks+=dt*30;
            while(flightTicks>=1 && flight!=Flight::Ground) {
                flightTicks-=1;
                flyTick(buttons);
            }
            return false;
        }
        auto before=player.pos;
        auto terrain=player.terrain;
        player.move(buttons,dt);
        if(room.area!=4 || script.story.stage!=29) return false;
        float dx=player.pos.x-room.angeliaCenter.x,dz=player.pos.z-room.angeliaCenter.z;
        if(dx*dx+dz*dz<=angeliaRadius*angeliaRadius) return false;
        player.pos=before;
        player.terrain=terrain;
        player.distanceMoved=0;
        player.motion=0;
        sound::hover(false);
        storyTalk(25639,295,303);
        if(!quit) storyTalk(25639,305,320); // No command references placeholder 304.
        if(!quit) {
            script.recruitAeon(worldScript);
            camp.refresh();
            storyTalk(25639,321,322);
            sound::music(1);
        }
        return true;
    };
    auto halRescue=[&] {
        sound::hover(false);
        // Enter/Escape skips the current segment. Only a window close cancels the transfer.
        playScene(25);
        if(quit) return;
        storyTalk(25523,896,901);
        if(quit) return;
        playScene(26);
        if(quit) return;
        storyTalk(25523,902,905);
        if(quit) return;
        playScene(27);
        if(quit) return;
        playCard(906);
        if(quit) return;
        auto mark=[&](unsigned id) {
            for(auto m:room.markers) if(m.id==id) return m;
            throw std::runtime_error("Missing rescue marker "+std::to_string(id));
        };
        auto guest=[&](unsigned actor,unsigned marker,unsigned idle) {
            auto m=mark(marker);
            FieldObject obj{};
            obj.id=actor; obj.pos=m.pos; obj.yaw=m.yaw;
            obj.modelFile=actor==25?19809:19785+actor;
            obj.idleFile=idle;
            room.objects.push_back(obj);
        };
        sound::music(66);
        room=farewell_room(archive,mods);
        player.pos=mark(4776).pos;
        player.facing=mark(4776).yaw;
        player.motion=0;
        guest(2,4777,20802);
        guest(3,4778,20886);
        guest(4,4779,20970);
        guest(5,4780,21054);
        guest(25,4781,22650);
        guest(8,4782,21307);
        guest(9,4783,21390);
        storyTalk(25507,907,925);
        if(quit) return;
        script.departRezner(load_asset(archive,mods,17195).bytes);
        camp.refresh();
        sound::music(0);
        playCard(926);
        if(quit) return;
        sound::music(69);
        room=load_room(archive,mods,{17613,0},true);
        room.start=mark(4753).pos;
        room.yaw=mark(4753).yaw;
        player=Player(room);
        view.rig.fixed=true;
        view.rig.arm=player.distance;
        guest(3,4754,20898);
        storyTalk(25588,927,930);
        if(quit) return;
        room.objects.pop_back();
        room.worldCell=-1;
        view.staged.reset();
        script.wakeEisengrad(load_asset(archive,mods,17164).bytes);
        active=player.trigger(room);
        std::cout<<"Hal rescue "<<script.story.stage<<" "<<room.area<<" "<<script.story.thirdId()<<" "<<script.story.siegeWins<<std::endl;
    };
    auto palaceEvent=[&] {
        const auto stage=script.story.stage;
        auto original=room.objects;
        auto mark=[&](unsigned id) {
            for(auto m:room.markers) if(m.id==id) return m;
            throw std::runtime_error("Missing palace marker "+std::to_string(id));
        };
        auto place=[&](unsigned id,unsigned marker,unsigned model,unsigned idle) {
            auto m=mark(marker);
            FieldObject obj{};
            obj.id=id; obj.pos=m.pos; obj.yaw=m.yaw; obj.modelFile=model; obj.idleFile=idle;
            room.objects.push_back(obj);
        };
        auto hero=[&](unsigned id) {
            auto m=mark(id);
            player.pos=m.pos; player.facing=m.yaw; player.motion=0;
        };
        room.objects.clear();
        if(stage==138) {
            hero(4754);
            place(5,4755,19790,21054);
            place(19,4756,19803,22146);
            storyTalk(25589,1673,1684);
            if(quit) return;
            room.objects.pop_back();
            hero(4761);
            storyTalk(25589,1685,1687);
            if(quit) return;
            sound::music(60);
            storyTalk(25589,1688,1702);
            sound::music(0);
        } else if(stage==139) {
            hero(4755);
            place(9,9,19794,21399);
            storyTalk(25589,1703,1727);
        } else if(stage==87) {
            hero(4754);
            place(120,4756,19902,20437);
            place(224,4757,20006,20437);
            storyTalk(25588,945,946);
        } else if(stage==88) {
            hero(4753);
            place(8,4754,19793,21307);
            storyTalk(25591,947,955);
        } else if(stage==89) {
            hero(4756);
            place(24,4753,19808,22571);
            place(25,4754,19809,22651);
            place(28,4757,19811,20562);
            place(29,4758,19812,20437);
            place(32,4759,19815,20562);
            place(33,4760,19816,20562);
            storyTalk(25591,956,970);
        } else if(stage==90) {
            hero(4757);
            place(26,4758,19810,22734);
            storyTalk(25591,971,978);
            sound::music(0);
        } else if(stage==91) {
            hero(4753);
            room.objects=original;
            storyTalk(25588,979,979);
        } else if(stage==92) {
            hero(4755);
            place(9,4753,19794,21399);
            answer=-1;
            storyTalk(25588,980,997);
            if(!quit) storyTalk(25588,answer?999:998,answer?999:998);
            if(!quit) storyTalk(25588,1000,1000);
        }
        room.objects=std::move(original);
        room.worldCell=-1;
        room.contact={};
        view.staged.reset();
        if(quit) return;
        script.palaceStage(load_asset(archive,mods,17164).bytes,view.inventory,answer);
        camp.refresh();
        active=player.trigger(room);
        if(stage>=138) {
            std::cout<<"Eisengrad report "<<script.story.stage<<" "<<room.area<<" "<<script.story.credits<<std::endl;
            return;
        }
        std::cout<<"Palace stage "<<script.story.stage<<" "<<room.area<<" "<<script.story.credits<<" "
                 <<int(view.inventory.items[891])<<" "<<int(view.inventory.items[904])<<" "<<int(view.inventory.items[906])<<std::endl;
    };
    auto blackTicket=[&] {
        const bool yard=room.area==5;
        auto original=room.objects;
        auto before=player;
        auto mark=[&](unsigned id) {
            for(auto m:room.markers) if(m.id==id) return m;
            throw std::runtime_error("Missing ticket marker "+std::to_string(id));
        };
        auto hero=mark(yard?4757:4765);
        player.pos=hero.pos;
        player.facing=hero.yaw;
        player.motion=0;
        if(yard) {
            sound::music(44);
            room.objects.clear();
        }
        constexpr unsigned workshop[]={4757,4771,4767,4766};
        for(unsigned i=2;i<=5;++i) {
            auto m=mark(yard?i:workshop[i-2]);
            FieldObject obj{};
            obj.id=i; obj.pos=m.pos; obj.yaw=m.yaw;
            obj.modelFile=19785+i; obj.idleFile=20802+84*(i-2);
            room.objects.push_back(obj);
        }
        if(yard) storyTalk(25631,1056,1073);
        else storyTalk(25631,1017,1055);
        room.objects=std::move(original);
        room.worldCell=-1;
        view.staged.reset();
        player=std::move(before);
        if(quit) return;
        script.ticketStage(load_asset(archive,mods,17174).bytes,view.inventory);
        camp.refresh();
        if(yard) enterWorld(3546);
        else active=player.trigger(room);
        std::cout<<"Black ticket "<<script.story.stage<<" "<<room.area<<" "<<int(view.inventory.items[935])<<std::endl;
    };
    auto marketAdmission=[&] {
        auto marker=[&](unsigned id) {
            for(auto m:room.markers) if(m.id==id) return m;
            throw std::runtime_error("Missing Black Market marker");
        };
        auto hero=[&](unsigned id) {
            auto m=marker(id);
            player.pos=m.pos; player.facing=m.yaw; player.motion=0;
        };
        auto guest=[&](unsigned actor,unsigned id,unsigned model,unsigned motion) {
            auto m=marker(id);
            FieldObject obj{};
            obj.id=actor; obj.pos=m.pos; obj.yaw=m.yaw;
            obj.modelFile=model; obj.idleFile=motion;
            room.objects.push_back(obj);
        };
        hero(4754);
        guest(219,4753,20001,20455);
        answer=-1;
        storyTalk(25603,1082,1082);
        if(quit) return;
        if(answer==1) {
            room.objects.pop_back();
            hero(4755);
            room.worldCell=-1;
            view.staged.reset();
            active=player.trigger(room);
            return;
        }
        storyTalk(25603,1083,1087);
        if(quit) return;
        auto tf=load_asset(archive,mods,17167);
        script.marketStage(tf.bytes);
        room=load_room(archive,mods,{17775,2889},true,0,0,99);
        player=Player(room);
        auto residents=std::move(room.objects);
        room.objects.clear();
        hero(4758);
        guest(2,4761,19787,20802);
        guest(3,4759,19788,20886);
        guest(4,4760,19789,20970);
        guest(5,4762,19790,21054);
        storyTalk(25603,1088,1096);
        if(quit) return;
        room.objects=std::move(residents);
        hero(4773);
        script.marketStage(tf.bytes);
        room.worldCell=-1;
        view.staged.reset();
        active=player.trigger(room);
        std::cout<<"Market admitted "<<script.story.stage<<" "<<room.area<<" "<<int(view.inventory.items[935])<<std::endl;
    };
    WorldTimeLimit prisonClock;
    double prisonTicks=0;
    auto prisonMark=[&](unsigned id) {
        for(auto m:room.markers) if(m.id==id) return m;
        throw std::runtime_error("Missing Scripttf marker "+std::to_string(id));
    };
    auto cellHero=[&](unsigned id) {
        auto m=prisonMark(id);
        player.pos=m.pos; player.facing=m.yaw; player.motion=0;
    };
    auto cellActor=[&](unsigned actor,unsigned marker,unsigned model,unsigned idle) {
        auto m=prisonMark(marker);
        FieldObject obj{};
        obj.id=actor; obj.pos=m.pos; obj.yaw=m.yaw;
        obj.modelFile=model; obj.idleFile=idle;
        room.objects.push_back(obj);
    };
    auto prisonEvent=[&](unsigned id) {
        auto tf=load_asset(archive,mods,17167);
        if(id==2893) {
            room=load_room(archive,mods,{17789,2893},true,0,0,100);
            player=Player(room);
            room.objects.clear();
            cellActor(18,4753,19802,22062);
            cellActor(20,4755,19804,22230);
            answer=-1;
            storyTalk(25603,1097,1100);
            if(quit) return;
            // -2 is a scripted arrival. Member 1 places the party explicitly.
            room=load_room(archive,mods,{17787,2894},true,0,0,100);
            player=Player(room);
            room.objects.clear();
            cellHero(4753);
            cellActor(18,4754,19802,22062);
            cellActor(20,4755,19804,22230);
            storyTalk(25603,1101,1103);
        } else if(id==2894) {
            if(script.story.stage==102) {
                storyTalk(25603,1104,1104);
                room.worldCell=-1;
                view.staged.reset();
                return;
            }
            cellHero(4761);
            storyTalk(25603,1104,1107);
            prisonClock=DungeonEvents::prisonTimer(tf.bytes,1);
            prisonTicks=0;
        } else {
            cellHero(4753);
            storyTalk(25603,1108,1108);
            if(quit) return;
            cellHero(4758);
            cellActor(11,4765,19796,21558);
            cellActor(18,4756,19802,22062);
            cellActor(20,4757,19804,22230);
            cellActor(213,4762,19995,20437);
            storyTalk(25603,1109,1146);
            prisonClock.cancel();
            cellHero(4759);
        }
        if(quit) return;
        script.prisonStage(tf.bytes);
        room.worldCell=-1;
        room.objects.clear();
        view.staged.reset();
        active=player.trigger(room);
        std::cout<<"Prison event "<<id<<" "<<script.story.stage<<" "<<room.area<<std::endl;
    };
    auto prisonUpdate=[&](double dt) {
        if(room.area!=17787 || script.story.stage!=102) return false;
        prisonTicks+=dt*60;
        while(prisonTicks>=1) {
            --prisonTicks;
            if(auto trigger=prisonClock.poll(0,false,0,0)) {
                prisonEvent(trigger);
                return true;
            }
        }
        return false;
    };
    int smokeFloor=0;
    auto selectLift=[&](unsigned gate)->int {
        bool dg=gate>=3407 && gate<=3410;
        // TN06 cabin files lack a walkable floor. Resolve the selected MAP row directly.
        constexpr unsigned eventByDoor[]={3401,3402,3403,3400};
        auto tf=load_asset(archive,mods,dg?17141:17167);
        auto floors=DungeonEvents::liftFloors(load_asset(archive,mods,2).bytes,tf.bytes,dg?gate:eventByDoor[gate-2894]);
        Page menu{};
        menu.messageId=3400;
        if(dg) menu.lines={"1F","B1F","Cancel"};
        else menu.lines={"R","2F","1F","B1F","Cancel"};
        for(unsigned i=0;i<floors.size();++i) if(floors[i]!=-9999) menu.choices.push_back(i);
        if(smoke) {
            while(menu.selection<menu.choices.size() && floors[menu.choices[menu.selection]]!=smokeFloor)
                ++menu.selection;
            if(menu.selection>=menu.choices.size()) throw std::runtime_error("Disabled lift floor");
            if(shots && gate==3410 && smokeFloor==-1) view.capture="tunnel-lift.bmp";
            if(shots && gate==2894 && smokeFloor==2) view.capture="lift-b1.bmp";
        }
        bool done=false,cancel=false;
        do {
            view.render(r,room,player,pilot,frame,nullptr,&menu);
            if(smoke) break;
            SDL_Event e;
            while(prefs::poll(&e)) {
                if(e.type==SDL_EVENT_QUIT) { quit=true; return 0; }
                if(e.type!=SDL_EVENT_KEY_DOWN || e.key.repeat) continue;
                auto k=e.key.key;
                if(k==SDLK_ESCAPE || k==SDLK_Z) { cancel=true; done=true; break; }
                if(k==SDLK_RETURN || k==SDLK_SPACE || k==SDLK_X) { done=true; break; }
                if(k==SDLK_UP || k==SDLK_W || k==SDLK_DOWN || k==SDLK_S) {
                    menu.moveChoice(k==SDLK_UP || k==SDLK_W?-1:1);
                    sound::play(0x105);
                }
            }
            if(!done) SDL_Delay(16);
        } while(!done);
        int floor=cancel?0:floors[menu.choices[menu.selection]];
        return floor;
    };
    auto marketLift=[&](unsigned gate) {
        auto floor=selectLift(gate);
        if(quit) return;
        auto cabin=load_asset(archive,mods,17795+2*(gate-2894));
        auto [area,marker]=DungeonEvents::liftDestination(cabin.bytes,floor);
        std::cout<<"Market lift "<<gate<<" "<<floor<<" "<<area<<" "<<marker<<std::endl;
        sound::play(0x13c);
        room=load_room(archive,mods,{area,marker},true,0,0,script.story.stage);
        player=Player(room);
        view.staged.reset();
        if(area==17793 && script.story.stage==104) {
            room.objects.clear();
            cellHero(4753);
            cellActor(2,4754,19787,20802);
            cellActor(3,4755,19788,20886);
            cellActor(4,4756,19789,20970);
            cellActor(5,4757,19790,21054);
            cellActor(11,11,19796,21558);
            cellActor(18,4762,19802,22062);
            cellActor(20,4761,19804,22230);
            cellActor(45,4760,19827,24162);
            sound::music(62);
            storyTalk(25603,1148,1178);
            if(quit) return;
            sound::music(0);
            script.controlRoomStage(load_asset(archive,mods,17167).bytes);
            room=load_room(archive,mods,{17793,2896},true,0,0,105);
            player=Player(room);
            cellHero(4758);
            room.worldCell=-1;
            view.staged.reset();
        }
        active=player.trigger(room);
    };
    auto landGaw=[&](int x,int z) {
        auto next=load_overworld(archive,mods,cellAt(float(x),float(z)),3539);
        float point[]={float(x),0,float(z)};
        float ground=-1e6f;
        for(auto& f:next.floor) {
            auto face=Player::convert(f);
            if(player.controls.func_00521B88(point,&face))
                ground=std::max(ground,player.controls.func_00521B50(point,&face));
        }
        if(ground==-1e6f) throw std::runtime_error("Missing Gaw landing floor");
        next.start={float(x),ground,float(z)};
        room=std::move(next);
        player=Player(room);
        active=player.trigger(room);
    };
    auto eisengradMorning=[&] {
        auto tc=load_asset(archive,mods,17164);
        auto arrive=[&](unsigned area,unsigned marker) {
            room=load_room(archive,mods,{area,0},true,0,0,script.story.stage);
            player=Player(room);
            cellHero(marker);
            view.rig.fixed=true;
            view.rig.arm=player.distance;
            view.staged.reset();
        };
        arrive(17613,4753);
        sound::music(60);
        storyTalk(25589,1730,1735);
        sound::music(0);
        if(quit) return;
        script.innScene(tc.bytes,1);
        arrive(17611,4763);
        cellActor(2,4759,19787,20802);
        cellActor(4,4760,19789,20970);
        cellActor(5,4761,19790,21054);
        cellActor(9,4762,19794,21390);
        storyTalk(25589,1736,1751);
        if(quit) return;
        script.innScene(tc.bytes,2);
        arrive(17609,4753);
        const auto count=room.objects.size();
        cellActor(2,4754,19787,20807);
        cellActor(4,4755,19789,20975);
        cellActor(5,4756,19790,21059);
        cellActor(9,4757,19794,21395);
        answer=-1;
        storyTalk(25589,1752,1762);
        if(quit) return;
        if(answer==1) storyTalk(25589,1763,1767);
        if(quit) return;
        storyTalk(25589,1768,1774);
        if(quit) return;
        room.objects.resize(count);
        cellActor(9,4761,19794,21399);
        storyTalk(25589,1775,1775);
        if(quit) return;
        script.innScene(tc.bytes,3,answer);
        room.objects.resize(count);
        cellHero(4760);
        active=player.trigger(room);
        view.staged.reset();
        camp.refresh();
        std::cout<<"Morning briefing "<<answer<<" "<<script.story.stage<<" "<<room.area<<" "<<script.story.credits<<std::endl;
    };
    auto roadStation=[&] {
        sound::play(0x104);
        auto& page=prompt.emplace();
        page.speaker="Save Point";
        page.lines={"Records","Cancel"};
        page.choices={0,1};
    };
    auto events = [&] {
        if(room.area==4 && script.story.stage==151) {
            if(!playCard(1842) && quit) return true;
            storyTalk(25640,1843,1845);
            if(quit) return true;
            script.falldustDeparture(worldScript);
            std::cout<<"Falldust departure "<<script.story.stage<<" "<<room.area<<" "<<script.story.credits<<std::endl;
            return true;
        }
        if(room.area==4 && script.story.stage==146) {
            storyTalk(25640,1792,1796);
            if(quit) return true;
            sound::music(71);
            storyTalk(25640,1797,1797);
            sound::music(0);
            if(quit) return true;
            storyTalk(25640,1798,1807);
            if(quit) return true;
            script.halReturn(worldScript);
            camp.refresh();
            std::cout<<"Hal rejoined "<<script.story.stage<<" "<<room.area<<" "<<script.story.credits<<std::endl;
            return true;
        }
        if(room.area==4 && script.story.stage==135) {
            storyTalk(25640,1635,1635);
            if(quit) return true;
            script.boardGaw(worldScript);
            auto tf=load_asset(archive,mods,17167);
            room=load_room(archive,mods,{17793,2896},true,0,0,136);
            player=Player(room);
            room.objects.clear();
            cellHero(4769);
            cellActor(2,4770,19787,20802);
            cellActor(4,4771,19789,20970);
            cellActor(5,4772,19790,21054);
            cellActor(11,11,19796,21558);
            sound::music(57);
            answer=-1;
            storyTalk(25604,1636,1636);
            if(quit) return true;
            int reply=answer;
            storyTalk(25604,reply?1638:1637,reply?1639:1637);
            if(quit) return true;
            storyTalk(25604,1640,1657);
            if(quit) return true;
            sound::music(70);
            storyTalk(25604,1658,1658);
            if(quit) return true;
            sound::music(57);
            storyTalk(25604,1659,1662);
            if(quit) return true;
            script.gawFarewell(tf.bytes,reply);
            room.objects.clear();
            cellActor(11,11,19796,21558);
            room.worldCell=-1;
            view.staged.reset();
            active=player.trigger(room);
            std::cout<<"Gaw farewell "<<reply<<" "<<script.story.stage<<" "<<room.area<<" "<<script.story.sniperStored()<<std::endl;
            return true;
        }
        if(script.story.stage==84) {
            halRescue();
            return true;
        }
        if(room.area==4 && room.worldCell!=cellAt(player.pos.x,player.pos.z)) {
            auto next=load_overworld(archive,mods,cellAt(player.pos.x,player.pos.z));
            next.start=player.pos;
            Player moved(next);
            moved.risk=player.risk;
            moved.pitch=player.pitch; moved.distance=player.distance;
            moved.facing=player.facing; moved.yaw=player.yaw;
            moved.motion=player.motion; moved.animation_time=player.animation_time;
            room=std::move(next);
            player=std::move(moved);
        }
        if(room.area==4) room.contact=script.story.stage==153?room.allianceApproach:
            script.story.stage==169?room.allianceReturn:script.story.stage==183?room.unicornBoundary:
            script.story.stage==194?room.akterFollowup:
            script.story.fortressCampaign() && script.story.stage<=255?room.fortressBarrier:Contact{};
        unsigned id = player.trigger(room);
        if (id == active) return false;
        active = id;
        if (!id) return false;
        if(room.area==4 && id==1893) {
            if(script.story.stage!=255) {
                storyTalk(25641,2971,2973);
                return true;
            }
            room.contact={};
            storyTalk(25641,2974,2978);
            if(!quit && script.story.thirdActive()) {
                int pilotId=script.story.thirdId();
                int line=pilotId==10?2979:pilotId==9?2980:pilotId==6?2981:0;
                if(line) storyTalk(25641,line,line);
            }
            if(!quit) storyTalk(25641,2982,2986);
            if(!quit) script.fortressStory(worldScript,load_asset(archive,mods,17174).bytes,256);
            return true;
        }
        if(room.area==4 && script.story.stage==194 && id==1891) {
            storyTalk(25641,2353,2360);
            if(!quit) {
                script.akterPhase(worldScript,195);
                room.contact={};
                active=0;
            }
            return true;
        }
        if(room.area==4 && script.story.stage==183 && id==1892) {
            storyTalk(25641,2195,2195);
            player.pos=room.unicornReturn.pos;
            player.facing=room.unicornReturn.yaw;
            active=0;
            return true;
        }
        if(lostCity(room.area) && id==3037 && !(script.story.cityWins&Story::cityCard)) {
            // Scriptdh member 2, 2049..2056 and 2243..2300. Neither branch spends the key.
            const bool key=view.inventory.items.at(938)!=0;
            int line=key?4752:4751;
            storyTalk(25470,line,line);
            if(!key || quit) return true;
            script.story.cityWins|=Story::cityCard;
        }
        if(tunnel(room.area) && id==3028 && !script.story.tunnelDoor) {
            bool key=view.inventory.items.at(937)!=0;
            int line=key?4752:4751;
            storyTalk(25470,line,line);
            if(!key || quit) return true;
            script.story.tunnelDoor=1;
        }
        if(room.area==18167 && id==1407 && script.story.stage==204) {
            auto dh=load_asset(archive,mods,17142);
            int priorMusic=sound::currentMusic();
            sound::music(25);
            storyTalk(25503,2468,2468);
            if(quit) return true;
            // BMAP unit 934 -> LDMS model 255 -> enemy template 184.
            // Use the six parts from the US global table, not the player's suit.
            SuitBuild enemy{};
            constexpr unsigned unit=934-0x2a7-0x47;
            for(int k=0;k<6;++k)
                enemy.parts[k]=camp.half(script.gameData(),camp.table(10)+100*unit+58+2*k);
            auto cut=field::load_room(archive,mods,{18167,4753},true,0,0,204,true,&enemy);
            cut.worldCell=1407;
            auto prior=player;
            std::swap(room,cut);
            cellHero(4753);
            storyTalk(25503,2469,2472);
            std::swap(room,cut);
            player=std::move(prior);
            if(quit) return true;
            storyTalk(25503,2473,2484);
            if(quit) return true;
            // Scriptdh hides the two encounter markers during the wide shot.
            auto wide=load_room(archive,mods,{18167,3031},true,0,0,204,true);
            wide.worldCell=2485;
            std::swap(room,wide);
            storyTalk(25503,2485,2485);
            std::swap(room,wide);
            if(quit) return true;
            storyTalk(25503,2486,2487);
            if(quit) return true;
            sound::music(priorMusic);
            script.lostCityBridge(dh.bytes);
            room.contact={};
            active=player.trigger(room);
            std::cout<<"Lost City bridge "<<script.story.stage<<" "<<room.area<<" "<<room.contact.id<<std::endl;
            return true;
        }
        if(room.area==18083 && id==1377 && script.story.stage==180) {
            auto dg=load_asset(archive,mods,17141);
            // Scriptdg 103, EVENT_funcM CHARAUNIT_COPY(4,9) precedes the first line.
            auto& state=script.story;
            auto inherited=camp.pilotBuild(4);
            auto colors=state.paint[4];
            bool customized=camp.suit(4).present();
            state.added[9]=state.added[4];
            state.layout[9]=state.layout[4];
            for(int i=0;i<2;++i) if(state.owner[i]==Story::ownerCode(4)) {
                state.owner[i]=Story::ownerCode(9);
                state.layout[4][4+i]=0;
            }
            auto copied=starter(script.gameData(),9,&inherited,&state.added[9],&fieldRules,&state);
            camp.commitTemplate(9,inherited,copied);
            if(customized) state.paint[9]=colors;
            state.suitNames[9]=state.suitNames[4];
            storyTalk(25499,2149,2149);
            if(quit) return true;
            // Scriptdg places unit 1034 at 4753 and runs it to 4754 before 2150.
            auto extras=suitExtras(script.gameData(),inherited.parts.data()+6,&copied);
            auto approach=field::load_room(archive,mods,{18083,4753},true,0,0,180,false,
                                           &inherited,&state.paint[9],&extras);
            approach.worldCell=1377;
            auto prior=player;
            std::swap(room,approach);
            auto from=prisonMark(4753),to=prisonMark(4754);
            player.facing=from.yaw;
            player.motion=2;
            int steps=smoke?1:42;
            Uint64 startWalk=SDL_GetTicksNS();
            for(int k=1;k<=steps;++k) {
                float t=float(k)/steps;
                player.pos={std::lerp(from.pos.x,to.pos.x,t),to.pos.y,std::lerp(from.pos.z,to.pos.z,t)};
                player.animation_time=t*std::hypot(to.pos.x-from.pos.x,to.pos.z-from.pos.z)/22.f;
                if(!smoke) {
                    if(interrupted()) { player.pos=to.pos; break; }
                    view.render(r,room,player,pilot,frame);
                    auto untilWalk=startWalk+Uint64(k)*1000000000ull/30;
                    auto now=SDL_GetTicksNS();
                    if(now<untilWalk) SDL_DelayNS(untilWalk-now);
                }
            }
            player.motion=0; player.animation_time=0;
            if(!quit) storyTalk(25499,2150,2176);
            std::swap(room,approach);
            player=std::move(prior);
            if(quit || !playScene(45)) return true;
            storyTalk(25499,2177,2187);
            if(quit) return true;
            auto& s=script.story;
            script.tunnelPhase(dg.bytes,181);
            s.bazuliHp=camp.bazuli.maxHp(s.bazuliUpgrade);
            camp.refresh();
            sound::music(71);
            storyTalk(25499,2188,2188);
            room.contact={};
            std::cout<<"Tunnel recruited "<<s.stage<<" "<<s.bazuliHp<<" "<<camp.switchRows()<<std::endl;
            return true;
        }
        if(room.area==4 && id==1884 && script.story.stage==169) {
            sound::hover(false);
            storyTalk(25640,2013,2025);
            if(quit) return true;
            script.alliancePhase(worldScript,170);
            room.contact={};
            active=0;
            std::cout<<"Alliance return "<<script.story.stage<<" "<<room.worldCell<<std::endl;
            return true;
        }
        if(room.area==4 && id==1883 && script.story.stage==153) {
            sound::hover(false);
            storyTalk(25640,1847,1848);
            if(quit) return true;
            auto signal=scene_audio(archive,mods,17121,smoke && !SDL_getenv("MSSAGA_TEST_AUDIO"));
            if(signal) {
                check(SDL_ResumeAudioStreamDevice(signal.get()));
                while(!smoke && SDL_GetAudioStreamQueued(signal.get())>0) {
                    if(interrupted()) break;
                    SDL_Delay(10);
                }
            }
            if(quit) return true;
            script.allianceSignal(worldScript);
            room.contact={};
            active=0;
            std::cout<<"Alliance signal "<<script.story.stage<<" "<<room.worldCell<<std::endl;
            return true;
        }
        if(room.area==17793 && id==11 && script.story.stage==118) {
            answer=-1;
            storyTalk(25603,1343,1343);
            if(quit || answer!=0) return true;
            room.objects.clear();
            cellHero(4758);
            cellActor(2,4754,19787,20802);
            cellActor(4,4756,19789,20970);
            cellActor(5,4757,19790,21054);
            cellActor(11,4759,19796,21575);
            view.staged.reset();
            storyTalk(25603,1344,1348);
            if(quit) return true;
            view.staged.reset();
            playScene(37);
            if(quit) return true;
            enterWorld(3539);
            storyTalk(25640,1349,1362);
            if(quit) return true;
            auto [x,z]=script.flyToTohai(load_asset(archive,mods,17167).bytes,
                                         load_asset(archive,mods,17254).bytes,worldScript);
            landGaw(x,z);
            std::cout<<"Tohai landing "<<script.story.stage<<" "<<room.area<<" "<<x<<" "<<z<<std::endl;
            return true;
        }
        if(room.area==17793 && id==11 && script.story.stage==105) {
            answer=-1;
            storyTalk(25603,1179,1179);
            if(quit || answer==1) {
                room.worldCell=-1;
                view.staged.reset();
                return true;
            }
            storyTalk(25603,1180,1180);
            if(quit) return true;
            script.joinVargas(load_asset(archive,mods,17167).bytes,load_asset(archive,mods,17245).bytes,
                              load_asset(archive,mods,17246).bytes);
            storyTalk(25603,1181,1185);
            if(quit) return true;
            view.staged.reset();
            playScene(28);
            if(quit) return true;
            playScene(29);
            if(quit) return true;
            enterWorld(3539);
            auto [x,z]=DungeonEvents::gawLanding(worldScript);
            landGaw(x,z);
            storyTalk(25640,1191,1209);
            if(!quit) script.gawReturn(worldScript);
            std::cout<<"Gaw return "<<script.story.stage<<" "<<room.area<<" "<<player.pos.x<<" "<<player.pos.z<<std::endl;
            return true;
        }
        if(tunnel(room.area) && id>=3407 && id<=3410) {
            int floor=selectLift(id);
            if(quit || floor==0) return true;
            sound::play(0x13c);
            std::cout<<"DN07 lift "<<id<<" "<<floor<<std::endl;
        }
        if(blackMarket(room.area) && id>=2894 && id<=2897 && script.story.stage>=104) {
            marketLift(id);
            return true;
        }
        if((room.area==17779 && id==2893 && script.story.stage==100) ||
           (room.area==17787 && id==2894 && (script.story.stage==101 || script.story.stage==102))) {
            prisonEvent(id);
            return true;
        }
        if(room.area==17895 && id==3637 && script.story.stage==208) {
            // Scriptti member 2 stops the exit trigger until the lab visit.
            storyTalk(25615,2557,2557);
            return true;
        }
        if(room.area==17899 && (id==1953 || id==2927) && script.story.stage<=201) {
            // The proximity target surrounds the HIT door. Do not bypass it on a long step.
            auto ti=load_asset(archive,mods,17170);
            auto lyra=std::find_if(room.objects.begin(),room.objects.end(),[](auto& o){return o.id==17;});
            if(lyra==room.objects.end()) throw std::runtime_error("Missing Lyra");
            lyra->yaw=std::atan2(player.pos.x-lyra->pos.x,player.pos.z-lyra->pos.z);
            lyra->idleFile=22003;
            room.worldCell=2421;
            view.staged.reset();
            answer=-1;
            if(script.story.stage<201) storyTalk(25615,2421,2421);
            else {
                storyTalk(25615,2422,2423);
                if(!quit && answer==0) {
                    lyra->idleFile=21992;
                    room.worldCell=2424;
                    view.staged.reset();
                    storyTalk(25615,2424,2426);
                }
            }
            if(quit) return true;
            if(!script.lyraDoor(ti.bytes,answer)) {
                cellHero(4754);
                auto mark=prisonMark(4753);
                lyra->pos=mark.pos;
                lyra->yaw=mark.yaw;
                lyra->idleFile=21978;
                room.worldCell=0;
                view.staged.reset();
                active=player.trigger(room);
                std::cout<<"Lyra return "<<script.story.stage<<" "<<answer<<" "<<active<<std::endl;
                return true;
            }
            room=load_room(archive,mods,{17905,2927},true,0,0,202);
            player=Player(room);
            cellHero(4757);
            cellActor(17,4758,19801,22007);
            room.worldCell=2427;
            view.staged.reset();
            sound::music(44);
            storyTalk(25615,2427,2430);
            if(quit) return true;
            auto professor=std::find_if(room.objects.begin(),room.objects.end(),[](auto& o){return o.id==50;});
            if(professor==room.objects.end()) throw std::runtime_error("Missing Astona");
            professor->pos=prisonMark(4756).pos;
            professor->yaw=std::atan2(player.pos.x-professor->pos.x,player.pos.z-professor->pos.z);
            room.worldCell=2431;
            view.staged.reset();
            storyTalk(25615,2431,2437);
            if(quit) return true;
            sound::music(70);
            storyTalk(25615,2438,2438);
            if(quit) return true;
            script.astonaKey(ti.bytes,view.inventory);
            std::cout<<"Astona key "<<script.story.stage<<" "<<room.area<<" "<<int(view.inventory.items.at(938))<<std::endl;
            sound::music(44);
            storyTalk(25615,2439,2456);
            if(quit) return true;
            script.astonaEnd(ti.bytes);
            room=load_room(archive,mods,{17905,2927},true,0,0,203);
            player=Player(room);
            cellHero(4757);
            view.staged.reset();
            active=player.trigger(room);
            return true;
        }
        if(room.area==17773 && id==1938 && script.story.stage==98) {
            marketAdmission();
            return true;
        }
        if(room.area==5 && id==1973 && script.story.stage==96) {
            blackTicket();
            return true;
        }
        if((room.area==17581 && id==1923 && script.story.stage==87) ||
           (room.area==17635 && id==1926 && script.story.stage==90)) {
            palaceEvent();
            return true;
        }
        if(room.area==17673 && id==1929 && !script.story.samniaSeen && script.story.stage>=65 && script.story.stage<=84) {
            auto cell=room.worldCell;
            for(auto m:room.markers) if(m.id==4755) player.pos=m.pos;
            player.motion=0;
            sound::music(44);
            storyTalk(25595,700,709);
            sound::music(0);
            if(!quit) script.samniaConversation(load_asset(archive,mods,17165).bytes);
            room.worldCell=cell;
            room.contact={};
            view.staged.reset();
            active=player.trigger(room);
            return true;
        }
        if(room.area==17701 && id==1928 && script.story.stage==65) {
            auto oldObjects=room.objects;
            auto cell=room.worldCell;
            for(auto& m:room.markers) if(m.id==4754) player.pos=m.pos;
            player.motion=0;
            storyTalk(25595,679,699);
            room.objects=std::move(oldObjects);
            room.worldCell=cell;
            view.staged.reset();
            if(!quit) script.departureStage(load_asset(archive,mods,17165).bytes,67);
            room.contact={};
            active=player.trigger(room);
            return true;
        }
        if(room.area==17535 && id==1918 && !script.story.dockSeen &&
           (script.story.stage==41 || script.story.stage==44)) {
            auto moveTo=[&](unsigned marker) {
                for(auto& m:room.markers) if(m.id==marker) {
                    player.pos=m.pos; player.facing=m.yaw; player.motion=0;
                    return;
                }
                throw std::runtime_error("Missing dock marker");
            };
            sound::hover(false);
            moveTo(4757);
            sound::music(57);
            storyTalk(25583,426,444);
            if(quit) return false;
            script.dockConversation(load_asset(archive,mods,17163).bytes);
            room=load_room(archive,mods,{17535,3559},true);
            room.contact={};
            player=Player(room);
            moveTo(4758);
            active=player.trigger(room);
            view.staged.reset();
            return true;
        }
        if(room.area==18645 && id==1739 && script.story.stage==55) {
            sound::hover(false);
            sound::music(48);
            storyTalk(25563,557,596);
            if(!quit) {
                script.system02Stage(load_asset(archive,mods,17157).bytes,57);
                room.contact={};
            }
            return true;
        }
        if(room.area==18641 && id==1738 && script.story.stage==53) {
            sound::hover(false);
            storyTalk(25563,545,551);
            if(!quit) {
                script.system02Stage(load_asset(archive,mods,17157).bytes,54);
                room.contact={};
            }
            return true;
        }
        if(room.area==4 && id==3501 && script.story.stage<66) {
            storyTalk(25639,725,725);
            return true;
        }
        if(room.area==17993 && id==1330 && script.story.stage==70) {
            sound::hover(false);
            storyTalk(25479,734,755);
            if(!quit) script.miningStage(load_asset(archive,mods,17136).bytes,71);
            room.contact={};
            active=player.trigger(room);
            return true;
        }
        if(room.area==17999 && id==1320 && script.story.stage<73) {
            storyTalk(25479,779,779);
            return true;
        }
        if(room.area==17999 && id==1335 && script.story.stage==73) {
            sound::hover(false);
            sound::music(53);
            storyTalk(25479,780,783);
            if(quit || !playScene(24)) return true;
            storyTalk(25479,784,793);
            if(quit) return true;
            script.miningStage(load_asset(archive,mods,17136).bytes,74);
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,18000).bytes,id);
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            std::cout<<"Xamel arena "<<initialTeam.terrain<<std::endl;
            return true;
        }
        if(room.area==18023 && id==1337 && script.story.stage==133) {
            WorldEncounters fixed;
            fixed.members=script.kowloonTeam(load_asset(archive,mods,17137).bytes,
                load_asset(archive,mods,17256).bytes,load_asset(archive,mods,18024).bytes);
            storyTalk(25483,1573,1582);
            if(quit || !playScene(39)) return true;
            storyTalk(25483,1583,1598);
            if(quit) return true;
            script.setStage(134);
            fixedContact=id;
            startBattle(fixed,16,true);
            // Scriptbt's stage 134 dialogue warns the party about the upcoming Boost Attack.
            storyTalk(25469,1599,1602,&roaming);
            return true;
        }
        if(wyvern(room.area) && id==1347) {
            storyTalk(25483,1520,1527);
            if(quit) return true;
        }
        if(room.area==18661 && id==1778 && script.story.stage==189) {
            storyTalk(25571,2279,2298);
            if(quit) return true;
            script.system04Phase(load_asset(archive,mods,17159).bytes,190);
            room=load_room(archive,mods,{18661,3273},true,0,0,190);
            active=0;
            std::cout<<"Escape ambush "<<script.story.stage<<" "<<room.defenders.size()<<std::endl;
            return true;
        }
        if((lostCity(room.area) && cityFight(id) && script.story.stage>=205) || (dn25(room.area) && dn25Fight(id)) || (allianceBase(room.area) && allianceFight(id)) || (wyvern(room.area) && ravineFight(id)) || (miningBase(room.area) && mineFight(id)) || (room.area==18653 && dn24Fight(id))) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,room.area+1).bytes,id);
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            if(cityFight(id)) std::erase_if(room.defenders,[&](auto& c){return c.id==id;});
            return true;
        }
        if(script.story.stage>=249 && ((fortVerde(room.area) && id==3065 && script.story.diVariable()!=-1) || (dn10(room.area) && id==3067 && script.story.djVariable()!=-1))) {
            if(id==3065) storyTalk(25508,2650,2650);
            else storyTalk(25511,2771,2771);
            return true;
        }
        if(taiga(room.area) && id==3070 && script.story.taigaDoor && script.story.fortressCampaign()) {
            script.lockedTaiga(load_asset(archive,mods,17146).bytes);
            storyTalk(25519,2842,2842);
            return true;
        }
        if(script.story.stage>=249 && ((room.area==18195 && id==1502) || (room.area==18173 && id==1453))) {
            const bool verde=id==1453;
            sound::hover(false);
            if(verde) sound::music(48);
            if(verde) storyTalk(25508,2642,2649);
            else storyTalk(25519,2836,2841);
            if(quit) return true;
            if(verde) sound::music(0);
            script.fortressWarning(load_asset(archive,mods,verde?17143:17146).bytes,id);
            room.contact={};
            return true;
        }
        if(taiga(room.area) && id==3070 && !script.story.taigaDoor) {
            if(script.story.stage<148) { storyTalk(25470,4749,4749); return true; }
            script.unlockTaiga(load_asset(archive,mods,17146).bytes);
            storyTalk(25470,4750,4750);
            if(quit) return true;
        }
        if(dn11(room.area) && id==2727) {
            roadStation();
            return true;
        }
        if(room.area==4 && id==3515 && !script.story.fortressCampaign()) return false;
        if(room.area==4 && script.story.stage==249 && script.story.clearedForts()==2 &&
           id>=3510 && id<=3517 && id!=3514 && id!=3515) {
            // Scriptwa 17185: only approaching a still active fortress recalls the Gaw.
            int phase=id<3512?script.story.diVariable():id<3514?script.story.djVariable():script.story.dlVariable();
            if(phase!=-1) {
                storyTalk(25641,2904,2915);
                if(!quit && !playCard(2916)) return true;
                if(quit) return true;
                enterWorld(3546);
                storyTalk(25641,2917,2918);
                if(quit) return true;
                room=load_room(archive,mods,{5,3546},true,0,0,script.story.stage);
                player=Player(room);
                storyTalk(25632,2919,2955);
                if(quit) return true;
                script.fortressStory(worldScript,load_asset(archive,mods,17174).bytes,250);
                camp.refresh();
                active=player.trigger(room);
                return true;
            }
        }
        if(room.area==5 && id==3546 && script.story.stage==250) {
            storyTalk(25632,2967,2967);
            return true;
        }
        if(room.area==4 && script.story.stage==248 && id>=3510 && id<=3517 && id!=3514 && id!=3515) {
            auto bt=load_asset(archive,mods,17177);
            storyTalk(25641,2891,2893);
            if(quit) return true;
            script.shiningIntercept(worldScript,bt.bytes,id);
            sound::music(62);
            storyTalk(25508,2894,2900);
            if(quit) return true;
            camp.returnPilot(load_asset(archive,mods,2).bytes,6);
            camp.refresh();
            sound::music(71);
            storyTalk(25508,2901,2902);
            if(quit) return true;
            sound::play(293);
            storyTalk(25508,2903,2903);
            if(quit) return true;
            script.shiningReturn(bt.bytes);
            enterWorld(id);
            return true;
        }
        if(room.area==18187 && script.story.fortressCampaign()) {
            if(id==3068) {
                storyTalk(25515,2712,2712);
                return true;
            }
            if(id==1500) {
                sound::hover(false);
                storyTalk(25515,2713,2713);
                if(!quit && script.story.thirdId()==10) storyTalk(25515,2714,2714);
                else if(!quit && script.story.thirdId()==9) storyTalk(25515,2715,2715);
                if(!quit) storyTalk(25515,2716,2718);
                // Scriptdk transfers to e2290201scr, which opens with SNE_DK.
                if(quit || !playScene(49)) return true;
                auto previousSong=sound::currentMusic();
                sound::music(51); // e2290201scr PC 348, PLAY_BGM 1/51/127/0
                storyTalk(25515,2719,2728);
                if(quit) return true;
                WorldEncounters fixed;
                fixed.members=script.ravenTeam(load_asset(archive,mods,17266).bytes,
                                               load_asset(archive,mods,18188).bytes);
                room.contact={};
                fixedContact=909;
                startBattle(fixed,20,true);
                fieldSong=previousSong;
                storyTalk(25469,2729,2736,&roaming);
                if(!quit) script.ravenCommands();
                return true;
            }
        }
        if(dn11(room.area) && id==1497 && !script.story.dkProgress) {
            sound::hover(false);
            storyTalk(25515,2704,2708);
            // CHECK_PTMEMBER checks the field party. The native front two
            // are Tristan and Fritz, with the selectable pilot in slot 3.
            if(!quit && script.story.thirdId()==6) storyTalk(25515,2709,2709);
            else if(!quit && script.story.thirdId()==9) storyTalk(25515,2710,2710);
            if(!quit) storyTalk(25515,2711,2711);
            if(!quit) {
                script.roadWarning(load_asset(archive,mods,17145).bytes);
                room=load_room(archive,mods,{18189,3515},true,0,0,247);
                active=player.trigger(room);
            }
            return true;
        }
        if(dn11(room.area) && dn11Fight(id)) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,18190).bytes,id);
            // Scriptdk 72..96: hide the target before the SENTO handoff.
            std::erase_if(room.defenders,[&](const auto& contact){return contact.id==id;});
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(dn10(room.area) && id==3067 && script.story.stage<61) {
            if(script.story.stage!=60) {
                storyTalk(25470,4749,4749);
                return true;
            }
            storyTalk(25511,634,638);
            if(quit) return true;
            script.departureStage(load_asset(archive,mods,17144).bytes,61);
        }
        if(room.area==4 && id==3537 && script.story.stage==62) {
            storyTalk(25639,657,660);
            if(quit) return true;
            script.departureStage(worldScript,63);
        }
        if(room.area==18641 && id==3267 && !(script.story.system02&Story::CardDoor)) {
            bool key=view.inventory.items[936]!=0;
            int line=key?4752:4751;
            storyTalk(25470,line,line);
            if(!key || quit) return true;
            script.story.system02|=Story::CardDoor;
            room.system02Flags=script.story.system02;
        }
        if(room.area==18663 && id==3274 && !script.story.system04Switch) {
            storyTalk(25470,4753,4753);
            return true;
        }
        if(room.area==18651 && id==3272 && !script.story.dn24Switch) {
            storyTalk(25470,4753,4753);
            return true;
        }
        if(room.area==18653 && id==3272 && script.story.stage<112) return false;
        if(room.area==18653 && id==3272 && script.story.stage==112) {
            storyTalk(25567,1255,1257);
            for(int scene=34;scene<=36 && !quit;++scene) playScene(scene);
            if(quit) return true;
            room=load_room(archive,mods,{18653,3272},false,0,unsigned(room.worldCell),113);
            player=Player(room);
            active=player.trigger(room);
            storyTalk(25567,1267,1292);
            if(!quit) script.dn24Exit(load_asset(archive,mods,17158).bytes,load_asset(archive,mods,17251).bytes,
                                      load_asset(archive,mods,17252).bytes,load_asset(archive,mods,17253).bytes);
            std::cout<<"DN24 exit scene "<<script.story.stage<<" "<<room.area<<std::endl;
            return true;
        }
        if(room.area==18653 && ((id==1767 && script.story.stage==110) ||
                                (id==1769 && script.story.stage==111))) {
            bool core=id==1769;
            auto dx=load_asset(archive,mods,17158).bytes;
            auto movie=load_asset(archive,mods,core?17250:17249).bytes;
            if(core) storyTalk(25567,1239,1239);
            if(quit) return true;
            playScene(core?33:32);
            if(quit) return true;
            if(!core) storyTalk(25567,1236,1238);
            if(quit) return true;
            // Scriptdx resumes at marker 1767 or 4753. Keep cleared contacts for this visit.
            auto next=load_room(archive,mods,{18653,core?4753u:1767u},false,0,
                                unsigned(room.worldCell),core?112:111);
            room=std::move(next);
            player=Player(room);
            active=player.trigger(room);
            if(core) storyTalk(25567,1240,1254);
            if(!quit) script.dn24Target(dx,movie,id);
            std::cout<<"DN24 return "<<id<<" "<<script.story.stage<<" "<<room.contact.id<<" "
                     <<room.defenders.size()<<std::endl;
            return true;
        }
        if(room.area==18643 && id==3268 && !(script.story.system02&Story::ExitDoor)) {
            storyTalk(25470,4753,4753);
            return true;
        }
        if(room.area==4 && id==3503) {
            if(script.story.stage<44) {
                storyTalk(25639,445,445);
                return true;
            }
            if(script.story.stage==44) {
                storyTalk(25639,446,453);
                if(quit) return false;
                script.pirateGate(worldScript);
            }
        }
        if(script.story.stage>=249 && ((room.area==18193 && id==3071 && script.story.dlVariable()==243 &&
                                         script.fortressCount(1503)==6) ||
                                        (room.area==18181 && id==1474 && script.story.djVariable()==236 &&
                                         script.fortressCount(1468)==6))) {
            bool dl=id==3071;
            if(dl) storyTalk(25519,2843,2844);
            else {
                storyTalk(25511,2772,2772);
                if(!quit && script.story.thirdId()==6) storyTalk(25511,2773,2773);
                else if(!quit && script.story.thirdId()==9) storyTalk(25511,2774,2774);
                if(!quit) storyTalk(25511,2775,2778);
            }
            if(quit || !playScene(dl?51:50)) return true;
            if(dl) storyTalk(25519,2845,2853);
            else storyTalk(25511,2779,2787);
            if(quit) return true;
            WorldEncounters fixed;
            fixedContact=dl?911:910;
            fixed.members=script.fortressBoss(fixedContact,load_asset(archive,mods,dl?17268:17267).bytes,
                                               load_asset(archive,mods,room.area+1).bytes);
            room.contact={};
            startBattle(fixed,dl?22:21,true);
            if(dl) storyTalk(25469,2854,2857,&roaming);
            else storyTalk(25469,2788,2792,&roaming);
            return true;
        }
        if(script.story.stage>=249 && ((room.area==18175 && verdePatrol(id)) ||
                                       (room.area==18181 && dn10Patrol(id)) ||
                                       (room.area==18193 && taigaFight(id)))) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,room.area+1).bytes,id);
            script.fortressContact(load_asset(archive,mods,verdePatrol(id)?17143:dn10Patrol(id)?17144:17146).bytes,id);
            std::erase_if(room.defenders,[&](const auto& d){return d.id==id;});
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(room.area==18193 && taigaFight(id)) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,18194).bytes,id);
            script.taigaContact(load_asset(archive,mods,17146).bytes,id);
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(dn10(room.area) && id>=1462 && id<=1467) {
            if(id==1462) {
                if(script.story.stage!=57) return false;
                sound::hover(false);
                storyTalk(25511,598,602);
                if(quit) return true;
                script.tremmieStage(load_asset(archive,mods,17144).bytes,59);
            }
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,room.area+1).bytes,id);
            fixedContact=id;
            startBattle(fixed,id==1462?21:player.defenderTerrain(),id==1462);
            return true;
        }
        if(pirateBase(room.area) && id>=1353 && id<=1357) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,room.area+1).bytes,id);
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(room.area==18039 && id==1352 && script.story.stage==47) {
            sound::hover(false);
            sound::music(52);
            storyTalk(25487,479,482);
            if(quit || !playScene(22)) return true;
            // Scene 22 returns to DN04A07 with marker -1. Use the connecting gate.
            room=load_room(archive,mods,{18037,3687},true);
            player=Player(room);
            active=player.trigger(room);
            sound::music(50);
            storyTalk(25487,485,495);
            if(quit) return true;
            script.zockStage(load_asset(archive,mods,17138).bytes,48);
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,18040).bytes,id);
            fixedContact=id;
            startBattle(fixed,14,true);
            return true;
        }
        if(room.area==18039 && id==1358 && script.story.stage==46) {
            sound::hover(false);
            room=load_room(archive,mods,{18039,3687},true);
            storyTalk(25487,463,478);
            if(!quit) script.pirateWarning(load_asset(archive,mods,17138).bytes);
            active=player.trigger(room);
            return true;
        }
        if(room.area==4 && id==3535) {
            if(script.story.stage<39) return false;
            if(script.story.stage==39) {
                sound::hover(false);
                sound::music(65);
                answer=-1;
                storyTalk(25639,406,406);
                if(!quit && answer==0) storyTalk(25639,407,408);
                if(!quit) storyTalk(25639,409,412);
                if(quit) return false;
                script.portGate(worldScript,answer);
            }
        }
        if(room.area==4 && id==3536) {
            if(script.story.stage<30) return false;
            answer=-1;
            if(script.story.stage==30) {
                storyTalk(25639,323,323);
                if(quit) return false;
                if(answer==0) storyTalk(25639,324,324);
                if(quit) return false;
            }
            if(script.story.stage==79) {
                storyTalk(25639,827,831);
                if(quit) return true;
            }
            script.eisengradGate(worldScript,answer);
            if(answer==1) return true;
        }
        if(room.area==18197 && id==1524 && script.story.stage==80) {
            sound::hover(false);
            answer=-1;
            storyTalk(25523,832,851);
            if(smoke) requestedChoice=0;
            while(!quit && answer==1) storyTalk(25523,852,852);
            if(quit) return true;
            if(answer!=0) throw std::runtime_error("Missing Rezner reply");
            storyTalk(25523,853,856);
            if(!quit) {
                script.siegeStage(load_asset(archive,mods,17147).bytes,81);
                room.contact={};
                active=player.trigger(room);
            }
            return true;
        }
        if(room.area==18203 && id==1539 && script.story.stage==83 && !(script.story.siegeWins&Story::siegeActive)) {
            sound::hover(false);
            // Scriptdm 4235 removes 1539 before the radio exchange. The wave spawns after the cutaway.
            room=load_room(archive,mods,{18203,0},true,0,script.story.siegeWins,83,true);
            storyTalk(25523,876,878);
            if(!quit) storyTalk(25523,879,889);
            if(!quit) storyTalk(25523,890,890);
            if(!quit) {
                script.startSiegeWave(load_asset(archive,mods,17147).bytes,load_asset(archive,mods,17195).bytes);
                room=load_room(archive,mods,{18203,0},true,0,script.story.siegeWins,83);
                active=player.trigger(room);
            }
            return true;
        }
        if(dn13(room.area) && (script.story.stage==266 || script.story.stage==269)) {
            // Scriptdm 183/239/295/351. Opening from the far side sets
            // 99[10..13] before the message. A locked attempt cancels MOV.
            struct Shortcut { unsigned gate,farSide,index; };
            constexpr Shortcut doors[]={{3082,18211,10},{3085,18241,11},
                                        {3087,18215,12},{3104,18247,13}};
            for(auto door:doors) if(id==door.gate) {
                unsigned bit=1u<<(18+door.index-10);
                if(!(script.story.hangarProgress&bit)) {
                    if(room.area!=door.farSide) {
                        storyTalk(25470,4759,4759);
                        return true;
                    }
                    script.story.hangarProgress|=bit;
                    storyTalk(25470,4760,4760);
                    if(quit) return true;
                }
            }
            if(room.area==18221 && id==1561 && script.story.stage==266) {
                storyTalk(25524,3112,3127);
                if(quit) return true;
                WorldEncounters fixed;
                fixed.members=script.hangarBoss(load_asset(archive,mods,17147).bytes,
                                               load_asset(archive,mods,18222).bytes);
                fixedContact=913;
                startBattle(fixed,player.defenderTerrain());
                storyTalk(25469,3128,3128,&roaming);
                script.hangarBattleStart();
                return true;
            }
            if(room.area>=18213 && hangarPatrol(id) && !(script.story.hangarProgress&hangarBit(id))) {
                if(id==1546) storyTalk(25524,3090,3093);
                if(id==1549) storyTalk(25524,3094,3096);
                if(id==1554) storyTalk(25524,3097,3103);
                if(quit) return true;
                if(id==1554) script.hangarTransfer(load_asset(archive,mods,17147).bytes);
                WorldEncounters fixed;
                fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                          load_asset(archive,mods,room.area+1).bytes,id);
                fixedContact=id;
                startBattle(fixed,player.defenderTerrain());
                return true;
            }
        }
        if(room.area==18203 && id==3075 && script.story.stage==257 && (script.story.dkProgress&Story::EisengradGuard)) {
            storyTalk(25524,3016,3038);
            if(quit || !playScene(52)) return true;
            storyTalk(25524,3039,3043);
            if(quit) return true;
            WorldEncounters fixed;
            fixed.members=script.devilTeam(load_asset(archive,mods,17269).bytes,load_asset(archive,mods,18204).bytes);
            fixedContact=912;
            startBattle(fixed,23,true);
            storyTalk(25469,3044,3046,&roaming);
            script.setStage(259);
            return true;
        }
        if(room.area==18203 && id==1545 && script.story.stage==257 &&
           !(script.story.dkProgress&Story::EisengradGuard)) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,18204).bytes,id);
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(dn13(room.area) && siegeFight(id) && script.story.stage>=81 && script.story.stage<=83) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,room.area+1).bytes,id);
            fixedContact=id;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(room.area==18199 && id==3073 && script.story.stage==81) {
            storyTalk(25523,857,861);
            if(quit) return true;
            script.siegeStage(load_asset(archive,mods,17147).bytes,82);
        }
        if(room.area==18201 && id==3074 && script.story.stage==256) {
            // CHECK_PTMEMBER on the current three-pilot route finds at most
            // one of Bazuli, Vargas and Li Fang. Stock pilots do not count.
            storyTalk(25524,2987,3004);
            if(!quit) storyTalk(25524,3014,3015);
            if(quit) return true;
            script.reznerReunion(load_asset(archive,mods,17147).bytes);
            camp.returnPilot(load_asset(archive,mods,2).bytes,7);
            camp.refresh();
        }
        if(room.area==18201 && id==3074 && script.story.stage==82) {
            storyTalk(25523,862,875);
            if(quit) return true;
            script.siegeStage(load_asset(archive,mods,17147).bytes,83);
        }
        if(room.area==18203 && id==3075 && script.story.stage==83) {
            storyTalk(25470,4749,4749);
            return true;
        }
        if(room.area==18199 && id==1523 && script.story.stage==33) {
            sound::hover(false);
            storyTalk(25523,334,348);
            if(quit) return false;
            script.halTransfer(load_asset(archive,mods,17147).bytes);
            // Map 44 has no MAP row for -2. Scripttc places the party at NPC markers.
            room=load_room(archive,mods,{17569,0},true);
            for(auto& marker:room.markers) if(marker.id==4758) room.start=marker.pos;
            player=Player(room);
            view.rig.fixed=true;
            storyTalk(25587,349,352);
            if(quit) return false;
            script.eisengradArrival(load_asset(archive,mods,17164).bytes);
            active=player.trigger(room);
            return true;
        }
        if(room.area==18197 && id==1522 && script.story.stage==31) {
            sound::hover(false);
            storyTalk(25523,325,329);
            if(quit) return false;
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,18198).bytes,id);
            guardianBattle=true;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(room.area==18175 && id>=1439 && id<=1443 && script.story.stage==24) {
            WorldEncounters fixed;
            fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                       load_asset(archive,mods,18176).bytes,id);
            defenderId=id;
            startBattle(fixed,player.defenderTerrain());
            return true;
        }
        if(room.area==18173 && id==1452 && script.story.stage==23) {
            storyTalk(25507,244,244);
            if(quit) return false;
            script.fortEntry(load_asset(archive,mods,17143).bytes);
            room=load_room(archive,mods,{18173,3510},true);
            active=player.trigger(room);
            return true;
        }
        if(room.area==4 && id==3510 && script.story.stage<=22) {
            // scriptwa member 2, five ordered comparisons at 1241.
            int stage=script.story.stage;
            int line=stage<=7?57:stage<=10?100:stage<=13?125:stage<=16?154:228;
            storyTalk(25639,line,line);
            return true;
        }
        if(fortVerde(room.area) && id==3065 && script.story.stage<=28) {
            // scriptdi member 2, 918..958. Both directions use the same gate.
            storyTalk(25507,280,280);
            return true;
        }
        if(room.area==17973 && id==1300 && script.story.stage==16) {
            sound::hover(false);
            sound::music(0);
            playScene(15);
            if(quit) return false;
            storyTalk(25475,160,161);
            if(quit) return false;
            playScene(16);
            if(quit) return false;
            storyTalk(25475,163,170);
            if(quit) return false;
            WorldEncounters fixed;
            fixed.members=DungeonEvents::arkTeam(load_asset(archive,mods,19163).bytes);
            startBattle(fixed,41);
            script.arkIntro(load_asset(archive,mods,17233).bytes,roaming,pilot);
            return true;
        }
        if(room.area==4 && id==3500 && script.story.stage<15) {
            int line=script.story.stage<=7?57:script.story.stage<=10?100:script.story.stage<=12?125:154;
            storyTalk(25639,line,line);
            return false;
        }
        if(room.area==4 && id==3534 && script.story.stage<10) {
            storyTalk(25639,57,57);
            return false;
        }
        if(room.area==4 && id==4744) {
            if(script.story.stage!=10) return false;
            sound::hover(false);
            storyTalk(25639,101,103);
            if(quit) return false;
            sound::music(0);
            playScene(11);
            if(quit) return false;
            // e100201scr transfers to map 17, TN01A16. The flashback
            // temporarily owns the room until map 732 resumes the world.
            auto outside=std::move(room);
            auto previous=std::move(player);
            room=load_room(archive,mods,{17515,0},true);
            player=Player(room);
            sound::music(60);
            storyTalk(25579,104,113);
            if(quit) return false;
            sound::music(0);
            playScene(12);
            if(quit) return false;
            playScene(13);
            if(quit) return false;
            room=std::move(outside);
            player=std::move(previous);
            sound::music(47);
            storyTalk(25579,118,122);
            if(quit) return false;
            if(playCard(123) && !quit) playCard(124);
            if(quit) return false;
            script.finishOrphanage(load_asset(archive,mods,17230).bytes);
            enterWorld(4744);
            return true;
        }
        if(room.area==4 && script.story.stage==10 && (id==3534 || id==3500 || id==3510)) {
            storyTalk(25639,100,100);
            return false;
        }
        if(room.area==1 && id==3523 && script.story.stage>=6) {
            enterWorld();
            return true;
        }
        // BMAP D_00596210, HIT type 4. 1256 and 1260 are excluded by func_00553FF8.
        if((room.area==18645 && id==1257 && script.story.stage>=57) ||
           (room.area==18665 && id==1259 && script.story.stage>=188)) {
            sound::hover(false); camp.load(archive,mods); camp.openSystem(); return true;
        }
        if(room.area<=3) script.enter(id, pilot);
        else if(std::none_of(room.routes.begin(),room.routes.end(),[&](auto route){return route.id==id && route.destination.area;})) {
            notice="Destination unavailable"; until=SDL_GetTicks()+2500;
            return false;
        }
        if (id==0x656 && script.destination()==0x2d3 && !script.pages.empty()) {
            sound::hover(false);
            playScene(4);
            return true;
        }
        if(id==3523 && script.destination()==725) {
            sound::hover(false);
            sound::music(0);
            playScene(6);
            sound::music(45);
            script.leave(pilot);
            departing=true;
            return true;
        }
        for (auto route : room.routes) {
            if (route.id != id) continue;
            if(room.area==4 && id==3527 && script.story.stage==203) {
                storyTalk(25641,2457,2467);
                if(quit) return true;
                script.lostCityGate(worldScript);
            }
            if(room.area==4 && id==3541 && script.story.stage>=198) {
                if(script.story.worldVisits&2) storyTalk(25641,2413,2413);
                else storyTalk(25641,2406,2412);
                if(!quit) script.digginsGate(worldScript,id);
                return true;
            }
            if(room.area==4 && id==3542 && !(script.story.worldVisits&1)) {
                storyTalk(25641,2414,2417);
                if(quit) return true;
                script.digginsGate(worldScript,id);
            }
            if(room.area==4 && id==3541 && script.story.stage==183) {
                storyTalk(25641,2196,2203);
                if(quit) return true;
                script.unicornPhase(worldScript,184);
                std::cout<<"Headquarters approach 184"<<std::endl;
            }
            if(room.area==4 && id==3543 && script.story.stage==170) {
                storyTalk(25640,2026,2028);
                if(quit) return true;
                script.villagePhase(worldScript,171);
            }
            if(room.area==17921) {
                if(script.story.stage==174 && (id==2933 || id==2934)) {
                    int line=id==2933?2111:2092;
                    storyTalk(25619,line,line);
                    return true;
                }
                if(script.story.stage==178 && id==2934) {
                    storyTalk(25619,2121,2121);
                    return true;
                }
                if(script.story.stage==174 && id==2935) {
                    storyTalk(25619,2093,2093);
                    if(quit) return true;
                }
            }
            if(room.area==18063 && id==3697 && script.story.stage==165) {
                storyTalk(25495,1966,1966);
                return true;
            }
            if(room.area==18063 && id==3019 && script.story.stage==165) {
                storyTalk(25495,1967,1967);
                if(quit) return true;
            }
            if(room.area==18049 && id==3019 && script.story.stage>=168) {
                if(script.firstSealedDoor()) storyTalk(25495,2001,2003);
                else storyTalk(25495,2004,2004);
                return true;
            }
            if(room.area==4 && id==3507 && script.story.stage<168) return false;
            if(room.area==4 && id==3506) {
                if(script.story.stage<154) {
                    storyTalk(25640,1846,1846);
                    return true;
                }
                if(script.story.stage==154) {
                    sound::hover(false);
                    sound::music(0);
                    playScene(40);
                    if(quit) return true;
                    sound::music(54);
                    storyTalk(25495,1849,1863);
                    if(quit) return true;
                    script.allianceLanding(worldScript,load_asset(archive,mods,17257).bytes);
                    sound::music(0);
                }
            }
            if(room.area==4 && id==3540 && script.story.stage==148) {
                storyTalk(25640,1809,1815);
                if(quit) return true;
                script.falldustArrival(worldScript,false);
            }
            if(room.area==4 && (id==3516 || id==3517) && script.story.stage==147) {
                storyTalk(25640,1808,1808);
                if(quit) return true;
                script.taigaEntry(worldScript);
            }
            if(room.area==17763 && id==2872 && script.story.stage==125) {
                script.tohaiClue(load_asset(archive,mods,17166).bytes,true);
                std::cout<<"Tohai clue exit "<<script.story.stage<<std::endl;
            }
            if(room.area==4 && id==3502 && script.story.stage<129) {
                if(script.story.stage!=128) {
                    storyTalk(25640,1516,1516);
                    return true;
                }
                storyTalk(25640,1517,1519);
                if(quit) return true;
                script.ravineStage(worldScript,129);
            }
            if(room.area==4 && id==3538) {
                if(script.story.stage<119) return false;
                if(script.story.stage==119) {
                    storyTalk(25640,1363,1371);
                    if(quit) return true;
                    script.enterTohai(worldScript);
                }
            }
            if(room.area==4 && id==3539) {
                if(script.story.stage<97) return false;
                if(script.story.stage==97) {
                    storyTalk(25640,1074,1081);
                    if(quit) return true;
                    script.marketStage(worldScript);
                }
            }
            if(room.area==17775 && id==2889 && script.story.stage==117) {
                storyTalk(25603,1319,1319);
                return true;
            }
            if(room.area==17773 && id==2889 && script.story.stage==98) return false;
            if(room.area==4 && id==3536 && script.story.stage>=35)
                route.destination=((script.story.stage>=80 && script.story.stage<=83) || script.story.stage==256 || script.story.stage==257 || script.story.stage==261 || script.story.stage==266 || script.story.stage==269)?Arrival{18197,3518}:Arrival{17569,3536};
            if(room.area==18205 && id==3078 && script.story.stage<35) return false;
            if(script.story.stage==144 && room.area==17571 && id==3565) {
                storyTalk(25589,1791,1791);
                return true;
            }
            if(script.story.stage==142 && ((room.area==17571 && id==3565) ||
                                          (room.area==17589 && id==2839))) {
                const int line=id==3565?1729:1728;
                storyTalk(25589,line,line);
                return true;
            }
            if(room.area==17569 && id==3536 && script.story.stage>=86 && script.story.stage<=92) {
                storyTalk(25588,1001,1001);
                return true;
            }
            if(route.destination.area==4) {
                // Scriptwa 13439 moves actor 741 away without changing SL_FIELD_POS.
                bool astona=script.story.stage==247 && script.story.clearedForts()==1;
                enterWorld(room.area==18197 && id==3518?3536:route.destination.marker,astona);
                if(astona) {
                    storyTalk(25641,2871,2887);
                    if(quit) return true;
                    sound::music(3);
                    storyTalk(25641,2888,2890);
                    if(quit) return true;
                    sound::music(45);
                    script.astonaCallComplete(worldScript);
                }
                if(script.story.stage==253 && script.story.clearedForts()==4) {
                    storyTalk(25641,2968,2970);
                    if(quit) return true;
                    script.fortressStory(worldScript,load_asset(archive,mods,17174).bytes,255);
                }
                if(id==3542 && script.story.stage==209) {
                    storyTalk(25641,2553,2554);
                    if(quit) return true;
                    sound::music(0);
                    if(!playScene(script.gawArrival(worldScript,load_asset(archive,mods,17264).bytes))) return true;
                    sound::music(45);
                    placeDigginsGaw(room,archive,mods);
                    if(room.gawLanded) player.addGawObstacle(room);
                    storyTalk(25641,2555,2556);
                    if(!quit) script.gawLanded(worldScript);
                    return true;
                }
                if(id==3531 && script.story.stage==192) {
                    script.verifySortie(load_asset(archive,mods,17181).bytes);
                    storyTalk(25641,2308,2320);
                    // Both visits to BT06 are scripted cutaways. Only contact
                    // 1885 starts combat, with a fixed terrain argument of 6.
                    if(!quit) storyTalk(25641,2321,2321);
                    if(quit) return true;
                    camp.returnPilot(load_asset(archive,mods,2).bytes,2);
                    storyTalk(25641,2322,2326);
                    if(!quit) storyTalk(25641,2327,2331);
                    if(quit) return true;
                    WorldEncounters fixed;
                    fixed.members=DungeonEvents::defenderTeam(load_asset(archive,mods,2).bytes,
                                                               load_asset(archive,mods,17356).bytes,1885);
                    script.akterPhase(worldScript,193);
                    camp.refresh();
                    fixedContact=1885;
                    startBattle(fixed,6);
                    return true;
                }
                if(id==3508 && script.story.stage==181) {
                    storyTalk(25641,2189,2194);
                    if(quit) return true;
                    script.tunnelPhase(worldScript,183);
                    std::cout<<"America arrival "<<script.story.stage<<" "<<room.area<<std::endl;
                }
                if(id==3543 && script.story.stage==178) {
                    storyTalk(25640,2122,2126);
                    if(quit) return true;
                    auto build=camp.pilotBuild(3);
                    auto extras=suitExtras(script.gameData(),build.parts.data()+6,&camp.tremmie);
                    auto snow=load_village_snow(archive,mods,build,script.story.paint[3],extras);
                    auto prior=player;
                    std::swap(room,snow);
                    player.pos=room.start;
                    player.facing=room.yaw;
                    player.motion=0;
                    sound::music(57);
                    storyTalk(25640,2127,2141);
                    std::swap(room,snow);
                    player=std::move(prior);
                    sound::music(71);
                    if(quit) return true;
                    storyTalk(25640,2142,2142);
                    if(quit) return true;
                    script.villagePhase(worldScript,179);
                    sound::music(1);
                    storyTalk(25640,2143,2143);
                    std::cout<<"Village reunion "<<script.story.stage<<" "<<room.area<<" "<<int(view.inventory.items.at(937))<<std::endl;
                }
                if(id==3506 && script.story.stage>=156 && script.story.stage<=160) {
                    script.allianceExit(true);
                    storyTalk(25640,1888,1890);
                }
                if(id==3507 && script.story.stage==168) {
                    storyTalk(25640,2005,2012);
                    if(!quit) script.alliancePhase(worldScript,169);
                }
                if(id==3538 && script.story.stage==126) {
                    storyTalk(25640,1506,1515);
                    if(!quit) script.ravineStage(worldScript,128);
                    return true;
                }
                if(id==3269 && script.story.stage==113) {
                    storyTalk(25640,1293,1306);
                    if(quit) return true;
                    script.marketReturn(worldScript,114);
                    auto tf=load_asset(archive,mods,17167);
                    room=load_room(archive,mods,{17793,2896},true,0,0,114);
                    player=Player(room);
                    room.objects.clear();
                    cellHero(4758);
                    cellActor(2,4754,19787,20802);
                    cellActor(3,4755,19788,20886);
                    cellActor(4,4756,19789,20970);
                    cellActor(5,4757,19790,21054);
                    cellActor(11,11,19796,21575);
                    storyTalk(25603,1307,1313);
                    if(quit) return true;
                    script.marketReturn(tf.bytes,115);
                    room.objects.clear();
                    cellActor(11,4759,19796,21558);
                    room.worldCell=-1;
                    view.staged.reset();
                    active=player.trigger(room);
                    std::cout<<"Market briefing "<<script.story.stage<<" "<<room.area<<" "<<room.objects.size()<<std::endl;
                    return true;
                }
                if(script.story.stage==94) {
                    storyTalk(25640,1002,1016);
                    if(!quit) script.ticketStage(worldScript,view.inventory);
                    return true;
                }
                if(script.story.stage==67) {
                    storyTalk(25639,710,724);
                    if(quit) return true;
                    script.miningStage(worldScript,69);
                }
                if(script.story.stage==61) {
                    sound::music(44);
                    storyTalk(25639,639,656);
                    if(quit) return true;
                    script.departureStage(worldScript,62);
                    sound::music(45);
                }
                if(id==3536 && script.story.stage==38) {
                    storyTalk(25639,395,405);
                    if(!quit) script.leaveEisengrad(worldScript);
                }
                if(id==3546 && script.story.stage==214) {
                    // Scriptwa 13075..13431. Only the second choice loops.
                    answer=-1;
                    storyTalk(25641,2608,2609);
                    if(quit) return true;
                    if(answer<0) throw std::runtime_error("Missing fort decision");
                    if(answer==1) storyTalk(25641,2610,2610);
                    if(quit) return true;
                    storyTalk(25641,2611,2617);
                    if(quit) return true;
                    do {
                        answer=-1;
                        storyTalk(25641,2618,2621);
                        if(quit) return true;
                        if(answer<0) throw std::runtime_error("Missing Gaw instructions");
                        if(smoke) requestedChoice=0;
                    } while(answer==1);
                    storyTalk(25641,2622,2622);
                    if(!quit) script.fortressDeparture(worldScript);
                }
                if(id==3546 && script.story.stage==8) {
                    storyTalk(25639,92,99);
                    if(!quit) script.finishMarie(archive,mods);
                }
                return true;
            }
            if (!route.destination.area) {
                notice = "World map unavailable";
                until = SDL_GetTicks() + 2500;
                return false;
            }
            auto fade = [&](bool out) {
                if (!script.fade) return;
                for (int i = 1; i <= 8; ++i) {
                    view.render(r, room, player, pilot, frame, nullptr, nullptr,
                                Uint8((out ? i : 8 - i) * 255 / 8));
                    if (!smoke) SDL_Delay(12);
                }
            };
            sound::hover(false);
            sound::play(0x109);
            // FMAP_IventOpenDoor / CloseDoor use rates +4 and -4. The last
            // moving key is at one second in both DN23 door animations.
            auto animateDoor=[&](bool opening) {
                if(!((lostCity(room.area) && id>=3029 && id<=3043) || (dn24(room.area) && id>=3270 && id<=3272) || (dn25(room.area) && (id==3273 || id==3274))) && !(dn23(room.area) && (id==3267 || id==3268)) && !(taiga(room.area) && (id==3070 || id==3071)) && !(dn11(room.area) && id==3069) && !(dn10(room.area) && (id==3066 || id==3067))) return;
                room.movingDoor=id;
                auto start=SDL_GetTicksNS();
                for(int n=0;n<=8;++n) {
                    room.doorTime=(opening?n:8-n)/8.f;
                    view.render(r,room,player,pilot,frame);
                    auto deadline=start+Uint64(n+1)*31250000;
                    auto now=SDL_GetTicksNS();
                    if(!smoke && n<8 && now<deadline) SDL_DelayNS(deadline-now);
                }
                if(!opening) room.movingDoor=0;
            };
            animateDoor(true);
            if(room.area==4 && id==3534 && script.story.stage==12) {
                storyTalk(25639,126,126);
                if(quit) return false;
                sound::music(0);
                playScene(14);
                if(quit) return false;
                sound::music(65);
                storyTalk(25579,129,139);
                if(quit) return false;
                script.finishAngelia(load_asset(archive,mods,17231).bytes);
            }
            bool yard=room.area==4 && id==3546 && script.story.stage==6;
            bool workshop=room.area==5 && id==2938 && script.story.stage==7;
            if(yard) {
                sound::music(44);
                storyTalk(25639,58,67);
                if(quit) return false;
                sound::music(0);
                playScene(8);
                if(quit) return false;
            }
            bool bedroom=room.area==17939 && id==2939 && script.story.stage==20;
            fade(true);
            if(bedroom) {
                sound::music(0);
                playScene(script.beginBedroom(load_asset(archive,mods,17174).bytes,load_asset(archive,mods,17236).bytes));
                if(quit) return false;
            }
            auto next = load_room(archive, mods, route.destination,contactCleared(route.destination.area,script.story.stage),script.story.verdeWins,lostCity(route.destination.area)?script.story.cityWins:dn25(route.destination.area)?script.story.system04Wins:dn13(route.destination.area)?script.story.siegeWins:pirateBase(route.destination.area) && script.story.stage>=52?128u:0u,script.story.stage);
            if(dn23(next.area)) next.system02Flags=script.story.system02;
            if(next.area==17673) {
                if(script.story.samniaSeen || script.story.stage<65 || script.story.stage>84) next.contact={};
                if(script.story.stage>=65 && script.story.stage<=84) {
                    for(unsigned actor:{2u,4u}) {
                        auto it=std::find_if(next.markers.begin(),next.markers.end(),[&](auto& m){return m.id==actor;});
                        if(it==next.markers.end()) throw std::runtime_error("Missing Samnia guest marker");
                        FieldObject guest{};
                        guest.id=actor; guest.modelFile=19785+actor; guest.idleFile=actor==2?20802:20975;
                        guest.pos=it->pos; guest.yaw=it->yaw;
                        next.objects.push_back(guest);
                    }
                    next.worldCell=65;
                }
            }
            if(next.area==17701 && script.story.stage!=65) next.contact={};
            if(next.area==17535 && script.story.dockSeen) next.contact={};
            if(room.area==4 && next.area==1) sound::music(22);
            if(next.area>=5) view.rig.fixed=true;
            Player arriving(next);
            room = std::move(next);
            arriving.pitch = player.pitch;
            arriving.distance = player.distance;
            player = std::move(arriving);
            view.rig.arm = player.distance;
            active = player.trigger(room);
            if(((lostCity(room.area) && id>=3029 && id<=3043) || (dn24(room.area) && id>=3270 && id<=3272) || (dn25(room.area) && (id==3273 || id==3274))) || (dn23(room.area) && (id==3267 || id==3268)) || (taiga(room.area) && (id==3070 || id==3071)) || (dn11(room.area) && id==3069) || (dn10(room.area) && (id==3066 || id==3067))) {
                room.movingDoor=id;
                room.doorTime=1.f;
            }
            fade(false);
            animateDoor(false);
            if(room.area==18207 && script.story.stage==261) {
                storyTalk(25524,3084,3089);
                if(quit) return true;
                script.hangarArrival(load_asset(archive,mods,17147).bytes);
            }
            if(room.area==17939 && script.story.stage==250) {
                storyTalk(25632,2956,2962);
                if(quit) return true;
                script.fortressStory(worldScript,load_asset(archive,mods,17174).bytes,253);
            }
            if(room.area==18175 && script.story.stage>=249 && script.story.diVariable()==224) {
                sound::music(25);
                storyTalk(25508,2651,2678);
                if(quit || !playScene(48)) return true;
                script.verdeReturn(load_asset(archive,mods,17143).bytes,load_asset(archive,mods,17265).bytes);
                room=load_room(archive,mods,{18175,3064},true,0,0,script.story.stage);
                player=Player(room);
                active=player.trigger(room);
                sound::music(0);
                storyTalk(25508,2679,2679);
                if(quit) return true;
                if(script.story.thirdActive()) {
                    int line=script.story.thirdId()==9?2680:script.story.thirdId()==6?2681:
                             script.story.thirdId()==10?2682:0;
                    if(line) storyTalk(25508,line,line);
                }
                if(quit) return true;
                storyTalk(25508,2683,2683);
                if(quit) return true;
            }
            if(room.area==18181 && script.story.stage>=249 && script.story.djVariable()==234) {
                storyTalk(25511,2762,2764);
                if(quit) return true;
                // Scriptdj 1772..1802 enables the diamonds before Li Fang speaks.
                script.dn10Ambush(load_asset(archive,mods,17144).bytes);
                room=load_room(archive,mods,{18181,id},true,0,0,script.story.stage);
                active=player.trigger(room);
                // BMAP 0x6e checks the deployed pilots, not the reserve roster.
                auto deployed=[&](int pilotId) {
                    return script.story.thirdActive() && script.story.thirdId()==pilotId;
                };
                if(deployed(6)) storyTalk(25511,2765,2765);
                else if(deployed(9)) storyTalk(25511,2766,2766);
                if(quit) return true;
                storyTalk(25511,2767,2768);
                if(quit) return true;
                if(deployed(10)) storyTalk(25511,2769,2769);
                else if(deployed(9)) storyTalk(25511,2770,2770);
                if(quit) return true;
            }
            if(room.area==17895 && script.story.stage==206) {
                auto ti=load_asset(archive,mods,17170);
                auto transfer=[&](unsigned area,unsigned marker) {
                    room=load_room(archive,mods,{area,0},true,0,0,script.story.stage);
                    player=Player(room);
                    cellHero(marker);
                    view.staged.reset();
                    active=player.trigger(room);
                };
                cellHero(4758);
                std::erase_if(room.objects,[](auto& o){return o.id==277;});
                cellActor(17,4761,19801,21978);
                sound::music(52);
                storyTalk(25615,2491,2498);
                if(quit) return true;
                fade(true);
                script.digginsHandoff(ti.bytes,view.inventory);
                std::cout<<"Broadcast handoff "<<script.story.stage<<" "<<int(view.inventory.items.at(911))<<std::endl;
                transfer(17897,4759);
                std::erase_if(room.objects,[](auto& o){return o.id==283;});
                cellActor(50,4767,19832,24582);
                room.worldCell=2499;
                fade(false);
                storyTalk(25615,2499,2499);
                if(quit) return true;
                fade(true);
                cellHero(4761);
                fade(false);
                storyTalk(25615,2500,2500);
                if(quit) return true;
                cellHero(4762);
                storyTalk(25615,2501,2503);
                if(quit) return true;
                sound::music(0);
                fade(true);
                if(!playScene(script.digginsFeed(ti.bytes,load_asset(archive,mods,17263).bytes))) return true;
                transfer(17917,4763);
                cellActor(2,4764,19787,20802);
                cellActor(3,4765,19788,20886);
                cellActor(4,4766,19789,20970);
                cellActor(10,4771,19795,21474);
                cellActor(11,4772,19796,21558);
                cellActor(50,4767,19832,24582);
                player.facing=1.570796327f;
                for(auto& actor:room.objects) {
                    if(actor.id==4) actor.yaw=3.141592654f;
                    if(actor.id==10) actor.yaw=-1.570796327f;
                    if(actor.id==50) actor.yaw=0;
                    if(actor.id==2) {
                        auto peer=prisonMark(4772).pos;
                        actor.yaw=std::atan2(peer.x-actor.pos.x,peer.z-actor.pos.z);
                    }
                }
                room.worldCell=2521;
                fade(false);
                storyTalk(25615,2521,2543);
                if(quit) return true;
                fade(true);
                script.digginsReturn(ti.bytes,load_asset(archive,mods,17283).bytes);
                transfer(17897,4763);
                // Scriptti 1214 PLAY_BGM -2 resolves to TMAP CMMV_hbgm_map.
                sound::music(12);
                player.facing=1.570796327f;
                fade(false);
                return true;
            }
            if(room.area==17893 && script.story.stage==199) {
                // Scriptti member 1, entrance at TN09A01.
                cellHero(4753);
                cellActor(2,4754,19787,20802);
                cellActor(3,4755,19788,20886);
                cellActor(4,4756,19789,20970);
                cellActor(10,4757,19795,21474);
                cellActor(11,4758,19796,21558);
                room.worldCell=199;
                view.staged.reset();
                storyTalk(25615,2418,2420);
                if(quit) return true;
                script.digginsArrival(load_asset(archive,mods,17170).bytes);
                view.staged.reset();
                room=load_room(archive,mods,{17893,3542},true,0,0,201);
                player=Player(room);
                cellHero(4753);
                active=player.trigger(room);
                return true;
            }
            if(room.area==17945 && script.story.stage==195) {
                // Scripttn loads six actors at 4753..4758 before the first line.
                cellHero(4753);
                cellActor(2,4754,19787,20802);
                cellActor(3,4755,19788,20886);
                cellActor(4,4756,19789,20970);
                cellActor(10,4757,19795,21474);
                // 0x07 takes actor 11 to 4759, then 0x0d selects 6672.
                cellActor(11,4759,19796,21574);
                // The arrival fade cached this area before the scene actors
                // were placed. Rebuild the cast here and on the same-map reload.
                room.worldCell=195; // D3D11 upload key for the scripted cast.
                view.staged.reset();
                storyTalk(25635,2361,2390);
                if(quit || !playCard(2391)) return true;
                storyTalk(25635,2392,2403);
                if(quit) return true;
                camp.returnPilot(load_asset(archive,mods,2).bytes,10);
                camp.refresh();
                storyTalk(25635,2404,2405);
                if(quit) return true;
                script.gawReunion(load_asset(archive,mods,17175).bytes);
                view.staged.reset();
                room=load_room(archive,mods,{17945,3547},true,0,0,198);
                player=Player(room);
                cellHero(4753);
                active=player.trigger(room);
                std::cout<<"Gaw reunion "<<script.story.stage<<" "<<room.area<<" "<<script.story.vargasHp<<std::endl;
                return true;
            }
            if(room.area==18659 && script.story.stage==190) {
                storyTalk(25571,2299,2300);
                if(quit) return true;
                script.system04Phase(load_asset(archive,mods,17159).bytes,191);
                room=load_room(archive,mods,{18659,id},true,0,script.story.system04Wins,191);
                active=0;
                std::cout<<"Escape reinforcements "<<script.story.stage<<" "<<room.defenders.size()<<std::endl;
                return true;
            }
            if(room.area==18657 && script.story.stage==187) {
                storyTalk(25571,2267,2269);
                if(quit) return true;
                script.system04Phase(load_asset(archive,mods,17159).bytes,188);
                std::cout<<"System04 entry "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(room.area==17829 && script.story.stage==184) {
                auto th=load_asset(archive,mods,17169);
                auto cast=[&](unsigned hero,unsigned host) {
                    room.objects.clear();
                    cellHero(hero);
                    cellActor(2,hero+1,19787,20802);
                    cellActor(4,hero+2,19789,20970);
                    cellActor(10,hero+3,19795,21474);
                    cellActor(19,host,19803,22146);
                    room.worldCell=int(hero);
                    view.staged.reset();
                };
                cast(4753,4758);
                storyTalk(25611,2204,2228);
                if(quit) return true;
                cellHero(4766);
                room.objects.clear();
                cellActor(4,4767,19789,20970);
                room.worldCell=4766;
                view.staged.reset();
                storyTalk(25611,2229,2235);
                if(quit) return true;
                script.unicornPhase(th.bytes,185);
                fade(true);
                room=load_room(archive,mods,{17881,2915},true,0,0,185);
                player=Player(room);
                cast(4754,19);
                fade(false);
                std::cout<<"Headquarters briefing "<<script.story.stage<<" "<<room.area<<std::endl;
                storyTalk(25611,2236,2262);
                if(quit) return true;
                for(auto id:{910,892}) {
                    auto& item=view.inventory.items.at(id);
                    item=uint8_t(std::min(99,int(item)+(id==910?50:1)));
                }
                storyTalk(25611,2263,2265);
                if(quit) return true;
                script.unicornPhase(th.bytes,187);
                room=load_room(archive,mods,{17881,2915},true,0,0,187);
                player=Player(room);
                cellHero(4754);
                view.staged.reset();
                active=player.trigger(room);
                std::cout<<"Headquarters complete "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(tunnel(room.area) && script.story.stage==179) {
                storyTalk(25499,2144,2148);
                if(quit) return true;
                script.tunnelPhase(load_asset(archive,mods,17141).bytes,180);
                std::cout<<"Tunnel entry "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(village(room.area) && script.story.stage>=171 && script.story.stage<=176) {
                auto tj=load_asset(archive,mods,17171);
                auto resetCast=[&](unsigned hero) {
                    // Keep chest indices intact for the animated lid rig.
                    std::erase_if(room.objects,[](auto& obj){return !obj.chest();});
                    cellHero(hero);
                    room.worldCell=int(hero);
                    view.staged.reset();
                };
                if(room.area==17919 && script.story.stage==171) {
                    // The three 0x07 moves finish before message 2029.
                    resetCast(4757);
                    cellActor(2,4758,19787,20802);
                    cellActor(4,4759,19789,20970);
                    storyTalk(25619,2029,2041);
                    if(quit) return true;
                    sound::music(13);
                    script.villagePhase(tj.bytes,172);
                    resetCast(4762);
                    cellActor(2,4763,19787,20802);
                    cellActor(4,4761,19789,20970);
                    storyTalk(25619,2042,2048);
                    if(quit) return true;
                    room=load_room(archive,mods,{17921,2933},true);
                    player=Player(room);
                    resetCast(4755);
                    cellActor(2,4756,19787,20802);
                    cellActor(4,4754,19789,20970);
                    cellActor(46,4757,19828,24246);
                    storyTalk(25619,2049,2062);
                    if(quit) return true;
                    resetCast(4760);
                    cellActor(46,4757,19828,24246);
                    storyTalk(25619,2063,2067);
                    if(quit || !playCard(2068)) return true;
                    resetCast(4762);
                    cellActor(46,4763,19828,24251);
                    storyTalk(25619,2069,2091);
                    if(quit) return true;
                    sound::music(13);
                    script.villagePhase(tj.bytes,174);
                    room=load_room(archive,mods,{17921,2933},true);
                    player=Player(room);
                    cellHero(4768);
                    view.staged.reset();
                    active=player.trigger(room);
                    std::cout<<"Village night "<<script.story.stage<<" "<<room.area<<std::endl;
                    return true;
                }
                if(room.area==17925 && script.story.stage==174 && id==2935) {
                    cellHero(4753);
                    sound::music(0);
                    storyTalk(25619,2094,2107);
                    if(quit || !playCard(2108)) return true;
                    sound::music(69);
                    // Scripttj 0x5d calls TownNaibu_ShukuhakuShuri(0) before removing Tremmie.
                    auto& s=script.story;
                    s.spentTp[0]=s.spentTp[1]=s.spentTp[3]=s.spentTp[8]=0;
                    s.hp=camp.maxFor(0);
                    s.aeonHp=camp.aeon.maxHp(s.aeonUpgrade);
                    s.tremmieHp=camp.tremmie.maxHp(s.tremmieUpgrade);
                    s.halHp=camp.hal.maxHp(s.halUpgrade);
                    script.villagePhase(tj.bytes,176);
                    camp.refresh();
                    storyTalk(25619,2109,2109);
                    if(quit) return true;
                    sound::music(13);
                    storyTalk(25619,2110,2110);
                    active=player.trigger(room);
                    std::cout<<"Village dawn "<<script.story.stage<<" "<<room.area<<" "<<script.story.tremmieJoined()<<std::endl;
                    return true;
                }
                if(room.area==17921 && script.story.stage==176) {
                    resetCast(4764);
                    cellActor(46,4766,19828,24246);
                    storyTalk(25619,2112,2115);
                    if(quit) return true;
                    sound::music(70);
                    storyTalk(25619,2116,2116);
                    if(quit) return true;
                    sound::music(13);
                    view.inventory.items.at(937)=1;
                    storyTalk(25619,2117,2120);
                    if(quit) return true;
                    script.villagePhase(tj.bytes,178);
                    room=load_room(archive,mods,{17921,2935},true);
                    player=Player(room);
                    cellHero(4764);
                    view.staged.reset();
                    active=player.trigger(room);
                    std::cout<<"Village key "<<script.story.stage<<" "<<room.area<<" "<<int(view.inventory.items.at(937))<<std::endl;
                    return true;
                }
            }
            if(room.area==17733 && script.story.stage==124) {
                auto residents=std::move(room.objects);
                room.objects.clear();
                cellHero(4764);
                cellActor(11,4765,19796,21558);
                auto& v=room.objects.back();
                player.facing=std::atan2(v.pos.x-player.pos.x,v.pos.z-player.pos.z);
                v.yaw=std::atan2(player.pos.x-v.pos.x,player.pos.z-v.pos.z);
                storyTalk(25599,1484,1491);
                if(quit) return true;
                script.tohaiCourtyard(load_asset(archive,mods,17166).bytes);
                room.objects=std::move(residents);
                room.worldCell=-1;
                view.staged.reset();
                active=player.trigger(room);
                std::cout<<"Tohai courtyard "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(room.area==17733 && script.story.stage==122) {
                room.objects.clear();
                cellHero(4755);
                cellActor(7,4753,19792,21222);
                cellActor(11,4754,19796,21558);
                storyTalk(25599,1421,1424);
                if(quit) return true;
                cellHero(4756);
                storyTalk(25599,1425,1436);
                if(quit) return true;
                view.staged.reset();
                playScene(38);
                if(quit) return true;
                room.objects.clear();
                cellHero(4759);
                cellActor(7,4757,19792,21222);
                cellActor(11,4758,19796,21558);
                storyTalk(25599,1440,1463);
                if(quit) return true;
                script.tohaiMeeting(load_asset(archive,mods,17166).bytes,load_asset(archive,mods,17255).bytes);
                room=load_room(archive,mods,{17765,2880},true,0,0,123);
                player=Player(room);
                cellHero(4756);
                active=player.trigger(room);
                view.staged.reset();
                std::cout<<"Tohai meeting "<<script.story.stage<<" "<<room.area<<std::endl;
                room.objects.clear();
                cellHero(4758);
                cellActor(11,4757,19796,21558);
                cellActor(191,4753,19973,20437);
                cellActor(192,4754,19974,20437);
                cellActor(201,4760,19983,20437);
                cellActor(190,4761,19972,20437);
                storyTalk(25599,1464,1472);
                if(quit) return true;
                // Scriptte requests 4764, absent from the MAP. Command 3046 places the player at NPC marker 4757.
                room=load_room(archive,mods,{17767,3615},true,0,0,123);
                player=Player(room);
                room.objects.clear();
                cellHero(4757);
                cellActor(11,4756,19796,21558);
                cellActor(49,4753,19831,24503);
                cellActor(191,4754,19973,20437);
                cellActor(192,4755,19974,20437);
                storyTalk(25599,1473,1483);
                if(quit) return true;
                script.tohaiManor(load_asset(archive,mods,17166).bytes);
                room=load_room(archive,mods,{17767,3615},true,0,0,124);
                player=Player(room);
                cellHero(4757);
                active=player.trigger(room);
                view.staged.reset();
                std::cout<<"Tohai manor "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(room.area==17775 && script.story.stage==117 && script.stayedAtInn()) {
                room.objects.clear();
                cellHero(4763);
                cellActor(2,4772,19787,20802);
                cellActor(4,4769,19789,20970);
                cellActor(5,4768,19790,21054);
                for(auto& obj:room.objects)
                    obj.yaw=std::atan2(player.pos.x-obj.pos.x,player.pos.z-obj.pos.z);
                storyTalk(25603,1320,1342);
                if(quit) return true;
                script.fritzLetter(load_asset(archive,mods,17167).bytes,view.inventory);
                camp.refresh();
                room=load_room(archive,mods,{17775,2891},true,0,0,118);
                player=Player(room);
                view.staged.reset();
                active=player.trigger(room);
                std::cout<<"Market letter "<<script.story.stage<<" "<<room.area<<" "
                         <<int(view.inventory.items[933])<<" "<<script.story.reserve<<" "<<script.story.credits<<std::endl;
                return true;
            }
            if(room.area==17779 && script.story.stage==115) {
                cellHero(4753);
                cellActor(3,4756,19788,20886);
                auto& fritz=room.objects.back();
                fritz.yaw=std::atan2(player.pos.x-fritz.pos.x,player.pos.z-fritz.pos.z);
                player.facing=std::atan2(fritz.pos.x-player.pos.x,fritz.pos.z-player.pos.z);
                storyTalk(25603,1314,1318);
                if(quit) return true;
                script.marketReturn(load_asset(archive,mods,17167).bytes,117);
                room.objects.pop_back();
                room.worldCell=-1;
                view.staged.reset();
                active=player.trigger(room);
                std::cout<<"Market Fritz "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(room.area==18653 && id==3272 && script.story.stage==109) {
                storyTalk(25567,1228,1229);
                if(quit) return true;
                playScene(31);
                if(quit) return true;
                storyTalk(25567,1230,1235);
                if(!quit) script.dn24Cutaway(load_asset(archive,mods,17158).bytes,
                                            load_asset(archive,mods,17248).bytes);
                std::cout<<"DN24 cutaway "<<id<<" "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(room.area==18651 && id==3271 && script.story.stage==108) {
                storyTalk(25567,1217,1227);
                if(!quit) script.dn24Arrival(load_asset(archive,mods,17158).bytes);
                std::cout<<"DN24 arrival "<<id<<" "<<script.story.stage<<" "<<room.area<<std::endl;
                return true;
            }
            if(room.area==17939 && script.story.stage==95) {
                blackTicket();
                return true;
            }
            if(room.area==18041 && id==3506 && script.story.stage>=156 && script.story.stage<=160) {
                storyTalk(25495,1891,1893);
                script.allianceExit(false);
                return true;
            }
            if(room.area==18061 && script.story.stage==157) {
                storyTalk(25495,1877,1887);
                if(!quit) script.alliancePhase(load_asset(archive,mods,17140).bytes,160);
                return true;
            }
            if(room.area==18065 && script.story.stage==160) {
                storyTalk(25495,1894,1896);
                if(quit || !playScene(41)) return true;
                storyTalk(25495,1897,1904);
                if(quit) return true;
                WorldEncounters fixed;
                fixed.members=script.allianceTeam(load_asset(archive,mods,17258).bytes,
                                                  load_asset(archive,mods,18066).bytes);
                fixedContact=907;
                startBattle(fixed,18,true);
                storyTalk(25469,1905,1908,&roaming);
                return true;
            }
            if(room.area==18049 && id==3019 && script.story.stage==165) {
                if(!playScene(44)) return true;
                storyTalk(25495,1968,1968);
                storyTalk(25495,1969,1979);
                if(quit) return true;
                auto door=load_room(archive,mods,{18063,3019},true);
                room=std::move(door);
                player=Player(room);
                storyTalk(25495,1980,1988);
                if(quit) return true;
                room=load_room(archive,mods,{18049,3019},true);
                player=Player(room);
                active=player.trigger(room);
                storyTalk(25495,1989,2000);
                if(!quit) script.alliancePhase(load_asset(archive,mods,17140).bytes,168);
                return true;
            }
            if(room.area==18041 && script.story.stage==155 && id==3506) {
                storyTalk(25495,1864,1868);
                if(quit) return true;
                script.allianceEntry(load_asset(archive,mods,17140).bytes);
                std::cout<<"Alliance entry "<<script.story.stage<<" "<<room.area<<" "<<room.objects.size()<<std::endl;
                return true;
            }
            if(room.area==17823 && script.story.stage==150 && id==2905) {
                auto residents=std::move(room.objects);
                auto residentCell=room.worldCell;
                room.objects.clear();
                cellHero(4756);
                cellActor(2,4757,19787,20807);
                cellActor(4,4758,19789,20975);
                cellActor(5,4759,19790,21054);
                cellActor(9,4755,19794,21395);
                cellActor(8,4754,19793,21307);
                cellActor(25,4753,19809,22655);
                storyTalk(25607,1818,1826);
                // Variable 7 == 1 branches from 1109 back to 1040 (line 1827).
                do {
                    answer=-1;
                    storyTalk(25607,1827,1830);
                    if(smoke) requestedChoice=0;
                } while(!quit && answer==1);
                if(!quit) storyTalk(25607,1831,1841);
                room.objects=std::move(residents);
                room.worldCell=residentCell;
                view.staged.reset();
                if(quit) return true;
                script.falldustBriefing(load_asset(archive,mods,17168).bytes);
                cellHero(4762);
                sound::music(45);
                active=player.trigger(room);
                std::cout<<"Falldust briefing "<<script.story.stage<<" "<<room.area<<" "<<script.story.credits<<std::endl;
                return true;
            }
            if(room.area==17803 && script.story.stage==149) {
                auto residents=std::move(room.objects);
                room.objects.clear();
                cellHero(4756);
                cellActor(2,4757,19787,20802);
                cellActor(4,4758,19789,20970);
                cellActor(5,4759,19790,21054);
                cellActor(9,4755,19794,21429);
                // The renderer keys geometry by area and worldCell. The five
                // visitors have a different joint layout from the resident NPCs.
                auto residentCell=room.worldCell;
                room.worldCell=1816;
                view.staged.reset();
                storyTalk(25607,1816,1817);
                room.worldCell=residentCell;
                room.objects=std::move(residents);
                view.staged.reset();
                if(quit) return true;
                script.falldustArrival(load_asset(archive,mods,17168).bytes,true);
                active=player.trigger(room);
                std::cout<<"Falldust arrival "<<script.story.stage<<" "<<room.area<<" "<<script.story.credits<<std::endl;
                return true;
            }
            if(room.area==17599 && script.story.stage==144) {
                auto count=room.objects.size();
                cellHero(4754);
                storyTalk(25589,1776,1776);
                if(quit) return true;
                sound::music(17);
                cellHero(4760);
                storyTalk(25589,1777,1778);
                if(quit) return true;
                cellHero(4755);
                storyTalk(25589,1779,1779);
                if(quit) return true;
                cellActor(9,4759,19794,21390);
                storyTalk(25589,1780,1780);
                if(quit) return true;
                room.objects.pop_back();
                cellActor(9,4756,19794,21429);
                storyTalk(25589,1781,1787);
                if(quit) return true;
                room.objects.resize(count);
                storyTalk(25589,1788,1789);
                if(quit) return true;
                sound::music(70);
                storyTalk(25589,1790,1790);
                sound::music(0);
                if(quit) return true;
                script.hangarGift(load_asset(archive,mods,17164).bytes);
                room.worldCell=-1;
                view.staged.reset();
                active=player.trigger(room);
                std::cout<<"Hangar gift "<<script.story.stage<<" "<<room.area<<" "<<script.story.gundamStored()<<std::endl;
                return true;
            }
            if((room.area==17571 && script.story.stage==138) ||
               (room.area==17607 && script.story.stage==139) ||
               (room.area==17635 && script.story.stage==88) ||
               (room.area==17653 && script.story.stage==89) ||
               (room.area==17589 && script.story.stage==91) ||
               (room.area==17607 && script.story.stage==92)) {
                palaceEvent();
                return true;
            }
            if(room.area==17611 && id==2841 && script.story.stage==86) {
                auto marker=[&](unsigned n) {
                    for(auto m:room.markers) if(m.id==n) return m;
                    throw std::runtime_error("Missing corridor marker");
                };
                // Scripttc 2402 ends the entrance walk at marker 4754.
                player.pos=marker(4754).pos;
                player.facing=marker(4754).yaw;
                player.motion=0;
                FieldObject guest{};
                guest.id=5; guest.modelFile=19790; guest.idleFile=21071;
                guest.pos=marker(4755).pos; guest.yaw=marker(4755).yaw;
                room.objects.push_back(guest);
                storyTalk(25588,931,944);
                room.objects.pop_back();
                room.worldCell=-1;
                view.staged.reset();
                if(!quit) script.finishCorridor(load_asset(archive,mods,17164).bytes);
                active=player.trigger(room);
                return true;
            }
            if(room.area==17991 && script.story.stage==71) {
                storyTalk(25479,756,778);
                if(!quit) script.miningStage(load_asset(archive,mods,17136).bytes,73);
                return true;
            }
            if(room.area==17981 && script.story.stage==69) {
                storyTalk(25479,726,733);
                if(!quit) script.miningStage(load_asset(archive,mods,17136).bytes,70);
                return true;
            }
            if(room.area==17671 && script.story.stage==64) {
                storyTalk(25595,666,678);
                if(quit) return true;
                script.departureStage(load_asset(archive,mods,17165).bytes,65);
                active=player.trigger(room);
                return true;
            }
            if(room.area==6 && script.story.stage==63) {
                storyTalk(25595,661,665);
                if(quit) return true;
                script.departureStage(load_asset(archive,mods,17165).bytes,64);
                active=player.trigger(room);
                return true;
            }
            if(room.area==18645 && script.story.stage==54) {
                storyTalk(25563,552,552);
                if(quit || !playScene(23)) return true;
                storyTalk(25563,553,556);
                if(!quit) script.system02Stage(load_asset(archive,mods,17157).bytes,55);
                return true;
            }
            if(room.area==17531 && script.story.stage==40) {
                storyTalk(25583,413,419);
                if(quit) return false;
                script.portArrival(load_asset(archive,mods,17163).bytes);
                // Scripttb reloads map 25 with marker -2 after the party disperses.
                room=load_room(archive,mods,{17531,3535},true);
                for(auto& marker:room.markers) if(marker.id==4759) { room.start=marker.pos; room.yaw=marker.yaw; }
                player=Player(room);
                active=player.trigger(room);
                return true;
            }
            if(room.area==17607 && script.story.stage==52) {
                storyTalk(25587,523,544);
                if(!quit) {
                    script.halSupplies(load_asset(archive,mods,17164).bytes,view.inventory);
                    camp.refresh();
                }
                return true;
            }
            if(room.area==17607 && script.story.stage==35) {
                storyTalk(25587,353,376);
                if(!quit) script.halOffice(load_asset(archive,mods,17164).bytes);
                return true;
            }
            if(room.area==18175 && script.verdeBossReady()) {
                startVerdeReturn();
                return true;
            }
            if(room.area==18175 && script.story.stage==24 && script.story.verdeWins==31) {
                storyTalk(25507,259,260);
                if(!quit) startVerdeBoss();
                return true;
            }
            if(bedroom) {
                storyTalk(25631,204,227);
                if(quit) return false;
                script.finishBedroom(load_asset(archive,mods,17174).bytes);
            }
            if(room.area==17953 && script.story.stage==15) {
                storyTalk(25475,155,158);
                if(quit) return false;
                script.enterMoonArk(load_asset(archive,mods,17135).bytes);
            }
            if(room.area==17505 && script.story.stage==28) {
                storyTalk(25579,281,294);
                if(quit) return false;
                script.oxReward(load_asset(archive,mods,17162).bytes);
                camp.refresh();
            }
            if(room.area==17505 && script.story.stage==22) {
                auto town=load_asset(archive,mods,17162);
                answer=-1;
                storyTalk(25579,229,237);
                if(quit) return false;
                int reply=script.oxReply(town.bytes,answer);
                storyTalk(25579,reply,243);
                if(quit) return false;
                script.finishAngelia(town.bytes);
                if(smoke) std::cout<<"Ox choice "<<answer<<" "<<reply<<" "<<script.story.stage<<std::endl;
            }
            if(room.area==17505 && script.story.stage==13) {
                storyTalk(25579,140,153);
                if(quit) return false;
                script.finishAngelia(load_asset(archive,mods,17162).bytes);
            }
            if(yard) {
                storyTalk(25631,68,68);
                if(quit) return false;
                script.finishMarie(archive,mods);
            } else if(workshop) {
                storyTalk(25631,69,74);
                if(quit) return false;
                sound::music(0);
                playScene(9);
                if(quit) return false;
                playScene(10);
                if(quit) return false;
                sound::music(48);
                storyTalk(25631,83,91);
                if(quit) return false;
                script.finishMarie(archive,mods);
            }
            notice = nullptr;
            until = 0;
            return true;
        }
        return false;
    };
    auto rescue=[&] {
        sound::hover(false);
        sound::music(0);
        script.beginRescue(load_asset(archive,mods,17214).bytes);
        playScene(script.rescueScene(load_asset(archive,mods,17234).bytes));
        if(quit) return;
        auto second=load_asset(archive,mods,17235);
        playScene(script.rescueScene(second.bytes));
        if(quit) return;
        playCard(script.rescueCard(second.bytes));
        if(quit) return;
        room=load_room(archive,mods,{17939,2938},true);
        player=Player(room);
        active=player.trigger(room);
        view.rig.fixed=true;
        view.rig.arm=player.distance;
        view.staged.reset();
        sound::music(48);
        storyTalk(25631,194,201);
        if(!quit) script.finishRescue(load_asset(archive,mods,17174).bytes);
    };
    if(resume && script.story.stage==84) {
        halRescue();
        if(quit) return FieldExit::Quit;
    }
    if(resume && script.story.stage==18) {
        rescue();
        if(quit) return FieldExit::Quit;
    }
    if(resume && script.story.stage==26) {
        storyTalk(25507,262,279);
        if(quit) return FieldExit::Quit;
        script.finishGouf(load_asset(archive,mods,17195).bytes);
    }
    if(resume && room.area==18175 && script.verdeBossReady()) startVerdeReturn();
    if(resume && room.area==18175 && script.story.stage==24 && script.story.verdeWins==31) {
        storyTalk(25507,259,260);
        if(quit) return FieldExit::Quit;
        startVerdeBoss();
    }
    auto fileInput=[&](unsigned pad) {
        auto result=saveMenu.input(slot,pad);
        if(!smoke && result!=SaveMenu::Waiting) {
            saveMenu.fade(r,font,false);
            // func_0056B778 returns to the map with SWEF_FadeIn(0x30,1,0).
            for(int alpha=255;alpha>0;alpha-=0x30) {
                view.render(r,room,player,pilot,0.f,nullptr,nullptr,Uint8(alpha));
                SDL_Delay(16);
            }
        }
        if(result==SaveMenu::Done) {
            sound::play(0x103);
            if(prompt) prompt->lines={"Game saved."};
            else { notice="Game saved."; until=SDL_GetTicks()+2500; }
        } else if(result==SaveMenu::Cancel) prompt.reset();
    };
    auto chooseFile=[&] {
        saveMenu.open(r,archive,mods,checkpoint());
        if(!smoke) saveMenu.fade(r,font,true);
        if(smoke) {
            fileInput(0x40);
            fileInput(0x40);
            if(saveMenu.step==SaveMenu::Confirm) { fileInput(0x1000); fileInput(0x40); }
            if(saveMenu.step!=SaveMenu::Closed) throw std::runtime_error("Save file selection failed");
        }
    };
    auto flyToMarie=[&] {
        script.departDiggins(worldScript);
        encounters={};
        player.motion=0;
        auto ship=[&](Point position,float heading) {
            int cell=cellAt(position.x,position.z);
            if(!room.gawFlight || cell!=room.worldCell) {
                auto next=field::load_overworld(archive,mods,cell,3542);
                placeDigginsGaw(next,archive,mods,true);
                room=std::move(next);
            }
            player.pos=position;
            player.facing=heading;
        };
        auto animate=[&](Point end,int ticks,float heading,bool fadeOut=false,bool fadeIn=false) {
            auto from=player.pos;
            auto start=SDL_GetTicksNS();
            for(int t=1;t<=ticks;++t) {
                if(smoke && t!=ticks && t!=ticks/2) continue;
                SDL_Event event;
                while(!smoke && prefs::poll(&event)) if(event.type==SDL_EVENT_QUIT) { quit=true; return; }
                float f=float(t)/ticks;
                ship({from.x+(end.x-from.x)*f,from.y+(end.y-from.y)*f,from.z+(end.z-from.z)*f},heading);
                int fade=fadeOut?std::max(0,t-ticks+10):fadeIn?std::max(0,10-t):0;
                view.render(r,room,player,pilot,1.f/30,nullptr,nullptr,Uint8(255*fade/10));
                if(!smoke) {
                    auto next=start+t*1000000000ull/30,now=static_cast<unsigned long long>(SDL_GetTicksNS());
                    if(next>now) SDL_DelayNS(next-now);
                }
            }
        };
        auto travel=[&](float x,float z) {
            float dx=x-player.pos.x,dz=z-player.pos.z;
            // NPC 741 move speed at 0x595d00 in the flight captures.
            animate({x,37,z},int(std::ceil(std::hypot(dx,dz)/2.9622856f)),std::atan2(dx,dz));
        };
        ship(Room::digginsGaw,0);
        sound::music(0);
        animate({6328,37,1066},36,0);
        if(quit) return;
        storyTalk(25641,2558,2559);
        if(quit) return;
        // Scriptwa 12880 starts toward 6000, waits 60 ticks and cuts
        // across the map with 0x7e before the blocking 0x5b legs.
        animate({6328-60*2.9622856f,37,1066},60,-DirectX::XM_PIDIV2,true);
        if(quit) return;
        ship({1642,37,958},-DirectX::XM_PIDIV2);
        animate({1371,37,958},92,-DirectX::XM_PIDIV2,false,true);
        if(quit) return;
        storyTalk(25641,2560,2575);
        if(quit) return;
        travel(290,1072);
        if(quit) return;
        animate({290,1.3f,1072},36,0,true);
        if(quit) return;
        script.returnToMarie(worldScript);
        room=load_room(archive,mods,{5,0},true,0,0,211);
        player=Player(room);
        view.rig={}; view.rig.fixed=true; view.staged.reset();
        cellHero(4764);
        room.objects.clear();
        cellActor(2,4758,19787,20802);
        cellActor(3,4759,19788,20886);
        cellActor(4,4760,19789,20970);
        cellActor(10,4761,19795,21474);
        cellActor(11,4765,19796,21558);
        room.objects[0].yaw=0;
        room.objects[1].yaw=-3*DirectX::XM_PI/4;
        room.objects[2].yaw=-DirectX::XM_PIDIV2;
        sound::music(44);
        storyTalk(25632,2576,2584);
        if(quit) return;
        script.marieYard(load_asset(archive,mods,17174).bytes);
        room=load_room(archive,mods,{5,0},true,0,0,213);
        player=Player(room);
        cellHero(4764);
        view.staged.reset();
        active=player.trigger(room);
        notice=nullptr;
    };
    // BMAP box steps 1/3/4. Keep the prompt separate from the award:
    // the player may decline, and a failed grant must preserve the tool.
    std::deque<Page> boxPages;
    unsigned protectedBox=0;
    auto showBoxPages=[&](std::deque<Page> pages) {
        prompt=std::move(pages.front());
        pages.pop_front();
        boxPages=std::move(pages);
    };
    auto field_key = [&](SDL_Keycode key) {
        if(flight!=Flight::Ground) {
            if(flight==Flight::Cruise && key==SDLK_Z) {
                if(auto y=shipHeight(room.landing,player.pos)) {
                    // func_0051D948 tests kind 1 to authorize landing (8),
                    // then takes the higher of kind 0 and kind 1 (10).
                    if(auto ground=shipHeight(room.floor,player.pos); ground && *ground<=player.pos.y+2)
                        *y=std::max(*y,*ground);
                    touchdown={player.pos.x,*y,player.pos.z};
                    flight=Flight::Descend;
                }
            }
            // During Scriptwa PC 394 the scripted descent owns input.
            // func_00522720 only accepts Cross outside mode 1.
            return false;
        }
        if(saveMenu.step!=SaveMenu::Closed) {
            fileInput(key==SDLK_Z || key==SDLK_ESCAPE?0x20:
                      key==SDLK_RETURN || key==SDLK_SPACE || key==SDLK_X?0x40:
                      key==SDLK_UP || key==SDLK_W || key==SDLK_LEFT || key==SDLK_A?0x1000:
                      key==SDLK_DOWN || key==SDLK_S || key==SDLK_RIGHT || key==SDLK_D?0x4000:0);
            return false;
        }
        if(switching) {
            auto oldReserve=script.story.reserve,oldThird=script.story.thirdSlot;
            camp.input(key);
            if(camp.mode!=Camp::Switch) {
                switching=false;
                camp.mode=Camp::Closed;
                if(oldReserve!=script.story.reserve || oldThird!=script.story.thirdSlot) {
                    auto team=firstBattle(script.gameData(),battleLogic,battleRoster,script.durability,initialTeam.terrain,&script.story,&camp.exclusions);
                    team.modelFlags=modelFlags;
                    team.player.hp=initialTeam.player.hp;
                    team.balance=initialTeam.balance;
                    team.stock=initialTeam.stock;
                    initialTeam=std::move(team);
                    restartBattle();
                    view.arena.reset();
                } else roaming.resetWheel();
            }
            return false;
        }
        if(key==SDLK_RETURN || key==SDLK_SPACE || key==SDLK_X) {
            if(!script.pages.empty() && view.finishText(script.pages.front())) return false;
            if(prompt && view.finishText(*prompt)) return false;
        }
        if (smoke && !script.pages.empty() && script.pages.front().menu!=&roaming) {
            const auto& p=script.pages.front();
            std::cout<<"INPUT "<<SDL_GetKeyName(key)<<" "<<p.messageId<<" "
                     <<(p.menu?int(p.menu->step):-1)<<" "<<(p.menu?p.menu->selected:-1)<<"\n";
        }
        if (!script.pages.empty()) {
            bool confirm = key == SDLK_RETURN || key == SDLK_SPACE || key == SDLK_X;
            if (auto* menu = script.pages.front().menu) {
                u16 pad = confirm ? 0x40 : key == SDLK_Z ? 0x20 :
                    key == SDLK_UP || key == SDLK_W ? 0x1000 : key == SDLK_DOWN || key == SDLK_S ? 0x4000 :
                    key == SDLK_LEFT || key == SDLK_A ? 0x8000 : key == SDLK_RIGHT || key == SDLK_D ? 0x2000 : 0;
                if(menu==&roaming && menu->step==BattleMenu::Commands) {
                    if(key==SDLK_TAB) pad=0x80;
                    if(key==SDLK_Q) pad=4;
                    if(key==SDLK_E) pad=8;
                }
                if(menu==&roaming && menu->step==BattleMenu::Pending && confirm &&
                   (fixedContact==910 || fixedContact==911 || fixedContact==912) && !menu->defeated()) {
                    // Scriptbt 6 checks the remaining HP percentage at the turn boundary.
                    if(!fortressHalf && menu->turn.enemies[2].hp*2<=initialTeam.opponents[2].hp) {
                        fortressHalf=true;
                        if(fixedContact==910) { storyTalk(25469,2793,2795,menu); script.reznerPhase(239); }
                        else if(fixedContact==912) { storyTalk(25469,3047,3052,menu); script.setStage(260); }
                        else storyTalk(25469,4122,4122,menu);
                    }
                    if(!quit && fixedContact==910 && menu->won()) { storyTalk(25469,2796,2802,menu); script.reznerPhase(240); }
                    if(quit) return true;
                }
                if (pad && menu->input(pad)) {
                    if(tool.mode==dev::Battle) return true;
                    if(menu==&roaming) {
                        if(sound::currentMusic()==(resultSong?resultSong:battleSong)) sound::music(fieldSong);
                        if(menu->won()) {
                            auto& state=script.story;
                            for(int who=0;who<3;++who) {
                                auto& start=initialTeam.ally(who);
                                if(start.id==0xffff) continue;
                                auto& end=who==2?menu->turn.third:who?menu->turn.partner:menu->turn.player;
                                if(end.tp<start.tp) state.spentTp.at(start.id)+=start.tp-end.tp;
                            }
                            state.hp=uint16_t(menu->turn.player.hp);
                            view.inventory.items[852]=uint8_t(menu->setup.stock[0]);
                            view.inventory.items[858]=uint8_t(menu->setup.stock[1]);
                            if(menu->setup.paired()) state.fritzHp=uint16_t(menu->turn.partner.hp);
                            if(menu->setup.recruited()) state.thirdHp()=uint16_t(menu->turn.third.hp);
                            unsigned ko=state.hp?0:1;
                            if(menu->setup.paired() && !state.fritzHp) ko|=1u<<2;
                            if(menu->setup.recruited() && !state.thirdHp()) ko|=1u<<state.thirdId();
                            script.awardExperience(menu->setup.experience,menu->turn.rng,ko);
                            state.addCredits(menu->setup.credits);
                            // US sento func_0051D7E0 state 0x29 awards EXP before raising KO suits to 1 HP.
                            if(!state.hp) state.hp=1;
                            if(menu->setup.paired() && !state.fritzHp) state.fritzHp=1;
                            if(menu->setup.recruited() && !state.thirdHp()) state.thirdHp()=1;
                            if(verdeBoss) {
                                storyTalk(25507,262,279,menu);
                                if(!quit) script.finishGouf(load_asset(archive,mods,17195).bytes);
                            }
                            if(fixedContact==1885) {
                                storyTalk(25641,2332,2352);
                                if(!quit) {
                                    script.akterPhase(worldScript,194);
                                    sound::music(45);
                                }
                            } else if(fixedContact==1462) {
                                storyTalk(25469,603,606,menu);
                                if(!quit) {
                                    room=load_room(archive,mods,{18183,3067},true);
                                    auto marker=std::find_if(room.markers.begin(),room.markers.end(),[](auto& m){return m.id==4757;});
                                    if(marker==room.markers.end()) throw std::runtime_error("Missing Tremmie return marker");
                                    player=Player(room);
                                    player.pos=marker->pos;
                                    player.facing=marker->yaw;
                                    active=player.trigger(room);
                                    answer=-1;
                                    storyTalk(25511,607,630);
                                    if(!quit) storyTalk(25511,answer?631:633,633);
                                    if(!quit) script.tremmieStage(load_asset(archive,mods,17144).bytes,60);
                                    sound::music(0);
                                }
                            } else if(hangarPatrol(fixedContact)) {
                                auto dm=load_asset(archive,mods,17147);
                                script.hangarVictory(dm.bytes,fixedContact);
                                if(fixedContact==1554) {
                                    storyTalk(25524,3104,3111);
                                    script.hangarDebrief(dm.bytes);
                                }
                                room=load_room(archive,mods,{room.area,0},true,0,state.siegeWins,state.stage);
                                active=player.trigger(room);
                            } else if(fixedContact==1545) {
                                state.dkProgress|=Story::EisengradGuard;
                                room=load_room(archive,mods,{room.area,0},true,0,state.siegeWins,state.stage);
                                active=player.trigger(room);
                            } else if(siegeFight(fixedContact)) {
                                script.siegeVictory(load_asset(archive,mods,17147).bytes,fixedContact);
                                room=load_room(archive,mods,{room.area,0},true,0,state.siegeWins,state.stage);
                                active=player.trigger(room);
                                if(state.stage==84) storyTalk(25523,891,895);
                            } else if(fixedContact==1335) {
                                storyTalk(25469,794,797,menu);
                                if(!quit) {
                                    script.miningStage(load_asset(archive,mods,17282).bytes,75);
                                    sound::music(61);
                                    storyTalk(25479,798,804);
                                }
                                if(!quit) storyTalk(25479,805,810);
                                if(!quit) {
                                    script.miningStage(load_asset(archive,mods,17136).bytes,79);
                                    room=load_room(archive,mods,{17999,0},true,0,0,state.stage);
                                    active=player.trigger(room);
                                }
                            } else if(fixedContact==1337) {
                                if(!quit) storyTalk(25483,1603,1610);
                                if(!quit) storyTalk(25483,1611,1629);
                                if(!quit) {
                                    script.kowloonVictory(load_asset(archive,mods,17191).bytes,load_asset(archive,mods,17137).bytes);
                                    storyTalk(25483,1630,1634);
                                }
                                if(!quit) enterWorld(3502);
                            } else if(allianceFight(fixedContact)) {
                                unsigned removed=unsigned(room.worldCell)|allianceBit(fixedContact);
                                room=load_room(archive,mods,{room.area,0},true,0,removed,state.stage);
                                active=player.trigger(room);
                                if(fixedContact==1369 && state.stage==156) {
                                    storyTalk(25495,1869,1876);
                                    if(!quit) script.alliancePhase(load_asset(archive,mods,17140).bytes,157);
                                }
                            } else if(fixedContact==913) {
                                script.hangarBossReturn(load_asset(archive,mods,17147).bytes);
                                room=load_room(archive,mods,{18221,4756},true,0,state.siegeWins,state.stage);
                                player=Player(room);
                                storyTalk(25525,3129,3135);
                                active=player.trigger(room);
                            } else if(fixedContact==912) {
                                storyTalk(25524,3053,3081);
                                if(!quit) {
                                    script.devilReturn(load_asset(archive,mods,17198).bytes,load_asset(archive,mods,17147).bytes);
                                    room=load_room(archive,mods,{18205,4753},true,0,state.siegeWins,state.stage);
                                    player=Player(room);
                                    storyTalk(25524,3082,3083);
                                    active=player.trigger(room);
                                }
                            } else if(fixedContact==911) {
                                storyTalk(25519,2858,2869);
                                if(!quit) {
                                    script.finishFortress(911,load_asset(archive,mods,17197).bytes);
                                    room=load_room(archive,mods,{18193,3071},true,0,0,state.stage);
                                    player=Player(room);
                                    active=player.trigger(room);
                                }
                            } else if(fixedContact==910) {
                                auto tm=load_asset(archive,mods,17174);
                                room=load_room(archive,mods,{17939,2938},true,0,0,state.stage);
                                player=Player(room);
                                storyTalk(25632,2803,2807);
                                if(!quit && state.thirdId()==10) storyTalk(25632,2808,2808);
                                else if(!quit && state.thirdId()==6) storyTalk(25632,2809,2809);
                                if(!quit) storyTalk(25632,2810,2822);
                                if(!quit && playCard(2823)) storyTalk(25632,2824,2835);
                                if(!quit) {
                                    script.finishFortress(910,tm.bytes);
                                    state.gawBerth={211.f,0.f,1070.f};
                                    active=player.trigger(room);
                                }
                            } else if(fixedContact==908) {
                                storyTalk(25508,2691,2703);
                                if(!quit) {
                                    script.finishVerdeReturn(load_asset(archive,mods,17143).bytes);
                                    room=load_room(archive,mods,{18175,0},true,0,0,state.stage);
                                    active=player.trigger(room);
                                }
                            } else if(fixedContact==909) {
                                script.ravenVictory();
                                sound::music(47);
                                storyTalk(25508,2747,2752);
                                if(!quit) ravenDestruction();
                                if(!quit) {
                                    script.ravenReturn(load_asset(archive,mods,17195).bytes);
                                    storyTalk(25515,2753,2761);
                                }
                                if(!quit) {
                                    sound::music(22);
                                    script.ravenComplete(load_asset(archive,mods,17145).bytes);
                                    room=load_room(archive,mods,{18187,1498},true,0,0,state.stage);
                                    player=Player(room);
                                    // The return leaves Y at zero until the first movement tick.
                                    player.pos=room.start;
                                }
                                active=player.trigger(room);
                            } else if(fixedContact==907) {
                                script.alliancePhase(load_asset(archive,mods,17282).bytes,162);
                                storyTalk(25495,1909,1929);
                                if(!quit && playScene(42)) storyTalk(25495,1930,1947);
                                if(!quit && playScene(43)) {
                                    storyTalk(25495,1948,1961);
                                    if(!quit) {
                                        auto df=load_asset(archive,mods,17140);
                                        script.alliancePhase(df.bytes,163);
                                        room=load_room(archive,mods,{18067,3698},true);
                                        player=Player(room);
                                        storyTalk(25495,1962,1965);
                                        if(!quit) script.alliancePhase(df.bytes,165);
                                        room=load_room(archive,mods,{18063,3697},true);
                                        player=Player(room);
                                        active=player.trigger(room);
                                    }
                                }
                            } else if(ravineFight(fixedContact)) {
                                auto dc=load_asset(archive,mods,17137);
                                script.ravineVictory(dc.bytes,fixedContact);
                                if(fixedContact==1347) {
                                    storyTalk(25469,1528,1532,menu);
                                    if(!quit) storyTalk(25483,1533,1561);
                                    if(!quit) script.recruitLiFang(dc.bytes);
                                }
                                if(fixedContact==1341 && state.stage==132) {
                                    storyTalk(25483,1562,1572);
                                    if(!quit) script.ravineDebrief(dc.bytes);
                                }
                                unsigned removed=(unsigned(room.worldCell)&1023u) | (1u<<(fixedContact-1338));
                                room=load_room(archive,mods,{room.area,0},false,0,removed,state.stage);
                                active=player.trigger(room);
                            } else if(cityFight(fixedContact)) {
                                // Scriptdh 1958 clears the active marker on battle entry.
                                // Commit it to the saved story only after a successful return.
                                state.cityWins|=cityBit(fixedContact);
                                room=load_room(archive,mods,{room.area,0},true,0,state.cityWins,state.stage);
                                active=player.trigger(room);
                            } else if(dn25Fight(fixedContact)) {
                                auto dy=load_asset(archive,mods,17159);
                                script.system04Victory(dy.bytes,fixedContact);
                                room=load_room(archive,mods,{room.area,0},true,0,state.system04Wins,state.stage);
                                active=0;
                                if(state.stage==191 && (state.system04Wins&0x780u)==0x780u) {
                                    storyTalk(25571,2301,2307);
                                    if(!quit) script.system04Phase(dy.bytes,192);
                                }
                            } else if(dn24Fight(fixedContact)) {
                                // Scriptdx member 2 @91 hides only this target after battle.
                                unsigned removed=unsigned(room.worldCell) | (1u<<(fixedContact-1764));
                                room=load_room(archive,mods,{18653,0},false,0,removed,state.stage);
                                active=player.trigger(room);
                            } else if(mineFight(fixedContact)) {
                                unsigned removed=(unsigned(room.worldCell)&0x3fffu) | mineBit(fixedContact);
                                room=load_room(archive,mods,{room.area,0},contactCleared(room.area,state.stage),0,removed);
                                active=player.trigger(room);
                            } else if(dn11Fight(fixedContact)) {
                                state.dkProgress|=roadBit(fixedContact);
                                room=load_room(archive,mods,{18189,3515},true,0,0,state.stage);
                                active=player.trigger(room);
                            } else if(state.stage>=249 && (verdePatrol(fixedContact) || dn10Patrol(fixedContact) || taigaFight(fixedContact))) {
                                script.fortressVictory(fixedContact);
                                room=load_room(archive,mods,{room.area,0},true,0,0,state.stage);
                                active=player.trigger(room);
                            } else if(taigaFight(fixedContact)) {
                                unsigned removed=(unsigned(room.worldCell)&63u) | (1u<<(fixedContact-1503));
                                room=load_room(archive,mods,{18193,0},true,0,removed,state.stage);
                                active=player.trigger(room);
                            } else if(fixedContact>=1463 && fixedContact<=1467) {
                                unsigned removed=(unsigned(room.worldCell)&31u) | (1u<<(fixedContact-1463));
                                room=load_room(archive,mods,{room.area,0},contactCleared(room.area,state.stage),0,removed);
                                active=player.trigger(room);
                            } else if(fixedContact==1352) {
                                storyTalk(25469,496,500,menu);
                                if(!quit) {
                                    script.zockStage(load_asset(archive,mods,17282).bytes,49);
                                    storyTalk(25487,501,515);
                                    if(!quit) script.zockStage(load_asset(archive,mods,17189).bytes,52);
                                }
                            } else if(fixedContact) {
                                if(fixedContact==1356) storyTalk(25487,454,462);
                                if(!quit) {
                                    script.pirateVictory(load_asset(archive,mods,17138).bytes,fixedContact);
                                    // Command 34 deletes the current NPC. Only 1356 advances the story.
                                    unsigned removed=(unsigned(room.worldCell)&31u) | (1u<<(fixedContact-1353));
                                    room=load_room(archive,mods,{room.area,0},contactCleared(room.area,state.stage),0,removed);
                                    active=player.trigger(room);
                                }
                            }
                            if(guardianBattle) {
                                auto dm=load_asset(archive,mods,17147);
                                script.guardians(dm.bytes,false);
                                room=load_room(archive,mods,{18197,3518},true);
                                active=player.trigger(room);
                                storyTalk(25523,330,333);
                                if(!quit) script.guardians(dm.bytes,true);
                            }
                            if(defenderId) {
                                script.defenderVictory(load_asset(archive,mods,17143).bytes,defenderId);
                                defenderId=0;
                                room=load_room(archive,mods,{18175,3064},true,state.verdeWins);
                                active=player.trigger(room);
                                if(state.verdeWins==31) {
                                    storyTalk(25507,245,247,menu);
                                    if(!quit) playScene(script.verdeScene(load_asset(archive,mods,17237).bytes,20));
                                    if(!quit) storyTalk(25507,249,251,menu);
                                    if(!quit) playScene(script.verdeScene(load_asset(archive,mods,17238).bytes,21));
                                    if(!quit) storyTalk(25507,255,260,menu);
                                }
                            }
                            if(room.area==17973 && state.stage==18 && menu->setup.terrain==41) {
                                storyTalk(25631,176,182,menu);
                                if(!quit) rescue();
                            }
                            camp.refresh();
                        } else if(fixedContact || guardianBattle || verdeBoss || (menu->step==BattleMenu::Pending && confirm)) {
                            restartBattle();
                            resultSong=0;
                            sound::music(battleSong);
                            return false;
                        }
                        bool launchVerde=!quit && verdePatrol(fixedContact) && script.verdeBossReady();
                        fixedContact=defenderId=0;
                        script.pages.pop_front();
                        view.arena.reset();
                        guardianBattle=verdeBoss=false;
                        if(launchVerde) startVerdeReturn();
                        if(!quit && room.area==18175 && script.story.stage==24 && script.story.verdeWins==31)
                            startVerdeBoss();
                        return false;
                    }
                    if(menu->won()) {
                        script.victory(pilot,view.inventory);
                        camp.refresh();
                        sound::music(0);
                        playScene(5);
                        script.returnToDungeon(pilot);
                        room=load_room(archive,mods,{3,4757},true);
                        player=Player(room);
                        active=player.trigger(room);
                        view.rig.arm=player.distance;
                        notice=nullptr;
                        sound::music(22);
                    } else script.advance(pilot);
                } else if(menu==&roaming && menu->step==BattleMenu::Commands &&
                          menu->wheel.result==1 && menu->wheel.unk4==6) {
                    camp.load(archive,mods);
                    camp.mode=Camp::Switch;
                    camp.who=script.story.reserve;
                    camp.feedback.clear();
                    switching=true;
                }
            } else if (confirm) {
                bool arkLine=script.pages.front().dialogueArena==&roaming;
                bool wasBattle=script.pages.front().inBattle;
                script.advance(pilot);
                if(arkLine && !script.pages.empty() && script.pages.front().menu==&roaming) {
                    if(verdeBoss) script.finishVerdeIntro();
                    else script.finishArkIntro();
                }
                bool entering=!wasBattle && !script.pages.empty() && script.pages.front().inBattle;
                sound::play(entering?0x105:0x13c);
                if(departing && script.pages.empty()) {
                    departing=false;
                    playScene(7);
                    if(!quit) enterWorld();
                }
            }
            return key == SDLK_ESCAPE;
        }
        bool accept=key==SDLK_RETURN || key==SDLK_SPACE || key==SDLK_X;
        if(prompt) {
            if(protectedBox) {
                if(key==SDLK_UP || key==SDLK_DOWN) prompt->moveChoice(key==SDLK_UP?-1:1);
                if(!accept && key!=SDLK_Z && key!=SDLK_ESCAPE) return false;
                auto id=protectedBox;
                protectedBox=0;
                bool remove=accept && prompt->selection==0;
                prompt.reset();
                if(!remove) return false;
                auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](const auto& o){return o.id==id;});
                if(it==room.objects.end() || view.inventory.opened(id)) return false;
                auto& tool=view.inventory.items.at(it->key);
                if(!tool) showBoxPages(script.itemPages(4727));
                else if(!camp.collectBox(*it)) showBoxPages(script.itemPages(4726,it->name,it->quantity));
                else {
                    --tool;
                    camp.refresh();
                    sound::play(0x10a);
                    view.opening=id;
                    view.lidTime=0;
                    showBoxPages(script.itemPages(it->message,it->name,it->quantity));
                }
                return false;
            }
            if(!boxPages.empty()) {
                if(accept || key==SDLK_Z || key==SDLK_ESCAPE) {
                    prompt=std::move(boxPages.front());
                    boxPages.pop_front();
                }
                return false;
            }
            if(dn11(room.area) && prompt->speaker=="Save Point" && !prompt->choices.empty()) {
                if(key==SDLK_UP || key==SDLK_DOWN) prompt->moveChoice(key==SDLK_UP?-1:1);
                if(accept || key==SDLK_ESCAPE || key==SDLK_Z) {
                    bool records=accept && prompt->selection==0;
                    prompt.reset();
                    if(records) chooseFile();
                }
                return false;
            }
            if((room.area==18645 || room.area==18665) && prompt->speaker=="G System" && !prompt->choices.empty()) {
                if(key==SDLK_UP || key==SDLK_DOWN) prompt->moveChoice(key==SDLK_UP?-1:1);
                if(accept || key==SDLK_ESCAPE || key==SDLK_Z) {
                    auto choice=prompt->selection;
                    prompt.reset();
                    if(accept && choice==0) { camp.load(archive,mods); camp.openGarage(true); }
                    if(accept && choice==1) chooseFile();
                }
                return false;
            }
            if(isTown(room.area)) {
                if(visit.inn) {
                    if(accept && visit.innStep==TownVisit::InnStep::Menu && visit.service[prompt->selection]==4) {
                        visit={}; prompt.reset(); camp.load(archive,mods); camp.openGarage();
                        return false;
                    }
                    if(visit.innInput(key,accept,camp,script,prompt)) {
                        chooseFile();
                        return false;
                    }
                    if(!prompt && room.area==17611 && script.story.stage==142 && script.stayedAtInn())
                        eisengradMorning();
                }
                else if(accept && visit.afterDialogue && visit.lines.empty())
                    visit.openInn(archive,*prompt,facilityRow(room.area));
                else visit.input(key,accept,camp,prompt);
                return false;
            }
            // OPEN_TBOX awards 911 immediately. Finish Scriptdh only after the player
            // dismisses the receipt, including when they use the back button.
            if(pendingCityData && (accept || key==SDLK_Z || key==SDLK_ESCAPE)) {
                pendingCityData=false;
                prompt.reset();
                sound::play(0x13c);
                storyTalk(25503,2488,2490);
                if(!quit) script.lostCityData(load_asset(archive,mods,17142).bytes);
                return false;
            }
            if(key==SDLK_Z || key==SDLK_ESCAPE) { sound::play(0xfe); prompt.reset(); confirmSave=false; }
            else if(accept) {
                if(confirmSave) {
                    confirmSave=false;
                    chooseFile();
                } else { sound::play(0x13c); prompt.reset(); }
            }
            return false;
        }
        if(key==SDLK_M || camp.mode!=Camp::Closed) {
            sound::hover(false);
            camp.load(archive,mods);
            camp.input(key);
            if(room.area==18665 && script.story.stage==188 && camp.fabricatedItem==910) {
                camp.fabricatedItem=0;
                camp.mode=Camp::Closed;
                storyTalk(25571,2270,2278);
                if(!quit) {
                    script.system04Phase(load_asset(archive,mods,17159).bytes,189);
                    std::cout<<"System04 fabricated "<<script.story.stage<<" "<<room.area<<std::endl;
                }
            }
            return false;
        }
        if(accept) {
            if(script.fortsReady() && player.facingGaw(room)) {
                boardShip();
                return false;
            }
            if(script.gawReady() && player.facingGaw(room)) {
                flyToMarie();
                return false;
            }
            auto obj=player.nearby(room);
            if(!obj) return false;
            sound::hover(false);
            if(room.area==17939 && obj->id==12 && script.story.stage==213) {
                cellHero(4765);
                cellActor(2,4757,19787,20802);
                cellActor(3,4771,19788,20886);
                cellActor(4,4767,19789,20970);
                cellActor(10,4773,19795,21474);
                cellActor(11,4772,19796,21558);
                storyTalk(25632,2586,2607);
                if(quit) return false;
                script.marieBriefing(load_asset(archive,mods,17174).bytes);
                room=load_room(archive,mods,{17939,2938},true,0,0,script.story.stage);
                player=Player(room);
                cellHero(4765);
                view.staged.reset();
                active=player.trigger(room);
                sound::music(44);
                return false;
            }
            if(room.area==17905 && obj->id==50 && script.story.stage==208) {
                // TMAP 0x691ca8 loops at 0x691e10 when all 45 slots are occupied.
                // Leave the conversation retryable instead of hanging or losing the suit.
                if(!camp.freeStock()) {
                    notice="Storage full."; until=SDL_GetTicks()+2500;
                    return false;
                }
                auto index=size_t(obj-room.objects.data());
                auto previous=*obj;
                auto cell=room.worldCell;
                player.facing=std::atan2(obj->pos.x-player.pos.x,obj->pos.z-player.pos.z);
                room.objects[index].yaw=std::atan2(player.pos.x-obj->pos.x,player.pos.z-obj->pos.z);
                storyTalk(25615,2544,2545);
                if(!quit) {
                    sound::music(70);
                    storyTalk(25615,2546,2546);
                }
                if(!quit) {
                    sound::music(12);
                    storyTalk(25615,2547,2552);
                }
                if(!quit) script.hyakuEnd(load_asset(archive,mods,17170).bytes);
                room.objects[index]=previous;
                room.worldCell=cell;
                view.staged.reset();
                return false;
            }
            if(room.area==17611 && obj->id==112 && script.story.stage==142) {
                answer=-1;
                storyTalk(25589,3952,3953);
                if(quit) return false;
                script.innScene(load_asset(archive,mods,17164).bytes,0,answer);
                if(!answer) visit.openInn(archive,prompt.emplace(),2);
                return false;
            }
            if(room.area==17763 && obj->id==184 && script.story.stage==125 && !script.foundRavine()) {
                player.facing=std::atan2(obj->pos.x-player.pos.x,obj->pos.z-player.pos.z);
                answer=-1;
                storyTalk(25599,1492,1494);
                if(!quit && answer==0) {
                    storyTalk(25599,1495,1505);
                    if(!quit) script.tohaiClue(load_asset(archive,mods,17166).bytes,false);
                }
                return false;
            }
            if(room.area==18135 && obj->id==1203) {
                int line=(script.story.cityWins&Story::citySwitch)?4758:4756;
                script.story.cityWins|=Story::citySwitch;
                storyTalk(25470,line,line);
                return false;
            }
            if(room.area==18663 && obj->id==1231) {
                int line=script.story.system04Switch?4758:4756;
                storyTalk(25470,line,line);
                if(!quit) script.story.system04Switch=1;
                return false;
            }
            if(room.area==18651 && obj->id==1230) {
                int line=script.story.dn24Switch?4758:4756;
                storyTalk(25470,line,line);
                if(!quit) script.story.dn24Switch=1;
                return false;
            }
            if(room.area==18643 && obj->id==1229) {
                int line=(script.story.system02&Story::SwitchOn)?4758:4756;
                storyTalk(25470,line,line);
                if(!quit) script.story.system02|=Story::SwitchOn|Story::ExitDoor;
                room.system02Flags=script.story.system02;
                return false;
            }
            if(room.area==17549 && obj->id==97 && (script.story.stage==41 || (script.story.stage>=52 && script.story.stage<=89 && !script.story.bountyPaid))) {
                auto cell=room.worldCell;
                auto index=size_t(obj-room.objects.data());
                auto previous=room.objects[index];
                room.objects[index].yaw=std::atan2(player.pos.x-obj->pos.x,player.pos.z-obj->pos.z);
                room.worldCell=420;
                view.staged.reset();
                if(script.story.stage==52) {
                    storyTalk(25583,516,521);
                    if(!quit) script.collectBounty(load_asset(archive,mods,17163).bytes);
                } else {
                    answer=-1;
                    storyTalk(25583,420,420);
                    if(!quit) storyTalk(25583,answer?425:421,answer?425:424);
                    if(!quit) script.constable(load_asset(archive,mods,17163).bytes,answer);
                }
                room.objects[index]=previous;
                room.worldCell=cell;
                view.staged.reset();
                return false;
            }
            if(dn11(room.area) && obj->id==2727) { roadStation(); return false; }
            auto& page=prompt.emplace();
            if(isTown(room.area) && !obj->chest()) {
                if(obj->garage>=0) {
                    visit={}; prompt.reset(); camp.load(archive,mods); camp.openGarage();
                    return false;
                }
                bool marie=room.area==17939 && obj->id==12 && script.story.stage==20;
                visit.open(archive,mods,*obj,room.area,camp,page,marie?202:0);
                return false;
            }
            if((room.area==18645 && obj->id==2761) || (room.area==18665 && obj->id==2766)) {
                page.speaker="G System"; page.lines={"Garage","Save","Cancel"}; page.choices={0,1,2};
                return false;
            }
            page.speaker=obj->chest()?"Treasure Chest":"Save Point";
            if(!obj->chest()) {
                sound::play(0x104);
                confirmSave=true;
                page.lines={"Save your game?", "Confirm to save. Cancel to go back."};
            } else if(view.inventory.opened(obj->id)) page.lines={"The chest is empty."};
            else if(obj->key==941) {
                bool hasTool=view.inventory.items.at(obj->key)!=0;
                protectedBox=hasTool?obj->id:0;
                showBoxPages(script.itemPages(hasTool?4728:4727));
            }
            else if(obj->key && !view.inventory.items.at(obj->key)) page.lines={"The chest is locked."};
            else if(obj->message==4724) {
                auto& money=script.story.credits;
                if(money==Story::maxCredits) page.lines={"Credit limit reached."};
                else {
                    auto gain=std::min<unsigned>(obj->quantity,Story::maxCredits-money);
                    page=script.itemMessage(obj->message,{},gain);
                    script.story.addCredits(gain);
                    unsigned bit=obj->id-2000;
                    view.inventory.flags.at(bit/8)|=uint8_t(1u<<(bit%8));
                    view.opening=obj->id;
                    view.lidTime=0;
                    sound::play(0x10a);
                }
            }
            else if(camp.collectBox(*obj)) {
                sound::play(0x10a);
                view.opening=obj->id;
                view.lidTime=0;
                camp.refresh();
                page=script.itemMessage(obj->message,obj->name,obj->quantity);
                pendingCityData=room.area==18135 && obj->id==2249 && script.story.stage==205;
            } else page=script.itemMessage(4726,obj->name,obj->quantity);
            return false;
        }
        if (key == SDLK_F11) {
            auto* window = SDL_GetRenderWindow(r);
            check(SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)));
        }
        if (key == SDLK_C) view.rig.fixed = !view.rig.fixed;
        if (key == SDLK_R) {
            view.rig.fixed = false;
            player.recenter();
        }
        if (key == SDLK_F5) {
            if(room.area>=5 && !storyDungeon(room.area)) { notice="Save on the world map"; until=SDL_GetTicks()+2500; return false; }
            chooseFile();
        }
        return key == SDLK_ESCAPE;
    };
    if (smoke) {
        view.render(r, room, player, pilot, frame);
        if (resume) {
            if (!script.pages.empty() || resume->story.stage!=6 || resume->story.companion!=2 || !resume->story.hp || !view.inventory.items[478] || !view.inventory.items[550] || checkpoint() != *resume || pilot != "Aristan" ||
                view.inventory.items[858]!=1 || view.inventory.items[852]!=8 || view.inventory.items[888]!=0 || script.durability!=1 ||
                !view.inventory.opened(2417) || view.inventory.collect(2416,852,3))
                throw std::runtime_error("Resume lost player state");
            std::cout << "Resumed " << pilot << " at " << player.pos.x << ", " << player.pos.z << "\n";
            return FieldExit::Title;
        }
        std::cout<<"REF camp "<<Camp::credits<<' '<<camp.unit.tp<<' '<<camp.hp()<<' '<<camp.unit.cost;
        for(auto id:camp.order) std::cout<<' '<<id<<' '<<int(view.inventory.items[id]);
        std::cout<<"\n";
        if (verifiedCues!=20) throw std::runtime_error("Missing intro dialogue");
        if (entry.area != 3 || entry.marker != 0x1292 || active != 0x4e8)
            throw std::runtime_error("Incorrect opening event destination");
        std::cout << "e000101scr: map 0x1D1, marker 0x1292, event 0x4E8\n";
        if (script.pages.size() != 3 || script.pages.front().speaker != "Fritz:" ||
            script.pages.back().speaker != pilot + ":")
            throw std::runtime_error("Tutorial message order or name substitution failed");
        for(unsigned type:{0,3,4,5}) {
            BattleSwitch test;
            for(unsigned seed=0;seed<64;++seed) {
                test={};
                test.prepare(archive,type,seed);
            }
            test.play(r,view.frame.get(),true);
            std::cout<<"SWEF "<<type<<" cells "<<test.D_00285888<<" frames "<<test.end<<std::endl;
        }
        field_key(SDLK_F5);
        if (notice || script.pages.size() != 3) throw std::runtime_error("Dialogue did not block saving");

        auto cue = script.pages.front().camera;
        auto shot = view.rig.pose(room, player, &script.pages.front(), frame);
        std::cout.precision(9);
        std::cout << "REF tutorial " << 0x1ce + room.area << ' ' << entry.marker << ' '
                  << shot.eye.x << ' ' << shot.eye.y << ' ' << shot.eye.z << ' '
                  << shot.eye.x + std::sin(shot.angle)*std::cos(shot.pitch) << ' '
                  << shot.eye.y + std::sin(shot.pitch) << ' '
                  << shot.eye.z - std::cos(shot.angle)*std::cos(shot.pitch) << "\n";
        if (cue.mode != 1 || cue.marker != 0x1293 || cue.angle != 20 ||
            view.rig.pose(room, player, &script.pages.front(), frame).focal < 600)
            throw std::runtime_error("Missing tutorial camera cue");
        if (shots) view.capture = "tutorial.bmp";
        while (!script.pages.empty()) {
            if(shots && script.pages.front().messageId==21) view.capture="monitor.bmp";
            view.render(r, room, player, pilot, frame, nullptr, &script.pages.front());
            field_key(SDLK_RETURN);
        }
        std::cout << "scriptdr: three tutorial pages, Fritz and " << pilot << "\n";
        auto fieldPose = view.rig.pose(room,player,nullptr,frame);
        std::cout << "REF field " << fieldPose.eye.x << ' ' << fieldPose.eye.y << ' ' << fieldPose.eye.z << "\n";
        if (SDL_getenv("MSSAGA_BENCH")) {
            for (int i = 0; i < 5; ++i) view.render(r,room,player,pilot,frame);
            if (view.gpu) view.gpu->waitForBenchmark();
            auto start = SDL_GetTicksNS();
            for (int i = 0; i < 60; ++i) view.render(r,room,player,pilot,frame);
            if (view.gpu) view.gpu->waitForBenchmark();
            std::cout << "60 field frames including present: " << double(SDL_GetTicksNS()-start)/6e7 << " ms/frame\n";
        }
        if (room.effects.size()!=6) throw std::runtime_error("Missing encounter diamond");
        if (shots) view.capture = "map-camera.bmp";
        view.render(r, room, player, pilot, frame);
        field_key(SDLK_C);
        auto original = player.capture(pilot);
        player.adjust(12.f, 3.f, -100.f);
        if (player.distance != 15 || player.pitch != .08f) throw std::runtime_error("Near camera limits");
        player.adjust(-24.f, -3.f, 100.f);
        if (player.distance != 44 || player.pitch != -1.15f) throw std::runtime_error("Far camera limits");
        if (shots) view.capture = "overhead.bmp";
        view.render(r, room, player, pilot, frame);
        field_key(SDLK_R);
        if (player.capture(pilot) != original) throw std::runtime_error("Camera reset failed");
        {
            Room test;
            Point p = player.pos;
            auto vertex = [&](float x, float y) {
                return Vertex{{p.x + x, p.y + y, p.z + 16}, 0, 0, 0, 0, 0};
            };
            test.triangles.push_back({vertex(-30,-10), vertex(30,-10), vertex(0,40), 0});
            FieldCamera rig;
            rig.pose(test, player, nullptr, frame);
            float nearArm = rig.arm;
            test.triangles.clear();
            rig.pose(test, player, nullptr, frame);
            if (!(nearArm < 17 && nearArm > 15 && rig.arm > nearArm && rig.arm < player.distance))
                throw std::runtime_error("Camera obstruction or recovery failed");
        }
        std::cout << "Camera: tutorial marker, orbit limits, reset, wall avoidance and recovery passed\n";
        if(gaitSound(false,2,0,.34f,.4f,.9f)!=0x10c ||
           gaitSound(false,2,0,.5f,.6f,.9f)!=0 ||
           gaitSound(true,2,0,.99f,1.2f,.6f)!=0x106 ||
           gaitSound(true,1,0,.36f,.39f,32.f/30)!=0x106 ||
           gaitSound(false,1,0,.95f,.99f,59.f/30)!=0x10c ||
           gaitSound(false,2,0x31,0,.01f,.9f)!=0x10d ||
           gaitSound(true,2,0x31,0,.01f,.6f)!=0)
            throw std::runtime_error("BMAP footfall timing");
        Point spawn = player.pos;
        for (int i = 0; i < 60; ++i)
            player.move(0x1000, 1.f / 60);
        if (std::hypot(player.pos.x - spawn.x, player.pos.z - spawn.z) < 1 || player.step(1000, 1000))
            throw std::runtime_error("Starting room movement or floor test failed");
        // A held run reaches the far side of the room and stops at its floor boundary.
        Point walked = player.pos;
        bool encountered = false;
        std::array<unsigned,5> encounterRoster{};
        for (int i = 0; i < 360; ++i) {
            player.move(0x1080, 1.f / 60);
            if (shots && i==87) {
                view.rig.fixed=true;
                view.capture="diamond.bmp";
                view.render(r,room,player,pilot,frame);
                auto ticks=view.effectTicks;
                view.effectTicks=30;
                view.capture="diamond-pulse.bmp";
                view.render(r,room,player,pilot,0);
                view.effectTicks=ticks;
                view.rig.fixed=false;
            }
            if (player.trigger(room) != 0x656) continue;
            events();
            if (script.pages.empty()) continue;
            if (encountered) throw std::runtime_error("Duplicate contact event");
            encountered = true;
            for (int id : {24,24,24,25,25,26,26}) {
                if (script.pages.empty() || script.pages.front().messageId != id || script.battle.team ||
                    script.pages.front().speaker != (id == 25 ? pilot + ":" : "Soldier:"))
                    throw std::runtime_error("Incorrect pre-battle dialogue");
                if (shots && id==26) view.capture="split.bmp";
                if (shots && id==25) view.capture="pilot.bmp";
                if (shots && id == 24 && script.pages.size() == 3) view.capture = "soldier.bmp";
                view.render(r, room, player, pilot, frame, nullptr, &script.pages.front());
                field_key(SDLK_RETURN);
            }
            if (script.battle.team != 0x382 || script.battle.terrain != 42 ||
                script.battle.enemies != std::array<unsigned,5>{65535,65535,166,65535,65535})
                throw std::runtime_error("Incorrect battle request");
            std::cout << "REF battle " << script.destination() << ' ' << script.battle.terrain;
            for (unsigned enemy : script.battle.enemies) std::cout << ' ' << enemy;
            std::cout << "\n";
            encounterRoster=script.battle.enemies;
            const auto& setup = script.battle.menu.setup;
            auto& p = setup.player;
            std::cout << "REF player " << p.id << ' ' << int(p.charge) << ' ' << p.tp << ' ' << p.hp;
            for (auto stat : setup.gmStats) std::cout << ' ' << stat;
            std::cout << "\nREF opponents";
            for (auto& e : setup.opponents) {
                std::cout << ' ' << e.id << ' ' << int(e.maxCharge);
                if (e.id != 0xffff)
                    std::cout << ' ' << e.tp << ' ' << e.hp << ' ' << int(e.charge) << ' ' << e.status << ' ' << e.flags;
            }
            std::cout << "\n";
            for (int id : {27,27,28,29,29,30,30}) {
                if (script.pages.empty()) throw std::runtime_error("Missing scriptbt page");
                auto& page = script.pages.front();
                if (!page.inBattle || page.messageId != id ||
                    page.speaker != (id % 2 ? "Fritz:" : pilot + ":"))
                    throw std::runtime_error("Unexpected scriptbt speaker or message");
                field_key(SDLK_F5);
                if (notice) throw std::runtime_error("Saving during battle tutorial");
                if (shots && id == 27 && script.pages.size() == 2) view.capture = "battle-tutorial.bmp";
                view.render(r, room, player, pilot, frame, nullptr, &page);
                field_key(SDLK_RETURN);
            }
            auto& stage = *view.arena;
            std::cout<<"REF idle";
            for (auto& keys:stage.clips[0].tracks) {
                auto k=joint_at(keys,.45888888836f);
                for (auto x:k.q) std::cout<<' '<<x;
                std::cout<<' '<<k.p.x<<' '<<k.p.y<<' '<<k.p.z;
            }
            DirectX::XMFLOAT4X4 matrix;
            DirectX::XMStoreFloat4x4(&matrix,view.soldier->cameraWorld);
            std::cout<<"\nREF cockpit";
            for (auto& row:matrix.m) for (int k=0;k<3;++k) std::cout<<' '<<row[k];
            std::cout<<"\n";
            std::cout << "REF stage";
            for (auto pos : {stage.stage.ally,stage.stage.enemy,stage.eye})
                std::cout << ' ' << pos.x << ' ' << pos.y << ' ' << pos.z;
            std::cout << ' ' << stage.fov << ' ' << stage.stage.nearClip << "\n";
            std::cout << "scriptbt: messages 27-30, seven pages, reached command boundary\n";
            if (script.pages.size()!=1 || !script.pages.front().menu) throw std::runtime_error("No command menu");
            auto& menu = script.battle.menu;
            // The Zeta starter's arm fills the second slot before the body does.
            const bool zeta=setup.starterBody==19;
            if (zeta && (setup.gmStats!=std::array<int,5>{800,150,150,115,210} || setup.attacks[1].mount!=3))
                throw std::runtime_error("Incorrect Zeta stats or mount");
            const unsigned secondItem=zeta ? 604 : 573;
            if (setup.attacks[0].item!=609 || setup.attacks[1].item!=secondItem || setup.enemyName!="Zaku I")
                throw std::runtime_error("Incorrect starter list or opponent");
            std::cout << "REF mounts";
            for (const auto& attack : setup.attacks) std::cout << ' ' << attack.mount << ' ' << attack.item;
            std::cout << "\n";
            menu.tick(.2f);
            field_key(SDLK_UP);
            if (menu.wheel.unk4!=3) throw std::runtime_error("Command wrap");
            field_key(SDLK_DOWN);
            field_key(SDLK_RIGHT); menu.tick(.2f);
            if (menu.wheel.unk4!=4) throw std::runtime_error("Command page");
            if (shots) view.capture="commands2.bmp";
            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
            field_key(SDLK_LEFT); menu.tick(.2f);
            if (shots) view.capture="fight.bmp";
            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
            field_key(SDLK_RETURN);
            if (menu.step != BattleMenu::Attack) throw std::runtime_error("Fight did not open");
            field_key(SDLK_Z); field_key(SDLK_RETURN);
            field_key(SDLK_RETURN);
            if (menu.step!=BattleMenu::Target || menu.command.item!=609) throw std::runtime_error("Knuckle selection");
            auto selection=menu;
            field_key(SDLK_RETURN);
            if (menu.step!=BattleMenu::Playback || menu.turn.hits.size()!=(zeta ? 1u : 3u) ||
                (zeta && menu.turn.enemy.hp!=0))
                throw std::runtime_error("Missing tutorial attack or counter");
            std::cout<<"REF rng "<<menu.turn.initialSeed<<' '<<menu.turn.afterDecision<<' '<<menu.turn.rng<<"\n";
            std::cout<<"REF command";
            for(auto v:std::bit_cast<std::array<uint8_t,18>>(menu.command)) std::cout<<' '<<int(v);
            std::cout<<"\nREF turn";
            for (const auto& h:menu.turn.hits)
                std::cout<<' '<<int(h.actor)<<' '<<int(h.target)<<' '<<h.item<<' '<<int(h.code)
                         <<' '<<h.delta<<' '<<h.hp<<' '<<int(h.charge)<<' '<<int(h.counter);
            std::cout<<"\nREF next "<<menu.turn.player.hp<<' '<<int(menu.turn.player.charge)
                     <<' '<<menu.turn.enemy.hp<<' '<<int(menu.turn.enemy.charge)<<std::endl;
            for(size_t n=0;n<menu.turn.hits.size();++n) {
                if (menu.action!=size_t(n)) throw std::runtime_error("Turn order");
                auto& current=menu.turn.hits[n];
                float sample=current.counter?.85f:current.melee()?14.f/30:20.f/30;
                menu.tick(sample-menu.actionTime);
                view.traceShot=true;
                if (shots) view.capture=n==0?"knuckle.bmp":n==1?"counter.bmp":"ranged.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                if (n==1) {
                    menu.tick(current.damageTime()+.14f-menu.actionTime);
                    if(!zeta && Vanguard::displayedHp(120,105,menu.actionTime-current.damageTime())!=108)
                        throw std::runtime_error("Counter HP animation");
                    menu.tick(.18f);
                    if (shots) view.capture="damage.bmp";
                    view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                    if(shots && !zeta) {
                        float savedTime=menu.actionTime;
                        menu.actionTime=current.duration()-.3f;
                        view.capture="return-jump.bmp";
                        view.render(r,room,player,pilot,0,nullptr,&script.pages.front());
                        menu.actionTime=savedTime;
                    }
                }
                menu.tick(current.duration()+.001f-menu.actionTime);
            }
            if (menu.step!=BattleMenu::Pending) throw std::runtime_error("End of first turn");
            auto firstResult=menu;
            if (shots) view.capture="turn-result.bmp";
            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
            menu=selection;
            field_key(SDLK_Z);
            if (menu.command.item!=0xffff) throw std::runtime_error("Stale selection");
            field_key(SDLK_DOWN);
            if (shots) view.capture="attacks.bmp";
            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
            field_key(SDLK_RETURN);
            if (menu.step!=BattleMenu::Target || menu.selected!=1) throw std::runtime_error("Target selection");
            if (shots) view.capture="target.bmp";
            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
            field_key(SDLK_Z); field_key(SDLK_RETURN); field_key(SDLK_RETURN);
            const auto& cmd = menu.command;
            if (menu.step!=BattleMenu::Playback || menu.turn.hits.size()!=(zeta ? 1u : 2u) ||
                (zeta && menu.turn.enemy.hp!=0) || cmd.actor!=0 || cmd.targets[0]!=8 || cmd.targets[1]!=0xff ||
                cmd.kind!=1 || cmd.item!=secondItem || cmd.extra!=0xff)
                throw std::runtime_error("Incorrect first Fight command");
            for (int tick=0;tick<300;++tick) menu.tick(frame);
            if (menu.step!=BattleMenu::Pending) throw std::runtime_error("Ranged turn playback");
            std::cout << "Fight: " << setup.attacks[0].name << " / " << setup.attacks[1].name << " -> " << setup.enemyName << "\n";
            menu=firstResult;
            for(int round=2;round<=3 && !menu.won();++round) {
                field_key(SDLK_RETURN);
                menu.tick(.2f);
                for(int click=0;click<3;++click) field_key(SDLK_RETURN);
                if(menu.step!=BattleMenu::Playback) throw std::runtime_error("Missing next turn");
                std::cout<<"REF exchange"<<round;
                for(auto& h:menu.turn.hits) std::cout<<' '<<int(h.actor)<<' '<<int(h.target)<<' '<<h.item
                    <<' '<<int(h.counter)<<' '<<h.delta<<' '<<h.hp;
                std::cout<<std::endl;
                bool sampled=false;
                for(int tick=0;tick<660 && menu.step==BattleMenu::Playback;++tick) {
                    float sample=round==2?.7f:menu.turn.hits[0].contact()+1.f;
                    if(!sampled && menu.action==(round==2?2:0) && menu.actionTime+frame>=sample) {
                        menu.tick(sample-menu.actionTime);
                        view.traceShot=sampled=true;
                        if(shots) view.capture=round==2?"second-exchange.bmp":"knockout.bmp";
                        view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                    } else menu.tick(frame);
                }
                if(!sampled) throw std::runtime_error("Missing follow-up shot");
            }
            if(!menu.won()) throw std::runtime_error("Missing victory");
            if(shots) view.capture="salvage.bmp";
            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
            field_key(SDLK_RETURN);
            if(script.story.stage!=4 || script.story.companion!=2 || room.contact.id || script.pages.empty() ||
               script.pages.front().messageId!=31 || script.pages.back().messageId!=46)
                throw std::runtime_error("Post-victory return failed");
            std::cout<<"Salvage "<<script.story.hp<<" "<<script.story.experience<<" "<<script.story.credits
                     <<" "<<int(view.inventory.items[478])<<" "<<int(view.inventory.items[550])<<std::endl;
            while(!script.pages.empty()) {
                if(shots && script.pages.front().messageId==45) view.capture="fritz.bmp";
                if(shots && script.pages.front().messageId==34) view.capture="return.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                field_key(SDLK_RETURN);
            }
            script.enter(1256,pilot);
            if(script.pages.size()!=2 || script.pages.front().messageId!=3978)
                throw std::runtime_error("Shutdown message missing");
            while(!script.pages.empty()) field_key(SDLK_RETURN);
            if (!script.pages.empty() || events() || !script.pages.empty())
                throw std::runtime_error("Encounter did not return cleanly");
            std::cout << "Contact 0x656 -> map 0x2D3 -> messages 24/25/26 -> team 898, terrain 42, enemy 166\n";
        }
        if (!encountered) throw std::runtime_error("Corridor encounter was skipped");
        if (walked.z - player.pos.z < 100 || player.pos.z < -139)
            throw std::runtime_error("The starting room corridor is not traversable");
        view.render(r, room, player, pilot, frame);
        std::cout << "G System 01: " << pilot << " entered at " << spawn.x << ", " << spawn.z
                  << " and moved to " << player.pos.x << ", " << player.pos.z << "\n";
        auto cross = [&](unsigned area) {
            bool warp = player.trigger(room) == 0xe97;
            if (!events() || room.area != area || script.fade != warp || events())
                throw std::runtime_error("Transition failed to area " + std::to_string(area));
            view.rig.fixed=true;
            auto cam=view.rig.pose(room,player,nullptr,frame);
            std::cout<<"Dungeon arrival "<<area<<" camera "<<cam.angle<<" "<<cam.pitch<<" "<<cam.focal<<"\n";
            if (shots) view.capture = area == 1 ? "area1.bmp" : area == 2 ? "area2.bmp" : "area3.bmp";
            view.render(r, room, player, pilot, frame, notice);
            view.rig.fixed=false;
            std::cout << "Entered area " << area << " at " << player.pos.x << ", " << player.pos.z << "\n";
        };
        cross(2);
        // Walk both corridors using the same input and floor checks as live play.
        auto walk = [&](float x, float z, unsigned target = 0) {
            for (int tick = 0; tick < 700; ++tick) {
                float dx = x - player.pos.x, dz = z - player.pos.z;
                if (!target && std::hypot(dx,dz) < .6f) return;
                player.yaw = std::atan2(dx,-dz) + 3.14159265f;
                player.move(0x1080, 1.f/60);
                if (target && player.trigger(room) == target && active != target) return;
                if (events()) throw std::runtime_error("Premature room change");
            }
            throw std::runtime_error("Blocked in area " + std::to_string(room.area) + " at " +
                                     std::to_string(player.pos.x) + ", " + std::to_string(player.pos.z));
        };
        auto interact=[&](unsigned id,unsigned item,unsigned count,const char* shot) {
            auto before=player;
            auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){return o.id==id;});
            if(it==room.objects.end() || it->item!=item || it->quantity!=count)
                throw std::runtime_error("Wrong G System object "+std::to_string(id));
            for(int n=0;n<360;++n) {
                float dx=it->center.x-player.pos.x,dz=it->center.z-player.pos.z;
                player.yaw=std::atan2(dx,-dz)+3.14159265f;
                if(player.nearby(room)==&*it) break;
                player.move(0x1080,frame);
            }
            if(player.nearby(room)!=&*it) throw std::runtime_error("Unreachable "+std::to_string(id)+
                " at "+std::to_string(player.pos.x)+","+std::to_string(player.pos.z));
            player.motion=0;
            player.animation_time=0;
            player.pitch=-.5f;
            player.yaw+=.62f;
            if(item && shots) view.capture=id==2415?"closed.bmp":nullptr;
            view.render(r,room,player,pilot,frame);
            field_key(SDLK_RETURN);
            if(!prompt) throw std::runtime_error("No interaction page");
            if(item && (prompt->lines.at(0).find(it->name)==std::string::npos ||
                        (count==3 && prompt->lines.at(0).find(" x 3")==std::string::npos)))
                throw std::runtime_error("Wrong item receipt");
            if(shots) view.capture=shot;
            view.render(r,room,player,pilot,.75f,nullptr,&*prompt);
            if(item) {
                field_key(SDLK_RETURN);
                field_key(SDLK_RETURN);
                if(!prompt || prompt->lines.front()!="The chest is empty." ||
                   !view.inventory.opened(id) || view.inventory.items.at(item)!=count+(item==852?5:0))
                    throw std::runtime_error("Chest duplicated or lost");
            } else {
                std::string status;
                auto old=slot.read(status);
                field_key(SDLK_Z);
                if(prompt || old!=slot.read(status)) throw std::runtime_error("Save cancellation");
                field_key(SDLK_RETURN);
                field_key(SDLK_RETURN);
                if(!prompt || slot.read(status)!=checkpoint()) throw std::runtime_error("Save point failed");
            }
            field_key(SDLK_RETURN);
            std::cout<<"Field object "<<id<<" item "<<item<<" count "<<count<<" OK\n";
            player=before;
        };
        walk(610,-88);
        interact(2745,0,0,"savepoint.bmp");
        walk(581,-61);
        interact(2415,858,1,"regen.bmp");
        interact(2416,852,3,"repair.bmp");
        walk(538,-37); walk(466,-52);
        walk(449,-67); walk(363,-106); walk(201,-175,0xe97);
        cross(1);
        walk(80,-120); walk(62,-96);
        interact(2417,888,1,"armor.bmp");
        walk(-36,62); walk(-188,200,0xdc3);
        if(!events() || !departing || script.pages.empty() || script.pages.front().messageId!=47 ||
            script.pages.back().messageId!=54) throw std::runtime_error("Departure event failed");
        while(!script.pages.empty()) {
            if(shots && script.pages.front().messageId==50) view.capture="departure.bmp";
            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
            field_key(SDLK_RETURN);
        }
        if (verifiedCues!=22 || room.area!=4 || script.story.stage!=6)
            throw std::runtime_error("Unexpected external transfer");
        if(SDL_getenv("MSSAGA_GRID_AUDIT")) {
            int tiles=0;
            for(int z:{1,4,7}) for(int x:{1,4,7,10,13}) {
                auto grid=load_overworld(archive,mods,14*z+x);
                tiles+=(x==13?2:3)*(z==7?2:3);
            }
            std::cout<<"World grid "<<tiles<<std::endl;
        }
        if(shots) view.capture="world.bmp";
        view.render(r,room,player,pilot,frame);
        std::cout<<"World arrival "<<player.pos.x<<" "<<player.pos.y<<" "<<player.pos.z<<std::endl;
        std::string worldStatus;
        if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
            throw std::runtime_error("World checkpoint failed");
        // Exercise both directions of each route with a point inside its retail HIT face.
        auto crossGate=[&](unsigned gate,unsigned dest) {
            if(gate==3541 && room.area==4) {
                // The HIT centroid is inside a solid building in another tile.
                // Walk from the return marker to the southern trigger edge.
                for(int i=0;i<32 && !player.trigger(room);++i)
                    if(!player.step(0,-.25f)) throw std::runtime_error("Unicorn approach blocked");
                if(player.trigger(room)!=gate || !events() || room.area!=dest)
                    throw std::runtime_error("Unicorn entrance");
                return;
            }
            for(auto& t:room.triggers) if(t.id==gate) {
                auto& v=t.face.vertices;
                auto& p=t.face.plane;
                float x=(v[0][0]+v[1][0]+v[2][0])/3,z=(v[0][1]+v[1][1]+v[2][1])/3;
                player.pos={x,-(p[0]*x+p[2]*z+p[3])/p[1],z};
                if(player.trigger(room)!=gate) continue;
                active=0;
                if(events() && room.area==dest) return;
                break;
            }
            throw std::runtime_error("Gate transfer failed "+std::to_string(gate));
        };
        unsigned digginsChests=0;
        int facilities=0,residents=0,merchants=0,rooms=0,transfers=0,garages=0;
        for(unsigned file=17489;file<=17943;file+=2) {
            unsigned area=file==17669?6:file==17937?5:file;
            if(!isTown(area) || area==17515) continue;
            std::cout<<"Checking town "<<file<<std::endl;
            auto test=load_room(archive,mods,{area,0},true);
            Player guest(test);
            if(area==17765) {
                // TN05A24A: run north into the table from the clear aisle,
                // including one long update that would end beyond the footprint.
                auto runner=guest;
                runner.pos={-1.6f,0,-3.f}; runner.yaw=0;
                if(!runner.step(0,0) || runner.solid.empty()) throw std::runtime_error("Tohai aisle");
                runner.move(0x1080,.6f);
                if(runner.pos.z<=-2.9f || runner.pos.z>=-.5f) throw std::runtime_error("Tohai table");
                std::cout<<"Tohai table stop "<<runner.pos.z<<std::endl;
            }
            Cinema scene(archive,mods,test,0);
            std::vector<DirectX::XMMATRIX> bones;
            scene.townPilot(guest.pos,guest.facing,0,0,frame,bones);
            if(area==17653) {
                if(shots) view.capture="eisengrad-cast.bmp";
                view.render(r,test,guest,pilot,frame);
                std::cout<<"Eisengrad cast "<<test.objects.size()<<" "<<bones.size()<<std::endl;
            }
            ++rooms;
            for(auto route:test.routes) {
                if(route.destination.area==4 || (area==17569 && route.id==3518)) continue;
                if(unicorn(area) && route.id>=2919 && route.id<=2921) continue; // TN08 lift cabins
                // TN06A13-A16 are script-only lift cabins with no HIT floors.
                if(blackMarket(area) && route.id>=2894 && route.id<=2897) continue;
                Player arrival(load_room(archive,mods,route.destination,true));
                ++transfers;
            }
            for(auto& obj:test.objects) {
                bool reachable=false;
                for(float d=obj.reach;d>obj.radius && !reachable;d-=.1f)
                    for(int k=0;k<32 && !reachable;++k) {
                        guest.facing=k*.19634954f;
                        guest.pos={obj.center.x-d*std::sin(guest.facing),obj.center.y,obj.center.z-d*std::cos(guest.facing)};
                        reachable=guest.step(0,0) && guest.nearby(test)==&obj;
                    }
                if(diggins(area) && obj.chest()) {
                    // TN09A02 shows chest 2111 across the room boundary.
                    // Its pickup point is in A03. Track all ten distinct pickups.
                    if(obj.id<2105 || obj.id>2114) throw std::runtime_error("Diggins chest ID");
                    if(reachable) digginsChests|=1u<<(obj.id-2105);
                    if(area==17895 && obj.id==2111) continue;
                }
                if(!reachable) throw std::runtime_error("No interaction point for "+std::to_string(obj.id));
                if(obj.chest()) continue;
                if(obj.garage>=0) { ++garages; continue; }
                TownVisit probe;
                Page page;
                probe.open(archive,mods,obj,area,camp,page);
                if(probe.inn || probe.afterDialogue) {
                    if(probe.afterDialogue) probe.openInn(archive,page,facilityRow(area));
                    if(std::find(page.lines.begin(),page.lines.end(),area==17907?"Records":"Save")==page.lines.end())
                        throw std::runtime_error("Missing facility save command");
                    auto c=checkpoint();
                    c.area=area; c.x=guest.pos.x; c.y=guest.pos.y; c.z=guest.pos.z;
                    auto other=slot.entry(1,15);
                    std::string status;
                    if(!other.write(c) || other.read(status)!=c || !Player(test).restore(c))
                        throw std::runtime_error("Facility save round trip "+std::to_string(area));
                    ++facilities;
                }
                ++residents;
                if(!probe.stock.empty()) ++merchants;
            }
        }

        if(digginsChests!=1023) throw std::runtime_error("Missing Diggins pickup");
        if(garages!=6) throw std::runtime_error("Garage count "+std::to_string(garages));
        if(facilities!=12 || rooms!=206 || residents!=296 || merchants!=4 || transfers!=390) throw std::runtime_error("Town coverage "+std::to_string(facilities)+" "+std::to_string(rooms)+" "+std::to_string(residents)+" "+std::to_string(transfers));
        std::cout<<"Facility saves "<<facilities<<std::endl;
        std::cout<<"Town audit "<<rooms<<" "<<residents<<" "<<merchants<<" "<<transfers<<std::endl;
        auto routes=room.routes;
        for(auto route:routes) if(route.destination.area>=5 && route.id!=3527 && route.id!=3542 && route.id!=3547 && route.id!=3531 && route.id!=3541 && route.id!=3508 && route.id!=3504 && route.id!=3543 && route.id!=3506 && route.id!=3507 && route.id!=3539 && route.id!=3538 && route.id!=3502 && route.id!=3501 && route.id!=3540 && route.id!=3516 && route.id!=3517 && route.id!=3515 && route.id!=3512 && route.id!=3513 && route.id!=3529 && route.id!=3503 && route.id!=3534 && route.id!=3535 && route.id!=3536 && route.id!=3500 && route.id!=3510 && route.id!=3511) {
            enterWorld(route.id);
            crossGate(route.id,route.destination.area);
            std::cout<<"Visit "<<room.area<<" gate "<<route.id<<std::endl;
            auto file="visit"+std::to_string(room.area)+".bmp";
            if(shots) view.capture=file.c_str();
            view.render(r,room,player,pilot,frame);
            player.move(0x1000,frame);
            view.render(r,room,player,pilot,frame);
            auto talk=[&](unsigned id,const char* shot,int expected=0) {
                auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){return o.id==id;});
                if(it==room.objects.end()) throw std::runtime_error("Missing town resident");
                player.facing=it->yaw+3.14159265f;
                player.pos={it->center.x-.9f*it->reach*std::sin(player.facing),it->center.y,
                            it->center.z-.9f*it->reach*std::cos(player.facing)};
                if(!player.step(0,0)) throw std::runtime_error("Town conversation outside floor");
                field_key(SDLK_RETURN);
                if(!prompt || prompt->messageId!=(expected?expected:int(it->message))) throw std::runtime_error("Town dialogue");
                if(shots) view.capture=shot;
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                while(prompt && !visit.trading && !visit.inn) field_key(SDLK_RETURN);
                if(visit.inn) {
                    if(id!=12 || visit.service[0]!=2) throw std::runtime_error("Marie save service");
                    field_key(SDLK_RETURN);
                    std::string status;
                    auto saved=slot.read(status);
                    if(!saved || *saved!=checkpoint() || !Player(room).restore(*saved))
                        throw std::runtime_error("Marie save round trip");
                }
            };
            if(room.area==5) {
                if(script.story.stage!=7) throw std::runtime_error("Missing yard story");
                crossGate(3546,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Yard save");
                crossGate(3546,5);
                crossGate(2938,17939);
                if(script.story.stage!=8 || view.inventory.items[932]!=1) throw std::runtime_error("Missing introduction");
                talk(12,"town-marie.bmp");
                crossGate(2939,17941); crossGate(2939,17939);
                crossGate(2940,17943); crossGate(2940,17939);
                crossGate(2938,5);
                crossGate(3546,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Workshop save");
                crossGate(3546,5); crossGate(2938,17939);
                if(script.story.stage!=10 || view.inventory.items[932]!=1) throw std::runtime_error("Workshop replay");
                crossGate(2938,5); crossGate(3546,4);
                std::cout<<"Workshop return "<<script.story.stage<<" "<<int(view.inventory.items[932])<<std::endl;
                crossGate(4744,4);
                if(script.story.stage!=12 || view.inventory.items[932]!=1 ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Orphanage return");
                std::cout<<"Orphanage return "<<script.story.stage<<" "<<player.pos.x<<" "<<player.pos.z<<std::endl;
                crossGate(3534,17489);
                if(script.story.stage!=13 || view.inventory.items[932]!=1) throw std::runtime_error("Angelia arrival");
                if(shots) view.capture="angelia.bmp";
                view.render(r,room,player,pilot,frame);
                crossGate(3534,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Angelia save");
                crossGate(3534,17489);
                crossGate(2802,17529);
                talk(76,"angelia-store.bmp");
                if(visit.stock.size()!=3) throw std::runtime_error("Angelia shop");
                field_key(SDLK_Z);
                crossGate(2802,17489);
                crossGate(2803,17501); crossGate(2812,17505);
                if(script.story.stage!=15 || view.inventory.items[932]) throw std::runtime_error("Ox handoff");
                talk(60,"unicorn-book.bmp");
                crossGate(2812,17501); crossGate(2803,17489); crossGate(3534,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Unicorn Base save");
                std::cout<<"Angelia return "<<script.story.stage<<" "<<int(view.inventory.items[932])<<std::endl;
                auto beforeArk=checkpoint();
                auto beforeArkOrder=camp.order;
                crossGate(3500,17953);
                if(script.story.stage!=16) throw std::runtime_error("Moon Ark arrival");
                if(shots) view.capture="moon-ark.bmp";
                view.render(r,room,player,pilot,frame);
                int boxes=0,stations=0,links=0;
                for(unsigned file=17953;file<=17979;file+=2) {
                    std::cout<<"Checking Moon Ark "<<file<<std::endl;
                    auto test=load_room(archive,mods,{file,0},true);
                    Player guest(test);
                    for(auto& obj:test.objects) {
                        if(!obj.chest()) { ++stations; continue; }
                        ++boxes;
                        script.itemMessage(obj.message,obj.name,obj.quantity);
                    }
                    for(auto& link:test.routes) if(link.destination.area!=4) {
                        Player arrival(load_room(archive,mods,link.destination,true));
                        ++links;
                    }
                }
                crossGate(3000,17955);
                auto interactDungeon=[&](unsigned id) {
                    auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){return o.id==id;});
                    if(it==room.objects.end()) throw std::runtime_error("Missing dungeon object");
                    bool found=false;
                    for(int i=0;i<32 && !found;++i) {
                        player.facing=i*.19634954f;
                        player.pos={it->center.x-.85f*it->reach*std::sin(player.facing),it->center.y,
                                    it->center.z-.85f*it->reach*std::cos(player.facing)};
                        found=player.step(0,0) && player.nearby(room)==&*it;
                    }
                    if(!found) throw std::runtime_error("Missing interaction position "+std::to_string(id));
                    field_key(SDLK_RETURN);
                    if(room.area==17905 && id==50 && !prompt) return;
                    if(room.area==18135 && id==1203) {
                        // Like the other door switches, 1203 completes its dialogue synchronously.
                        if(prompt || quit || !(script.story.cityWins&Story::citySwitch))
                            throw std::runtime_error("City switch interaction");
                        return;
                    }
                    if(!prompt && !(room.area==17611 && id==112 && answer==1) && !(room.area==17763 && id==184) && !(room.area==17549 && id==97) && id!=1229 && id!=1230 && id!=1231 && id!=2766) throw std::runtime_error("Missing interaction prompt");
                };
                interactDungeon(2700);
                if(!confirmSave) throw std::runtime_error("Moon Ark station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Moon Ark station save");
                field_key(SDLK_RETURN);
                if(shots) view.capture="moon-station.bmp";
                view.render(r,room,player,pilot,frame);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Moon Ark save");
                crossGate(3001,17957);
                interactDungeon(2155);
                if(!prompt || !view.inventory.opened(2155) || !view.inventory.items[477]) throw std::runtime_error("Moon Ark chest");
                if(shots) view.capture="moon-box.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                field_key(SDLK_RETURN);
                crossGate(3001,17955);
                crossGate(3002,17959); crossGate(3003,17961); crossGate(3004,17967);
                crossGate(3007,17969);
                interactDungeon(2161);
                if(view.inventory.opened(2161) || !prompt || prompt->messageId!=4727 || boxPages.size()!=1)
                    throw std::runtime_error("Locked chest");
                field_key(SDLK_RETURN);
                if(!prompt || prompt->lines.size()!=2) throw std::runtime_error("Protection explanation");
                field_key(SDLK_RETURN);
                crossGate(3009,17975); crossGate(3010,17977); crossGate(3011,17979);
                auto moneyBefore=script.story.credits;
                interactDungeon(2162); field_key(SDLK_RETURN);
                interactDungeon(2162); field_key(SDLK_RETURN);
                if(script.story.credits!=moneyBefore+10000 || !view.inventory.opened(2162))
                    throw std::runtime_error("Moon Ark credit chest");
                crossGate(3011,17977); crossGate(3010,17975); crossGate(3009,17969);
                crossGate(3008,17971);
                auto arkKeys=[&](std::initializer_list<SDL_Keycode> seq) { for(auto k:seq) field_key(k); };
                // These assisted replays selected 478 and 550 before the
                // SUB setter corrected their menu order. Verify the item too.
                auto issueSalvage=[&] {
                    int actor=roaming.actor;
                    field_key(SDLK_RETURN);
                    if(actor==0) field_key(SDLK_DOWN);
                    if(actor>1 || roaming.step!=BattleMenu::Attack ||
                       roaming.setup.choice(actor,roaming.selected).item!=Story::weapon[actor])
                        throw std::runtime_error("Replay equipment selection");
                    arkKeys({SDLK_RETURN,SDLK_RETURN});
                };
                auto leadOrder=[](const BattleSetup& setup,int actor,int index) {
                    if(actor==0 && setup.count[0]==3 && setup.choice(0,1).item==478 &&
                       setup.choice(0,2).item==573 && (index==1 || index==2)) return 3-index;
                    return index;
                };
                arkKeys({SDLK_M,SDLK_DOWN,SDLK_DOWN,SDLK_RETURN,SDLK_RIGHT,SDLK_RETURN,SDLK_DOWN,SDLK_LEFT,SDLK_RETURN,
                         SDLK_Z,SDLK_UP,SDLK_UP,SDLK_RETURN});
                if(camp.mode!=Camp::Items) throw std::runtime_error("Ark inventory");
                for(size_t k=0;k<camp.order.size() && camp.order.at(camp.cursor)!=852;++k) field_key(SDLK_DOWN);
                arkKeys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN,SDLK_M});
                if(script.story.hp!=camp.hp() || script.story.owner!=std::array<uint16_t,2>{1,2})
                    throw std::runtime_error("Ark party preparation");
                camp.cursor=0;
                crossGate(3012,17973);
                if(room.contact.id!=1300) throw std::runtime_error("Missing Ark encounter");
                player.pos=room.contact.center; active=0;
                if(!events() || script.pages.empty() || initialTeam.terrain!=41)
                    throw std::runtime_error("Missing Ark battle");
                int lastLine=170;
                while(!script.pages.empty() && script.pages.front().dialogueArena==&roaming) {
                    const auto& line=script.pages.front();
                    if(script.story.stage!=17 || line.lines.empty() || (line.messageId!=lastLine && line.messageId!=lastLine+1))
                        throw std::runtime_error("Ark exchange");
                    if(shots && lastLine==170) view.capture="ark-dialogue.bmp";
                    lastLine=line.messageId;
                    view.render(r,room,player,pilot,frame,nullptr,&line);
                    field_key(SDLK_RETURN);
                }
                if(lastLine!=175 || script.story.stage!=18 || script.pages.empty() || script.pages.front().menu!=&roaming)
                    throw std::runtime_error("Ark handoff");
                if(shots) view.capture="ark-battle.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                for(int round=0;round<30 && !roaming.won();++round) {
                    roaming.tick(.2f);
                    for(int i=0;i<2 && roaming.step!=BattleMenu::Playback;++i) {
                        roaming.tick(.2f);
                        int target=roaming.setup.player.hp<=roaming.setup.partner.hp?0:1;
                        if(!roaming.available(1) && (!roaming.setup.player.hp || !roaming.setup.partner.hp))
                            target=roaming.actor;
                        int hp=target?roaming.setup.partner.hp:roaming.setup.player.hp;
                        bool revive=hp==0;
                        if(!i && hp<=65 && roaming.available(revive?1:0)>0) {
                            arkKeys({SDLK_UP,SDLK_RETURN});
                            if(revive) field_key(SDLK_DOWN);
                            field_key(SDLK_RETURN);
                            if(roaming.recipient!=target) field_key(SDLK_RIGHT);
                            field_key(SDLK_RETURN);
                        } else issueSalvage();
                    }
                    for(auto& hit:roaming.turn.hits) std::cout<<"Ark hit "<<int(hit.actor)<<" "<<int(hit.target)<<" "<<hit.delta<<" "<<hit.hp<<std::endl;
                    if(roaming.step!=BattleMenu::Playback) throw std::runtime_error("Ark commands");
                    for(int i=0;i<1500 && roaming.step==BattleMenu::Playback;++i) roaming.tick(.1f);
                    if(roaming.defeated()) throw std::runtime_error("Ark defeat");
                    if(!roaming.won()) field_key(SDLK_RETURN);
                }
                if(!roaming.won()) throw std::runtime_error("Ark victory");
                field_key(SDLK_RETURN);
                if(script.story.stage!=20 || room.area!=17939 || !script.pages.empty()) throw std::runtime_error("Ark result");
                std::cout<<"Ark victory "<<script.story.hp<<" "<<script.story.fritzHp<<" "<<script.story.credits<<std::endl;
                crossGate(2938,5); crossGate(3546,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Moon Ark exit");
                auto afterBoss=load_room(archive,mods,{17973,3012},script.story.stage>=17);
                if(afterBoss.contact.id) throw std::runtime_error("Ark boss replay");
                std::cout<<"Moon Ark audit "<<links<<" "<<boxes<<" "<<stations<<" "<<script.story.stage<<std::endl;
                crossGate(3546,5); crossGate(2938,17939);
                talk(12,"marie-bedroom.bmp",202);
                crossGate(2939,17941);
                if(script.story.stage!=22) throw std::runtime_error("Aeon introduction");
                crossGate(2939,17939); crossGate(2939,17941); crossGate(2939,17939);
                crossGate(2938,5); crossGate(3546,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Aeon save");
                std::cout<<"Bedroom return "<<script.story.stage<<std::endl;
                auto summoned=script.story;
                enterWorld(3510);
                // The west gate stays closed pending Ox's briefing.
                crossGate(3510,4);
                enterWorld(3534);
                for(int choice:{0,1}) {
                    requestedChoice=choice;
                    script.restoreStory(summoned);
                    crossGate(3534,17489); crossGate(2803,17501); crossGate(2812,17505);
                    if(script.story.stage!=23 || answer!=choice) throw std::runtime_error("Ox reply");
                    crossGate(2812,17501); crossGate(2803,17489); crossGate(3534,4);
                    if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Ox save");
                }
                enterWorld(3510);
                crossGate(3510,18173);
                if(room.contact.id!=1452 || room.objects.size()!=1) throw std::runtime_error("Verde entry");
                interactDungeon(2723);
                if(!confirmSave) throw std::runtime_error("Verde station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Verde station save");
                field_key(SDLK_RETURN);
                if(shots) view.capture="verde-west.bmp";
                view.render(r,room,player,pilot,frame);
                player.pos=room.contact.center; active=0;
                if(!events() || room.contact.id || script.story.stage!=24) throw std::runtime_error("Verde contact");
                crossGate(3064,18175);
                if(room.objects.size()!=4) throw std::runtime_error("Verde courtyard");
                if(shots) view.capture="verde-center.bmp";
                view.render(r,room,player,pilot,frame);
                auto loot=[&](unsigned id,unsigned item,unsigned quantity) {
                    unsigned before=view.inventory.items.at(item);
                    auto tools=view.inventory.items.at(941);
                    interactDungeon(id);
                    if(protectedBox) {
                        if(protectedBox!=id || !tools || prompt->messageId!=4728 || prompt->choices.size()!=2)
                            throw std::runtime_error("Protected box prompt");
                        field_key(SDLK_RETURN);
                        if(view.inventory.items.at(941)!=tools-1) throw std::runtime_error("Tool cost");
                        while(!boxPages.empty()) field_key(SDLK_RETURN);
                    }
                    if(!view.inventory.opened(id) || view.inventory.items.at(item)!=before+quantity)
                        throw std::runtime_error("Verde chest "+std::to_string(id));
                    field_key(SDLK_RETURN);
                    interactDungeon(id);
                    if(view.inventory.items.at(item)!=before+quantity) throw std::runtime_error("Verde duplicate");
                    field_key(SDLK_RETURN);
                };
                loot(2265,941,1); loot(2266,435,1); loot(2267,858,1); loot(2268,852,3);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Verde save");
                auto fieldLevel=script.durability;
                script.durability=8;
                script.story.fritzUpgrade=8;
                // Disposable combat fixture. Carry damage and consumable use across all five fights.
                view.inventory.items[852]=24;
                script.story.hp=uint16_t(camp.hp());
                script.story.fritzHp=uint16_t(camp.maxFor(1));
                for(unsigned id:{1442u,1439u,1443u,1440u,1441u}) {
                    // Use the camp item path to repair both pilots between battles.
                    for(int who=0;who<2;++who) if(camp.health(who)<camp.maxFor(who)) {
                        arkKeys({SDLK_M,SDLK_RETURN});
                        if(camp.mode!=Camp::Items) throw std::runtime_error("Verde inventory");
                        auto kit=std::find(camp.order.begin(),camp.order.end(),852u);
                        if(kit==camp.order.end()) throw std::runtime_error("Verde kit shortage");
                        camp.cursor=int(kit-camp.order.begin());
                        field_key(SDLK_RETURN);
                        if(camp.who!=who) field_key(SDLK_RIGHT);
                        field_key(SDLK_RETURN);
                        if(camp.mode!=Camp::Receipt) throw std::runtime_error("Verde repair");
                        field_key(SDLK_M);
                    }
                    auto it=std::find_if(room.defenders.begin(),room.defenders.end(),[&](auto& c){return c.id==id;});
                    if(it==room.defenders.end()) throw std::runtime_error("Missing defender");
                    bool reached=false;
                    for(int j=0;j<32 && !reached;++j) {
                        player.pos=it->center;
                        player.pos.x+=.8f*it->reach*std::sin(j*.19634954f);
                        player.pos.z+=.8f*it->reach*std::cos(j*.19634954f);
                        reached=player.step(0,0) && player.trigger(room)==id && player.defenderTerrain()==24;
                    }
                    active=0;
                    if(!reached || !events() || defenderId!=id) throw std::runtime_error("Defender contact");
                    std::cout<<"Defender "<<id<<" terrain "<<initialTeam.terrain<<std::endl;
                    if(id==1442) {
                        if(shots) view.capture="verde-fight.bmp";
                        view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                        roaming.tick(.2f);
                        field_key(SDLK_Z);
                        if(defenderId || !script.pages.empty() || script.story.verdeWins || room.defenders.size()!=5)
                            throw std::runtime_error("Defender cancel");
                        active=0;
                        if(!events()) throw std::runtime_error("Defender retry");
                    }
                    for(int round=0;round<40 && !roaming.won();++round) {
                        for(int i=0;i<2 && roaming.step!=BattleMenu::Playback;++i) {
                            roaming.tick(.2f);
                            int target=roaming.setup.player.hp<=roaming.setup.partner.hp?0:1;
                            int hp=target?roaming.setup.partner.hp:roaming.setup.player.hp;
                            if(i==0 && hp>0 && hp<145 && roaming.available(0)) {
                                arkKeys({SDLK_UP,SDLK_RETURN,SDLK_RETURN});
                                if(roaming.recipient!=target) field_key(SDLK_RIGHT);
                                field_key(SDLK_RETURN);
                            } else issueSalvage();
                        }
                        if(roaming.step!=BattleMenu::Playback) throw std::runtime_error("Defender orders");
                        for(int t=0;t<1800 && roaming.step==BattleMenu::Playback;++t) roaming.tick(.1f);
                        if(roaming.defeated()) throw std::runtime_error("Defender defeat "+std::to_string(id));
                        if(!roaming.won()) field_key(SDLK_RETURN);
                    }
                    if(!roaming.won()) throw std::runtime_error("Defender victory");
                    field_key(SDLK_RETURN);
                    std::cout<<"Verde win "<<id<<" "<<script.story.verdeWins<<" "<<script.story.hp<<" "<<script.story.fritzHp<<" "<<script.story.credits<<std::endl;
                    if(verdeBoss) {
                        if(script.story.stage!=25 || initialTeam.terrain!=20 || initialTeam.opponents[2].id!=168 ||
                           !initialTeam.recruited() || initialTeam.third.id!=8 || initialTeam.thirdParts[0]!=11 ||
                           initialTeam.choice(2,0).item!=536 || initialTeam.choice(2,1).item!=508)
                            throw std::runtime_error("Hal recruitment");
                        int introPages=0;
                        while(!script.pages.empty() && script.pages.front().dialogueArena==&roaming) {
                            ++introPages;
                            if(script.pages.front().messageId!=261) throw std::runtime_error("Gouf intro");
                            if(shots) view.capture="gouf-intro.bmp";
                            view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                            field_key(SDLK_RETURN);
                        }
                        if(script.story.stage!=26 || introPages!=6) throw std::runtime_error("Gouf stage");
                        roaming.tick(.2f);
                        field_key(SDLK_Z);
                        if(!verdeBoss || script.pages.empty()) throw std::runtime_error("Gouf skipped");
                        // Queue both repairs, then back out of the two orders separately.
                        for(int a=0;a<2;++a) {
                            roaming.tick(.2f);
                            arkKeys({SDLK_UP,SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
                        }
                        if(roaming.actor!=2 || roaming.available(0)!=initialTeam.stock[0]-2)
                            throw std::runtime_error("Hal reserved stock");
                        field_key(SDLK_Z);
                        if(roaming.actor!=1 || roaming.available(0)!=initialTeam.stock[0]-1)
                            throw std::runtime_error("Fritz reserved stock");
                        field_key(SDLK_Z);
                        if(roaming.actor || roaming.available(0)!=initialTeam.stock[0])
                            throw std::runtime_error("GM reserved stock");
                        bool halStrike=false;
                        for(int round=0;round<50 && !roaming.won();++round) {
                            for(int i=0;i<3 && roaming.step!=BattleMenu::Playback;++i) {
                                roaming.tick(.2f);
                                if(roaming.actor==2 && round==0) {
                                    if(shots) view.capture="hal-command.bmp";
                                    view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                                }
                                arkKeys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
                            }
                            if(roaming.step!=BattleMenu::Playback) throw std::runtime_error("Gouf orders");
                            for(int t=0;t<1800 && roaming.step==BattleMenu::Playback;++t) {
                                auto& hit=roaming.turn.hits.at(roaming.action);
                                if(!halStrike && hit.actor==2 && hit.target==8 && !hit.counter && roaming.actionTime>=.7f) {
                                    halStrike=true;
                                    if(shots) view.capture="hal-strike.bmp";
                                    view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                                }
                                roaming.tick(.1f);
                            }
                            if(roaming.defeated()) throw std::runtime_error("Gouf defeat");
                            if(!roaming.won()) field_key(SDLK_RETURN);
                        }
                        if(!halStrike || !roaming.won()) throw std::runtime_error("Gouf victory");
                        field_key(SDLK_RETURN);
                        std::cout<<"Gouf victory "<<script.story.halHp<<" "<<script.story.halExp<<" "<<script.story.credits<<std::endl;
                    }
                    if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint() || player.trigger(room)==id)
                        throw std::runtime_error("Verde defender persistence");
                    auto saved=slot.read(worldStatus).value();
                    auto restored=load_room(archive,mods,{saved.area,3064},true,saved.story.verdeWins);
                    Player probe(restored);
                    if(!probe.restore(saved) || restored.defenders.size()!=room.defenders.size() ||
                       std::any_of(restored.defenders.begin(),restored.defenders.end(),[&](auto& c){return c.id==id;}))
                        throw std::runtime_error("Defender respawn");
                    script.restoreStory(saved.story);
                }
                if(script.story.verdeWins!=31 || !room.defenders.empty()) throw std::runtime_error("Verde clear");
                std::cout<<"Verde kits "<<int(view.inventory.items[852])<<std::endl;
                if(script.story.stage!=28 || camp.recruited() || script.story.hp!=std::max(1,int(roaming.turn.player.hp)) || script.story.fritzHp!=std::max(1,int(roaming.turn.partner.hp)))
                    throw std::runtime_error("Gouf field return");
                std::cout<<"Gouf return "<<script.story.stage<<" "<<script.story.hp<<" "<<script.story.fritzHp<<std::endl;
                // Isolated roster test. The actual post-battle script has already removed Hal.
                const auto afterGouf=checkpoint();
                auto guest=afterGouf.story;
                guest.stage=26;
                guest.hp=guest.fritzHp=0;
                guest.halHp=uint16_t(camp.hal.maxHp(guest.halUpgrade)-10);
                view.inventory.items[852]=8;
                script.restoreStory(guest);
                arkKeys({SDLK_M});
                if(shots) view.capture="hal-party.bmp";
                view.render(r,room,player,pilot,0.f);
                camp.cmd=3;
                arkKeys({SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Status || camp.who!=2 || camp.health(2)!=script.story.halHp)
                    throw std::runtime_error("Hal status");
                if(shots) view.capture="hal-status.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_Z);
                camp.cmd=0;
                field_key(SDLK_RETURN);
                camp.cursor=int(std::find(camp.order.begin(),camp.order.end(),852u)-camp.order.begin());
                field_key(SDLK_RETURN);
                for(int i=0;i<3 && camp.who!=2;++i) field_key(SDLK_DOWN);
                arkKeys({SDLK_RETURN,SDLK_M});
                if(camp.health(2)!=camp.maxFor(2) || view.inventory.items[852]!=7) throw std::runtime_error("Hal repair");
                std::cout<<"Hal camp "<<camp.health(2)<<" "<<int(view.inventory.items[852])<<std::endl;
                script.restoreStory(afterGouf.story);
                view.inventory=afterGouf.inventory;
                camp.refresh();
                camp.cursor=camp.who=0;
                if(checkpoint()!=afterGouf) throw std::runtime_error("Guest fixture leaked");
                crossGate(3065,18175); // Fritz turns the party back through stage 28.
                crossGate(3064,18173);
                if(room.contact.id) throw std::runtime_error("Verde repeated contact");
                crossGate(3510,4);
                enterWorld(3511);
                crossGate(3511,18177);
                if(room.objects.size()!=1) throw std::runtime_error("Verde east");
                loot(2269,228,1);
                if(shots) view.capture="verde-east.bmp";
                view.render(r,room,player,pilot,frame);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Verde east save");
                crossGate(3065,18177);
                crossGate(3511,4);
                std::cout<<"Verde return "<<script.story.stage<<std::endl;
                enterWorld(3534);
                auto beforePaymentTicks=view.effectTicks;
                auto beforePaymentHud=std::move(view.fieldHud);
                auto due=script.story.credits;
                for(int visitIndex=0;visitIndex<2;++visitIndex) {
                    crossGate(3534,17489); crossGate(2803,17501); crossGate(2812,17505);
                    if(script.story.stage!=29 || script.story.credits!=due+1000)
                        throw std::runtime_error("Angelia reward or repeat");
                    crossGate(2812,17501); crossGate(2803,17489); crossGate(3534,4);
                    if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                        throw std::runtime_error("Angelia payment save");
                    script.restoreStory(slot.read(worldStatus)->story);
                }
                std::cout<<"Ox payment "<<due<<" "<<script.story.credits<<" "<<script.story.stage<<std::endl;
                auto landing=player;
                bool recruited=false;
                for(int path=0;path<16 && !recruited;++path) {
                    player=landing;
                    player.yaw=path*.39269908f;
                    for(int n=0;n<400;++n) {
                        auto previous=player.pos;
                        if(moveField(0x1080,1.f/30)) {
                            if(player.pos.x!=previous.x || player.pos.z!=previous.z || player.pos.y!=previous.y ||
                               player.distanceMoved || std::hypot(previous.x-room.angeliaCenter.x,previous.z-room.angeliaCenter.z)>100.001f)
                                throw std::runtime_error("World limit rollback");
                            recruited=true;
                            break;
                        }
                        if(player.distanceMoved<.001f) break;
                    }
                }
                if(!recruited || script.story.stage!=30 || !camp.recruited() || script.story.thirdId()!=1 ||
                   camp.health(2)!=camp.maxFor(2) || camp.health(2)<=0 || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Aeon recruitment");
                auto joined=slot.read(worldStatus).value();
                script.restoreStory(joined.story);
                if(!player.restore(joined) || moveField(0x1080,1.f/30) || player.distanceMoved<.001f)
                    throw std::runtime_error("Aeon release");
                arkKeys({SDLK_M});
                if(shots) view.capture="aeon-party.bmp";
                view.render(r,room,player,pilot,0.f);
                camp.cmd=3;
                arkKeys({SDLK_RETURN,SDLK_UP});
                if(camp.who!=2 || camp.pilotName(2)!="Aeon") throw std::runtime_error("Aeon status");
                if(shots) view.capture="aeon-status.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                WorldEncounters aeonFight;
                aeonFight.members={65535,65535,2,65535,65535};
                startBattle(aeonFight,2);
                if(initialTeam.third.id!=1 || initialTeam.thirdParts[0]!=7 || initialTeam.count[2]!=3 ||
                   initialTeam.choice(2,0).item!=609 || initialTeam.choice(2,1).item!=478 || initialTeam.choice(2,2).item!=457)
                    throw std::runtime_error("Aeon loadout");
                for(int i=0;i<2;++i) {
                    roaming.tick(.2f);
                    arkKeys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
                }
                roaming.tick(.2f);
                if(roaming.actor!=2) throw std::runtime_error("Aeon turn");
                arkKeys({SDLK_RETURN,SDLK_UP});
                if(shots) view.capture="aeon-command.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                field_key(SDLK_RETURN);
                if(roaming.step!=BattleMenu::Attack || roaming.selected!=2 || initialTeam.third.charge>=3)
                    throw std::runtime_error("Aeon cannon requires three EN");
                arkKeys({SDLK_UP,SDLK_RETURN,SDLK_RETURN});
                if(roaming.step!=BattleMenu::Playback || roaming.command.item!=478)
                    throw std::runtime_error("Aeon machine gun order");
                for(int round=0;round<20;++round) {
                    for(int t=0;t<1800 && roaming.step==BattleMenu::Playback;++t) roaming.tick(.1f);
                    if(roaming.step!=BattleMenu::Pending || roaming.defeated()) throw std::runtime_error("Aeon battle");
                    bool won=roaming.won();
                    field_key(SDLK_RETURN);
                    if(won) break;
                    for(int i=0;i<3 && roaming.step!=BattleMenu::Playback;++i) {
                        roaming.tick(.2f);
                        arkKeys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
                    }
                }
                if(!script.pages.empty() || !script.story.aeonExp || script.story.halExp!=joined.story.halExp ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Aeon settlement");
                std::cout<<"Aeon joins "<<script.story.stage<<" "<<joined.story.aeonHp<<" "<<script.story.aeonHp<<" "
                         <<script.story.aeonExp<<" "<<script.story.credits<<std::endl;
                enterWorld(3536);
                requestedChoice=1;
                crossGate(3536,4);
                if(script.story.stage!=30 || answer!=1) throw std::runtime_error("Eisengrad refusal");
                requestedChoice=0;
                crossGate(3536,18197);
                if(script.story.stage!=31 || room.contact.id!=1522) throw std::runtime_error("Eisengrad entry");
                crossGate(3518,4);
                crossGate(3536,18197);
                camp.cmd=0;
                for(int who=0;who<2;++who) if(camp.health(who)<camp.maxFor(who)) {
                    arkKeys({SDLK_M,SDLK_RETURN});
                    auto kit=std::find(camp.order.begin(),camp.order.end(),852u);
                    if(kit==camp.order.end()) throw std::runtime_error("Eisengrad kit shortage");
                    camp.cursor=int(kit-camp.order.begin());
                    field_key(SDLK_RETURN);
                    for(int i=0;i<3 && camp.who!=who;++i) field_key(SDLK_DOWN);
                    arkKeys({SDLK_RETURN,SDLK_M});
                }
                interactDungeon(2731);
                if(!confirmSave) throw std::runtime_error("Eisengrad station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Eisengrad save");
                field_key(SDLK_RETURN);
                if(shots) view.capture="eisengrad-entry.bmp";
                view.render(r,room,player,pilot,frame);
                // Follow the straight road from arrival 3518 into the first contact.
                player=Player(room);
                active=player.trigger(room);
                int steps=0;
                while(steps<600 && player.trigger(room)!=1522 && player.step(.25f,0)) ++steps;
                if(!steps || player.trigger(room)!=1522 || !events() || !guardianBattle || script.pages.empty() ||
                   initialTeam.terrain!=20 || initialTeam.opponents[1].id!=169 || initialTeam.opponents[2].id!=169 ||
                   initialTeam.opponents[1].hp!=130 || initialTeam.opponents[2].hp!=130)
                    throw std::runtime_error("Guardian contact "+std::to_string(steps));
                if(shots) view.capture="guardian-fight.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                // Smoke only. Plan legal orders on copies and replay them through the UI.
                constexpr int roundLimit=110;
                using Orders=std::array<int,3>;
                // Regular weapon orders encode target*10 + slot. Boost orders also
                // need a menu index and an optional gun selection.
                constexpr int boostOrder=100;
                auto visitOrders=[&](const BattleMenu& start,auto&& visit) {
                    Orders orders{};
                    auto search=[&](auto&& self,const BattleMenu& m)->void {
                        if(m.step==BattleMenu::Playback) {
                            int score=0;
                            for(auto& e:m.turn.enemies) if(e.id!=0xffff && e.hp>0) score-=6*e.hp+900;
                            for(auto& a:{m.turn.player,m.turn.partner,m.turn.third}) if(a.hp>0) score+=a.hp+300+15*a.charge;
                            visit(m,orders,score);
                            return;
                        }
                        int a=m.actor;
                        if(fixedContact==909 || fixedContact==1545 || hangarPatrol(fixedContact) || fixedContact==912 || fixedContact==913) {
                            const auto& moves=m.setup.boosts[a];
                            for(size_t b=0;b<moves.size();++b) {
                                const auto& move=moves[b];
                                if(!m.setup.canBoost(a,move) || move.friendly()) continue;
                                int weapons=move.chooseGun()?m.setup.count[a]:1;
                                for(int gun=0;gun<weapons;++gun) {
                                    if(move.chooseGun() && !move.accepts(m.setup.choice(a,gun))) continue;
                                    auto trial=m;
                                    auto& cmd=trial.command;
                                    cmd={}; cmd.actor=uint8_t(a); cmd.kind=3; cmd.item=move.id;
                                    cmd.extra=move.chooseGun()?m.setup.choice(a,gun).item:0x7fff;
                                    if(!trial.setup.opponents[trial.target].hp) trial.cycle(1);
                                    cmd.targets[0]=uint8_t(6+trial.target); cmd.targets[1]=255;
                                    orders[a]=boostOrder+int(b)*10+gun+1000*trial.target;
                                    trial.selected=int(b);
                                    trial.submit();
                                    self(self,trial);
                                }
                            }
                        }
                        // Include Charge, Defend, kits and all equipped attacks.
                        for(int index=-5;index<m.setup.count[a];++index) {
                            int j=leadOrder(m.setup,a,index);
                            auto trial=m;
                            auto& cmd=trial.command;
                            cmd={}; cmd.actor=uint8_t(a); cmd.targets[1]=255;
                            if(j<=-4) {
                                cmd.kind=uint8_t(1-j); cmd.targets[0]=uint8_t(a);
                            } else if(j<0) {
                                int who=-1-j, kit=!m.setup.ally(who).hp;
                                if(!m.eligible(kit,who) || m.available(kit)<=0) continue;
                                cmd.kind=4; cmd.item=kit?858:852; cmd.targets[0]=uint8_t(who);
                            } else {
                                auto& attack=m.setup.choice(a,j);
                                if(!attack.usable(m.setup.ally(a).charge)) continue;
                                cmd.kind=1; cmd.item=attack.item; cmd.extra=255;
                            }
                            if(j<0) {
                                orders[a]=j;
                                trial.submit();
                                self(self,trial);
                            } else {
                                for(int t=0;t<5;++t) {
                                    auto& enemy=m.setup.opponents[t];
                                    if(enemy.id==0xffff || enemy.hp<=0) continue;
                                    auto shot=trial;
                                    shot.command.targets[0]=uint8_t(6+t);
                                    orders[a]=10*t+j;
                                    shot.submit();
                                    self(self,shot);
                                }
                            }
                        }
                    };
                    search(search,start);
                };
                // Keep several routes through healing, EN recovery and lethal volleys.
                // Never assign a preview back to the game. Replay through field_key.
                auto planTeamBattle=[&](const BattleMenu& start) {
                    struct Route { BattleMenu menu; std::vector<Orders> inputs; int score; };
                    std::vector<Route> frontier{{start,{},0}};
                    const size_t width=(fixedContact>=909 && fixedContact<=913) || fixedContact==1545 || hangarPatrol(fixedContact)?24:6;
                    for(int round=0;round<roundLimit && !frontier.empty();++round) {
                        std::vector<Route> next;
                        for(const auto& path:frontier) {
                            visitOrders(path.menu,[&](const BattleMenu& m,const Orders& orders,int score) {
                                if(m.defeated()) return;
                                if(fixedContact==909 || fixedContact==1545 || hangarPatrol(fixedContact) || fixedContact==912 || fixedContact==913) {
                                    // Retain routes that can survive the next volley and afford Boosts.
                                    for(auto& ally:{m.turn.player,m.turn.partner,m.turn.third})
                                        if(ally.hp>0) score+=3*ally.hp+170*ally.charge+900;
                                }
                                bool clear=true;
                                for(auto& e:m.turn.enemies) if(e.id!=0xffff && e.hp>0) clear=false;
                                if(clear) score+=1000000;
                                if(next.size()>=width && score<=next.back().score) return;
                                // Skip equivalent outcomes reached by different
                                // inputs. The preview consumes its own stock and EN.
                                for(const auto& r:next) if(r.score==score &&
                                    r.menu.turn.rng==m.turn.rng && r.menu.setup.stock==m.setup.stock &&
                                    r.menu.turn.player.charge==m.turn.player.charge && r.menu.turn.partner.charge==m.turn.partner.charge &&
                                    r.menu.turn.third.charge==m.turn.third.charge && r.menu.turn.player.hp==m.turn.player.hp &&
                                    r.menu.turn.partner.hp==m.turn.partner.hp &&
                                    r.menu.turn.third.hp==m.turn.third.hp) {
                                    bool same=true;
                                    for(int i=0;i<5;++i)
                                        if(r.menu.turn.enemies[i].hp!=m.turn.enemies[i].hp) same=false;
                                    if(same) return;
                                }
                                auto pos=std::find_if(next.begin(),next.end(),[&](auto& r){return r.score<score;});
                                auto it=next.insert(pos,Route{m,path.inputs,score});
                                it->inputs.push_back(orders);
                                if(next.size()>width) next.pop_back();
                            });
                        }
                        for(auto& route:next) {
                            auto& m=route.menu;
                            m.step=BattleMenu::Pending;
                            if(m.won()) {
                                std::cout<<(script.story.stage>=249?"Fortress planned ":fixedContact==1335?"Xamel planned ":dn24Fight(fixedContact)?"DN24 planned ":dn11Fight(fixedContact)?"DN11 planned ":fixedContact==909?"Raven planned ":"Campaign planned ")<<fixedContact<<" rounds "<<route.inputs.size()<<std::endl;
                                return route.inputs;
                            }
                            m.advanceRound();
                        }
                        if((fixedContact==909 || fixedContact==1545 || hangarPatrol(fixedContact) || fixedContact==912 || fixedContact==913) && (round<8 || round%5==0 || next.empty())) {
                            auto& lead=frontier.front().menu.setup;
                            std::cout<<"Raven search "<<round<<" party "<<lead.player.hp<<" "<<lead.partner.hp
                                <<" "<<lead.third.hp<<" enemy "<<lead.opponents[2].hp<<" routes "<<next.size()<<std::endl;
                        }
                        frontier=std::move(next);
                    }
                    throw std::runtime_error("No battle route for contact "+std::to_string(fixedContact));
                };
                auto fightContact=[&](bool exerciseRetry=false) {
                    if(!roaming.setup.logic) throw std::runtime_error("Missing campaign SENTO AI");
                    std::vector<Orders> planned;
                    if(exerciseRetry) {
                        // Start the loss probe wounded. Leave initialTeam and the enemies
                        // untouched so the retry must restore the full encounter.
                        for(auto* ally:{&roaming.setup.player,&roaming.setup.partner,&roaming.setup.third})
                            if(ally->hp>0) ally->hp=1;
                        roaming.previewEnemies();
                    } else planned=planTeamBattle(roaming);
                    for(int round=0;round<roundLimit;++round) {
                        // Deliberately leave the enemy unopposed on the loss/restart path.
                        auto orders=exerciseRetry?Orders{-5,-5,-5}:planned.at(round);
                        for(int i=0;i<3 && roaming.step!=BattleMenu::Playback;++i) {
                            roaming.tick(.2f);
                            int j=orders.at(roaming.actor);
                            if(j>=boostOrder) {
                                int target=j/1000,move=(j%1000-boostOrder)/10,gun=(j-boostOrder)%10;
                                const auto& skill=roaming.setup.boosts.at(roaming.actor).at(move);
                                std::cout<<"Raven Boost "<<round<<" "<<roaming.actor<<" "<<skill.id<<" "<<gun<<std::endl;
                                arkKeys({SDLK_DOWN,SDLK_RETURN});
                                for(int k=0;k<move;++k) field_key(SDLK_DOWN);
                                field_key(SDLK_RETURN);
                                if(skill.chooseGun()) {
                                    for(int k=0;k<gun;++k) field_key(SDLK_DOWN);
                                    field_key(SDLK_RETURN);
                                }
                                if(!skill.group()) for(int k=0;k<5 && roaming.target!=target;++k) field_key(SDLK_RIGHT);
                                if(roaming.step!=BattleMenu::BoostTarget || (!skill.group() && roaming.target!=target) || (fixedContact==909 && roaming.target!=2) ||
                                   roaming.selected!=move) throw std::runtime_error("Raven Boost selection");
                                field_key(SDLK_RETURN);
                                continue;
                            }
                            if(j<=-4) {
                                field_key(SDLK_RIGHT);
                                roaming.tick(.25f);
                                if(j==-5) field_key(SDLK_DOWN);
                                field_key(SDLK_RETURN);
                                continue;
                            }
                            if(j<0) {
                                int who=-1-j;
                                arkKeys({SDLK_UP,SDLK_RETURN});
                                if(!roaming.setup.ally(who).hp) field_key(SDLK_DOWN);
                                field_key(SDLK_RETURN);
                                for(int k=0;k<3 && roaming.recipient!=who;++k) field_key(SDLK_RIGHT);
                            } else {
                                field_key(SDLK_RETURN);
                                for(int k=0;k<j%10;++k) field_key(SDLK_DOWN);
                                field_key(SDLK_RETURN);
                                for(int k=0;k<5 && roaming.target!=j/10;++k) field_key(SDLK_RIGHT);
                            }
                            field_key(SDLK_RETURN);
                        }
                        if(roaming.step!=BattleMenu::Playback || !roaming.setup.logic || roaming.turn.hits.empty())
                            throw std::runtime_error("Campaign command playback "+std::to_string(fixedContact));
                        for(int t=0;t<1800 && roaming.step==BattleMenu::Playback;++t) roaming.tick(.1f);
                        if(exerciseRetry && roaming.step==BattleMenu::Pending && roaming.defeated()) {
                            field_key(SDLK_RETURN);
                            for(int n=0;n<3;++n)
                                if(roaming.setup.ally(n).hp!=initialTeam.ally(n).hp)
                                    throw std::runtime_error("Campaign retry HP");
                            for(int n=0;n<5;++n)
                                if(roaming.setup.opponents[n].hp!=initialTeam.opponents[n].hp)
                                    throw std::runtime_error("Campaign retry opponents");
                            return;
                        }
                        if(roaming.step!=BattleMenu::Pending || roaming.defeated()) throw std::runtime_error("Contact "+std::to_string(fixedContact)+" battle round "+std::to_string(round)+" step "+std::to_string(roaming.step)+" lost "+std::to_string(roaming.defeated()));
                        bool won=roaming.won();
                        field_key(SDLK_RETURN);
                        if(won) {
                            if(round+1!=int(planned.size())) throw std::runtime_error("Campaign route diverged");
                            return;
                        }
                    }
                    throw std::runtime_error("Campaign round limit "+std::to_string(fixedContact));
                };
                fightContact();
                if(!script.pages.empty() || script.story.stage!=33 || guardianBattle || room.contact.id ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Guardian settlement");
                auto clearedGate=slot.read(worldStatus).value();
                auto revisit=load_room(archive,mods,{clearedGate.area,3518},contactCleared(clearedGate.area,clearedGate.story.stage));
                if(revisit.contact.id) throw std::runtime_error("Guardian replay");
                std::cout<<"Eisengrad Guardians "<<steps<<" "<<script.story.stage<<" "<<script.story.credits<<std::endl;
                crossGate(3072,18199);
                int halSteps=0;
                while(halSteps<1000 && player.trigger(room)!=1523 && player.step(.25f,0)) ++halSteps;
                if(!halSteps || player.trigger(room)!=1523 || !events() || room.area!=17569 || script.story.stage!=35)
                    throw std::runtime_error("Hal transfer "+std::to_string(halSteps));
                if(shots) view.capture="eisengrad-town.bmp";
                view.render(r,room,player,pilot,frame);
                int bridgeSteps=0;
                while(bridgeSteps<500 && player.trigger(room)!=3565 && player.step(0,-.05f)) ++bridgeSteps;
                if(!bridgeSteps || player.trigger(room)!=3565 || !events() || room.area!=17571)
                    throw std::runtime_error("Eisengrad bridge walk "+std::to_string(bridgeSteps));
                std::cout<<"Eisengrad bridge steps "<<bridgeSteps<<std::endl;
                crossGate(3565,17569);
                crossGate(3536,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Town return save");
                crossGate(3536,17569);
                crossGate(3565,17571);
                crossGate(2829,17611);
                crossGate(2840,17615);
                crossGate(2843,17607);
                if(script.story.stage!=38) throw std::runtime_error("Hal briefing");
                crossGate(2843,17615);
                crossGate(2843,17607);
                crossGate(2843,17615);
                crossGate(2840,17611);
                crossGate(2829,17571);
                crossGate(3565,17569);
                crossGate(3536,4);
                if(script.story.stage!=39 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Hal briefing save");
                crossGate(3536,17569);
                std::cout<<"Hal transfer "<<halSteps<<" "<<script.story.stage<<" "<<room.area<<std::endl;
                // DN13A05 has a town exit. TN03A01 uses the same arrival for its world gate
                // and its dungeon marker, with no reverse 3518 HIT face.
                room=load_room(archive,mods,{18205,3078},true);
                player=Player(room);
                crossGate(3078,17569);
                if(room.area!=17569 || script.story.stage!=39) throw std::runtime_error("DN13 town exit");
                int dnLinks=0;
                for(unsigned area=18197;area<=18257;area+=2) {
                    auto probe=load_room(archive,mods,{area,0},true);
                    Player spawn(probe);
                    for(auto route:probe.routes) if(dn13(route.destination.area)) {
                        auto other=load_room(archive,mods,route.destination,true);
                        Player arrival(other);
                        ++dnLinks;
                    }
                }
                if(dnLinks!=74) throw std::runtime_error("DN13 dnLinks "+std::to_string(dnLinks));
                std::cout<<"DN13 rooms 31 links "<<dnLinks<<std::endl;
                enterWorld(3503);
                crossGate(3503,4);
                if(script.story.stage!=39) throw std::runtime_error("Pirate Base early access");
                auto beforePort=script.story;
                for(int reply:{0,1}) {
                    script.restoreStory(beforePort);
                    enterWorld(3535);
                    requestedChoice=reply;
                    crossGate(3535,17531);
                    if(script.story.stage!=41 || answer!=reply || room.objects.empty())
                        throw std::runtime_error("Port Marley arrival");
                    if(shots) view.capture="marley-arrival.bmp";
                    view.render(r,room,player,pilot,frame);
                    crossGate(3535,4);
                    if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                        throw std::runtime_error("Port Marley save");
                    crossGate(3535,17531);
                    std::cout<<"Port Marley gate "<<reply<<" "<<script.story.stage<<std::endl;
                }
                crossGate(3557,17533);
                crossGate(3559,17535);
                int dockSteps=0;
                while(dockSteps<400 && player.trigger(room)!=1918 && player.step(0,.05f)) ++dockSteps;
                if(!dockSteps || player.trigger(room)!=1918 || !events() || !script.story.dockSeen || room.contact.id ||
                   script.story.stage!=41 || !player.step(0,0)) throw std::runtime_error("Dock meeting "+std::to_string(dockSteps));
                std::cout<<"Aeon dock "<<dockSteps<<" "<<script.story.stage<<" "<<script.story.dockSeen<<std::endl;
                crossGate(3559,17533);
                crossGate(3557,17531);
                crossGate(3535,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Dock save");
                script.restoreStory(slot.read(worldStatus)->story);
                crossGate(3535,17531);
                crossGate(3557,17533);
                crossGate(3559,17535);
                if(room.contact.id) throw std::runtime_error("Dock scene replay");
                interactDungeon(2);
                if(!prompt || prompt->messageId!=4941) throw std::runtime_error("Aeon followup");
                for(int i=0;i<20 && prompt;++i) field_key(SDLK_RETURN);
                if(prompt) throw std::runtime_error("Aeon dialogue");
                crossGate(3559,17533);
                crossGate(3557,17531);
                crossGate(2819,17545);
                crossGate(3563,17555);
                crossGate(2825,17549);
                requestedChoice=1;
                interactDungeon(97);
                if(answer!=1 || script.story.stage!=41 || prompt) throw std::runtime_error("Constable refusal");
                requestedChoice=0;
                interactDungeon(97);
                if(answer!=0 || script.story.stage!=44 || prompt) throw std::runtime_error("Constable accepted");
                interactDungeon(97);
                if(!prompt || prompt->messageId!=4934) throw std::runtime_error("Constable repeat");
                for(int i=0;i<20 && prompt;++i) field_key(SDLK_RETURN);
                if(prompt) throw std::runtime_error("Constable dialogue");
                crossGate(2825,17555);
                crossGate(3563,17545);
                crossGate(2819,17531);
                crossGate(3535,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Constable save");
                std::cout<<"Port Marley return "<<script.story.stage<<" "<<room.area<<std::endl;
                enterWorld(3503);
                crossGate(3503,18025);
                if(script.story.stage!=45) throw std::runtime_error("Pirate Base entry");
                if(shots) view.capture="pirate-entry.bmp";
                view.render(r,room,player,pilot,frame);
                // Isolate combat coverage from supplies consumed by the earlier regression fights.
                script.durability=8;
                script.story.fritzUpgrade=script.story.aeonUpgrade=8;
                view.inventory.items[852]=80;
                camp.refresh();
                auto prepareDefender=[&](unsigned id) {
                    // Refill the assisted route at the first DN10 contact, after
                    // the uninterrupted fifth Verde patrol and boss sequence.
                    if(id==1454 || id==1468 || id==1545 || hangarPatrol(id) || id==912 || id==913 || id==909 || dn11Fight(id) || cityFight(id) || dn25Fight(id) || allianceFight(id) || taigaFight(id) || id==1337 || ravineFight(id) || dn24Fight(id) || siegeFight(id) || id==1335 || mineFight(id)) {
                        view.inventory.items[852]=99;
                        view.inventory.items[858]=50;
                        camp.refresh();
                    }
                    // Each Repair Kit restores 150 HP. Larger builds can need more than five.
                    if(id!=1358) for(int who=0;who<3;++who) if(who!=1 || !script.story.fritzAway()) for(int kitNo=0;kitNo*150<camp.maxFor(who) && camp.health(who)<camp.maxFor(who);++kitNo) {
                        camp.cmd=0;
                        arkKeys({SDLK_M,SDLK_RETURN});
                        auto kit=std::find(camp.order.begin(),camp.order.end(),852u);
                        if(kit==camp.order.end()) throw std::runtime_error("Pirate repair stock");
                        camp.cursor=int(kit-camp.order.begin());
                        field_key(SDLK_RETURN);
                        for(int i=0;i<3 && camp.who!=who;++i) field_key(SDLK_DOWN);
                        arkKeys({SDLK_RETURN,SDLK_M});
                    }
                };
                auto fightDefender=[&](unsigned id) {
                    prepareDefender(id);
                    auto it=std::find_if(room.defenders.begin(),room.defenders.end(),[&](auto& c){return c.id==id;});
                    if(it==room.defenders.end()) throw std::runtime_error("Missing pirate "+std::to_string(id));
                    bool reached=false;
                    for(int j=0;j<32 && !reached;++j) {
                        player.pos=it->center;
                        // The A02 trigger origin is 2.31 units below its walkable surface.
                        if(id==1329) player.pos.y+=2.31f;
                        // DN25A01's last two origins are 2.05 units below the HIT floor.
                        if(id==1788 || id==1789) player.pos.y=99.748f;
                        // The northern siege markers sit two units below the street.
                        if(id>=1532 && id<=1534) player.pos.y=0;
                        player.pos.x+=.7f*it->reach*std::sin(j*.19634954f);
                        player.pos.z+=.7f*it->reach*std::cos(j*.19634954f);
                        // PCSX2 dhupper2, the bridge floor is three units above the NPC origin.
                        // Contacts captured in dy-dk20 and dy-dkclear11.
                        if(id==1498) player.pos={319.95554f,.382086f,-20.968317f};
                        if(id==1499) player.pos={249.22015f,.382086f,-16.178028f};
                        if(id==1413) player.pos={-99.799385f,24.736099f,-78.461594f};
                        reached=player.step(0,0) && player.trigger(room)==id && (!allianceFight(id) || player.defenderTerrain()==(room.area==18057?50:21)) && (!taigaFight(id) || player.defenderTerrain()==26) && (!dn24Fight(id) || player.defenderTerrain()==46) && (!dn25Fight(id) || player.defenderTerrain()==50) && (!cityFight(id) || player.defenderTerrain()==(id==1413?29:id==1411?35:32)) && (cityFight(id) || allianceFight(id) || id==1337 || ravineFight(id) || id==1335 || (mineFight(id) && player.defenderTerrain()!=1) || id>=1462 || id==1358 || player.defenderTerrain()==17 || j>=24);
                    }
                    active=0;
                    if(!reached || !events()) throw std::runtime_error("Defender trigger "+std::to_string(id));
                    if(id==1358) return;
                    if(id==1337 || ravineFight(id)) std::cout<<"Ravine arena "<<id<<" "<<initialTeam.terrain<<" "<<initialTeam.credits<<" "<<initialTeam.experience<<std::endl;
                    if(taigaFight(id)) std::cout<<"Taiga arena "<<id<<" "<<initialTeam.terrain<<" "<<initialTeam.credits<<" "<<initialTeam.experience<<std::endl;
                    if(siegeFight(id)) std::cout<<"Siege arena "<<id<<" "<<initialTeam.terrain<<std::endl;
                    if(fixedContact!=id || (cityFight(id)?initialTeam.terrain!=(id==1413?25:id==1411?31:28):id==1337?initialTeam.terrain!=16:ravineFight(id)?!initialTeam.terrain:dn25Fight(id)?initialTeam.terrain!=46:dn24Fight(id)?initialTeam.terrain!=42:siegeFight(id)?!initialTeam.terrain:id==1335?initialTeam.terrain!=12:mineFight(id)?(initialTeam.terrain!=11 && initialTeam.terrain!=48 && initialTeam.terrain!=1):allianceFight(id)?initialTeam.terrain!=(room.area==18057?46:17):taigaFight(id)?initialTeam.terrain!=22:dn11Fight(id)?initialTeam.terrain!=20:id>=1462?initialTeam.terrain!=21:id==1352?initialTeam.terrain!=14:(initialTeam.terrain!=13 && !(id==1355 && initialTeam.terrain==1)))) throw std::runtime_error("Pirate arena "+std::to_string(initialTeam.terrain));
                    if(dn24Fight(id)) {
                        if(initialTeam.credits!=375 || initialTeam.experience!=(id==1768?1100:750))
                            throw std::runtime_error("DN24 rewards");
                        for(int j=0;j<5;++j) {
                            bool special=id==1768 && j==2;
                            if(initialTeam.opponents[j].id!=(special?36:35) || initialTeam.opponents[j].hp!=(special?740:290))
                                throw std::runtime_error("DN24 roster");
                        }
                    }
                    if(cityFight(id)) {
                        constexpr std::array<unsigned,5> expected[]={
                            {107,107,107,107,107},{37,37,107,107,65535},
                            {65535,107,108,107,65535},{65535,106,38,106,65535},{106,37,37,37,65535},{37,37,37,37,37}};
                        if(battleRoster!=expected[id-1408] || std::any_of(room.defenders.begin(),room.defenders.end(),
                            [&](auto& c){return c.id==id;})) throw std::runtime_error("City battle setup");
                    }
                    if(dn11Fight(id)) {
                        constexpr std::array<unsigned,5> teams[]={
                            {65535,37,38,37,65535},{106,116,116,106,65535}};
                        // SentoNaibu_NigeruCmdChk: START_BATTLE2 sets GLB_DATA+12F5E.
                        if(initialTeam.third.id!=10 || roaming.setup.thirdName()!="Vargas")
                            throw std::runtime_error("DN11 pilot identity");
                        if(roaming.wheel.cmdOk[7]!=-1) throw std::runtime_error("DN11 retreat enabled");
                        if(battleRoster!=teams[id-1498] || std::any_of(room.defenders.begin(),room.defenders.end(),
                           [&](const auto& d){return d.id==id;})) throw std::runtime_error("DN11 team setup");
                    }
                    std::string image=dn11Fight(id)?"road-fight-"+std::to_string(id)+".bmp":cityFight(id)?"city-fight-"+std::to_string(id)+".bmp":dn25Fight(id)?"system04-fight-"+std::to_string(id)+".bmp":allianceFight(id)?"alliance-patrol-"+std::to_string(id)+".bmp":taigaFight(id)?"taiga-"+std::to_string(id)+".bmp":(id==1337 || ravineFight(id))?"ravine-fight-"+std::to_string(id)+".bmp":dn24Fight(id)?"dn24-"+std::to_string(id)+".bmp":siegeFight(id)?"siege-"+std::to_string(id)+".bmp":id==1335?"xamel-battle.bmp":script.story.thirdSlot==2?"gavenger-battle.bmp":script.story.thirdSlot==1 && !mineFight(id)?"tremmie-battle.bmp":
                        (mineFight(id)?"mine-":id>=1462?"dn10-":"pirate-")+std::to_string(id)+".bmp";
                    if(shots) view.capture=image.c_str();
                    view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                    if(script.story.thirdSlot==1 && !ravineFight(id) && !mineFight(id) && !siegeFight(id) && !dn24Fight(id) && !dn25Fight(id) && !cityFight(id)) {
                        if(initialTeam.count[2]!=5 || initialTeam.choice(2,0).item!=531 ||
                           initialTeam.choice(2,1).item!=480 || initialTeam.choice(2,2).item!=447 ||
                           initialTeam.choice(2,3).item!=447 || initialTeam.choice(2,4).item!=574 ||
                           initialTeam.positions[2]!=std::array<uint16_t,7>{0,1,4,3,5,0,0})
                            throw std::runtime_error("GM Command mounts");
                        for(int i=0;i<2;++i) {
                            roaming.tick(.2f);
                            arkKeys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
                        }
                        roaming.tick(.2f);
                        arkKeys({SDLK_RETURN,SDLK_UP});
                        if(roaming.actor!=2 || roaming.selected!=4) throw std::runtime_error("Tremmie turn");
                        if(shots) view.capture="tremmie-command.bmp";
                        view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                        arkKeys({SDLK_RETURN,SDLK_RETURN});
                        if(roaming.step!=BattleMenu::Playback || roaming.command.item!=574)
                            throw std::runtime_error("Tremmie command");
                        restartBattle();
                    }
                    auto beforeFight=script.story;
                    fightContact(id==1374 || taigaFight(id) || id==1337 || id==1338 || id==1341 || id==1768 || id==1408 || id==1498);
                    if(id==1408) {
                        if(fixedContact!=id || roaming.step!=BattleMenu::Commands || roaming.rounds ||
                           script.story!=beforeFight || roaming.setup.stock!=initialTeam.stock ||
                           room.defenders.size()!=1 || room.defenders.front().id!=1409)
                            throw std::runtime_error("City retry");
                        fightContact();
                    }
                    if(id==1498) {
                        if(fixedContact!=id || roaming.step!=BattleMenu::Commands || roaming.rounds ||
                           script.story!=beforeFight || roaming.setup.stock!=initialTeam.stock ||
                           room.defenders.size()!=1 || room.defenders.front().id!=1499)
                            throw std::runtime_error("DN11 retry");
                        fightContact();
                    }
                    if(dn11Fight(id) && (script.story.credits!=beforeFight.credits+initialTeam.credits ||
                       script.story.dkProgress!=(beforeFight.dkProgress|roadBit(id)) || script.story.stage!=247))
                        throw std::runtime_error("DN11 settlement");
                    if(cityFight(id) && (script.story.credits!=beforeFight.credits+initialTeam.credits ||
                       script.story.cityWins!=(beforeFight.cityWins|cityBit(id)) || script.story.stage!=205))
                        throw std::runtime_error("City settlement");
                    if(id==1374 || taigaFight(id)) {
                        if(fixedContact!=id || roaming.step!=BattleMenu::Commands || roaming.rounds || script.story!=beforeFight ||
                           roaming.setup.stock!=initialTeam.stock || script.pages.size()!=1 || script.pages.front().menu!=&roaming)
                            throw std::runtime_error("Taiga retry");
                        std::cout<<(id==1374?"Alliance retry ":"Taiga retry ")<<id<<" "<<script.story.credits<<std::endl;
                        fightContact();
                        if(fixedContact || script.story.credits!=beforeFight.credits+initialTeam.credits)
                            throw std::runtime_error("Taiga settlement "+std::to_string(id));
                    }
                    if(id==1337) {
                        if(fixedContact!=id || roaming.step!=BattleMenu::Commands || roaming.rounds ||
                           roaming.setup.stock!=initialTeam.stock || script.story!=beforeFight ||
                           roaming.setup.opponents[2].id!=176 || roaming.setup.opponents[2].hp!=4500 ||
                           initialTeam.credits!=2000 || initialTeam.experience!=5000 || script.story.stage!=134)
                            throw std::runtime_error("Apsalus retry");
                        std::cout<<"Apsalus retry "<<script.story.stage<<" "<<script.story.credits<<" "<<roaming.setup.opponents[2].hp<<std::endl;
                        fightContact();
                        // XP is settled before a defeated pilot is raised to 1 HP.
                        if(initialTeam.third.id!=6 || script.story.liFangExp!=beforeFight.liFangExp+
                           (roaming.turn.third.hp?initialTeam.experience:0))
                            throw std::runtime_error("Apsalus Li Fang experience");
                        if(fixedContact || script.story.credits!=beforeFight.credits+2000 ||
                           script.story.stage!=135 || room.area!=4) throw std::runtime_error("Apsalus settlement");
                    }
                    if(id==1338 || id==1341) {
                        if(fixedContact!=id || roaming.step!=BattleMenu::Commands || roaming.rounds ||
                           roaming.setup.stock!=initialTeam.stock || script.story!=beforeFight ||
                           room.defenders.size()!=1 || room.defenders.front().id!=id ||
                           script.pages.size()!=1 || script.pages.front().menu!=&roaming)
                            throw std::runtime_error("Ravine retry settlement");
                        std::cout<<"Ravine retry "<<id<<" "<<script.story.stage<<" "<<script.story.credits<<std::endl;
                        fightContact();
                        if(fixedContact || script.story.credits!=beforeFight.credits+initialTeam.credits ||
                           script.story.stage!=(id==1341?133:132) || !slot.write(checkpoint()) ||
                           slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Ravine victory checkpoint");
                    }
                    if(id==1768) {
                        // Verify the intact formation before replaying the SP patrol.
                        if(fixedContact!=id || roaming.step!=BattleMenu::Commands || roaming.rounds ||
                           roaming.setup.opponents[2].hp!=740 || roaming.setup.stock!=initialTeam.stock ||
                           script.story!=beforeFight || room.defenders.size()!=1 || room.defenders.front().id!=id ||
                           script.pages.size()!=1 || script.pages.front().menu!=&roaming)
                            throw std::runtime_error("DN24 SP retry");
                        std::cout<<"DN24 retry "<<id<<" "<<script.story.stage<<" "<<script.story.credits<<std::endl;
                        fightContact();
                        if(script.story.credits!=beforeFight.credits+initialTeam.credits)
                            throw std::runtime_error("DN24 SP settlement");
                    }
                    if(fixedContact || !script.pages.empty() || std::any_of(room.defenders.begin(),room.defenders.end(),
                        [&](auto& c){return c.id==id;})) throw std::runtime_error("Pirate settlement");
                    std::cout<<(dn11Fight(id)?"DN11 win ":cityFight(id)?"City win ":dn25Fight(id)?"Escape win ":allianceFight(id)?"Alliance settlement ":taigaFight(id)?"Taiga settlement ":(id==1337 || ravineFight(id))?"Ravine win ":dn24Fight(id)?"DN24 win ":siegeFight(id)?"Siege win ":id==1335?"Xamel win ":script.story.thirdSlot==2?"Gavenger win ":mineFight(id)?"Mine win ":script.story.thirdSlot?"Tremmie win ":id>=1462?"DN10 win ":"Pirate win ")<<id<<" "<<script.story.stage<<" "<<script.story.credits<<" "
                             <<script.story.hp<<" "<<script.story.fritzHp<<" "<<script.story.thirdHp()<<std::endl;
                };
                crossGate(3678,18027);
                fightDefender(1353);
                crossGate(3678,18025);
                crossGate(3679,18029);
                crossGate(3680,18031);
                fightDefender(1354);
                interactDungeon(2709);
                if(!confirmSave) throw std::runtime_error("Pirate save point");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Pirate save");
                field_key(SDLK_RETURN);
                crossGate(3681,18033);
                fightDefender(1355);
                fightDefender(1356);
                crossGate(3684,18035);
                crossGate(3684,18033);
                if(script.story.stage!=46 || std::any_of(room.defenders.begin(),room.defenders.end(),
                    [](auto& c){return c.id==1356;})) throw std::runtime_error("Pirate story replay");
                crossGate(3685,18037);
                fightDefender(1357);
                crossGate(3687,18039);
                fightDefender(1358);
                if(script.story.stage!=47 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Pirate warning save");
                std::cout<<"Pirate warning "<<script.story.stage<<" "<<room.area<<std::endl;
                fightDefender(1352);
                if(script.story.stage!=52 || room.area!=18037 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Zock return save");
                std::cout<<"Zock return "<<script.story.stage<<" "<<room.area<<std::endl;
                crossGate(3687,18039);
                if(!room.defenders.empty()) throw std::runtime_error("Zock respawn");
                enterWorld(3535);
                crossGate(3535,17531);
                crossGate(2819,17545);
                crossGate(3563,17555);
                crossGate(2825,17549);
                auto beforeBounty=script.story.credits;
                interactDungeon(97);
                if(prompt || !script.story.bountyPaid || script.story.credits!=beforeBounty+2000)
                    throw std::runtime_error("Pirate bounty");
                interactDungeon(97);
                if(!prompt || prompt->messageId!=4934 || script.story.credits!=beforeBounty+2000)
                    throw std::runtime_error("Repeated pirate bounty");
                for(int i=0;i<20 && prompt;++i) field_key(SDLK_RETURN);
                crossGate(2825,17555);
                crossGate(3563,17545);
                crossGate(2819,17531);
                crossGate(3535,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Pirate bounty save");
                std::cout<<"Marley bounty "<<beforeBounty<<" "<<script.story.credits<<std::endl;
                enterWorld(3536);
                crossGate(3536,17569);
                crossGate(3565,17571);
                crossGate(2829,17611);
                crossGate(2840,17615);
                auto supplies=view.inventory.items;
                for(unsigned k:{902u,892u,936u}) supplies[k]=uint8_t(std::min(99,int(supplies[k])+(k==902?50:1)));
                for(int visit=0;visit<2;++visit) {
                    crossGate(2843,17607);
                    if(script.story.stage!=53 || view.inventory.items!=supplies) throw std::runtime_error("Hal supplies");
                    crossGate(2843,17615);
                }
                crossGate(2840,17611);
                crossGate(2829,17571);
                crossGate(3565,17569);
                crossGate(3536,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Hal supply save");
                std::cout<<"Hal supplies "<<script.story.stage<<" "<<int(supplies[902])<<" "<<int(supplies[892])<<" "<<int(supplies[936])<<std::endl;
                enterWorld(3529);
                crossGate(3529,18639);
                if(room.objects.size()!=3) throw std::runtime_error("G System 02 objects");
                interactDungeon(2760);
                if(!confirmSave) throw std::runtime_error("G System 02 station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("G System 02 station save");
                field_key(SDLK_RETURN);
                if(prompt) throw std::runtime_error("Station dismissal");
                crossGate(3758,18641);
                player.pos=room.contact.center;
                active=0;
                if(!player.step(0,0) || !events() || script.story.stage!=54 || room.contact.id)
                    throw std::runtime_error("G System 02 Aeon contact");
                auto card=view.inventory.items[936];
                view.inventory.items[936]=0;
                crossGate(3267,18641);
                if(script.story.system02) throw std::runtime_error("Missing card accepted");
                view.inventory.items[936]=card;
                crossGate(3267,18643);
                if(script.story.system02!=Story::CardDoor || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Card door persistence");
                crossGate(3268,18643);
                interactDungeon(1229);
                if(room.system02Flags!=7) throw std::runtime_error("Switch not activated");
                interactDungeon(1229);
                if(script.story.system02!=7 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("G System 02 switch persistence");
                crossGate(3268,18645);
                if(script.story.stage!=55 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("G System 02 activation");
                player.pos=room.contact.center;
                active=0;
                if(!player.step(0,0) || player.trigger(room)!=1739) throw std::runtime_error("Gavenger approach");
                if(shots) view.capture="system02-core.bmp";
                view.render(r,room,player,pilot,frame);
                if(!events() || script.story.stage!=57 || room.contact.id || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Gavenger return");
                crossGate(3268,18643);
                crossGate(3268,18645);
                if(room.contact.id) throw std::runtime_error("Gavenger repeated");
                {
                    auto beforeGarage=checkpoint();
                    auto previousOrder=camp.order;
                    auto previousPlayer=player;
                    auto previousActive=active;
                    interactDungeon(2761);
                    if(!prompt || prompt->choices.size()!=3) throw std::runtime_error("G System garage terminal");
                    field_key(SDLK_RETURN);
                    if(prompt || camp.mode!=Camp::GarageMenu || !camp.limitedBay)
                        throw std::runtime_error("G System garage menu");
                    if(shots) view.capture="garage-units.bmp";
                    view.render(r,room,player,pilot,frame);
                    field_key(SDLK_RETURN); field_key(SDLK_RETURN);
                    if(camp.bay!=Camp::Bay::Slots) throw std::runtime_error("Garage part selection");
                    if(shots) view.capture="garage-parts.bmp";
                    view.render(r,room,player,pilot,frame);
                    for(int i=0;i<3;++i) field_key(SDLK_Z);
                    if(camp.mode!=Camp::Closed) throw std::runtime_error("Garage close");
                    bool entered=false;
                    for(auto& t:room.triggers) if(t.id==1257) {
                        auto& v=t.face.vertices;
                        float x=(v[0][0]+v[1][0]+v[2][0])/3,z=(v[0][1]+v[1][1]+v[2][1])/3;
                        auto& p=t.face.plane;
                        player.pos={x,-(p[0]*x+p[2]*z+p[3])/p[1],z};
                        active=0;
                        if(player.trigger(room)==1257 && events()) { entered=true; break; }
                    }
                    if(!entered || camp.bay!=Camp::Bay::Fabricate) throw std::runtime_error("G System trigger");
                    if(shots) view.capture="garage-system.bmp";
                    view.render(r,room,player,pilot,frame);
                    field_key(SDLK_RETURN); field_key(SDLK_DOWN); field_key(SDLK_RETURN); field_key(SDLK_Z);
                    if(view.inventory.items[892] || view.inventory.items[902] || camp.suit(-1).parts[0]!=9)
                        throw std::runtime_error("G System 02 Gouf");
                    auto tmp=slot.entry(1,14);
                    auto built=checkpoint();
                    if(!tmp.write(built) || tmp.read(worldStatus)!=built) throw std::runtime_error("G System build save");
                    script.story=beforeGarage.story; view.inventory=beforeGarage.inventory;
                    camp.order=previousOrder; camp.bayUnits.clear(); camp.restoreBuilds();
                    player=previousPlayer; active=previousActive;
                    std::cout<<"G System 02 garage and Gouf save passed"<<std::endl;
                }
                crossGate(3268,18643);
                crossGate(3267,18641);
                if(room.contact.id) throw std::runtime_error("G System 02 repeated Aeon");
                crossGate(3758,18639);
                crossGate(3529,4);
                std::cout<<"System 02 return "<<script.story.stage<<" "<<script.story.system02<<" "<<room.area<<std::endl;
                enterWorld(3512);
                crossGate(3512,18179);
                interactDungeon(2725);
                if(!confirmSave) throw std::runtime_error("DN10 station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("DN10 station save");
                field_key(SDLK_RETURN);
                crossGate(3066,18181);
                if(room.defenders.size()!=5 || room.objects.size()!=5) throw std::runtime_error("DN10 roster");
                for(unsigned id=1463;id<=1467;++id) {
                    view.inventory.items[852]=99;
                    view.inventory.items[858]=50;
                    camp.refresh();
                    fightDefender(id);
                }
                if(!room.defenders.empty()) throw std::runtime_error("DN10 room clear");
                crossGate(3067,18181);
                if(script.story.stage!=57) throw std::runtime_error("DN10 locked gate");
                crossGate(3066,18179);
                crossGate(3512,4);
                enterWorld(3513);
                crossGate(3513,18183);
                auto beforeTremmie=checkpoint();
                auto beforeTremmieOrder=camp.order;
                for(int reply:{0,1}) {
                    if(reply) {
                        script.restoreStory(beforeTremmie.story);
                        view.inventory=beforeTremmie.inventory;
                        camp.order=beforeTremmieOrder;
                        camp.refresh();
                        room=load_room(archive,mods,{18183,3067});
                        player=Player(room);
                        active=0;
                    }
                    requestedChoice=reply;
                    fightDefender(1462);
                    if(answer!=reply || !script.story.tremmieJoined() || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                        throw std::runtime_error("Tremmie recruitment");
                }
                crossGate(3513,4);
                crossGate(3513,18183);
                if(!room.defenders.empty()) throw std::runtime_error("Tremmie replay");
                auto& party60=script.story;
                auto savedAeon=party60.aeonHp, savedExp=party60.aeonExp;
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Switch || camp.who!=3) throw std::runtime_error("Tremmie selection");
                if(shots) view.capture="tremmie-switch.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_RETURN);
                if(party60.thirdId()!=3 || camp.health(2)!=camp.maxFor(2) || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Tremmie slot");
                script.restoreStory(slot.read(worldStatus)->story);
                if(shots) view.capture="tremmie-party.bmp";
                view.render(r,room,player,pilot,0.f);
                camp.cmd=3;
                arkKeys({SDLK_RETURN,SDLK_UP});
                if(camp.who!=2 || camp.pilotName(2)!="Tremmie") throw std::runtime_error("Tremmie status");
                if(shots) view.capture="tremmie-status.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                crossGate(3067,18181);
                if(party60.stage!=61) throw std::runtime_error("DN10 unlock");
                fightDefender(1465);
                std::cout<<"Tremmie party "<<initialTeam.third.id<<" "<<initialTeam.thirdParts[0]<<" "
                         <<initialTeam.thirdMax<<" "<<initialTeam.count[2]<<" "<<initialTeam.choice(2,0).item<<" "
                         <<initialTeam.choice(2,1).item<<" "<<initialTeam.choice(2,2).item<<" "<<initialTeam.choice(2,3).item<<" "
                         <<initialTeam.choice(2,4).item<<" "<<party60.tremmieExp<<std::endl;
                if(initialTeam.third.id!=3 || initialTeam.thirdParts[0]!=1 || !party60.tremmieExp ||
                   party60.aeonHp!=savedAeon || party60.aeonExp!=uint16_t(savedExp+initialTeam.experience) || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Tremmie settlement");
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_DOWN,SDLK_DOWN,SDLK_RETURN,SDLK_M});
                if(party60.thirdId()!=1 || party60.thirdHp()!=savedAeon) throw std::runtime_error("Restore Aeon");
                camp.cmd=camp.who=0;
                crossGate(3067,18183);
                crossGate(3513,4);
                if(party60.stage!=62 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("DN10 world introduction");
                std::cout<<"DN10 return "<<script.story.stage<<" "<<room.area<<" "<<answer<<std::endl;
                enterWorld(3537);
                crossGate(3537,6);
                if(party60.stage!=64) throw std::runtime_error("El Dar Samnia entry");
                crossGate(3589,17671);
                if(party60.stage!=65) throw std::runtime_error("Olivia introduction");
                crossGate(3590,17673);
                if(room.contact.id!=1929) throw std::runtime_error("Samnia side contact");
                player.pos=room.contact.center;
                active=0;
                if(!events() || !party60.samniaSeen || room.contact.id) throw std::runtime_error("Samnia conversation");
                crossGate(3590,17671);
                crossGate(3590,17673);
                if(room.contact.id) throw std::runtime_error("Repeated Samnia conversation");
                crossGate(3590,17671);
                crossGate(3589,6);
                crossGate(3537,4);
                enterWorld(3501);
                crossGate(3501,4);
                if(party60.stage!=65) throw std::runtime_error("Mining Base lock");
                enterWorld(3537);
                crossGate(3537,6);
                crossGate(3589,17671);
                crossGate(3592,17683);
                crossGate(3598,17685);
                crossGate(3599,17687);
                crossGate(2867,17701);
                if(room.contact.id!=1928) throw std::runtime_error("Elder contact");
                player.pos=room.contact.center;
                active=0;
                if(!events() || party60.stage!=67 || room.contact.id) throw std::runtime_error("Elder meeting");
                crossGate(2867,17687);
                crossGate(2867,17701);
                if(room.contact.id) throw std::runtime_error("Elder replay");
                crossGate(2867,17687);
                crossGate(3599,17685);
                crossGate(3598,17683);
                crossGate(3592,17671);
                crossGate(3589,6);
                crossGate(3537,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("El Dar Samnia save");
                crossGate(3537,6);
                crossGate(3589,17671);
                crossGate(3589,6);
                crossGate(3537,4);
                std::cout<<"El Dar Samnia return "<<party60.stage<<" "<<room.area<<" "<<party60.samniaSeen<<std::endl;
                enterWorld(3501);
                crossGate(3501,17981);
                if(party60.stage!=70) throw std::runtime_error("Mining Base intro");
                if(shots) view.capture="mine-entry.bmp";
                view.render(r,room,player,pilot,frame);
                interactDungeon(2704);
                if(!confirmSave) throw std::runtime_error("Mining Base save");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Mining Base save read");
                field_key(SDLK_RETURN);
                for(unsigned file=17981;file<=17999;file+=2) {
                    auto probe=load_room(archive,mods,{file,0});
                    std::cout<<"Mine room "<<file<<" "<<probe.defenders.size()<<" "<<probe.objects.size()<<std::endl;
                }
                fightDefender(1328);
                crossGate(3656,17983);
                fightDefender(1329);
                loot(2176,889,1);
                crossGate(3656,17981);
                crossGate(3657,17985);
                fightDefender(1327);
                crossGate(3659,17987);
                loot(2177,887,3); loot(2178,503,1); loot(2179,941,1);
                crossGate(3659,17985);
                crossGate(3657,17981);
                crossGate(3658,17989);
                loot(2180,891,1);
                fightDefender(1325);
                fightDefender(1326);
                crossGate(3661,17991);
                crossGate(3663,17995);
                party60.tremmieUpgrade=8;
                party60.thirdSlot=1;
                fightDefender(1321);
                fightDefender(1323);
                crossGate(3665,17997);
                loot(2181,892,1); loot(2182,896,15); loot(2183,437,1);
                fightDefender(1322);
                crossGate(3665,17995);
                crossGate(3666,17999);
                player.pos=room.contact.center;
                active=0;
                if(!events() || party60.stage!=70) throw std::runtime_error("Mine warning");
                crossGate(3666,17995);
                crossGate(3663,17991);
                crossGate(3662,17993);
                if(room.contact.id!=1330) throw std::runtime_error("Mine ambush contact");
                player.pos=room.contact.center;
                active=0;
                if(!events() || party60.stage!=71 || room.contact.id) throw std::runtime_error("Mine ambush");
                for(unsigned id:{1324u,1331u,1332u,1333u,1334u}) fightDefender(id);
                crossGate(3662,17991);
                if(party60.stage!=73 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Mine escape");
                crossGate(3661,17989);
                crossGate(3658,17981);
                crossGate(3501,4);
                std::cout<<"Mine return "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<std::endl;
                // Revisit with the newly recruited Dom and leave both reserves untouched.
                enterWorld(3501);
                crossGate(3501,17981);
                auto reserveBefore=party60;
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Switch || camp.who!=4) throw std::runtime_error("Gavenger selection");
                if(shots) view.capture="gavenger-switch.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_RETURN);
                if(party60.thirdId()!=4 || camp.health(2)!=camp.maxFor(2) || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Gavenger slot");
                script.restoreStory(slot.read(worldStatus)->story);
                if(shots) view.capture="gavenger-party.bmp";
                view.render(r,room,player,pilot,0.f);
                camp.cmd=3;
                arkKeys({SDLK_RETURN,SDLK_UP});
                if(camp.who!=2 || camp.pilotName(2)!="Gavenger") throw std::runtime_error("Gavenger status");
                if(shots) view.capture="gavenger-status.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                fightDefender(1328);
                std::cout<<"Gavenger party "<<initialTeam.third.id<<" "<<initialTeam.thirdParts[0]<<" "
                         <<initialTeam.thirdMax<<" "<<initialTeam.count[2];
                for(int i=0;i<initialTeam.count[2];++i) std::cout<<" "<<initialTeam.choice(2,i).item<<"/"<<int(initialTeam.positions[2][i]);
                std::cout<<" "<<party60.gavengerExp<<std::endl;
                if(initialTeam.third.id!=4 || initialTeam.thirdParts[0]!=10 || party60.gavengerExp!=uint16_t(reserveBefore.gavengerExp+220) ||
                   initialTeam.count[2]!=3 || initialTeam.choice(2,0).item!=552 || initialTeam.choice(2,1).item!=488 ||
                   initialTeam.choice(2,2).item!=593 || initialTeam.positions[2]!=std::array<uint16_t,7>{0,1,5,0,0,0,0} ||
                   party60.aeonHp!=reserveBefore.aeonHp || party60.aeonExp!=uint16_t(reserveBefore.aeonExp+initialTeam.experience) ||
                   party60.tremmieHp!=reserveBefore.tremmieHp || party60.tremmieExp!=uint16_t(reserveBefore.tremmieExp+initialTeam.experience) ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Gavenger settlement");
                crossGate(3658,17989);
                crossGate(3661,17991);
                crossGate(3663,17995);
                crossGate(3666,17999);
                party60.gavengerUpgrade=8;
                fightDefender(1335);
                if(party60.stage!=79 || room.contact.id || !room.defenders.empty() ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Xamel settlement");
                crossGate(3666,17995);
                crossGate(3666,17999);
                if(room.contact.id || !room.defenders.empty()) throw std::runtime_error("Xamel repeated");
                crossGate(3666,17995);
                crossGate(3663,17991);
                crossGate(3661,17989);
                crossGate(3658,17981);
                crossGate(3501,4);
                std::cout<<"Xamel return "<<party60.stage<<" "<<room.area<<std::endl;
                enterWorld(3536);
                crossGate(3536,18197);
                if(party60.stage!=80 || room.contact.id!=1524 || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Eisengrad siege arrival");
                if(shots) view.capture="siege-arrival.bmp";
                view.render(r,room,player,pilot,frame);
                crossGate(3518,4);
                crossGate(3536,18197);
                if(room.contact.id!=1524) throw std::runtime_error("Eisengrad siege revisit");
                std::cout<<"Siege return "<<party60.stage<<" "<<room.area<<" "<<room.contact.id<<std::endl;
                const auto siegeStart=checkpoint();
                for(int reply:{0,1}) {
                    if(reply) {
                        script.restoreStory(siegeStart.story);
                        room=load_room(archive,mods,{18197,3518},true,0,0,80);
                        player=Player(room);
                    }
                    requestedChoice=reply;
                    active=0;
                    player.pos=room.contact.center;
                    if(!events() || party60.stage!=81 || room.contact.id || answer!=0 ||
                       !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                        throw std::runtime_error("Rezner recruitment");
                    std::cout<<"Rezner reply "<<reply<<" "<<answer<<" "<<party60.reznerHp<<std::endl;
                }
                auto beforeGyan=party60;
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Switch || camp.who!=5) throw std::runtime_error("Rezner selection");
                if(shots) view.capture="rezner-switch.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_RETURN);
                if(party60.thirdId()!=7 || camp.health(2)!=camp.maxFor(2) || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Rezner slot");
                script.restoreStory(slot.read(worldStatus)->story);
                if(shots) view.capture="rezner-party.bmp";
                view.render(r,room,player,pilot,0.f);
                camp.cmd=3;
                arkKeys({SDLK_RETURN,SDLK_UP});
                if(camp.who!=2 || camp.pilotName(2)!="Rezner") throw std::runtime_error("Rezner status");
                if(shots) view.capture="rezner-status.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                party60.reznerUpgrade=8;
                crossGate(3072,18199);
                fightDefender(1525);
                std::cout<<"Rezner party "<<initialTeam.third.id<<" "<<initialTeam.thirdParts[0]<<" "
                         <<initialTeam.thirdMax<<" "<<initialTeam.count[2];
                for(int i=0;i<initialTeam.count[2];++i) std::cout<<" "<<initialTeam.choice(2,i).item<<"/"<<int(initialTeam.positions[2][i]);
                std::cout<<" "<<party60.reznerExp<<std::endl;
                if(initialTeam.third.id!=7 || initialTeam.thirdParts[0]!=13 || initialTeam.count[2]!=2 ||
                   initialTeam.choice(2,0).item!=538 || initialTeam.choice(2,1).item!=424 ||
                   initialTeam.positions[2]!=std::array<uint16_t,7>{0,4,0,0,0,0,0} || party60.reznerExp!=uint16_t(beforeGyan.reznerExp+420) ||
                   party60.gavengerHp!=beforeGyan.gavengerHp || party60.gavengerExp!=uint16_t(beforeGyan.gavengerExp+initialTeam.experience) ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Rezner settlement");
                fightDefender(1526); fightDefender(1527);
                crossGate(3073,18201);
                loot(2325,858,2); loot(2326,853,1); loot(2327,869,1);
                for(unsigned id=1528;id<=1531;++id) fightDefender(id);
                crossGate(3074,18203);
                if(party60.stage!=83 || room.contact.id!=1539 || party60.siegeWins!=127 ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Siege advance");
                std::cout<<"Siege advance "<<party60.stage<<" "<<room.area<<" "<<room.contact.id<<" "<<party60.siegeWins<<std::endl;
                view.inventory.items[852]=80;
                camp.refresh();
                loot(2328,852,5); loot(2329,880,2); loot(2330,854,1);
                player.pos=room.contact.center;
                active=0;
                if(!events() || room.contact.id || room.defenders.size()!=7) throw std::runtime_error("Siege wave");
                if(shots) view.capture="siege-wave.bmp";
                view.render(r,room,player,pilot,frame);
                for(unsigned id=1532;id<=1538;++id) {
                    fightDefender(id);
                    if(id==1534) {
                        if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Siege wave save");
                        script.restoreStory(slot.read(worldStatus)->story);
                        room=load_room(archive,mods,{18203,0},true,0,party60.siegeWins,party60.stage);
                        if(room.contact.id || room.defenders.size()!=4) throw std::runtime_error("Siege wave restore");
                    }
                }
                if(party60.stage!=84 || !room.defenders.empty() || room.contact.id ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Siege clear");
                std::cout<<"Siege clear "<<party60.stage<<" "<<room.area<<" "<<party60.siegeWins<<" "<<party60.credits<<std::endl;
                for(unsigned chest=2325;chest<=2330;++chest)
                    if(!view.inventory.opened(chest)) throw std::runtime_error("Siege chest flag");
                script.restoreStory(slot.read(worldStatus)->story);
                if(!events() || quit || party60.stage!=86 || room.area!=17613 || party60.reznerJoined() ||
                   party60.thirdSlot==3 || room.worldCell!=-1) throw std::runtime_error("Hal rescue transfer");
                if(shots) view.capture="hal-rescue-awake.bmp";
                view.render(r,room,player,pilot,frame);
                crossGate(2841,17611);
                if(party60.stage!=87) throw std::runtime_error("Gavenger corridor");
                crossGate(2841,17613);
                crossGate(2841,17611);
                crossGate(2829,17571);
                crossGate(3565,17569);
                crossGate(3536,17569);
                if(party60.stage!=87 || active!=3536) throw std::runtime_error("Premature departure");
                std::cout<<"Eisengrad blocked "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<std::endl;
                crossGate(3565,17571);
                crossGate(3570,17581);
                auto palaceContact=[&](unsigned id) {
                    if(room.contact.id!=id) throw std::runtime_error("Missing palace contact "+std::to_string(id));
                    player.pos=room.contact.center;
                    active=0;
                    if(!player.step(0,0) || player.trigger(room)!=id || !events() || room.contact.id)
                        throw std::runtime_error("Palace contact "+std::to_string(id));
                };
                palaceContact(1923);
                crossGate(3574,17585);
                crossGate(3575,17587);
                crossGate(3576,17589);
                crossGate(2839,17635);
                if(party60.stage!=89 || room.contact.id) throw std::runtime_error("Rezner palace entry");
                crossGate(3579,17637);
                crossGate(2849,17639);
                crossGate(3586,17651);
                crossGate(3588,17653);
                if(party60.stage!=90 || party60.credits!=32231) throw std::runtime_error("Palace award");
                crossGate(3588,17651);
                crossGate(3588,17653);
                crossGate(3588,17651);
                crossGate(3586,17639);
                crossGate(2849,17637);
                crossGate(3579,17635);
                palaceContact(1926);
                crossGate(2839,17589);
                crossGate(3576,17587);
                crossGate(3575,17585);
                crossGate(3574,17581);
                if(party60.stage!=92 || room.contact.id) throw std::runtime_error("Palace return");
                crossGate(3570,17571);
                crossGate(2829,17611);
                crossGate(2840,17615);
                auto beforeData=party60;
                auto beforeDataStock=view.inventory;
                for(int pick:{0,1}) {
                    if(pick) {
                        script.restoreStory(beforeData);
                        view.inventory=beforeDataStock;
                    }
                    requestedChoice=pick;
                    crossGate(2843,17607);
                    if(party60.stage!=94 || answer!=pick || party60.credits!=32231 ||
                       view.inventory.items[904+pick*2]!=std::min(99,beforeDataStock.items[904+pick*2]+50) ||
                       view.inventory.items[906-pick*2]!=beforeDataStock.items[906-pick*2])
                        throw std::runtime_error("Hal suit data choice");
                    crossGate(2843,17615);
                }
                crossGate(2843,17607);
                crossGate(2843,17615);
                crossGate(2840,17611);
                crossGate(2829,17571);
                crossGate(3565,17569);
                crossGate(3536,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Awakening save");
                auto invalid=checkpoint();
                invalid.story.thirdSlot=3;
                if(slot.write(invalid) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Departed pilot save");
                std::cout<<"Palace return "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<std::endl;
                requestedChoice=0;
                if(party60.stage!=95) throw std::runtime_error("Eisengrad radio");
                enterWorld(3546);
                crossGate(3546,5);
                crossGate(2938,17939);
                if(party60.stage!=96 || view.inventory.items[935]!=1) throw std::runtime_error("Ticket grant");
                crossGate(2938,5);
                crossGate(2938,17939);
                crossGate(2938,5);
                palaceContact(1973);
                if(room.area!=4 || party60.stage!=97 || view.inventory.items[935]!=1 ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Workshop ticket save");
                enterWorld(3539);
                crossGate(3539,17771);
                if(party60.stage!=98) throw std::runtime_error("Market approach");
                crossGate(3616,17773);
                requestedChoice=1;
                player.pos=room.contact.center;
                active=0;
                if(room.contact.id!=1938 || !events() || party60.stage!=98 || answer!=1 ||
                   room.contact.id!=1938 || player.trigger(room)==1938) throw std::runtime_error("Market refusal");
                requestedChoice=0;
                palaceContact(1938);
                if(party60.stage!=100 || room.area!=17775 || view.inventory.items[935]!=1)
                    throw std::runtime_error("Black Market admission");
                // Check both timing divisors before testing live dispatch.
                auto prison=load_asset(archive,mods,17167);
                for(int divisor:{1,2}) {
                    auto timer=DungeonEvents::prisonTimer(prison.bytes,divisor);
                    if(timer.poll(1,false,0,0) || timer.poll(0,true,0,0) ||
                       timer.poll(0,false,0x10,0) || timer.poll(0,false,0,2))
                        throw std::runtime_error("Blocked prison timeout");
                    for(int tick=0;tick<600/divisor;++tick)
                        if(timer.poll(0,false,0,0)) throw std::runtime_error("Early prison timeout");
                    if(timer.poll(0,false,0,0)!=4749 || timer.poll(0,false,0,2))
                        throw std::runtime_error("Prison timeout dispatch");
                    timer.cancel();
                    if(timer.poll(0,false,0,0)) throw std::runtime_error("Prison timeout cancellation");
                }
                std::cout<<"Prison timeout 4749 checked at both divisors"<<std::endl;
                crossGate(2889,17773);
                if(room.contact.id) throw std::runtime_error("Repeated ticket check");
                crossGate(3616,17771);
                crossGate(3539,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Market checkpoint");
                crossGate(3539,17771);
                crossGate(3616,17773);
                crossGate(2889,17775);
                crossGate(3617,17777);
                crossGate(3618,17779);
                requestedChoice=1;
                crossGate(2893,17787);
                if(party60.stage!=101 || answer!=1) throw std::runtime_error("Prison arrest");
                requestedChoice=0;
                crossGate(2894,17787);
                if(party60.stage!=102 || prisonUpdate(5)) throw std::runtime_error("Prison lock");
                crossGate(2894,17787);
                if(prisonUpdate(5) || !prisonUpdate(1./60) || party60.stage!=104 ||
                   prisonUpdate(12) || room.area!=17787 || player.pos.z!=prisonMark(4759).pos.z)
                    throw std::runtime_error("Prison release");
                smokeFloor=0;
                crossGate(2894,17787);
                smokeFloor=2;
                crossGate(2894,17793);
                if(party60.stage!=105 || player.pos.z!=prisonMark(4758).pos.z)
                    throw std::runtime_error("Control room meeting");
                smokeFloor=127;
                crossGate(2896,17781);
                smokeFloor=-1;
                crossGate(2897,17787);
                smokeFloor=1;
                crossGate(2894,17789);
                crossGate(2893,17779);
                crossGate(3618,17777);
                crossGate(3617,17775);
                crossGate(2889,17773);
                crossGate(3616,17771);
                crossGate(3539,4);
                if(party60.stage!=105 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Control room world save");
                std::cout<<"Market return "<<party60.stage<<" "<<room.area<<std::endl;
                crossGate(3539,17771);
                crossGate(3616,17773);
                crossGate(2889,17775);
                crossGate(3617,17777);
                crossGate(3618,17779);
                crossGate(2893,17789);
                smokeFloor=2;
                crossGate(2895,17793);
                if(room.contact.id!=11) throw std::runtime_error("Vargas contact");
                player.pos=room.contact.center;
                active=0;
                requestedChoice=1;
                if(!events() || answer!=1 || party60.stage!=105 || room.contact.id!=11)
                    throw std::runtime_error("Vargas refusal");
                active=0;
                requestedChoice=0;
                if(!events() || answer!=0 || !party60.vargasJoined() || party60.stage!=108 || room.area!=4 || player.pos.x!=330 || player.pos.z!=790 ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Gaw return checkpoint");
                crossGate(3530,7);
                crossGate(3270,18649);
                interactDungeon(2762);
                if(!confirmSave || party60.stage!=108) throw std::runtime_error("DN24 station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("DN24 station save");
                field_key(SDLK_RETURN);
                crossGate(3271,18651);
                if(party60.stage!=109) throw std::runtime_error("DN24 briefing");
                loot(2545,891,1);
                loot(2546,890,1);
                crossGate(3272,18651);
                if(party60.dn24Switch) throw std::runtime_error("DN24 locked door");
                interactDungeon(1230);
                interactDungeon(1230);
                if(!party60.dn24Switch) throw std::runtime_error("DN24 switch");
                crossGate(3271,18649);
                interactDungeon(2762);
                if(!confirmSave) throw std::runtime_error("DN24 station revisit");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("DN24 switch checkpoint");
                field_key(SDLK_RETURN);
                std::cout<<"DN24 station "<<party60.stage<<" "<<party60.dn24Switch<<" "
                         <<view.inventory.opened(2545)<<" "<<view.inventory.opened(2546)<<std::endl;
                crossGate(3270,7);
                crossGate(3269,4);
                crossGate(3530,7);
                crossGate(3270,18649);
                crossGate(3271,18651);
                crossGate(3272,18653);
                if(party60.stage!=110 || !party60.dn24Switch) throw std::runtime_error("DN24 cutaway");
                // Smoke fixture uses Gavenger's previously upgraded Dom.
                party60.thirdSlot=2;
                camp.refresh();
                for(unsigned target:{1764u,1765u,1766u}) fightDefender(target);
                auto dxEvent=[&](unsigned target,unsigned stage) {
                    if(room.contact.id!=target) throw std::runtime_error("DN24 missing trigger");
                    player.pos=room.contact.center;
                    active=0;
                    if(player.trigger(room)!=target || !events() || party60.stage!=stage || events())
                        throw std::runtime_error("DN24 scene return "+std::to_string(target));
                };
                dxEvent(1767,111);
                // Supply tuning kits in the test inventory and apply them through camp.
                auto tuneForReplay=[&](unsigned kit,int member) {
                    view.inventory.items.at(kit)=8;
                    camp.refresh();
                    for(int level=camp.tuning(kit,member);level<8;++level) {
                        camp.cmd=0;
                        arkKeys({SDLK_M,SDLK_RETURN});
                        auto it=std::find(camp.order.begin(),camp.order.end(),kit);
                        if(it==camp.order.end()) throw std::runtime_error("Missing tuning kit");
                        camp.cursor=int(it-camp.order.begin());
                        field_key(SDLK_RETURN);
                        for(int i=0;i<3 && camp.who!=member;++i) field_key(SDLK_DOWN);
                        arkKeys({SDLK_RETURN,SDLK_M});
                        if(camp.tuning(kit,member)!=level+1) throw std::runtime_error("Campaign tuning");
                    }
                };
                tuneForReplay(889,0);
                tuneForReplay(890,0);
                fightDefender(1768);
                if(!room.defenders.empty() || party60.stage!=111) throw std::runtime_error("DN24 settlement");
                dxEvent(1769,112);
                if(room.contact.id || !room.defenders.empty()) throw std::runtime_error("DN24 core replay");
                crossGate(3272,18653);
                if(party60.stage!=113 || room.contact.id) throw std::runtime_error("DN24 exit replay");
                crossGate(3272,18651);
                crossGate(3271,18649);
                interactDungeon(2762);
                if(!confirmSave) throw std::runtime_error("DN24 return station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("DN24 stage 113 checkpoint");
                field_key(SDLK_RETURN);
                std::cout<<"DN24 saved "<<party60.stage<<" "<<room.area<<std::endl;
                crossGate(3270,7);
                crossGate(3269,17793);
                if(party60.stage!=115 || room.contact.id || player.pos.z!=prisonMark(4758).pos.z)
                    throw std::runtime_error("Market briefing return");
                smokeFloor=1;
                crossGate(2896,17789);
                crossGate(2893,17779);
                if(party60.stage!=117) throw std::runtime_error("Fritz reunion");
                crossGate(3618,17777);
                crossGate(3617,17775);
                crossGate(2889,17775);
                if(party60.stage!=117) throw std::runtime_error("Market rest gate");
                crossGate(2892,17785);
                auto beforeInn=party60;
                interactDungeon(219);
                if(!visit.inn || visit.rates!=std::array<unsigned,2>{150,50}) throw std::runtime_error("Inn rates");
                if(shots) view.capture="market-inn.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                party60.credits=0;
                field_key(SDLK_RETURN);
                if(!prompt || party60.credits || script.stayedAtInn()) throw std::runtime_error("Inn funds");
                field_key(SDLK_Z);
                party60=beforeInn;
                crossGate(2891,17775);
                if(party60.stage!=117 || script.stayedAtInn()) throw std::runtime_error("Inn cancellation");
                crossGate(2892,17785);
                party60.fritzHp=0;
                interactDungeon(219);
                arkKeys({SDLK_DOWN,SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
                if(prompt || party60.fritzHp || party60.credits!=beforeInn.credits-50 || !script.stayedAtInn())
                    throw std::runtime_error("Inn rest");
                script.restoreStory(beforeInn);
                party60.fritzHp=0;
                interactDungeon(219);
                arkKeys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
                if(prompt || party60.fritzHp!=camp.maxFor(1) || party60.credits!=beforeInn.credits-150 ||
                   !script.stayedAtInn()) throw std::runtime_error("Inn repairs");
                crossGate(2891,17775);
                if(!party60.fritzAway() || !party60.reserve || view.inventory.items[933]!=1 ||
                   camp.nextPilot(0,1)!=2 || camp.canUse(852,1)) throw std::runtime_error("Fritz letter");
                crossGate(2889,17773);
                crossGate(3616,17771);
                crossGate(3539,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Market letter checkpoint");
                std::cout<<"Market letter return "<<party60.stage<<" "<<room.area<<std::endl;
                crossGate(3539,17771);
                crossGate(3616,17773);
                crossGate(2889,17775);
                crossGate(3617,17777);
                crossGate(3618,17779);
                crossGate(2893,17789);
                smokeFloor=2;
                crossGate(2895,17793);
                if(room.contact.id!=11) throw std::runtime_error("Missing Gaw departure");
                player.pos=room.contact.center;
                active=0;
                requestedChoice=1;
                if(!events() || answer!=1 || party60.stage!=118 || room.area!=17793)
                    throw std::runtime_error("Gaw wait choice");
                active=0;
                requestedChoice=0;
                if(!events() || answer!=0 || party60.stage!=119 || room.area!=4 ||
                   player.pos.x!=2187 || player.pos.z!=1414 || !party60.fritzAway() ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Tohai landing checkpoint");
                enterWorld(3538);
                crossGate(3538,17719);
                if(party60.stage!=122) throw std::runtime_error("Tohai arrival");
                if(shots) view.capture="tohai-gate.bmp";
                view.render(r,room,player,pilot,frame);
                crossGate(3606,17727);
                crossGate(3606,17719);
                crossGate(3538,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Tohai exit checkpoint");
                crossGate(3538,17719);
                std::cout<<"Tohai revisit "<<party60.stage<<" "<<room.area<<" "<<room.objects.size()<<std::endl;
                crossGate(3606,17727);
                crossGate(3612,17767);
                if(party60.stage!=124) throw std::runtime_error("Tohai manor return");
                if(shots) view.capture="tohai-upstairs.bmp";
                view.render(r,room,player,pilot,frame);
                crossGate(3615,17765);
                if(shots) view.capture="tohai-room.bmp";
                view.render(r,room,player,pilot,frame);
                crossGate(2880,17733);
                if(party60.stage!=125) throw std::runtime_error("Tohai courtyard");
                crossGate(3612,17727);
                crossGate(3611,17725);
                crossGate(3610,17723);
                crossGate(3609,17721);
                crossGate(2872,17763);
                requestedChoice=1;
                interactDungeon(184);
                if(answer!=1 || script.foundRavine()) throw std::runtime_error("Child refusal");
                crossGate(2872,17721);
                if(party60.stage!=125) throw std::runtime_error("Premature ravine clue");
                crossGate(2872,17763);
                requestedChoice=0;
                interactDungeon(184);
                if(answer!=0 || !script.foundRavine() || party60.stage!=125) throw std::runtime_error("Ravine clue");
                crossGate(2872,17721);
                crossGate(3609,17723);
                crossGate(3610,17725);
                crossGate(3611,17727);
                crossGate(3606,17719);
                crossGate(3538,4);
                if(party60.stage!=128 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Wyvern world checkpoint");
                std::cout<<"Tohai clue saved "<<party60.stage<<" "<<room.area<<std::endl;
                enterWorld(3502);
                crossGate(3502,18001);
                if(party60.stage!=129) throw std::runtime_error("Wyvern entry");
                auto ravineRoom=[&](unsigned gate,unsigned file) {
                    crossGate(gate,file);
                    std::cout<<"Ravine room "<<room.area<<" "<<room.objects.size()<<std::endl;
                    std::string name="ravine-"+std::to_string(file)+".bmp";
                    if(shots) view.capture=name.c_str();
                    view.render(r,room,player,pilot,frame);
                };
                interactDungeon(2706);
                if(!confirmSave) throw std::runtime_error("Ravine save point");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Ravine station save");
                field_key(SDLK_RETURN);
                // Smoke fixture for the two-pilot chapters. The accelerated route
                // skips suit acquisition. Use GLB ZZ Gundam parts and normal tuning.
                auto& suit=party60.garage.pilot[0];
                suit.source=0;
                suit.parts={27,207,254,105,154,66,365,408,408,408};
                for(auto part:suit.parts) ++view.inventory.items.at(part);
                camp.refresh();
                if(!camp.restoreSavedBuilds(archive,mods)) throw std::runtime_error("Ravine equipment");
                party60.hp=camp.maxFor(0);
                fightDefender(1347);
                if(!party60.liFangJoined() || !party60.fritzAway() || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Li Fang recruitment checkpoint");
                ravineRoom(3667,18003);
                ravineRoom(3669,18005);
                fightDefender(1338);
                ravineRoom(3670,18007);

                crossGate(3670,18005);
                crossGate(3669,18003);
                ravineRoom(3667,18001);
                ravineRoom(3668,18009);

                ravineRoom(3671,18011);
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Switch || camp.who!=5) throw std::runtime_error("Li Fang selection");
                if(shots) view.capture="lifang-switch.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_RETURN);
                if(party60.thirdId()!=6 || camp.health(2)!=camp.maxFor(2) || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Li Fang slot");
                script.restoreStory(slot.read(worldStatus)->story);
                if(shots) view.capture="lifang-party.bmp";
                view.render(r,room,player,pilot,0.f);
                camp.cmd=3;
                arkKeys({SDLK_RETURN,SDLK_UP});
                if(camp.who!=2 || camp.pilotName(2)!="Li Fang") throw std::runtime_error("Li Fang status");
                if(shots) view.capture="lifang-status.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                auto liFangBefore=party60.liFangExp;
                auto reserveDom=party60.gavengerHp;
                auto reserveExp=party60.gavengerExp;
                party60.liFangUpgrade=8;
                fightDefender(1341);
                if(initialTeam.third.id!=6 || initialTeam.thirdParts!=std::array<uint16_t,6>{3,198,224,126,130,42} ||
                   initialTeam.count[2]!=2 || initialTeam.gear[14].item!=614 || party60.liFangExp!=uint16_t(liFangBefore+1000) ||
                   party60.gavengerHp!=reserveDom || party60.gavengerExp!=uint16_t(reserveExp+initialTeam.experience))
                    throw std::runtime_error("Guncannon loadout or settlement");
                std::cout<<"Li Fang party "<<initialTeam.third.id<<" "<<initialTeam.thirdParts[0]<<" "
                         <<initialTeam.count[2]<<" "<<initialTeam.gear[14].item<<" "<<party60.liFangExp<<std::endl;
                ravineRoom(3672,18013);
                ravineRoom(3674,18015);
                crossGate(3674,18013);
                crossGate(3672,18011);
                ravineRoom(3673,18017);
                ravineRoom(3675,18019);
                ravineRoom(3676,18021);
                interactDungeon(2707);
                if(!confirmSave) throw std::runtime_error("Ravine upper save point");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Ravine upper save");
                field_key(SDLK_RETURN);
                ravineRoom(3677,18023);
                tuneForReplay(889,2);
                fightDefender(1337);
                if(party60.stage!=135 || room.area!=4 || party60.liFangJoined() || party60.thirdSlot==4 ||
                   !party60.fritzAway() || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Kowloon return checkpoint");
                std::cout<<"Kowloon return "<<party60.stage<<" "<<room.area<<" "<<party60.thirdId()<<" "<<party60.liFangExp<<std::endl;
                const auto pickup=checkpoint();
                for(int reply:{1,0}) {
                    if(!reply) {
                        script.restoreStory(pickup.story);
                        enterWorld(3502);
                    }
                    requestedChoice=reply;
                    if(!events() || quit || answer!=reply || party60.stage!=138 || room.area!=17793 ||
                       party60.vargasJoined() || !party60.sniperStored() || !party60.fritzAway())
                        throw std::runtime_error("Gaw farewell branch");
                }
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN});
                if(shots) view.capture="gaw-garage.bmp";
                view.render(r,room,player,pilot,frame);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                smokeFloor=1;
                crossGate(2896,17789);
                crossGate(2893,17779);
                crossGate(3618,17777);
                crossGate(3617,17775);
                crossGate(2889,17773);
                crossGate(3616,17771);
                crossGate(3539,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Sky Pirates return save");
                std::cout<<"Gaw departure "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<std::endl;
                enterWorld(3536);
                crossGate(3536,17569);
                crossGate(3565,17571);
                if(party60.stage!=139 || player.pos.z!=prisonMark(4761).pos.z)
                    throw std::runtime_error("Olivia street return");
                crossGate(3565,17569);
                crossGate(3536,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Olivia world checkpoint");
                crossGate(3536,17569);
                crossGate(3565,17571);
                crossGate(2829,17611);
                crossGate(2840,17615);
                crossGate(2843,17607);
                if(party60.stage!=142 || !party60.fritzAway() || party60.vargasJoined())
                    throw std::runtime_error("Hal arms report");
                crossGate(2843,17615);
                crossGate(2843,17607);
                crossGate(2843,17615);
                crossGate(2840,17611);
                crossGate(2829,17571);
                crossGate(3565,17571);
                crossGate(3570,17581);
                crossGate(3574,17585);
                crossGate(3575,17587);
                crossGate(3576,17589);
                crossGate(2839,17589);
                if(party60.stage!=142 || active!=2839) throw std::runtime_error("Unprotected palace");
                std::cout<<"Hal curfew "<<party60.stage<<" "<<room.area<<" "<<active<<std::endl;
                crossGate(3576,17587);
                crossGate(3575,17585);
                crossGate(3574,17581);
                crossGate(3570,17571);
                crossGate(2829,17611);
                auto curfew=party60;
                requestedChoice=1;
                interactDungeon(112);
                if(prompt || script.stayedAtInn() || party60!=curfew) throw std::runtime_error("Rest refusal");
                requestedChoice=0;
                interactDungeon(112);
                if(!visit.inn || visit.rates!=std::array<unsigned,2>{30,10}) throw std::runtime_error("Eisengrad rates");
                if(shots) view.capture="eisengrad-inn.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                party60.credits=9;
                arkKeys({SDLK_DOWN,SDLK_RETURN});
                if(!prompt || script.stayedAtInn() || party60.credits!=9) throw std::runtime_error("Eisengrad funds");
                field_key(SDLK_Z);
                party60=curfew;
                if(prompt || script.stayedAtInn() || party60.stage!=142) throw std::runtime_error("Eisengrad cancel");
                for(int reply:{1,0}) {
                    if(!reply) {
                        script.restoreStory(curfew);
                        room=load_room(archive,mods,{17611,2829},true,0,0,142);
                        player=Player(room);
                    }
                    requestedChoice=0;
                    interactDungeon(112);
                    requestedChoice=reply;
                    if(reply) field_key(SDLK_DOWN);
                    arkKeys({SDLK_RETURN,SDLK_RETURN});
                    if(prompt || party60.stage!=144 || room.area!=17609 || answer!=reply ||
                       party60.credits!=curfew.credits-(reply?10:30) || !party60.fritzAway() ||
                       player.pos.x!=prisonMark(4760).pos.x) throw std::runtime_error("Eisengrad briefing");
                }
                crossGate(2842,17615);
                crossGate(2840,17611);
                crossGate(2829,17571);
                crossGate(3565,17571);
                crossGate(3566,17599);
                if(party60.stage!=146 || !party60.gundamStored()) throw std::runtime_error("Missing Gundam");
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN});
                if(shots) view.capture="hangar-garage.bmp";
                view.render(r,room,player,pilot,frame);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                crossGate(3566,17571);
                crossGate(3566,17599);
                crossGate(3566,17571);
                crossGate(3565,17569);
                crossGate(3536,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Hangar checkpoint");
                std::cout<<"Hangar departure "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<std::endl;
                auto invalidHal=checkpoint();
                invalidHal.story.thirdSlot=5;
                if(slot.write(invalidHal)) throw std::runtime_error("Early Hal selection");
                script.restoreStory(slot.read(worldStatus)->story);
                if(!events() || quit || !party60.halRejoined() || !party60.fritzAway()) throw std::runtime_error("Hal world return");
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Switch || camp.who!=5) throw std::runtime_error("Hal switch");
                if(shots) view.capture="hal-rejoined.bmp";
                view.render(r,room,player,pilot,frame);
                arkKeys({SDLK_RETURN,SDLK_M});
                if(party60.thirdId()!=8 || camp.pilotName(2)!="Hal" || camp.health(2)!=std::min(int(party60.halHp),camp.maxFor(2)) ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Hal roster save");
                std::cout<<"Hal switch "<<party60.stage<<" "<<party60.thirdId()<<" "<<party60.thirdSlot<<std::endl;
                camp.cmd=camp.who=0;
                const auto beforeTaiga=party60;
                enterWorld(3517);
                crossGate(3517,18195);
                if(party60.stage!=148 || party60.taigaDoor) throw std::runtime_error("Taiga far gate");
                crossGate(3517,4);
                script.restoreStory(beforeTaiga);
                enterWorld(3516);
                crossGate(3516,18191);
                if(party60.stage!=148 || party60.taigaDoor) throw std::runtime_error("Taiga entry");
                loot(2311,510,1);
                crossGate(3070,18193);
                if(!party60.taigaDoor || room.defenders.size()!=6) throw std::runtime_error("Taiga defenders");
                if(shots) view.capture="taiga-corridor.bmp";
                view.render(r,room,player,pilot,frame);
                for(unsigned id=1503;id<=1508;++id) fightDefender(id);
                if(!room.defenders.empty()) throw std::runtime_error("Taiga settlement");
                crossGate(3071,18195);
                loot(2310,873,1);
                interactDungeon(2729);
                if(!confirmSave) throw std::runtime_error("Taiga station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Taiga station checkpoint");
                field_key(SDLK_RETURN);
                crossGate(3517,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Taiga world checkpoint");
                std::cout<<"Taiga return "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<" "<<party60.taigaDoor<<std::endl;
                enterWorld(3540);
                crossGate(3540,17803);
                if(party60.stage!=150 || player.pos.x!=prisonMark(4756).pos.x) throw std::runtime_error("Falldust arrival");
                crossGate(3540,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Falldust world checkpoint");
                enterWorld(3506);
                crossGate(3506,4);
                if(party60.stage!=150) throw std::runtime_error("Alliance early entry");
                enterWorld(3540);
                crossGate(3540,17803);
                if(party60.stage!=150) throw std::runtime_error("Falldust replay");
                auto oldRezner=party60;
                requestedChoice=1;
                crossGate(2898,17821);
                crossGate(2905,17823);
                if(party60.stage!=151 || !party60.reznerJoined() || !party60.halRejoined() ||
                   !party60.fritzAway() || player.pos.x!=prisonMark(4762).pos.x ||
                   party60.reznerHp!=oldRezner.reznerHp || party60.reznerExp!=oldRezner.reznerExp ||
                   party60.reznerUpgrade!=oldRezner.reznerUpgrade) throw std::runtime_error("Falldust briefing state");
                crossGate(2905,17821);
                crossGate(2905,17823);
                crossGate(2905,17821);
                crossGate(2898,17803);
                crossGate(3540,4);
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Switch || camp.who!=6) throw std::runtime_error("Falldust roster");
                if(shots) view.capture="falldust-roster.bmp";
                view.render(r,room,player,pilot,0.f);
                arkKeys({SDLK_RETURN,SDLK_M});
                if(party60.thirdId()!=7 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Falldust Rezner checkpoint");
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP,SDLK_UP,SDLK_RETURN,SDLK_M});
                if(party60.thirdId()!=8 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Falldust Hal checkpoint");
                camp.cmd=camp.who=0;
                std::cout<<"Falldust roster 7 8 "<<party60.stage<<" "<<room.area<<std::endl;
                script.restoreStory(slot.read(worldStatus)->story);
                if(!events() || quit || party60.stage!=153 || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Falldust departure checkpoint");
                player.pos=room.allianceApproach.center;
                player.pos.x-=room.allianceApproach.reach+1;
                active=0;
                if(events() || party60.stage!=153) throw std::runtime_error("Alliance contact range");
                player.pos=room.allianceApproach.center;
                if(!events() || party60.stage!=154 || room.contact.id || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Alliance signal checkpoint");
                script.restoreStory(slot.read(worldStatus)->story);
                crossGate(3506,18041);
                if(party60.stage!=156 || room.objects.size()!=1 || room.objects.front().id!=2713)
                    throw std::runtime_error("Alliance landing");
                if(shots) view.capture="alliance-entry.bmp";
                view.render(r,room,player,pilot,frame);
                interactDungeon(2713);
                if(!confirmSave) throw std::runtime_error("Alliance station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Alliance station checkpoint");
                field_key(SDLK_RETURN);
                crossGate(3506,4);
                crossGate(3506,18041);
                if(party60.stage!=156) throw std::runtime_error("Alliance reentry");
                std::cout<<"Alliance station 2713 "<<party60.stage<<" "<<room.area<<std::endl;
                crossGate(3688,18043);
                crossGate(3690,18045);
                if(shots) view.capture="alliance-west.bmp";
                view.render(r,room,player,pilot,frame);
                for(unsigned id=1374;id<=1376;++id) fightDefender(id);
                loot(2208,356,1);
                crossGate(3691,18047);
                loot(2205,908,10); loot(2206,452,1); loot(2207,403,1);
                crossGate(3691,18045);
                crossGate(3690,18043);
                crossGate(3688,18041);
                crossGate(3689,18051);
                crossGate(3693,18053);
                if(shots) view.capture="alliance-east.bmp";
                view.render(r,room,player,pilot,frame);
                for(unsigned id=1362;id<=1366;++id) fightDefender(id);
                crossGate(3694,18055);
                for(unsigned id=1367;id<=1369;++id) fightDefender(id);
                if(party60.stage!=157) throw std::runtime_error("Alliance patrol report");
                loot(2209,237,1); loot(2210,909,7);
                crossGate(3020,18057);
                fightDefender(1370); fightDefender(1371);
                loot(2211,872,1);
                crossGate(3021,18059);
                fightDefender(1372); fightDefender(1373);
                loot(2212,859,1); loot(2213,855,3);
                interactDungeon(2712);
                if(!confirmSave) throw std::runtime_error("Alliance summit station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Alliance summit checkpoint");
                field_key(SDLK_RETURN);
                // Accelerated route skips acquisition. Equip Hal for the boss
                // with GLB Master Gundam parts, keeping his handheld mounts.
                auto& melee=party60.garage.pilot[8];
                melee.source=8;
                melee.parts={37,217,264,115,164,76,366,374,374,408};
                for(auto item:melee.parts) ++view.inventory.items.at(item);
                camp.refresh();
                if(!camp.restoreSavedBuilds(archive,mods) || party60.thirdId()!=8)
                    throw std::runtime_error("Alliance boss equipment");
                tuneForReplay(889,2);
                tuneForReplay(890,2);
                party60.hp=camp.maxFor(0);
                party60.halHp=camp.maxFor(2);
                crossGate(3695,18061);
                if(party60.stage!=160) throw std::runtime_error("Alliance summit");
                crossGate(3696,18065);
                if(fixedContact!=907 || initialTeam.terrain!=18 || party60.stage!=161 ||
                   initialTeam.opponents[2].hp!=7000) throw std::runtime_error("Big Zam encounter");
                if(shots) view.capture="alliance-big-zam.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                auto bossCredits=party60.credits;
                fightContact(true);
                if(party60.credits!=bossCredits || fixedContact!=907 || party60.stage!=161)
                    throw std::runtime_error("Big Zam retry");
                fightContact();
                if(party60.stage!=165 || room.area!=18063 || party60.reznerJoined() ||
                   party60.credits!=bossCredits+initialTeam.credits) throw std::runtime_error("Big Zam victory");
                std::cout<<"Big Zam victory "<<party60.stage<<" "<<party60.credits<<std::endl;
                crossGate(3697,18063);
                crossGate(3019,18049);
                if(party60.stage!=168 || party60.gavengerJoined()) throw std::runtime_error("Alliance escape");
                crossGate(3019,18049);
                crossGate(3019,18049);
                interactDungeon(2714);
                if(!confirmSave) throw std::runtime_error("Alliance escape station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Alliance escape checkpoint");
                field_key(SDLK_RETURN);
                crossGate(3507,4);
                if(party60.stage!=169 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Alliance world return");
                std::cout<<"Alliance escape "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<std::endl;
                script.restoreStory(slot.read(worldStatus)->story);
                player.pos=room.allianceReturn.center;
                active=0;
                if(!events() || quit || party60.stage!=170 || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint() || events())
                    throw std::runtime_error("Alliance follow-up checkpoint");
                enterWorld(3507);
                crossGate(3507,18049);
                crossGate(3507,4);
                if(party60.stage!=170 || party60.credits!=bossCredits+initialTeam.credits)
                    throw std::runtime_error("Alliance exit replay");
                enterWorld(3543);
                crossGate(3543,17921);
                if(party60.stage!=174 || room.area!=17921 || !party60.tremmieJoined())
                    throw std::runtime_error("Village night checkpoint");
                auto villageCredits=party60.credits;
                party60.thirdSlot=1;
                party60.spentTp[1]=2;
                party60.tremmieHp=0;
                loot(2117,880,3);
                crossGate(2933,17921);
                crossGate(2934,17921);
                crossGate(2935,17925);
                if(party60.stage!=176 || party60.tremmieJoined() ||
                   party60.credits!=villageCredits || party60.spentTp[1] || party60.hp!=camp.maxFor(0) ||
                   party60.tremmieHp!=camp.tremmie.maxHp(party60.tremmieUpgrade) || camp.switchRows()!=4 ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Village morning checkpoint");
                script.restoreStory(slot.read(worldStatus)->story);
                crossGate(2935,17921);
                if(party60.stage!=178 || view.inventory.items.at(937)!=1)
                    throw std::runtime_error("Village key award");
                crossGate(2934,17921);
                crossGate(2933,17919);
                loot(2115,858,3); loot(2116,853,3);
                crossGate(3543,4);
                if(party60.stage!=179 || !party60.tremmieJoined() || !slot.write(checkpoint()) ||
                   slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Village departure checkpoint");
                crossGate(3543,17919);
                crossGate(2933,17921);
                crossGate(2934,17923);
                auto conversation=[&](unsigned actor,unsigned message) {
                    auto found=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){
                        return o.id==actor && o.message==message;
                    });
                    if(found==room.objects.end() || DungeonEvents::townMessage(load_asset(archive,mods,25707).bytes,message,pilot).empty())
                        throw std::runtime_error("Village party dialogue");
                };
                conversation(4,6301);
                loot(2118,891,1);
                crossGate(2934,17921);
                crossGate(2935,17925);
                conversation(2,6300);
                crossGate(2935,17921);
                crossGate(2933,17919);
                crossGate(3543,4);
                if(party60.stage!=179 || view.inventory.items.at(937)!=1 || !view.inventory.opened(2117))
                    throw std::runtime_error("Village revisit");
                enterWorld(3504);
                crossGate(3504,18099);
                if(party60.stage!=180 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Tunnel entry save");
                view.inventory.items.at(937)=0;
                crossGate(3028,18099);
                if(party60.tunnelDoor) throw std::runtime_error("Tunnel door bypass");
                view.inventory.items.at(937)=1;
                crossGate(3028,18097);
                if(!party60.tunnelDoor) throw std::runtime_error("Tunnel key flag");
                smokeFloor=0; crossGate(3410,18097);
                smokeFloor=-1; crossGate(3410,18095);
                smokeFloor=1; crossGate(3409,18097);
                smokeFloor=-1; crossGate(3410,18095);
                crossGate(3027,18093);
                crossGate(3709,18091); crossGate(3708,18089);
                loot(2222,941,1); loot(2223,855,3);
                crossGate(3707,18087); crossGate(3706,18083);
                player.pos=room.contact.center; active=0;
                if(!events() || quit || party60.stage!=181 || !party60.bazuliJoined() || room.contact.id)
                    throw std::runtime_error("Tunnel recruitment");
                party60.thirdSlot=camp.switchSlot(5);
                if(camp.pilotBuild(4).parts!=camp.pilotBuild(9).parts || camp.bazuli.tp!=120)
                    throw std::runtime_error("Tunnel unit inheritance");
                if(party60.thirdId()!=9 || camp.pilotName(2)!="Bazuli") throw std::runtime_error("Tunnel party");
                auto bazuliBattle=firstBattle(script.gameData(),{},{0xffff,0xffff,2,0xffff,0xffff},
                                             script.durability,1,&party60,&camp.exclusions);
                if(bazuliBattle.third.id!=9 || bazuliBattle.thirdName()!="Bazuli" || bazuliBattle.thirdMax!=party60.bazuliHp ||
                   party60.bazuliHp!=camp.gavenger.maxHp(party60.gavengerUpgrade))
                    throw std::runtime_error("Tunnel battle setup");
                auto factory=starter(script.gameData(),4);
                std::cout<<"Bazuli template "<<factory.maxHp(0)<<" "<<camp.bazuli.tp<<" "
                         <<party60.bazuliUpgrade<<std::endl;
                crossGate(3026,18085);
                // Assisted route visits all six locked chests without shopping.
                if(view.inventory.items.at(941)!=1) throw std::runtime_error("Tunnel tool stock");
                view.inventory.items.at(941)+=5;
                std::cout<<"Tunnel supplied tools 5"<<std::endl;
                loot(2224,353,1); loot(2225,892,1); loot(2226,425,1);
                loot(2227,919,10); loot(2228,891,3); loot(2229,390,1);
                crossGate(3026,18083);
                crossGate(3705,18081); crossGate(3704,18079);
                loot(2220,173,1); loot(2221,891,1);
                crossGate(3703,18077); crossGate(3702,18075);
                crossGate(3025,18073);
                smokeFloor=1; crossGate(3408,18071);
                smokeFloor=-1; crossGate(3407,18073);
                smokeFloor=1; crossGate(3408,18071);
                crossGate(3024,18069);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Tunnel exit save");
                std::cout<<"Tunnel exit "<<party60.stage<<" "<<room.area<<" "<<party60.thirdId()<<std::endl;
                crossGate(3508,4);
                if(party60.stage!=183 || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("America save");
                player.pos=room.unicornBoundary.center; active=0;
                if(!events() || player.pos.x!=room.unicornReturn.pos.x) throw std::runtime_error("Unicorn route");
                enterWorld(3541);
                auto hqItems=view.inventory.items;
                hqItems[910]=uint8_t(std::min(99,hqItems[910]+50));
                hqItems[892]=uint8_t(std::min(99,hqItems[892]+1));
                crossGate(3541,17881);
                if(party60.stage!=187 || view.inventory.items!=hqItems) throw std::runtime_error("Unicorn awards");
                crossGate(2915,17847);
                crossGate(3633,17845);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint() || !Player(room).restore(*slot.read(worldStatus)))
                    throw std::runtime_error("Unicorn save");
                crossGate(2906,17829);
                crossGate(3541,4);
                crossGate(3541,17829);
                crossGate(3541,4);
                if(party60.stage!=187 || view.inventory.items!=hqItems || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Unicorn re-entry");
                std::cout<<"Headquarters return "<<party60.stage<<" "<<room.area<<std::endl;
                enterWorld(3531);
                crossGate(3531,18657);
                crossGate(3756,18659);
                auto save04=[&]() {
                    interactDungeon(2765);
                    if(!confirmSave) throw std::runtime_error("System04 station");
                    field_key(SDLK_RETURN);
                    auto saved=slot.read(worldStatus);
                    if(saved!=checkpoint() || !Player(room).restore(*saved))
                        throw std::runtime_error("System04 station restore");
                    field_key(SDLK_RETURN);
                    std::cout<<"System04 save "<<party60.stage<<" "<<int(party60.system04Switch)<<std::endl;
                };
                save04();
                loot(2565,357,1); loot(2566,880,2);
                crossGate(3757,18661);
                loot(2567,408,1); loot(2568,888,1);
                crossGate(3273,18663);
                crossGate(3274,18663);
                if(party60.system04Switch) throw std::runtime_error("System04 lock");
                interactDungeon(1231); interactDungeon(1231);
                crossGate(3273,18661);
                crossGate(3757,18659);
                save04();
                crossGate(3757,18661);
                crossGate(3273,18663);
                crossGate(3274,18665);
                interactDungeon(2766);
                if(!prompt || prompt->choices.size()!=3) throw std::runtime_error("System04 terminal");
                field_key(SDLK_RETURN);
                if(!camp.limitedBay || camp.mode!=Camp::GarageMenu) throw std::runtime_error("System04 garage");
                field_key(SDLK_Z);
                auto core04=[&]() {
                    for(auto& t:room.triggers) if(t.id==1259) {
                        auto& v=t.face.vertices;
                        float x=(v[0][0]+v[1][0]+v[2][0])/3,z=(v[0][1]+v[1][1]+v[2][1])/3;
                        auto& p=t.face.plane;
                        player.pos={x,-(p[0]*x+p[2]*z+p[3])/p[1],z};
                        active=0;
                        if(player.trigger(room)==1259 && events() && camp.bay==Camp::Bay::Fabricate) {
                            auto rows=camp.garageRows();
                            for(auto& row:rows) {
                                if(row.first==910) return;
                                field_key(SDLK_DOWN);
                            }
                        }
                    }
                    throw std::runtime_error("System04 core");
                };
                auto stock04=view.inventory.items;
                core04();
                field_key(SDLK_RETURN); field_key(SDLK_Z); field_key(SDLK_Z);
                if(camp.mode!=Camp::Closed || party60.stage!=188 || stock04!=view.inventory.items)
                    throw std::runtime_error("System04 cancel");
                core04();
                int built04=camp.freeStock();
                if(!built04) throw std::runtime_error("System04 storage");
                field_key(SDLK_RETURN); field_key(SDLK_DOWN); field_key(SDLK_RETURN);
                if(party60.stage!=189 || camp.mode!=Camp::Closed || stock04[892]!=view.inventory.items[892]+1 ||
                   stock04[910]!=view.inventory.items[910]+50 || camp.suit(built04).parts!=camp.recipes[17].parts)
                    throw std::runtime_error("System04 fabrication");
                crossGate(3274,18663);
                crossGate(3273,18661);
                if(room.contact.id!=1778) throw std::runtime_error("System04 ambush");
                std::cout<<"System04 contact "<<room.contact.id<<std::endl;
                // Preserve the independent pre-ambush save probe.
                crossGate(3757,18659);
                save04();
                crossGate(3757,18661);
                player.pos=room.contact.center;
                active=0;
                if(!player.step(0,0) || !events() || party60.stage!=190 || room.defenders.size()!=4)
                    throw std::runtime_error("System04 ambush activation");
                for(unsigned enemy=1779;enemy<=1782;++enemy) fightDefender(enemy);
                crossGate(3757,18659);
                if(party60.stage!=191 || room.defenders.size()!=3) throw std::runtime_error("System04 reinforcements");
                for(unsigned enemy=1783;enemy<=1785;++enemy) fightDefender(enemy);
                save04();
                crossGate(3757,18661);
                if(!room.defenders.empty() || room.contact.id) throw std::runtime_error("System04 defenders repeated");
                crossGate(3757,18659);
                if(!room.defenders.empty()) throw std::runtime_error("System04 reinforcements repeated");
                crossGate(3756,18657);
                for(unsigned enemy=1786;enemy<=1789;++enemy) {
                    if(party60.stage!=191) throw std::runtime_error("System04 early advance");
                    fightDefender(enemy);
                }
                if(party60.stage!=192 || party60.system04Wins!=0x7ff) throw std::runtime_error("System04 surface");
                crossGate(3756,18659);
                save04();
                crossGate(3756,18657);
                if(!room.defenders.empty()) throw std::runtime_error("System04 surface repeated");
                std::cout<<"Escape surface "<<party60.stage<<" "<<party60.system04Wins<<std::endl;
                auto beforeFritz=view.inventory.items;
                if(!party60.fritzAway()) throw std::runtime_error("Fritz premature return");
                crossGate(3531,4);
                auto storedFritz=camp.pilotBuild(2);
                std::cout<<"Fritz return "<<party60.fritzHp;
                for(auto item:camp.fritz.mounts) std::cout<<" "<<item;
                std::cout<<std::endl;
                for(int item:{5,179,226,83,132,44,453,465})
                    if(view.inventory.items[item]!=std::min(99,beforeFritz[item]+1))
                        throw std::runtime_error("Fritz equipment grant");
                if(party60.stage!=193 || fixedContact!=1885 || party60.fritzAway() ||
                   storedFritz.parts!=std::array<uint16_t,10>{5,179,226,83,132,44,65535,65535,65535,65535} ||
                   storedFritz.hp!=3 || storedFritz.attack!=3 || storedFritz.mobility!=3 ||
                   party60.fritzHp!=759 || !roaming.canSwitch ||
                   camp.fritz.mounts!=std::array<uint16_t,6>{609,453,465,577,65535,65535} ||
                   battleRoster!=std::array<unsigned,5>{65535,62,178,62,65535} || initialTeam.terrain!=6)
                    throw std::runtime_error("Akter battle setup");
                auto beforeAkter=party60;
                fightContact(true);
                if(party60!=beforeAkter || fixedContact!=1885 || roaming.step!=BattleMenu::Commands ||
                   roaming.rounds || roaming.setup.stock!=initialTeam.stock) throw std::runtime_error("Akter retry");
                std::cout<<"Akter retry "<<party60.stage<<" "<<initialTeam.terrain<<std::endl;
                fightContact();
                if(party60.stage!=194 || fixedContact || party60.credits!=beforeAkter.credits+initialTeam.credits ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Akter victory");
                script.restoreStory(slot.read(worldStatus)->story);
                if(!camp.restoreSavedBuilds(archive,mods) || !Player(room).restore(*slot.read(worldStatus)) ||
                   party60.fritzAway() || camp.pilotBuild(2)!=storedFritz || camp.nextPilot(0,1)!=1)
                    throw std::runtime_error("Fritz restore");
                std::cout<<"Akter victory "<<party60.stage<<" "<<party60.credits<<std::endl;
                player.pos=room.akterFollowup.center; active=0;
                if(!events() || party60.stage!=195 || room.contact.id || events() ||
                   !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                    throw std::runtime_error("Akter followup");
                std::cout<<"Akter followup "<<party60.stage<<" "<<room.area<<std::endl;
                auto beforeGaw=view.inventory.items;
                crossGate(3547,17945);
                auto kaempfer=camp.pilotBuild(10);
                std::cout<<"Gaw mounts";
                for(auto item:camp.vargas.mounts) std::cout<<" "<<item;
                std::cout<<std::endl;
                if(party60.stage!=198 || !party60.vargasReturned() || party60.vargasHp!=615 ||
                   camp.switchRows()!=7 || !camp.companionAvailable(10) ||
                   kaempfer.parts!=std::array<uint16_t,10>{14,190,238,92,141,53,65535,65535,65535,65535} ||
                   kaempfer.hp!=3 || kaempfer.attack!=3 || kaempfer.mobility!=3 ||
                   camp.vargas.mounts!=std::array<uint16_t,6>{536,508,418,578,65535,65535})
                    throw std::runtime_error("Gaw recruitment");
                for(int item:{14,190,238,92,141,53,536,508,418})
                    if(view.inventory.items[item]!=std::min(99,beforeGaw[item]+1))
                        throw std::runtime_error("Gaw inventory");
                camp.cmd=4;
                arkKeys({SDLK_M,SDLK_RETURN});
                for(int i=0;i<7 && camp.who!=6;++i) field_key(SDLK_UP);
                if(camp.mode!=Camp::Switch || camp.who!=6) throw std::runtime_error("Gaw roster");
                if(shots) view.capture="gaw-roster.bmp";
                view.render(r,room,player,pilot,0.f);
                arkKeys({SDLK_RETURN,SDLK_UP,SDLK_RETURN,SDLK_UP});
                if(camp.mode!=Camp::Status || camp.who!=2) throw std::runtime_error("Gaw status");
                if(shots) view.capture="gaw-status.bmp";
                view.render(r,room,player,pilot,0.f);
                field_key(SDLK_M);
                camp.cmd=camp.who=0;
                if(party60.thirdId()!=10 || camp.pilotName(2)!="Vargas") throw std::runtime_error("Gaw pilot");
                auto gawTeam=firstBattle(script.gameData(),{},{0xffff,0xffff,2,0xffff,0xffff},
                                          script.durability,1,&party60,&camp.exclusions);
                if(gawTeam.third.id!=10 || gawTeam.thirdMax!=615) throw std::runtime_error("Gaw battle");
                for(int actor:{213,3,2,4,11,10}) {
                    auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){return o.id==actor;});
                    if(it==room.objects.end()) throw std::runtime_error("Gaw resident "+std::to_string(actor));
                    TownVisit probe;
                    Page line;
                    probe.open(archive,mods,*it,room.area,camp,line);
                    if(line.lines.empty()) throw std::runtime_error("Gaw resident line");
                }
                if(shots) view.capture="gaw-camp.bmp";
                view.render(r,room,player,pilot,frame);
                loot(2145,881,1); loot(2146,941,1); loot(2147,891,1);
                loot(2148,889,1); loot(2149,884,1);
                crossGate(3547,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Gaw save");
                auto gawSave=*slot.read(worldStatus);
                script.restoreStory(gawSave.story);
                if(!camp.restoreSavedBuilds(archive,mods) || !Player(room).restore(gawSave) ||
                   party60.thirdId()!=10 || camp.pilotBuild(10)!=kaempfer) throw std::runtime_error("Gaw restore");
                crossGate(3547,17945);
                crossGate(3547,4);
                if(party60!=gawSave.story || view.inventory!=gawSave.inventory)
                    throw std::runtime_error("Gaw duplicate");
                std::cout<<"Gaw restored "<<party60.stage<<" "<<party60.thirdId()<<" "<<room.area<<std::endl;
                auto saveVisits=[&](unsigned stage,unsigned flags) {
                    auto current=checkpoint();
                    if(party60.stage!=stage || party60.worldVisits!=flags || !slot.write(current) ||
                       slot.read(worldStatus)!=current) throw std::runtime_error("Diggins save");
                    script.restoreStory(slot.read(worldStatus)->story);
                    if(!Player(room).restore(current)) throw std::runtime_error("Diggins position");
                    std::cout<<"Diggins restored "<<stage<<" "<<flags<<std::endl;
                };
                auto labApproach=[&] {
                    crossGate(3637,17895);
                    crossGate(3450,17897);
                    crossGate(2926,17899);
                };
                auto labExit=[&] {
                    crossGate(2926,17897);
                    crossGate(3450,17895);
                    crossGate(3637,17893);
                    crossGate(3542,4);
                };
                auto walkToLyra=[&] {
                    if(room.contact.id!=1953 || view.inventory.items.at(938))
                        throw std::runtime_error("Lyra contact");
                    cellHero(4754);
                    active=player.trigger(room);
                    for(int i=0;i<16 && !player.trigger(room);++i)
                        if(!player.step(0,-.15f)) throw std::runtime_error("Lyra approach blocked");
                    if(player.trigger(room)!=1953 || !events() || quit) throw std::runtime_error("Lyra approach");
                };
                for(bool oliviaFirst:{true,false}) {
                    script.restoreStory(gawSave.story);
                    if(!oliviaFirst) {
                        enterWorld(3542);
                        crossGate(3542,17893);
                        labApproach();
                        walkToLyra();
                        if(party60.stage!=198 || room.area!=17899 || player.trigger(room) ||
                           player.pos.z!=prisonMark(4754).pos.z) throw std::runtime_error("Lyra early return");
                        labExit();
                        saveVisits(198,1);
                    }
                    enterWorld(3541);
                    crossGate(3541,4);
                    enterWorld(3541);
                    saveVisits(oliviaFirst?198:199,oliviaFirst?2:3);
                    if(oliviaFirst) crossGate(3541,4);
                    enterWorld(3542);
                    crossGate(3542,17893);
                    if(party60.stage!=201) throw std::runtime_error("Diggins arrival");
                    crossGate(3542,4);
                    saveVisits(201,3);
                    crossGate(3542,17893);
                    crossGate(3542,4);
                    if(party60.stage!=201 || party60.thirdId()!=10)
                        throw std::runtime_error("Diggins revisit");
                }
                crossGate(3542,17893);
                labApproach();
                requestedChoice=1;
                walkToLyra();
                if(answer!=1 || party60.stage!=201 || room.area!=17899 || player.trigger(room) ||
                   player.pos.z!=prisonMark(4754).pos.z) throw std::runtime_error("Lyra refusal");
                requestedChoice=0;
                walkToLyra();
                if(answer!=0 || party60.stage!=203 || room.area!=17905 || view.inventory.items.at(938)!=1)
                    throw std::runtime_error("Astona lab");
                crossGate(2927,17899);
                if(room.contact.id) throw std::runtime_error("Lyra repeated");
                labExit();
                saveVisits(203,3);
                auto labSave=*slot.read(worldStatus);
                view.inventory=labSave.inventory;
                crossGate(3542,17893);
                labApproach();
                if(room.contact.id) throw std::runtime_error("Lyra restored");
                crossGate(2927,17905);
                if(party60!=labSave.story || view.inventory!=labSave.inventory || view.inventory.items.at(938)!=1)
                    throw std::runtime_error("Astona repeat");
                std::cout<<"Astona restored "<<party60.stage<<" "<<room.area<<" "<<int(view.inventory.items.at(938))<<std::endl;
                crossGate(2927,17899);
                labExit();
                crossGate(3542,17893);
                crossGate(3637,17895);
                crossGate(2923,17907);
                interactDungeon(278);
                if(!visit.inn || visit.rates!=std::array<unsigned,2>{240,80} ||
                   prompt->choices.size()!=4 || visit.service[2]!=2) throw std::runtime_error("Diggins inn menu");
                if(shots) view.capture="diggins-inn.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                arkKeys({SDLK_DOWN,SDLK_DOWN,SDLK_RETURN});
                auto innSave=slot.read(worldStatus);
                if(prompt || !innSave || *innSave!=checkpoint() || innSave->area!=17907)
                    throw std::runtime_error("Diggins Records");
                // Match the isolated PCSX2 slot 49 recovery fixture.
                party60.credits=329;
                party60.hp=party60.vargasHp=20;
                party60.fritzHp=0;
                party60.spentTp[0]=party60.spentTp[2]=party60.spentTp[10]=1;
                auto injured=party60;
                interactDungeon(278);
                arkKeys({SDLK_DOWN,SDLK_RETURN,SDLK_DOWN,SDLK_RETURN});
                if(!prompt || visit.innStep!=TownVisit::InnStep::Menu || prompt->selection!=1 ||
                   party60!=injured) throw std::runtime_error("Diggins payment refusal");
                arkKeys({SDLK_RETURN,SDLK_RETURN});
                if(!prompt || visit.innStep!=TownVisit::InnStep::Save || prompt->selection!=1 ||
                   party60.credits!=249 || party60.hp!=20 || party60.vargasHp!=20 || party60.fritzHp ||
                   party60.spentTp[0] || party60.spentTp[10] || party60.spentTp[2]!=1)
                    throw std::runtime_error("Diggins rest");
                std::cout<<"Diggins inn rest "<<party60.credits<<" "<<party60.hp<<" "<<party60.fritzHp<<" "<<party60.vargasHp<<std::endl;
                field_key(SDLK_RETURN);
                if(prompt || slot.read(worldStatus)!=innSave) throw std::runtime_error("Diggins decline save");
                interactDungeon(278);
                arkKeys({SDLK_RETURN,SDLK_RETURN});
                if(!prompt || visit.innStep!=TownVisit::InnStep::Save || party60.credits!=9 ||
                   party60.hp!=camp.maxFor(0) || party60.fritzHp!=camp.maxFor(1) || party60.spentTp[2] ||
                   party60.vargasHp!=camp.vargas.maxHp(party60.vargasUpgrade))
                    throw std::runtime_error("Diggins repair");
                arkKeys({SDLK_UP,SDLK_RETURN});
                auto repaired=slot.read(worldStatus);
                if(prompt || !repaired || *repaired!=checkpoint()) throw std::runtime_error("Diggins paid save");
                room=load_room(archive,mods,{repaired->area,0},true,0,0,repaired->story.stage);
                player=Player(room);
                script.restoreStory(repaired->story);
                view.inventory=repaired->inventory;
                if(!player.restore(*repaired) || !camp.restoreSavedBuilds(archive,mods) ||
                   party60!=repaired->story || view.inventory.items.at(938)!=1 || player.nearby(room)==nullptr ||
                   player.nearby(room)->id!=278) throw std::runtime_error("Diggins resume");
                std::cout<<"Diggins inn resume "<<party60.stage<<" "<<room.area<<" "<<party60.credits<<std::endl;
                // Resume the campaign with the original party and funds.
                script.restoreStory(innSave->story);
                view.inventory=innSave->inventory;
                if(!player.restore(*innSave) || !camp.restoreSavedBuilds(archive,mods))
                    throw std::runtime_error("Diggins original party");
                crossGate(2923,17895);
                crossGate(3637,17893);
                crossGate(3542,4);
                enterWorld(3527);
                auto cityVisit=[&](unsigned stage) {
                    crossGate(3527,18171);
                    if(party60.stage!=stage || !view.inventory.items.at(938))
                        throw std::runtime_error("Lost City gate");
                    crossGate(3030,18169);
                    crossGate(3031,18167);
                    if(room.contact.id!=(stage==204?1407u:0u)) throw std::runtime_error("Lost City trigger");
                };
                auto cityReturn=[&](unsigned stage) {
                    crossGate(3031,18169);
                    crossGate(3030,18171);
                    crossGate(3029,4);
                    if(party60.stage!=stage || !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
                        throw std::runtime_error("Lost City save");
                    auto saved=*slot.read(worldStatus);
                    script.restoreStory(saved.story);
                    view.inventory=saved.inventory;
                    if(!player.restore(saved) || !camp.restoreSavedBuilds(archive,mods))
                        throw std::runtime_error("Lost City restore");
                    std::cout<<"Lost City resume "<<party60.stage<<" "<<room.area<<" "<<int(view.inventory.items.at(938))<<std::endl;
                };
                cityVisit(204);
                cityReturn(204);
                cityVisit(204);
                for(int i=0;i<250 && !player.trigger(room);++i)
                    if(!player.step(0,-.5f)) throw std::runtime_error("Lost City bridge blocked");
                if(player.trigger(room)!=1407 || !events() || quit || party60.stage!=205 || room.contact.id || events())
                    throw std::runtime_error("Lost City encounter");
                fightDefender(1408);
                cityReturn(205);
                cityVisit(205);
                if(room.defenders.size()!=1 || room.defenders.front().id!=1409 || party60.cityWins!=1)
                    throw std::runtime_error("City first patrol restore");
                fightDefender(1409);
                cityReturn(205);
                cityVisit(205);
                if(!room.defenders.empty() || party60.cityWins!=3)
                    throw std::runtime_error("City second patrol restore");
                auto cityReader=[&]() {
                    crossGate(3034,18163);
                    crossGate(3035,18159);
                    if(room.objects.size()!=1 || room.objects.front().id!=2246 || room.objects.front().item!=511 ||
                       room.objects.front().key!=941 || room.objects.front().quantity!=1)
                        throw std::runtime_error("Lost City chest table");
                };
                cityReader();
                for(unsigned id:{1410u,1411u,1412u}) fightDefender(id);
                view.inventory.items.at(938)=0;
                crossGate(3037,18159);
                if(party60.cityWins!=31) throw std::runtime_error("City missing card");
                view.inventory.items.at(938)=1;
                crossGate(3037,18131);
                if(party60.cityWins!=(31u|Story::cityCard) || view.inventory.items.at(938)!=1)
                    throw std::runtime_error("City card reader");
                crossGate(3037,18159);
                crossGate(3035,18163);
                crossGate(3034,18167);
                cityReturn(205);
                cityVisit(205);
                cityReader();
                if(!room.defenders.empty() || party60.cityWins!=(31u|Story::cityCard))
                    throw std::runtime_error("City reader restore");
                crossGate(3037,18131);
                std::cout<<"City reader "<<room.area<<" "<<party60.stage<<" "<<view.inventory.items.at(938)+0<<std::endl;
                crossGate(3038,18135);
                auto saveCity=[&](unsigned stage) {
                    interactDungeon(2719);
                    if(!confirmSave || party60.stage!=stage) throw std::runtime_error("City station");
                    field_key(SDLK_RETURN);
                    auto saved=slot.read(worldStatus);
                    if(!saved || saved!=checkpoint() || saved->area!=18135)
                        throw std::runtime_error("City station write "+std::to_string(stage));
                    field_key(SDLK_RETURN);
                    script.restoreStory(saved->story);
                    view.inventory=saved->inventory;
                    room=load_room(archive,mods,{saved->area,0},true,0,party60.cityWins,stage);
                    player=Player(room);
                    if(!player.restore(*saved) || !camp.restoreSavedBuilds(archive,mods) ||
                       !player.nearby(room) || player.nearby(room)->id!=2719)
                        throw std::runtime_error("City station reload");
                    std::cout<<"City station "<<stage<<" "<<int(view.inventory.items.at(911))<<" "
                             <<view.inventory.opened(2249)<<" "<<room.defenders.size()<<" "
                             <<bool(party60.cityWins&Story::citySwitch)<<std::endl;
                };
                saveCity(205);
                fightDefender(1413);
                loot(2245,880,2);
                loot(2248,873,1);
                interactDungeon(2249);
                if(!prompt || !pendingCityData || party60.stage!=205 || !view.inventory.opened(2249) ||
                   view.inventory.items.at(911)!=1) throw std::runtime_error("Hyaku Shiki receipt");
                field_key(SDLK_RETURN);
                if(party60.stage!=206 || pendingCityData || prompt) throw std::runtime_error("Hyaku Shiki call");
                interactDungeon(1203);
                saveCity(206);
                if(!room.defenders.empty() || !(party60.cityWins&Story::citySwitch))
                    throw std::runtime_error("Lost City flags");
                interactDungeon(1203);
                interactDungeon(2249);
                if(!prompt || pendingCityData || view.inventory.items.at(911)!=1 ||
                   prompt->lines.front()!="The chest is empty.") throw std::runtime_error("City duplicate data");
                field_key(SDLK_RETURN);
                crossGate(3038,18131);
                crossGate(3037,18159);
                crossGate(3043,18135);
                if(party60.stage!=206 || !room.defenders.empty()) throw std::runtime_error("City shortcut");
                crossGate(3043,18159);
                crossGate(3035,18163);
                crossGate(3034,18167);
                crossGate(3031,18169);
                crossGate(3030,18171);
                crossGate(3029,4);
                enterWorld(3534);
                enterWorld(3542);
                crossGate(3542,17893);
                if(party60.stage!=206 || view.inventory.items.at(911)!=1) throw std::runtime_error("Missing city data");
                crossGate(3637,17897);
                if(party60.stage!=208 || player.pos.x!=prisonMark(4763).pos.x || view.inventory.items.at(911) ||
                   view.inventory.items.at(938)!=1) throw std::runtime_error("Broadcast return");
                crossGate(3450,17895);
                crossGate(3637,17895);
                crossGate(2923,17907);
                interactDungeon(278);
                arkKeys({SDLK_DOWN,SDLK_DOWN,SDLK_RETURN});
                auto broadcast=slot.read(worldStatus);
                if(prompt || !broadcast || *broadcast!=checkpoint() || broadcast->story.stage!=208)
                    throw std::runtime_error("Broadcast Records");
                room=load_room(archive,mods,{broadcast->area,0},true,0,0,broadcast->story.stage);
                player=Player(room);
                script.restoreStory(broadcast->story);
                view.inventory=broadcast->inventory;
                if(!player.restore(*broadcast) || !camp.restoreSavedBuilds(archive,mods))
                    throw std::runtime_error("Broadcast resume");
                crossGate(2923,17895);
                crossGate(3637,17895);
                crossGate(3450,17897);
                crossGate(2926,17899);
                if(room.contact.id || party60.stage!=208 || view.inventory!=broadcast->inventory)
                    throw std::runtime_error("Broadcast replayed");
                std::cout<<"Broadcast restored "<<party60.stage<<" "<<room.area<<" "<<int(view.inventory.items.at(911))
                         <<" "<<int(view.inventory.items.at(938))<<std::endl;
                crossGate(2927,17905);
                auto beforeHyaku=party60;
                int hyaku=camp.freeStock();
                if(!hyaku) throw std::runtime_error("Missing reward space");
                // Saturate only this throwaway fixture, then retry the same NPC with real stock.
                for(auto& suit:party60.garage.stock) if(!suit.present()) suit=camp.recipes.at(18);
                auto fullHyaku=party60;
                interactDungeon(50);
                if(prompt || !notice || std::string(notice)!="Storage full." || party60!=fullHyaku ||
                   view.inventory!=broadcast->inventory) throw std::runtime_error("Full Hyaku garage");
                notice=nullptr;
                party60=beforeHyaku;
                interactDungeon(50);
                auto expectedBag=broadcast->inventory;
                for(unsigned id:{18,195,242,96,145,57,358}) ++expectedBag.items.at(id);
                auto reward=camp.suit(hyaku);
                if(prompt || quit || party60.stage!=209 || party60.garage.pilot!=beforeHyaku.garage.pilot ||
                   reward.parts!=std::array<uint16_t,10>{18,195,242,96,145,57,358,65535,65535,65535} ||
                   reward.source!=SuitBuild::fromStock || reward.hp || reward.attack || reward.mobility ||
                   camp.suitLabel(hyaku,18)!="Hyaku Shiki" || party60.paint.at(Story::nameIndex(hyaku))!=Story::Paint{} ||
                   view.inventory!=expectedBag) throw std::runtime_error("Hyaku Shiki award");
                std::cout<<"Hyaku reward "<<party60.stage<<" "<<reward.parts[0]<<" "<<reward.parts[6]<<std::endl;
                crossGate(2927,17899);
                crossGate(2926,17897);
                crossGate(3450,17895);
                crossGate(2923,17907);
                interactDungeon(278);
                arkKeys({SDLK_DOWN,SDLK_DOWN,SDLK_RETURN});
                auto hyakuSave=slot.read(worldStatus);
                if(prompt || !hyakuSave || *hyakuSave!=checkpoint() || hyakuSave->story.stage!=209)
                    throw std::runtime_error("Hyaku Records");
                room=load_room(archive,mods,{hyakuSave->area,0},true,0,0,hyakuSave->story.stage);
                player=Player(room);
                script.restoreStory(hyakuSave->story);
                view.inventory=hyakuSave->inventory;
                if(!player.restore(*hyakuSave) || !camp.restoreSavedBuilds(archive,mods) ||
                   camp.suit(hyaku)!=reward || camp.suitLabel(hyaku,18)!="Hyaku Shiki")
                    throw std::runtime_error("Hyaku resume");
                crossGate(2923,17895);
                crossGate(3450,17897);
                crossGate(2926,17899);
                crossGate(2927,17905);
                interactDungeon(50);
                if(!prompt || prompt->messageId!=6216 || visit.lines.size()!=1)
                    throw std::runtime_error("Astona post-award dialogue");
                field_key(SDLK_RETURN);
                if(!prompt || prompt->messageId!=6216 || !visit.lines.empty())
                    throw std::runtime_error("Astona follow-up page");
                field_key(SDLK_RETURN);
                if(party60!=hyakuSave->story || view.inventory!=expectedBag || prompt)
                    throw std::runtime_error("Hyaku duplicate");
                std::cout<<"Hyaku restored "<<party60.stage<<" "<<room.area<<" "<<camp.suitLabel(hyaku,18)<<std::endl;
                crossGate(2927,17899);
                labExit();
                auto verifyLanding=[&] {
                    if(room.area!=4 || !room.gawLanded || !script.gawReady()) throw std::runtime_error("Gaw arrival");
                };
                verifyLanding();
                if(shots) view.capture="arrival-ready.bmp";
                view.render(r,room,player,pilot,frame);
                saveVisits(211,3);
                auto landedSave=*slot.read(worldStatus);
                auto restoredWorld=load_overworld(archive,mods,cellAt(landedSave.x,landedSave.z));
                restoredWorld.start={landedSave.x,landedSave.y,landedSave.z};
                if(!restoredWorld.gawLanded || restoredWorld.triangles.size()!=room.triangles.size() ||
                   !Player(restoredWorld).restore(landedSave)) throw std::runtime_error("Gaw reload");
                verifyLanding();
                auto checkGawContact=[&](Player probe,const Room& world) {
                    if(probe.facingGaw(world)) throw std::runtime_error("Gaw too far");
                    // dy-board3: approached on foot, stopped facing +Z at PC 22457.
                    probe.pos={6319.216796875f,1.29999f,1051.0406494140625f};
                    probe.facing=0;
                    if(!probe.facingGaw(world) || probe.trigger(world) || probe.step(0,.1f))
                        throw std::runtime_error("Gaw hull");
                    probe.facing=-DirectX::XM_PIDIV4;
                    if(probe.facingGaw(world)) throw std::runtime_error("Gaw outside cone");
                    probe.pos={6328.f,1.3f,1047.75f};
                    probe.facing=0;
                    if(!probe.facingGaw(world)) throw std::runtime_error("Gaw reach");
                    probe.pos.z-=.1f;
                    if(probe.facingGaw(world)) throw std::runtime_error("Gaw reach limit");
                };
                checkGawContact(player,room);
                checkGawContact(Player(restoredWorld),restoredWorld);
                field_key(SDLK_X);
                if(!script.gawReady()) throw std::runtime_error("Distant Gaw boarding");
                player.pos={6319.216796875f,1.29999f,1051.0406494140625f};
                player.facing=0;
                field_key(SDLK_X);
                if(quit || room.area!=5 || party60.stage!=213 || script.gawReady() ||
                   std::abs(player.pos.x-2.340815f)>.001f || std::abs(player.pos.z-19.967731f)>.001f)
                    throw std::runtime_error("Gaw yard transfer");
                saveVisits(213,3);
                auto yardSave=*slot.read(worldStatus);
                room=load_room(archive,mods,{yardSave.area,0},true,0,0,yardSave.story.stage);
                player=Player(room);
                if(worldStatus!="MARIE" || !player.restore(yardSave)) throw std::runtime_error("Marie yard resume");
                view.staged.reset();
                if(!yardSave.mapCamera) throw std::runtime_error("Marie yard camera");
                if(shots) view.capture="arrival-resumed.bmp";
                view.render(r,room,player,pilot,frame);
                // The assisted PS2 party has only Vargas and Fritz here.
                // Check all five eligible NPCs for the native campaign roster.
                auto talkYard=[&](unsigned actor,unsigned message,unsigned pages,Point from,float facing) {
                    player.pos=from; player.facing=facing;
                    auto target=player.nearby(room);
                    if(!target || target->id!=actor) throw std::runtime_error("Yard contact "+std::to_string(actor));
                    field_key(SDLK_X);
                    for(unsigned i=0;i<pages;++i) {
                        if(!prompt || prompt->messageId!=message || prompt->lines.empty())
                            throw std::runtime_error("Yard page "+std::to_string(message));
                        if(shots && !i && actor==11) {
                            view.capture="arrival-vargas.bmp";
                            view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                        }
                        field_key(SDLK_X);
                    }
                    if(prompt || party60.stage!=213) throw std::runtime_error("Yard conversation exit");
                };
                talkYard(11,6510,2,{2.940369f,.025355f,19.163124f},2.480543f);
                talkYard(3,6505,4,{4.1848f,.025856f,20.19969f},.841807f);
                for(auto [id,line,count]:std::initializer_list<std::array<unsigned,3>>{
                      {2,6506,5},{4,6507,3},{10,6512,2}}) {
                    auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){return o.id==id;});
                    if(it==room.objects.end()) throw std::runtime_error("Missing yard actor "+std::to_string(id));
                    auto p=it->pos;
                    p.z-=.6f;
                    talkYard(id,line,count,p,0);
                }
                if(!player.restore(yardSave)) throw std::runtime_error("Yard position");
                std::cout<<"Marie yard talks 213 5 16"<<std::endl;
                crossGate(2938,17939);
                player.pos={-3.64120555f,.03182118f,3.83142614f};
                player.facing=-1.928842f;
                field_key(SDLK_X);
                if(quit || party60.stage!=214 || prompt || std::abs(player.pos.x+2.857833f)>.001f)
                    throw std::runtime_error("Marie briefing");
                saveVisits(214,3);
                auto cabinSave=*slot.read(worldStatus);
                room=load_room(archive,mods,{17939,0},true,0,0,cabinSave.story.stage);
                player=Player(room);
                view.staged.reset();
                if(worldStatus!="MARIE" || !player.restore(cabinSave)) throw std::runtime_error("Cabin resume");
                player.pos={-3.586032f,.03182118f,3.016534f};
                player.facing=-2.005188f;
                auto marie=player.nearby(room);
                if(!marie || marie->id!=12 || marie->message!=6502)
                    throw std::runtime_error("Marie fortress reminder");
                field_key(SDLK_X);
                for(int i=0;i<3;++i) {
                    if(!prompt || prompt->messageId!=6502) throw std::runtime_error("Marie reminder page");
                    field_key(SDLK_X);
                }
                if(prompt || visit.inn || party60.stage!=214) throw std::runtime_error("Marie reminder exit");
                crossGate(2938,5);
                requestedChoice=1;
                crossGate(3546,4);
                if(!script.fortsReady() || !room.gawLanded || room.gawPosition.x!=290 ||
                   room.gawPosition.z!=1072) throw std::runtime_error("Fort departure");
                saveVisits(247,3);
                auto fortSave=*slot.read(worldStatus);
                auto fortWorld=load_overworld(archive,mods,cellAt(fortSave.x,fortSave.z));
                fortWorld.start={fortSave.x,fortSave.y,fortSave.z};
                if(!script.fortsReady() || !fortWorld.gawLanded || fortWorld.gawPosition.x!=290 ||
                   !Player(fortWorld).restore(fortSave)) throw std::runtime_error("Fort resume");
                if(shots) view.capture="arrival-fortworld.bmp";
                view.render(r,room,player,pilot,frame);
                // PCSX2 dy-fly2..6. Approach assisted, then Cross and
                // 36 ticks north over water and 35 south to a landing face.
                player.pos={285.411163f,1.3f,1088.71057f};
                player.facing=DirectX::XM_PI;
                player.yaw=DirectX::XM_PI;
                field_key(SDLK_X);
                auto fly=[&](uint16_t buttons,int ticks) {
                    for(int i=0;i<ticks;++i) moveField(buttons,1.f/30);
                };
                fly(0,5);
                if(flight!=Flight::Climb || std::abs(player.pos.y-6.3f)>.001f)
                    throw std::runtime_error("Gaw takeoff");
                fly(0,31);
                if(flight!=Flight::Cruise || player.pos.y!=37) throw std::runtime_error("Gaw altitude");
                fly(0x1080,36);
                field_key(SDLK_Z);
                if(flight!=Flight::Cruise || std::abs(player.pos.z-965.35791f)>.002f)
                    throw std::runtime_error("Gaw water rejection");
                if(shots) view.capture="arrival-cruise.bmp";
                view.render(r,room,player,pilot,frame);
                fly(0x4080,35);
                field_key(SDLK_Z);
                if(flight!=Flight::Descend) throw std::runtime_error("Gaw landing face");
                fly(0,36);
                if(flight!=Flight::Ground || !room.gawLanded || std::abs(player.pos.z-1088.03772f)>.002f ||
                   std::abs(room.gawPosition.z-1069.03772f)>.002f) throw std::runtime_error("Gaw disembark");
                saveVisits(247,3);
                auto berthSave=*slot.read(worldStatus);
                auto berthWorld=load_overworld(archive,mods,cellAt(berthSave.x,berthSave.z));
                berthWorld.start={berthSave.x,berthSave.y,berthSave.z};
                if(!berthWorld.gawLanded || berthWorld.gawPosition.z!=room.gawPosition.z ||
                   !Player(berthWorld).restore(berthSave)) throw std::runtime_error("Gaw berth reload");
                if(shots) view.capture="arrival-disembark.bmp";
                view.render(r,room,player,pilot,frame);
                std::cout<<"Gaw free flight 247 36 35"<<std::endl;
                // Reboard from a freshly reconstructed room and checkpoint.
                auto reloadShip=[&](const Checkpoint& saved) {
                    room=load_overworld(archive,mods,cellAt(saved.x,saved.z));
                    room.start={saved.x,saved.y,saved.z};
                    player=Player(room);
                    if(!player.restore(saved)) throw std::runtime_error("Gaw shore resume");
                    player.yaw=DirectX::XM_PI;
                    fly(0x1080,2);
                    field_key(SDLK_X);
                    if(flight!=Flight::Climb) throw std::runtime_error("Gaw shore reboard");
                    fly(0,36);
                };
                reloadShip(berthSave);
                // dy-edge3..6. Cross the row boundary on disembarkation.
                fly(0x2080,288);
                fly(0x4080,40);
                field_key(SDLK_Z);
                fly(0,18);
                field_key(SDLK_X);
                if(flight!=Flight::Descend || player.pos.y!=19.f) throw std::runtime_error("Gaw descent lock");
                fly(0,18);
                if(flight!=Flight::Ground || room.worldCell!=29 || !room.gawLanded ||
                   std::abs(player.pos.x-1143.13672f)>.005f || std::abs(player.pos.z-1206.52893f)>.005f)
                    throw std::runtime_error("Gaw sector crossing");
                saveVisits(247,3);
                reloadShip(*slot.read(worldStatus));
                // dy-edge9..13. The +19 exit is outside every walking face.
                fly(0x2080,385);
                fly(0x4080,116);
                field_key(SDLK_Z);
                fly(0,36);
                if(flight!=Flight::Ground || !player.shore || std::abs(player.pos.x-2283.60498f)>.005f ||
                   std::abs(player.pos.z-1550.15344f)>.005f || player.step(0,.1f))
                    throw std::runtime_error("Gaw shoreline exit "+std::to_string(player.pos.x)+" "+
                        std::to_string(player.pos.z)+" "+std::to_string(int(flight))+" "+std::to_string(bool(player.shore)));
                if(shots) view.capture="arrival-shore.bmp";
                view.render(r,room,player,pilot,frame);
                saveVisits(247,3);
                reloadShip(*slot.read(worldStatus));
                if(flight!=Flight::Cruise || player.pos.y!=37) throw std::runtime_error("Gaw shore ascent");
                field_key(SDLK_Z);
                fly(0,36);
                if(flight!=Flight::Ground) throw std::runtime_error("Gaw shore return");
                std::cout<<"Gaw shore 29 31 247"<<std::endl;
                crossGate(3515,18189);
                auto saveRoad=[&](unsigned progress) {
                    // dy-dk5 and dy-dk7. Contact opens Records without Cross.
                    active=0;
                    player.pos={438.33795f,.382086f,-35.31684f};
                    if(!events() || !prompt || prompt->choices.size()!=2) throw std::runtime_error("DN11 station");
                    field_key(SDLK_DOWN);
                    field_key(SDLK_RETURN);
                    if(prompt || events()) throw std::runtime_error("DN11 station cancel");
                    player.pos={448.f,.382086f,-35.31684f};
                    events();
                    player.pos={426.95813f,.382086f,-24.64654f};
                    if(!events() || !prompt || prompt->selection!=0) throw std::runtime_error("DN11 station reentry");
                    field_key(SDLK_RETURN);
                    auto saved=slot.read(worldStatus);
                    if(!saved || saved!=checkpoint() || saved->area!=18189 || saved->story.dkProgress!=progress)
                        throw std::runtime_error("DN11 station write");
                    script.restoreStory(saved->story);
                    view.inventory=saved->inventory;
                    room=load_room(archive,mods,{saved->area,0},true,0,0,saved->story.stage);
                    player=Player(room);
                    if(!player.restore(*saved) || !camp.restoreSavedBuilds(archive,mods) ||
                       !script.fortsReady() || room.contact.id!=(progress?0:1497) ||
                       room.defenders.size()!=(progress==1?2u:progress==3?1u:0u) || player.trigger(room)!=2727)
                        throw std::runtime_error("DN11 station reload");
                };
                saveRoad(0);
                const auto roadEffects=room.effects.size();
                player.pos={407.80945f,.382086f,-25.04179f};
                active=0;
                if(player.trigger(room)!=1497 || !events() || !party60.dkProgress || room.defenders.size()!=2)
                    throw std::runtime_error("DN11 warning");
                if(room.effects.size()!=roadEffects+12 || room.worldCell!=4)
                    throw std::runtime_error("DN11 diamond layers "+std::to_string(room.effects.size()-roadEffects));
                if(shots) view.capture="arrival-warning.bmp";
                view.render(r,room,player,pilot,frame);
                // dy-dktool2..7: decline and retry at the same chest.
                auto& tools=view.inventory.items.at(941);
                auto& barrier=view.inventory.items.at(383);
                if(tools!=1 || barrier>=99) throw std::runtime_error("DN11 chest stock "+std::to_string(tools));
                auto beforeBarrier=barrier;
                interactDungeon(2295);
                if(protectedBox!=2295 || !prompt || prompt->messageId!=4728 || prompt->choices.size()!=2)
                    throw std::runtime_error("DN11 tool choice");
                if(shots) view.capture="arrival-protection.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                field_key(SDLK_DOWN);
                field_key(SDLK_RETURN);
                if(prompt || tools!=1 || view.inventory.opened(2295) || barrier!=beforeBarrier)
                    throw std::runtime_error("DN11 tool decline");
                barrier=99;
                interactDungeon(2295);
                field_key(SDLK_RETURN);
                if(!prompt || prompt->messageId!=4726 || tools!=1 || view.inventory.opened(2295) || barrier!=99)
                    throw std::runtime_error("DN11 tool full");
                field_key(SDLK_RETURN);
                barrier=beforeBarrier;
                loot(2295,383,1);
                saveRoad(1);
                if(tools || barrier!=beforeBarrier+1 || !view.inventory.opened(2295))
                    throw std::runtime_error("DN11 chest reload");
                std::cout<<"DN11 box 2295 941 383 saved"<<std::endl;
                auto bmap=load_asset(archive,mods,2);
                auto dkRoom=load_asset(archive,mods,18190);
                player.pos={319.95554f,.382086f,-20.968317f};
                if(!player.step(0,0) || player.trigger(room)!=1498 || player.defenderTerrain()!=24)
                    throw std::runtime_error("DN11 patrol contact "+std::to_string(player.trigger(room))+" "+
                                             std::to_string(player.defenderTerrain()));
                if(DungeonEvents::defenderTeam(bmap.bytes,dkRoom.bytes,1498)!=std::array<uint16_t,5>{65535,37,38,37,65535} ||
                   DungeonEvents::defenderTeam(bmap.bytes,dkRoom.bytes,1499)!=std::array<uint16_t,5>{106,116,116,106,65535})
                    throw std::runtime_error("DN11 patrols");
                crossGate(3515,4);
                if(!room.gawLanded || std::abs(room.gawPosition.x-2283.60498f)>.005f || !script.fortsReady())
                    throw std::runtime_error("DN11 berth return");
                crossGate(3515,18189);
                if(room.contact.id || room.defenders.size()!=2) throw std::runtime_error("DN11 repeated warning");
                std::cout<<"DN11 road 3515 2727 1497 229 605 606"<<std::endl;
                fightDefender(1498);
                saveRoad(3);
                crossGate(3515,4);
                crossGate(3515,18189);
                if(room.contact.id || room.defenders.size()!=1 || room.defenders.front().id!=1499 ||
                   room.effects.size()!=roadEffects+6) throw std::runtime_error("DN11 first patrol return");
                fightDefender(1499);
                saveRoad(7);
                if(!room.defenders.empty() || room.effects.size()!=roadEffects || !view.inventory.opened(2295))
                    throw std::runtime_error("DN11 patrol reload");
                std::cout<<"DN11 patrols 1498 1499 247 7"<<std::endl;
                // Match dy-dk90913's lineup via the normal formation menu.
                if(party60.reserve) {
                    camp.cmd=4;
                    arkKeys({SDLK_M,SDLK_RETURN,SDLK_UP,SDLK_RETURN,SDLK_M});
                }
                if(party60.reserve || party60.thirdId()!=10 || party60.companion!=2)
                    throw std::runtime_error("Raven party selection");
                // The accelerated route skips shopping and suit acquisition.
                // Supply the Ravine fixture's GLB ZZ build for Vargas.
                auto ravenSuit=camp.pilotBuild(10);
                ravenSuit.parts={27,207,254,105,154,66,365,408,408,408};
                for(auto part:ravenSuit.parts) ++view.inventory.items.at(part);
                camp.assign(10,ravenSuit);
                camp.refresh();
                if(!camp.restoreSavedBuilds(archive,mods)) throw std::runtime_error("Raven equipment");
                // Assisted replay only: use the same camp tuning and repair
                // inputs as the other fortress battles before challenging Raven.
                for(int member:{1,2}) for(unsigned kit:{888u,889u,890u}) tuneForReplay(kit,member);
                prepareDefender(909);
                // Assisted HIT placement in both directions, then walk from the
                // authored return marker to the first Scriptdk 1500 contact.
                crossGate(3069,18187);
                if(room.contact.id!=1500 || !room.defenders.empty() ||
                   std::abs(room.contact.reach-122.f)>.001f || std::abs(room.contact.center.x+130.f)>.001f ||
                   std::abs(player.pos.x-161.85f)>.01f || std::abs(player.pos.z+22.4886f)>.01f)
                    throw std::runtime_error("DN11 courtyard group or marker");
                crossGate(3069,18189);
                if(party60.dkProgress!=7 || !room.defenders.empty() || room.contact.id ||
                   !view.inventory.opened(2295) || std::abs(player.pos.x-179.788f)>.01f)
                    throw std::runtime_error("DN11 road return");
                crossGate(3069,18187);
                for(int step=0;step<180 && player.trigger(room)!=1500;++step)
                    if(!player.step(-1.f,0.f)) throw std::runtime_error("DN11 courtyard walk");
                if(player.trigger(room)!=1500 || player.pos.x < -9.1f || player.pos.x > -8.f ||
                   !events() || events() || party60.stage!=247 || party60.dkProgress!=7)
                    throw std::runtime_error("DN11 courtyard contact");
                std::cout<<"DN11 courtyard 3069 18187 1500 49"<<std::endl;
                if(fixedContact!=909 || room.contact.id || script.pages.size()!=1 ||
                   script.pages.front().menu!=&roaming || initialTeam.terrain!=20 ||
                   battleRoster!=std::array<unsigned,5>{65535,65535,182,65535,65535} ||
                   roaming.wheel.cmdOk[7]!=-1 || roaming.target!=2 || initialTeam.partner.id!=2 ||
                   initialTeam.partner.hp<=0 || initialTeam.third.id!=10)
                    throw std::runtime_error("Raven setup");
                if(shots) view.capture="arrival-raven-commands.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&script.pages.front());
                std::cout<<"Raven HP "<<initialTeam.player.hp<<" "<<initialTeam.partner.hp<<" "
                         <<initialTeam.third.hp<<" "<<initialTeam.opponents[2].hp<<std::endl;
                for(int who=0;who<3;++who) {
                    std::cout<<"Raven gear "<<who;
                    for(int j=0;j<initialTeam.count[who];++j) std::cout<<" "<<initialTeam.choice(who,j).item;
                    for(auto& b:initialTeam.boosts[who]) if(b.weapon>=0) std::cout<<" boost "<<b.id<<"/"<<int(b.cost);
                    std::cout<<std::endl;
                }
                auto beforeRaven=party60;
                fightContact(true);
                if(fixedContact!=909 || roaming.step!=BattleMenu::Commands || roaming.rounds ||
                   party60!=beforeRaven || roaming.setup.stock!=initialTeam.stock || roaming.wheel.cmdOk[7]!=-1)
                    throw std::runtime_error("Raven retry");
                fightContact();
                if(!script.pages.empty() || fixedContact || party60.stage!=247 || party60.dkProgress!=15 ||
                   party60.credits!=beforeRaven.credits+initialTeam.credits || !script.fortsReady())
                    throw std::runtime_error("Raven victory");
                std::cout<<"Raven settlement 909 20 182 "<<party60.credits<<" "<<party60.dkProgress<<std::endl;
                if(room.area!=18187 || room.contact.id || player.pos.x || player.pos.y ||
                   player.pos.z || player.facing || player.motion)
                    throw std::runtime_error("Raven courtyard return transform");
                if(shots) view.capture="arrival-raven-control.bmp";
                view.render(r,room,player,pilot,frame);
                std::cout<<"Raven return 353 1498 0 0 0 0"<<std::endl;
                // Follow the runway and pass the station on its south side.
                // Exercise collision and event polling without placing the suit on a HIT.
                auto walkOut=[&](float dx,float dz,int steps,unsigned gate=0) {
                    for(int i=0;i<steps;++i) {
                        if(!player.step(dx,dz))
                            throw std::runtime_error("DN11 blocked at "+std::to_string(player.pos.x)+" "+std::to_string(player.pos.z));
                        auto trigger=player.trigger(room);
                        if(events()) {
                            if(gate && trigger==gate) return;
                            throw std::runtime_error("Unexpected DN11 event "+std::to_string(trigger));
                        }
                    }
                    if(gate) throw std::runtime_error("Missed DN11 gate "+std::to_string(gate));
                };
                walkOut(0,-.25f,94);
                walkOut(.25f,0,680,3069);
                if(room.area!=18189 || std::abs(player.pos.x-179.788f)>.01f ||
                   std::abs(player.pos.z+24.6927f)>.01f || std::abs(player.facing-1.570796f)>.001f)
                    throw std::runtime_error("DN11 road arrival after Raven");
                walkOut(0,.25f,38);
                walkOut(.25f,0,1320,3515);
                if(room.area!=4 || room.gawLanded || !script.fortsReady() || party60.clearedForts()!=1 ||
                   std::abs(player.pos.x-2225.f)>.01f || std::abs(player.pos.z-1551.f)>.01f)
                    throw std::runtime_error("Raven world return");
                std::cout<<"Raven walkout 3069 3515 2225 1551 1"<<std::endl;
                saveVisits(248,3);
                if(!script.fortsReady() || party60.dkProgress!=15 || party60.vargasJoined() ||
                   party60.thirdActive() || camp.switchRows()!=6 || !party60.garage.pilot[10].present() ||
                   party60.gawBerth!=beforeRaven.gawBerth)
                    throw std::runtime_error("Astona call restore");
                crossGate(3515,18189);
                saveRoad(15);
                crossGate(3069,18187);
                if(room.contact.id || !room.defenders.empty()) throw std::runtime_error("Raven respawn");
                if(party60.stage!=248) throw std::runtime_error("Astona call lost on station reload");
                std::cout<<"Raven station reload 248 15"<<std::endl;
                crossGate(3069,18189);
                crossGate(3515,4);
                if(party60.stage!=248 || !script.fortsReady() || room.gawLanded || party60.vargasJoined())
                    throw std::runtime_error("Astona repeat");
                // Assisted approach at the Taiga world marker, as in intercept1.
                enterWorld(3516);
                auto beforeShining=view.inventory.items[441];
                crossGate(3516,4);
                auto shining=camp.pilotBuild(6);
                if(party60.stage!=249 || !script.fortsReady() || party60.thirdId()!=6 ||
                   !party60.liFangJoined() || party60.vargasJoined() || !camp.companionAvailable(6) ||
                   shining.parts!=std::array<uint16_t,10>{30,210,257,108,157,69,65535,65535,65535,65535} ||
                   camp.liFang.mounts!=std::array<uint16_t,6>{615,441,441,585,65535,65535} ||
                   view.inventory.items[441]!=std::min(99,int(beforeShining)+2) ||
                   std::abs(player.pos.x-2660.3044f)>.01f || std::abs(player.pos.z-464.405f)>.01f)
                    throw std::runtime_error("Shining Gundam return");
                saveVisits(249,3);
                if(!camp.restoreSavedBuilds(archive,mods) || camp.pilotBuild(6)!=shining)
                    throw std::runtime_error("Shining Gundam reload");
                crossGate(3516,18191);
                std::cout<<"Shining return 249 3516 18191"<<std::endl;
                auto checkPatrol=[&](unsigned first,unsigned count) {
                    if(room.defenders.size()!=count) throw std::runtime_error("Fortress patrol size "+std::to_string(first));
                    auto overlay=load_asset(archive,mods,2);
                    auto pack=load_asset(archive,mods,room.area+1);
                    for(unsigned i=0;i<count;++i) {
                        if(room.defenders[i].id!=first+i ||
                           DungeonEvents::defenderTeam(overlay.bytes,pack.bytes,first+i)[2]==65535)
                            throw std::runtime_error("Fortress patrol team");
                    }
                    for(unsigned i=0;i<count;++i) {
                        unsigned id=first+i;
                        prepareDefender(id);
                        auto target=room.defenders.at(0);
                        player.pos=target.center;
                        active=0;
                        if(player.trigger(room)!=id || !events() || fixedContact!=id ||
                           script.fortressCount(id)!=int(i+1) || (party60.dkProgress&fortressBit(id)) ||
                           room.defenders.size()!=count-i-1 ||
                           initialTeam.third.id!=6 || roaming.wheel.cmdOk[7]!=-1)
                            throw std::runtime_error("Fortress patrol trigger "+std::to_string(id));
                        if(id==1458 && (initialTeam.terrain!=20 ||
                           battleRoster!=std::array<unsigned,5>{109,109,110,109,109}))
                            throw std::runtime_error("Verde team 592");
                        auto before=party60.credits;
                        if(id==1458) {
                            fightContact(true);
                            if(fixedContact!=id || roaming.step!=BattleMenu::Commands || roaming.rounds ||
                               script.fortressCount(id)!=int(i+1) || (party60.dkProgress&fortressBit(id)) ||
                               party60.credits!=before || room.defenders.size()!=count-i-1)
                                throw std::runtime_error("Verde retry counted twice");
                        }
                        auto patrolTeam=initialTeam;
                        fightContact();
                        if(id==1458) {
                            if(fixedContact!=908 || initialTeam.terrain!=20 || initialTeam.opponents[2].hp!=5000 ||
                               roaming.wheel.cmdOk[7]!=-1 || party60.clearedForts()!=2)
                                throw std::runtime_error("Verde boss entry");
                            fightContact(true);
                            if(fixedContact!=908 || script.fortsReady() || party60.clearedForts()!=2)
                                throw std::runtime_error("Verde boss retry");
                            fightContact();
                            if(!script.fortsReady() || party60.diVariable()!=-1 || party60.clearedForts()!=3)
                                throw std::runtime_error("Verde boss settlement");
                            std::cout<<"Verde return boss 908 179 5000 3"<<std::endl;
                        }
                        if(fixedContact || party60.credits!=before+patrolTeam.credits ||
                           room.defenders.size()!=count-i-1 || !(party60.dkProgress&fortressBit(id)))
                            throw std::runtime_error("Fortress patrol settlement "+std::to_string(id));
                        std::cout<<"Fortress patrol "<<id<<" "<<patrolTeam.terrain<<" "<<patrolTeam.credits<<std::endl;
                    }
                };
                auto warning=[&](unsigned id) {
                    if(room.contact.id!=id) throw std::runtime_error("Fortress contact "+std::to_string(id));
                    player.pos=room.contact.center;
                    active=0;
                    if(player.trigger(room)!=id || !events() || room.contact.id || !script.fortsReady())
                        throw std::runtime_error("Fortress warning "+std::to_string(id));
                };
                crossGate(3070,18191);
                crossGate(3516,4);
                enterWorld(3517);
                crossGate(3517,18195);
                warning(1502);
                crossGate(3071,18193);
                checkPatrol(1503,6);
                crossGate(3071,18193);
                if(fixedContact!=911 || initialTeam.terrain!=22 || initialTeam.opponents[2].hp!=10000 ||
                   party60.clearedForts()!=1) throw std::runtime_error("Akter entry");
                fightContact(true);
                if(fixedContact!=911 || party60.clearedForts()!=1) throw std::runtime_error("Akter retry");
                fightContact();
                if(fixedContact || !script.fortsReady() || party60.dlVariable()!=-1 || party60.clearedForts()!=2)
                    throw std::runtime_error("Akter victory");
                std::cout<<"Akter victory 911 180 10000 2"<<std::endl;
                crossGate(3071,18195);
                if(room.contact.id) throw std::runtime_error("Akter repeat");
                crossGate(3517,4);
                enterWorld(3510);
                crossGate(3510,5);
                if(party60.stage!=250 || !party60.vargasAvailable() || camp.switchRows()!=8 ||
                   party60.clearedForts()!=2) throw std::runtime_error("Vargas return");
                crossGate(3546,5);
                crossGate(2938,17939);
                if(party60.stage!=253 || !script.fortsReady()) throw std::runtime_error("Marie recovery");
                crossGate(2938,5);
                crossGate(3546,4);
                saveVisits(253,3);
                enterWorld(3510);
                crossGate(3510,18173);
                warning(1453);
                crossGate(3064,18175);
                crossGate(3065,18175);
                checkPatrol(1454,5);
                crossGate(3065,18177);
                crossGate(3065,18175);
                if(!room.defenders.empty() || fixedContact || !script.fortsReady())
                    throw std::runtime_error("Verde courtyard respawn");
                crossGate(3064,18173);
                crossGate(3510,4);
                enterWorld(3512);
                crossGate(3512,18179);
                crossGate(3066,18181);
                crossGate(3067,18181);
                checkPatrol(1468,6);
                if(room.contact.id!=1474) throw std::runtime_error("Missing Rezner contact");
                player.pos=room.contact.center;
                active=0;
                if(!events() || fixedContact!=910 || initialTeam.terrain!=21 ||
                   initialTeam.opponents[2].hp!=10000 || party60.clearedForts()!=3)
                    throw std::runtime_error("Rezner entry");
                fightContact(true);
                if(fixedContact!=910 || party60.clearedForts()!=3) throw std::runtime_error("Rezner retry");
                fightContact();
                if(fixedContact || !script.fortsReady() || room.area!=17939 || party60.djVariable()!=-1 ||
                   party60.clearedForts()!=4) throw std::runtime_error("Rezner victory");
                std::cout<<"Rezner victory 910 181 10000 4"<<std::endl;
                crossGate(2938,5);
                crossGate(3546,4);
                saveVisits(255,3);
                if(!script.fortsReady() || party60.dkProgress!=0xfffffff || party60.clearedForts()!=4)
                    throw std::runtime_error("Fortress warnings reload");
                std::cout<<"Fortress returns 255 -1 -1 -1 17"<<std::endl;
                player.pos=room.fortressBarrier.center;
                active=0;
                if(!events() || party60.stage!=256 || room.contact.id || player.trigger(room)==1893)
                    throw std::runtime_error("Barrier encounter");
                std::cout<<"Barrier down 1893 256"<<std::endl;
                // At the barrier center the same position now exposes the entrance HIT.
                if(player.trigger(room)!=3536 || !events() || room.area!=18197)
                    throw std::runtime_error("Eisengrad entrance after barrier");
                crossGate(3072,18199);
                crossGate(3073,18201);
                saveVisits(256,3);
                std::cout<<"DN13 return 256 18201"<<std::endl;
                auto beforeMarasai=view.inventory.items;
                crossGate(3074,18203);
                auto marasai=camp.pilotBuild(7);
                if(!party60.reznerJoined() || party60.thirdId()!=6 || camp.switchRows()!=9 ||
                   camp.switchSlot(8)!=3 || marasai.parts[0]!=21 || party60.reznerHp!=900)
                    throw std::runtime_error("Rezner Marasai arrival "+std::to_string(party60.reznerHp));
                for(int item:{21,199,247,99,148,60,540,486,426})
                    if(view.inventory.items[item]!=std::min(99,1+beforeMarasai[item]))
                        throw std::runtime_error("Marasai inventory");
                saveVisits(257,3);
                if(!camp.restoreSavedBuilds(archive,mods) || camp.pilotBuild(7)!=marasai)
                    throw std::runtime_error("Marasai reload");
                crossGate(3074,18201);
                crossGate(3074,18203);
                if(view.inventory.items[540]!=std::min(99,1+beforeMarasai[540]))
                    throw std::runtime_error("Repeated Marasai");
                std::cout<<"Rezner reunion 257 18203 900"<<std::endl;
                if(room.defenders.size()!=1 || room.defenders[0].id!=1545)
                    throw std::runtime_error("Eisengrad guard group");
                prepareDefender(1545);
                player.pos=room.defenders[0].center;
                if(player.trigger(room)!=1545 || player.defenderTerrain()!=24)
                    throw std::runtime_error("Eisengrad central floor");
                // Match fortend157 on the doorway itself. Type 16 does not
                // supply an arena, unlike the type 1 floor at the actor.
                player.pos={-906.f,.15f,-24.f};
                active=0;
                if(player.trigger(room)!=1545 || player.defenderTerrain()!=1 ||
                   !events() || fixedContact!=1545 || initialTeam.terrain!=1)
                    throw std::runtime_error("Eisengrad guard arena");
                for(auto& enemy:initialTeam.opponents)
                    if(enemy.hp!=940) throw std::runtime_error("Eisengrad guard strength");
                fightContact(true);
                if(fixedContact!=1545 || (party60.dkProgress&Story::EisengradGuard))
                    throw std::runtime_error("Eisengrad guard retry");
                fightContact();
                if(fixedContact || !room.defenders.empty() || !(party60.dkProgress&Story::EisengradGuard))
                    throw std::runtime_error("Eisengrad guard settlement");
                crossGate(3074,18201);
                crossGate(3074,18203);
                if(!room.defenders.empty()) throw std::runtime_error("Eisengrad guard respawn");
                saveVisits(257,3);
                std::cout<<"Eisengrad guard 1545 628 5 940"<<std::endl;
                prepareDefender(912);
                crossGate(3075,18203);
                if(fixedContact!=912 || party60.stage!=259 || initialTeam.terrain!=23 ||
                   initialTeam.opponents[2].hp!=15000) throw std::runtime_error("Devil Gundam entry");
                fightContact(true);
                if(fixedContact!=912 || party60.stage!=259) throw std::runtime_error("Devil retry");
                fightContact();
                if(fixedContact || party60.stage!=261 || room.area!=18205) throw std::runtime_error("Devil return");
                saveVisits(261,3);
                std::cout<<"Devil Gundam 912 23 15000 261"<<std::endl;
                crossGate(3076,18207);
                saveVisits(266,3);
                crossGate(3076,18205);
                crossGate(3076,18207);
                if(party60.stage!=266 || !script.fortsReady()) throw std::runtime_error("Hangar reentry");
                std::cout<<"Underground Hangar 3076 18207 266"<<std::endl;
                crossGate(3079,18213);
                if(room.defenders.size()!=3) throw std::runtime_error("Hangar group");
                auto hangarFight=[&](unsigned id,float floor,unsigned attr=29) {
                    prepareDefender(id);
                    if(room.defenders.empty() || room.defenders.front().id!=id)
                        throw std::runtime_error("Missing Hangar contact");
                    player.pos=room.defenders.front().center;
                    // The upper floor is 2.038 above 1548 and the deck
                    // 2.049 above 1560. Use the walkable surface for FMAP.
                    player.pos.y=floor;
                    active=0;
                    if(player.trigger(room)!=id || player.defenderTerrain()!=attr ||
                       !events() || fixedContact!=id || initialTeam.terrain!=attr-4)
                        throw std::runtime_error("Hangar contact "+std::to_string(id));
                    if(script.hangarPending()!=(id==1554)) throw std::runtime_error("Hangar transfer");
                    if(id==1546 || id==1554) {
                        auto beforeRetry=party60.hangarProgress;
                        fightContact(true);
                        if(fixedContact!=id || party60.hangarProgress!=beforeRetry || script.hangarPending()!=(id==1554))
                            throw std::runtime_error("Hangar retry");
                    }
                    fightContact();
                    if(fixedContact || !(party60.hangarProgress&hangarBit(id)))
                        throw std::runtime_error("Hangar settlement");
                };
                hangarFight(1546,.249238f);
                hangarFight(1548,35.138f);
                hangarFight(1560,.249238f);
                loot(2332,880,3); loot(2333,854,1); loot(2334,881,1); loot(2335,870,1);
                crossGate(3085,18213);
                crossGate(3087,18213);
                crossGate(3079,18207);
                crossGate(3079,18213);
                if(!room.defenders.empty() || party60.hangarProgress!=0x4005)
                    throw std::runtime_error("Hangar patrol respawn");
                saveVisits(266,3);
                std::cout<<"Hangar hub 1546 1548 1560 2332 2335"<<std::endl;
                crossGate(3084,18235);
                crossGate(3099,18233);
                crossGate(3082,18233);
                hangarFight(1547,35.2329f);
                loot(2347,859,1); loot(2348,941,1); loot(2349,514,1);
                interactDungeon(2733);
                if(!confirmSave) throw std::runtime_error("Hangar station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Hangar station save");
                field_key(SDLK_RETURN);
                crossGate(3097,18231);
                crossGate(3104,18231);
                crossGate(3097,18233);
                crossGate(3098,18237);
                crossGate(3086,18213);
                crossGate(3088,18239);
                crossGate(3100,18243);
                // fortend225. At the 3102 gate, 1549 takes priority even
                // though the model origin itself is outside the radius.
                player.pos={-484.171f,35.2533f,392.459f};
                if(player.trigger(room)!=1549) throw std::runtime_error("Hangar guard offset");
                hangarFight(1549,35.2533f);
                loot(2336,891,1); loot(2337,852,2);
                crossGate(3101,18241);
                crossGate(3085,18213);
                crossGate(3085,18241);
                crossGate(3101,18243);
                if(!room.defenders.empty()) throw std::runtime_error("Hangar west respawn");
                crossGate(3083,18211);
                crossGate(3082,18233);
                if(!room.defenders.empty() || party60.hangarProgress!=0xc400f)
                    throw std::runtime_error("Hangar shortcut flags");
                saveVisits(266,3);
                crossGate(3082,18211);
                crossGate(3083,18243);
                std::cout<<"Hangar flanks 1547 2733 1549 3085 3082"<<std::endl;
                crossGate(3102,18245);
                crossGate(3103,18247);
                hangarFight(1551,.6332f);
                hangarFight(1555,.6332f);
                loot(2338,859,1); loot(2339,882,1); loot(2340,873,1); loot(2341,517,1);
                crossGate(3104,18231);
                crossGate(3104,18247);
                if(!room.defenders.empty() || party60.hangarProgress!=0x2c422f)
                    throw std::runtime_error("Hangar north shortcut");
                crossGate(3106,18249);
                crossGate(3108,18253);
                hangarFight(1552,35.0307f);
                hangarFight(1553,35.0307f);
                loot(2342,919,10); loot(2343,916,8); loot(2344,856,1); loot(2345,891,1);
                crossGate(3109,18251);
                hangarFight(1550,1.084f,28);
                loot(2346,428,1);
                crossGate(3109,18253);
                crossGate(3108,18249);
                crossGate(3106,18247);
                crossGate(3107,18255);
                crossGate(3110,18257);
                hangarFight(1554,1.0767f,28);
                if(!script.fortsReady()) throw std::runtime_error("Hangar continuation");
                crossGate(3105,18247);
                saveVisits(266,3);
                std::cout<<"Hangar branches 3104 1551 1555 1552 1553 1550 1554 2346"<<std::endl;
                crossGate(3096,18229);
                crossGate(3095,18227);
                hangarFight(1556,33.9776f,28);
                crossGate(3094,18225);
                hangarFight(1557,33.9578f,28);
                hangarFight(1558,33.9578f,28);
                crossGate(3093,18223);
                hangarFight(1559,33.9578f,28);
                crossGate(3092,18221);
                if(party60.hangarProgress!=0x2c7fff) throw std::runtime_error("Hangar patrol flags");
                saveVisits(266,3);
                std::cout<<"Hangar corridor 1556 1557 1558 1559 18221"<<std::endl;
                prepareDefender(913);
                if(room.defenders.size()!=1 || room.defenders.front().id!=1561)
                    throw std::runtime_error("Altron contact");
                player.pos=room.defenders.front().center;
                active=0;
                if(player.trigger(room)!=1561 || !events() || fixedContact!=913 ||
                   party60.stage!=268 || initialTeam.terrain!=24 ||
                   initialTeam.opponents[2].id!=184 || initialTeam.opponents[2].hp!=8000)
                    throw std::runtime_error("Altron battle");
                fightContact(true);
                if(fixedContact!=913 || party60.stage!=268 || (party60.hangarProgress&hangarBit(1561)))
                    throw std::runtime_error("Altron retry");
                fightContact();
                if(fixedContact || party60.stage!=269 || room.area!=18221 || !room.defenders.empty() ||
                   std::abs(player.pos.x-728.2978f)>.01f || std::abs(player.pos.z+773.9948f)>.01f ||
                   !party60.reznerJoined()) throw std::runtime_error("Altron return");
                saveVisits(269,3);
                std::cout<<"Altron Gundam 913 24 8000 269 4756"<<std::endl;
                crossGate(3091,18219);
                hangarFight(1562,33.9578f,28);
                hangarFight(1563,33.9578f,28);
                interactDungeon(2732);
                if(!confirmSave) throw std::runtime_error("Hangar exit station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Hangar exit save");
                field_key(SDLK_RETURN);
                crossGate(3091,18221);
                if(!room.defenders.empty()) throw std::runtime_error("Altron respawn");
                crossGate(3091,18219);
                if(!room.defenders.empty() || party60.hangarProgress!=0x2fffff)
                    throw std::runtime_error("Hangar exit patrols");
                saveVisits(269,3);
                std::cout<<"Hangar exit 1562 1563 2732 269"<<std::endl;
                view.effectTicks=beforePaymentTicks;
                view.fieldHud=std::move(beforePaymentHud);
                script.durability=fieldLevel;
                script.restoreStory(beforeArk.story);
                view.inventory=beforeArk.inventory;
                camp.order=beforeArkOrder;
                camp.restoreBuilds();
                view.opening=0;
                // Restore the existing stage-six encounter fixture.
                script.setStage(6);
                view.inventory.items[932]=0; camp.refresh();
                continue;
            } else if(room.area==6) {
                crossGate(3589,17671);
                talk(183,"town-talk.bmp");
                crossGate(2860,17707);
                talk(186,"town-interior.bmp");
                if(!prompt || visit.stock.size()!=12 || visit.stock[0]!=852) throw std::runtime_error("Shop stock");
                auto& money=script.story.credits;
                auto& qty=view.inventory.items[852];
                auto balance=money;
                auto oldQty=qty;
                int cost=TownVisit::value(camp,852);
                if(shots) view.capture="town-shop.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                field_key(SDLK_RETURN); field_key(SDLK_Z);
                if(money!=balance || qty!=oldQty || !prompt) throw std::runtime_error("Shop cancellation");
                money=0; field_key(SDLK_RETURN);
                if(visit.confirming || money || qty!=oldQty) throw std::runtime_error("Shop funds");
                money=balance; qty=99; field_key(SDLK_RETURN);
                if(visit.confirming || money!=balance || qty!=99) throw std::runtime_error("Shop capacity");
                qty=oldQty;
                field_key(SDLK_RETURN); field_key(SDLK_RETURN);
                if(qty!=oldQty+1 || money!=balance-cost) throw std::runtime_error("Shop purchase");
                field_key(SDLK_RIGHT);
                auto sell=visit.list(camp);
                auto kit=std::find(sell.begin(),sell.end(),852u);
                if(kit==sell.end()) throw std::runtime_error("Shop sale list");
                for(auto it=sell.begin();it!=kit;++it) field_key(SDLK_DOWN);
                field_key(SDLK_RETURN); field_key(SDLK_RETURN);
                if(qty!=oldQty || money!=balance-cost+cost/2) throw std::runtime_error("Shop sale");
                field_key(SDLK_LEFT);
                field_key(SDLK_RETURN); field_key(SDLK_RETURN);
                if(qty!=oldQty+1 || money!=balance-2*cost+cost/2) throw std::runtime_error("Return to buying");
                field_key(SDLK_Z);
                crossGate(2860,17671); crossGate(3589,6);
                crossGate(route.id,4);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Shop checkpoint");
                std::cout<<"Town trade "<<cost<<" "<<money<<std::endl;
                money=balance; qty=oldQty;
                continue;
            }
            crossGate(room.area==7?3269:route.id,4);
        }
        enterWorld();
        WorldEncounters probe;
        auto walker=player;
        int step=0;
        while(step<750 && !probe.advance(room,walker,10.f)) ++step;
        if(step<10 || step>=750 || probe.team<0 ||
           std::none_of(probe.members.begin(),probe.members.end(),[](auto id){return id<270;}))
            throw std::runtime_error("World encounter roll failed");
        std::cout<<"Encounter roll "<<step<<" "<<probe.team<<" "<<walker.terrain;
        for(auto id:probe.members) std::cout<<" "<<id;
        std::cout<<std::endl;
        script.story.reserve=1; // Keep the solo reference fight as a regression.
        auto beforeFight=checkpoint();
        auto beforeTicks=view.effectTicks;
        auto formation=[&](unsigned team) {
            auto result=probe;
            auto& data=room.encounters;
            auto half=[&](size_t p){return uint16_t(data.at(p)|(unsigned(data.at(p+1))<<8));};
            if(team>=half(28)) throw std::runtime_error("ENC team out of bounds");
            result.team=team;
            for(int i=0;i<5;++i) result.members[i]=half(2796+20*half(26)+12*team+2+2*i);
            return result;
        };
        if(SDL_getenv("MSSAGA_AUDIT_ENCOUNTERS")) {
            auto& data=room.encounters;
            auto half=[&](size_t p){return uint16_t(data.at(p)|(unsigned(data.at(p+1))<<8));};
            int failures=0;
            std::vector<bool> used(half(28)),models(270);
            for(unsigned terrain=1;terrain<=7;++terrain) {
                startBattle(probe,terrain);
                load_first_arena(archive,mods,&initialTeam);
                script.pages.clear();
            }
            for(int j=0;j<half(26)*10;++j) {
                auto team=half(2796+2*j);
                if(team!=0xffff) used.at(team)=true;
            }
            for(unsigned t=0;t<used.size();++t) if(used[t]) {
                auto test=formation(t);
                try {
                    startBattle(test,walker.terrain);
                    roaming.tick(.2f);
                    for(int i=0;i<3;++i) roaming.input(0x40);
                    if(roaming.step!=BattleMenu::Playback) throw std::runtime_error("No attack");
                    bool load=false;
                    for(auto id:test.members) if(id!=0xffff && !models.at(id)) models[id]=load=true;
                    if(load) load_first_arena(archive,mods,&initialTeam);
                    script.pages.clear();
                    script.story.reserve=0;
                    startBattle(test,walker.terrain);
                    for(int unit=0;unit<2;++unit) {
                        roaming.tick(.2f);
                        for(int i=0;i<3;++i) roaming.input(0x40);
                    }
                    if(roaming.step!=BattleMenu::Playback || !roaming.setup.paired())
                        throw std::runtime_error("Missing party turn");
                } catch(const std::exception& e) {
                    ++failures;
                    std::cout<<"ENC failure "<<t<<" "<<e.what()<<std::endl;
                }
                script.story.reserve=1;
                script.pages.clear();
            }
            std::cout<<"ENC audit "<<std::count(used.begin(),used.end(),true)<<" teams "
                     <<std::count(models.begin(),models.end(),true)<<" models"<<std::endl;
            if(failures) throw std::runtime_error("World encounter coverage failed");
        }
        startBattle(probe,walker.terrain);
        verifyBattleSlots(initialTeam);
        std::cout<<"Party slots: active, reserve, empty, status and KO OK"<<std::endl;
        auto combatFrame=[&](const char* name) {
            if(shots) view.capture=name;
            view.render(r,room,player,pilot,1.f/60,nullptr,&script.pages.front());
        };
        roaming.tick(.2f);
        combatFrame("world-combat.bmp");
        field_key(SDLK_Z);
        if(!script.pages.empty() || checkpoint()!=beforeFight) throw std::runtime_error("World retreat");
        startBattle(probe,walker.terrain);
        unsigned targets=0,actors=0;
        for(int round=0;round<20 && !roaming.won();++round) {
            roaming.tick(.2f);
            field_key(SDLK_RETURN); field_key(SDLK_RETURN);
            if(roaming.step!=BattleMenu::Target) throw std::runtime_error("World targeting");
            if(!round) {
                field_key(SDLK_RIGHT);
                if(roaming.target!=2) throw std::runtime_error("World selection");
                combatFrame("world-target.bmp");
            }
            field_key(SDLK_RETURN);
            if(!round) {
                roaming.tick(.84f);
                combatFrame("world-strike.bmp");
            }
            for(auto& h:roaming.turn.hits) {
                if(h.actor) actors|=1u<<h.actor;
                else targets|=1u<<h.target;
                std::cout<<"World action "<<int(h.actor)<<" "<<int(h.target)<<" "<<h.delta<<" "<<h.hp<<std::endl;
            }
            for(int i=0;i<1500 && roaming.step==BattleMenu::Playback;++i) roaming.tick(1.f/60);
            if(roaming.step!=BattleMenu::Pending || !roaming.turn.player.hp) throw std::runtime_error("World playback");
            if(!roaming.won()) field_key(SDLK_RETURN);
        }
        if(!roaming.won() || targets!=384 || !actors) throw std::runtime_error("World victory");
        combatFrame("world-result.bmp");
        field_key(SDLK_RETURN);
        if(!script.pages.empty() || script.story.hp!=roaming.turn.player.hp ||
           script.story.experience!=beforeFight.story.experience+initialTeam.experience ||
           script.story.credits!=beforeFight.story.credits+initialTeam.credits || room.area!=4)
            throw std::runtime_error("World rewards");
        std::cout<<"World victory "<<targets<<" "<<actors<<" "<<script.story.hp<<" "<<initialTeam.experience<<" "<<initialTeam.credits<<std::endl;
        if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
            throw std::runtime_error("World victory checkpoint");
        script.restoreStory(beforeFight.story);
        for(int team:{11,235}) {
            startBattle(formation(team),walker.terrain);
            roaming.tick(.2f);
            field_key(SDLK_RETURN); field_key(SDLK_RETURN);
            int count=team==11?3:5;
            int first=roaming.target;
            for(int i=0;i<count;++i) {
                if(roaming.target!=first+i) throw std::runtime_error("ENC target order");
                field_key(SDLK_RIGHT);
            }
            if(roaming.target!=first) throw std::runtime_error("ENC target wrap");
            view.render(r,room,player,pilot,0.f);
            combatFrame(team==11?"world-mixed.bmp":"world-five.bmp");
            roaming.setup.player.hp=1;
            field_key(SDLK_RETURN);
            for(int i=0;i<1500 && roaming.step==BattleMenu::Playback;++i) roaming.tick(1.f/60);
            if(roaming.turn.player.hp!=0 || roaming.won()) throw std::runtime_error("World defeat");
            field_key(SDLK_RETURN);
            if(roaming.step!=BattleMenu::Commands || roaming.setup.player.hp!=beforeFight.story.hp)
                throw std::runtime_error("World retry");
            field_key(SDLK_Z);
            if(!script.pages.empty() || checkpoint()!=beforeFight) throw std::runtime_error("World rollback");
        }
        camp.refresh();
        // Assign salvage through camp and exercise the actual two-command path.
        script.story.reserve=0;
        const auto stockParty=checkpoint();
        auto stockOrder=camp.order;
        auto keys=[&](std::initializer_list<SDL_Keycode> sequence) {
            for(auto key:sequence) field_key(key);
        };
        auto campFrame=[&](const char* name) {
            if(shots) view.capture=name;
            view.render(r,room,player,pilot,0.f);
        };
        keys({SDLK_M,SDLK_DOWN,SDLK_DOWN,SDLK_RETURN,SDLK_RIGHT,SDLK_RETURN,SDLK_DOWN,SDLK_LEFT,SDLK_RETURN});
        if(camp.mode!=Camp::Equip || script.story.owner!=std::array<uint16_t,2>{1,2})
            throw std::runtime_error("Party equipment assignment");
        campFrame("party-equip.bmp");
        keys({SDLK_TAB,SDLK_RETURN,SDLK_RIGHT,SDLK_RETURN});
        if(camp.mode!=Camp::EquipmentBoard || script.story.layout[0][4]!=2)
            throw std::runtime_error("Equipment board input");
        campFrame("party-grid.bmp");
        keys({SDLK_RETURN,SDLK_LEFT,SDLK_Z});
        if(script.story.layout[0][4]!=2 || camp.held!=-1)
            throw std::runtime_error("Equipment board rollback");
        keys({SDLK_TAB});
        keys({SDLK_Z,SDLK_DOWN,SDLK_RETURN,SDLK_DOWN});
        campFrame("fritz-status.bmp");
        keys({SDLK_Z,SDLK_DOWN,SDLK_RETURN,SDLK_RIGHT,SDLK_RETURN});
        if(!script.story.reserve) throw std::runtime_error("Reserve assignment");
        keys({SDLK_RETURN,SDLK_LEFT,SDLK_RETURN,SDLK_M});
        if(script.story.reserve || camp.mode!=Camp::Closed) throw std::runtime_error("Active assignment");
        view.render(r,room,player,pilot,0.f);
        startBattle(probe,walker.terrain);
        if(!initialTeam.paired() || initialTeam.count[0]!=3 || initialTeam.count[1]!=1 ||
           initialTeam.choice(0,0).item!=609 || initialTeam.choice(0,1).item!=478 ||
           initialTeam.choice(0,2).item!=573 || initialTeam.choice(1,0).item!=550)
            throw std::runtime_error("Loadout did not reach battle");
        {
            auto test=roaming;
            test.setup.player.hp=std::max(1,test.setup.playerMax-60);
            test.setup.partner.charge=0;
            test.setup.partner.tp=2;
            test.input(0x40); test.input(0x40); test.input(0x40);
            test.tick(.2f);
            test.input(0x4000); test.input(0x4000); test.input(0x40);
            if(test.step!=BattleMenu::Techniques || test.setup.techniques[1].at(0).id!=18)
                throw std::runtime_error("Fritz learned technique");
            test.input(0x40);
            if(test.step!=BattleMenu::Techniques) throw std::runtime_error("Repair accepted without EN");
            test.setup.partner.charge=1;
            test.input(0x40); test.input(0x1000); test.input(0x40);
            auto heal=std::find_if(test.turn.hits.begin(),test.turn.hits.end(),[](auto& h){return h.item==18;});
            if(test.step!=BattleMenu::Playback || heal==test.turn.hits.end() || heal->target!=0 ||
               heal->delta<=0 || heal->charge!=0 || test.turn.partner.tp || test.turn.used[0])
                throw std::runtime_error("Repair HP, TP and EN");
            std::cout<<"Fritz technique seed "<<test.turn.techniqueSeed<<" INT "<<test.setup.intelligence[1]<<std::endl;
            std::cout<<"Fritz Repair "<<heal->delta<<" HP, 2 TP, 1 EN"<<std::endl;
        }
        unsigned acted=0;
        for(int round=0;round<12 && !roaming.won();++round) {
            roaming.tick(.2f);
            if(!round) {
                keys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN,SDLK_Z});
                if(roaming.actor || roaming.queued.actor!=255) throw std::runtime_error("Order cancellation");
                roaming.tick(.2f);
            }
            if(roaming.setup.player.hp) keys({SDLK_RETURN,SDLK_DOWN,SDLK_RETURN,SDLK_RETURN});
            if(roaming.setup.partner.hp) {
                roaming.tick(.2f);
                keys({SDLK_RETURN,SDLK_UP});
                if(!round) combatFrame("fritz-command.bmp");
                keys({SDLK_RETURN,SDLK_RIGHT,SDLK_RETURN});
            }
            if(roaming.step!=BattleMenu::Playback) throw std::runtime_error("Party turn did not start");
            for(auto& h:roaming.turn.hits) {
                if(!h.counter && ((h.actor==0 && h.item==478) || (h.actor==1 && h.item==550))) acted|=1u<<h.actor;
                std::cout<<"Party action "<<int(h.actor)<<" "<<int(h.target)<<" "<<h.item<<" "<<h.delta<<std::endl;
            }
            bool captured=false;
            for(int i=0;i<1500 && roaming.step==BattleMenu::Playback;++i) {
                if(!round && !captured && roaming.turn.hits[roaming.action].actor==1 && roaming.actionTime>=.8f)
                    { captured=true; combatFrame("fritz-action.bmp"); }
                else roaming.tick(1.f/60);
            }
            if(roaming.step!=BattleMenu::Pending || roaming.defeated()) throw std::runtime_error("Party playback");
            if(!roaming.won()) field_key(SDLK_RETURN);
        }
        if(!roaming.won() || acted!=3) throw std::runtime_error("Party attacks");
        combatFrame("party-result.bmp");
        field_key(SDLK_RETURN);
        if(script.story.fritzHp!=roaming.turn.partner.hp || script.story.fritzExp!=initialTeam.experience ||
           !slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Party save");
        std::cout<<"Party victory "<<script.story.hp<<" "<<script.story.fritzHp<<" "<<script.story.fritzExp<<std::endl;
        // Only Fritz is standing. Revive the leader, then use one shared kit.
        script.story.hp=0;
        if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint())
            throw std::runtime_error("Disabled leader save");
        view.render(r,room,player,pilot,0.f);
        startBattle(probe,walker.terrain);
        auto finishRound=[&]() {
            if(roaming.step!=BattleMenu::Playback) throw std::runtime_error("Missing kit turn");
            for(int i=0;i<1500 && roaming.step==BattleMenu::Playback;++i) roaming.tick(1.f/60);
            if(roaming.step!=BattleMenu::Pending || roaming.defeated()) throw std::runtime_error("Lost kit turn");
            field_key(SDLK_RETURN);
        };
        roaming.tick(.2f);
        keys({SDLK_UP,SDLK_RETURN,SDLK_DOWN,SDLK_RETURN});
        if(roaming.actor!=1 || roaming.step!=BattleMenu::Recipient || roaming.recipient!=0)
            throw std::runtime_error("Fritz revival targeting");
        combatFrame("party-revive.bmp");
        field_key(SDLK_RETURN);
        if(!roaming.turn.player.hp || roaming.turn.player.flags || roaming.turn.used[1]!=1)
            throw std::runtime_error("Battle regeneration");
        finishRound();
        roaming.tick(.2f);
        keys({SDLK_UP,SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
        if(roaming.queued.kind!=4 || roaming.available(0)!=initialTeam.stock[0]-1)
            throw std::runtime_error("Reserved battle item");
        field_key(SDLK_Z);
        if(roaming.available(0)!=initialTeam.stock[0]) throw std::runtime_error("Canceled battle item");
        roaming.tick(.2f);
        keys({SDLK_UP,SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
        roaming.tick(.2f);
        keys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
        if(roaming.turn.used[0]!=1 || roaming.turn.player.hp<=50) throw std::runtime_error("Battle repair");
        finishRound();
        for(int round=0;round<10 && !script.pages.empty();++round) {
            for(int actor=0;actor<2 && roaming.step==BattleMenu::Commands;++actor) {
                roaming.tick(.2f);
                keys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
            }
            finishRound();
        }
        if(!script.pages.empty() || !script.story.hp || view.inventory.items[852]+1!=initialTeam.stock[0] ||
           view.inventory.items[858]+1!=initialTeam.stock[1]) throw std::runtime_error("Battle kit settlement");
        std::cout<<"Party kits: revive, cancel, repair, settlement OK"<<std::endl;
        view.inventory=stockParty.inventory;
        camp.refresh();
        script.story.fritzHp=0;
        camp.cmd=0;
        keys({SDLK_M,SDLK_RETURN});
        auto selectKit=[&](unsigned id) {
            auto found=std::find(camp.order.begin(),camp.order.end(),id);
            if(found==camp.order.end()) throw std::runtime_error("No test kit");
            camp.cursor=int(found-camp.order.begin());
        };
        selectKit(858);
        auto disabled=checkpoint();
        keys({SDLK_RETURN,SDLK_Z});
        if(checkpoint()!=disabled) throw std::runtime_error("Canceled regeneration");
        keys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN});
        if(script.story.fritzHp!=50 || view.inventory.items[858]+1!=disabled.inventory.items[858])
            throw std::runtime_error("Regeneration Kit");
        selectKit(852);
        field_key(SDLK_RETURN);
        if(!camp.who) field_key(SDLK_DOWN);
        campFrame("fritz-repair.bmp");
        keys({SDLK_RETURN,SDLK_M});
        if(script.story.fritzHp!=camp.maxFor(1) || view.inventory.items[852]+1!=disabled.inventory.items[852])
            throw std::runtime_error("Fritz field repair");
        script.restoreStory(stockParty.story);
        view.inventory=stockParty.inventory;
        camp.order=stockOrder;
        camp.refresh(); camp.cmd=camp.cursor=camp.who=0;
        view.effectTicks=beforeTicks;
        auto landing=player;
        player.pos={598,1.3f,720};
        if(!player.step(0,0)) throw std::runtime_error("World seam has no floor");
        walk(602,720);
        if(room.worldCell!=15) throw std::runtime_error("Missing east grid change");
        walk(598,720);
        if(room.worldCell!=14) throw std::runtime_error("Missing return grid change");
        player=std::move(landing);
        walk(290,1148,3523);
        if(!events() || room.area!=1) throw std::runtime_error("G System return failed");
        walk(-36,62); walk(62,-96); walk(80,-120); walk(182,-179,0xe97);
        cross(2);
        walk(363,-106); walk(449,-67); walk(466,-52); walk(538,-37);
        walk(581,-61); walk(610,-88); walk(615,-117,0xc67);
        cross(3);
        walk(0,-125); walk(0,-137,0xc67);
        cross(2);
        if(!view.inventory.opened(2415) || !view.inventory.opened(2416) || !view.inventory.opened(2417))
            throw std::runtime_error("Lost chest flags on room change");
        player.adjust(.5f, -.24f, 6.f);
        auto campShot=[&](const char* file) {
            if(shots) view.capture=file;
            view.render(r,room,player,pilot,frame);
        };
        auto entryState=checkpoint();
        FieldInventory old;
        old.collect(2416,852,3);
        uint8_t level=0;
        Camp migrated(r,font,script.gameData(),old,level,pilot,false);
        if(old.items[852]!=8 || old.items[877]!=3) throw std::runtime_error("Legacy inventory migration");
        field_key(SDLK_M);
        campShot("party.bmp");
        field_key(SDLK_RETURN);
        campShot("inventory.bmp");
        field_key(SDLK_RETURN);
        if(camp.mode==Camp::Target) field_key(SDLK_Z);
        if(camp.mode!=Camp::Items || checkpoint()!=entryState) throw std::runtime_error("Repair cancellation");
        field_key(SDLK_TAB);
        campShot("sort.bmp");
        field_key(SDLK_UP); field_key(SDLK_RETURN);
        if(camp.order.front()!=852 || camp.mode!=Camp::Items) throw std::runtime_error("Sort by amount");
        for(size_t n=0;n<camp.order.size() && camp.order.at(camp.cursor)!=888;++n) {
            field_key(SDLK_RIGHT);
            if(camp.order.at(camp.cursor)!=888) field_key(SDLK_DOWN);
        }
        if(camp.order.at(camp.cursor)!=888) throw std::runtime_error("Kit unavailable");
        field_key(SDLK_RETURN);
        campShot("kit.bmp");
        field_key(SDLK_Z);
        if(checkpoint()!=entryState || camp.mode!=Camp::Items) throw std::runtime_error("Kit cancellation");
        field_key(SDLK_RETURN); field_key(SDLK_RETURN);
        auto upgraded=firstBattle(script.gameData(),load_asset(archive,mods,4).bytes,encounterRoster,script.durability);
        if(upgraded.player.hp!=camp.hp()) throw std::runtime_error("Battle HP differs from camp");
        if(script.durability!=1 || view.inventory.items[888] || camp.mode!=Camp::Receipt ||
           (camp.unit.parts[0]==0 && camp.hp()!=137)) throw std::runtime_error("HP upgrade");
        field_key(SDLK_RETURN); field_key(SDLK_Z);
        for(int i=0;i<3;++i) field_key(SDLK_DOWN);
        field_key(SDLK_RETURN);
        campShot("pilot-status.bmp");
        field_key(SDLK_RIGHT);
        campShot("ms-status.bmp");
        field_key(SDLK_ESCAPE); field_key(SDLK_ESCAPE);
        if(camp.mode!=Camp::Closed) throw std::runtime_error("Camp exit");
        std::cout<<"Camp HP "<<camp.hp()<<" Repair "<<int(view.inventory.items[852])
                 <<" Med "<<int(view.inventory.items[877])<<" Durability "<<int(script.durability)<<"\n";
        if (shots) view.capture = "orbit.bmp";
        auto saved = checkpoint();
        auto outside = saved;
        outside.x += 1000;
        if (player.restore(outside) || !slot.write(outside))
            throw std::runtime_error("Checkpoint floor test failed");
        if (field_key(SDLK_F5) || !notice || until <= SDL_GetTicks())
            throw std::runtime_error("F5 did not display checkpoint status");
        std::string status;
        if (slot.read(status) != saved) throw std::runtime_error("Checkpoint state changed");
        view.render(r, room, player, pilot, frame, notice);
        return FieldExit::Title;
    }
    if(tool.mode==dev::Battle || tool.mode==dev::Camera) {
        WorldEncounters roll;
        roll.team=tool.mode==dev::Camera?0:tool.id;
        roll.members=dev::team(room.encounters,roll.team);
        startBattle(roll,tool.option,true);
        if(tool.mode==dev::Camera) {
            auto module=load_asset(archive,{},9).bytes;
            if(tool.probe) {
                auto retail=load_asset(archive,{},4).bytes;
                auto shots=dev::choices(dev::Camera,archive);
                for(auto& entry:shots) {
                    auto a=module.begin()+0xf6648+44*entry.id;
                    if(!std::equal(a,a+44,retail.begin()+0x88038+44*entry.id))
                        throw std::runtime_error("STEST / SENTO camera mismatch");
                    test_camera(archive,module,entry.id);
                }
                std::cout<<"Verified "<<shots.size()<<" STEST paths"<<std::endl;
            }
            view.preview=test_camera(archive,module,tool.id);
            view.relativeShot=dev::half(module,0xf6648+44*tool.id+2)!=0;
            auto last=SDL_GetTicksNS();
            bool paused=false;
            for(;;) {
                SDL_Event e;
                while(SDL_PollEvent(&e)) {
                    if(e.type==SDL_EVENT_QUIT) return FieldExit::Quit;
                    if(e.type!=SDL_EVENT_KEY_DOWN) continue;
                    auto k=e.key.scancode;
                    if(k==SDL_SCANCODE_ESCAPE || k==SDL_SCANCODE_F12) return FieldExit::Quit;
                    if(k==SDL_SCANCODE_SPACE && !e.key.repeat) paused=!paused;
                    if(k==SDL_SCANCODE_R) { view.previewFrame=0; paused=false; }
                    if(k==SDL_SCANCODE_LEFT || k==SDL_SCANCODE_RIGHT) {
                        paused=true;
                        view.previewFrame=std::clamp(std::floor(view.previewFrame)+(k==SDL_SCANCODE_LEFT?-1.f:1.f),0.f,view.preview->frames);
                    }
                }
                auto now=SDL_GetTicksNS();
                float dt=paused?0.f:std::min(.1f,float(now-last)*1e-9f);
                last=now;
                view.previewFrame=tool.probe?view.preview->frames*.5f:paused?view.previewFrame:
                    std::fmod(view.previewFrame+dt*30,view.preview->frames);
                view.render(r,room,player,pilot,dt,nullptr,&script.pages.front());
                if(tool.probe) return FieldExit::Quit;
            }
        }
        sound::music(1);
    }
    if(tool.mode) {
        view.render(r,room,player,pilot,frame,nullptr,script.pages.empty()?nullptr:&script.pages.front());
        if(tool.probe) {
            if(tool.mode==dev::Map && SDL_getenv("MSSAGA_CONFIG_TEST")) {
                field_key(SDLK_M); field_key(SDLK_UP); field_key(SDLK_RETURN);
                if(camp.mode!=Camp::Config || camp.cmd!=5 || !gamecfg::path.empty())
                    throw std::runtime_error("Config entry");
                view.capture="config.bmp";
                view.render(r,room,player,pilot,frame);
                field_key(SDLK_RIGHT); field_key(SDLK_DOWN);
                if(gamecfg::values[0]!=1) throw std::runtime_error("Config unconfirmed edit");
                field_key(SDLK_LEFT); field_key(SDLK_RETURN);
                if(gamecfg::values[1]!=3 || gamecfg::values[3]!=0) throw std::runtime_error("Shortcut swap");
                for(int i=0;i<4;++i) field_key(SDLK_DOWN);
                field_key(SDLK_LEFT); field_key(SDLK_RETURN);
                field_key(SDLK_DOWN); field_key(SDLK_RIGHT); field_key(SDLK_RETURN);
                field_key(SDLK_Z);
                if(camp.mode!=Camp::Commands || gamecfg::values[5] || !gamecfg::mono)
                    throw std::runtime_error("Config commit");
                field_key(SDLK_RETURN); field_key(SDLK_UP); field_key(SDLK_UP);
                field_key(SDLK_RETURN); field_key(SDLK_DOWN); field_key(SDLK_RETURN);
                if(camp.mode!=Camp::Commands || gamecfg::values!=gamecfg::defaults || gamecfg::mono)
                    throw std::runtime_error("Config reset");
                field_key(SDLK_M);
                std::cout<<"Config menu passed"<<std::endl;
                return FieldExit::Quit;
            }
            if(tool.mode==dev::Battle && SDL_getenv("MSSAGA_CONFIG_TEST")) {
                if(roaming.canSwitch) {
                    field_key(SDLK_E);
                    if(!switching) throw std::runtime_error("Switch shortcut");
                    field_key(SDLK_Z);
                    if(switching) throw std::runtime_error("Switch cancellation");
                    field_key(SDLK_E); field_key(SDLK_DOWN); field_key(SDLK_RETURN);
                    if(switching || roaming.setup.paired()) throw std::runtime_error("Switch to reserve");
                    field_key(SDLK_E); field_key(SDLK_UP); field_key(SDLK_RETURN);
                    if(switching || !roaming.setup.paired()) throw std::runtime_error("Switch to active");
                }
                for(int i=1;i<=2;++i) {
                    restartBattle();
                    gamecfg::values[i]=1;
                    for(int actor=0;actor<=tool.party;++actor) field_key(SDLK_TAB);
                    if(roaming.step!=BattleMenu::Playback || roaming.turn.hits.empty() ||
                       (roaming.turn.hits.front().code!=i+3 && i==1))
                        throw std::runtime_error("Battle shortcut");
                    for(int n=0;n<1000 && roaming.step==BattleMenu::Playback;++n) roaming.tick(.1f);
                    std::cout<<"Command "<<i<<" defeat "<<roaming.defeated()<<" victory "<<roaming.won()<<std::endl;
                    if(roaming.defeated() || roaming.won()) {
                        if(roaming.step!=BattleMenu::Pending || !roaming.input(0x40))
                            throw std::runtime_error("Terminal command");
                    } else {
                        roaming.input(0x40);
                        if(roaming.step!=BattleMenu::Commands || roaming.wheel.unk4!=i+3)
                            throw std::runtime_error("Cursor memory");
                        gamecfg::values[4]=0;
                        roaming.resetWheel();
                        if(roaming.wheel.unk4) throw std::runtime_error("Cursor reset");
                    }
                    gamecfg::values=gamecfg::defaults;
                }
                std::cout<<"Battle shortcuts passed"<<std::endl;
                return FieldExit::Quit;
            }
            if(tool.mode==dev::Battle) {
                for(int actor=0;actor<=tool.party;++actor) {
                    roaming.tick(.2f);
                    for(int i=0;i<3;++i) roaming.input(0x40);
                }
                if(roaming.step!=BattleMenu::Playback) throw std::runtime_error("Developer battle attack failed");
                roaming.tick(.4f);
            } else view.collision=true;
            view.fly=true;
            if(SDL_getenv("MSSAGA_DEV_CAPTURE")) {
                view.fly=false;
                view.collision=false;
                if(auto camera=SDL_getenv("MSSAGA_DEV_VIEW")) {
                    auto& c=view.inspection;
                    view.fly=std::sscanf(camera,"%f,%f,%f,%f,%f,%f",&c.eye.x,&c.eye.y,&c.eye.z,&c.angle,&c.pitch,&c.focal)==6;
                }
                view.capture="developer-frame.bmp";
                std::cout<<"Fog "<<room.fog.start<<".."<<room.fog.end<<" triangles "<<room.triangles.size()<<std::endl;
            }
            view.render(r,room,player,pilot,frame,nullptr,script.pages.empty()?nullptr:&script.pages.front());
            std::cout<<"Test rendered area "<<room.area<<" stage "<<script.story.stage<<" actors "<<room.objects.size()<<std::endl;
            return FieldExit::Quit;
        }
    }
    auto prev = SDL_GetTicksNS();
    struct MouseLook {
        SDL_Window* window;
        bool held = false;
        void set(bool on) {
            if (on != held) held = SDL_SetWindowRelativeMouseMode(window, on) && on;
        }
        ~MouseLook() { set(false); }
    } mouse{SDL_GetRenderWindow(r)};
    for (;;) {
        SDL_Event event;
        while (prefs::poll(&event)) {
            if (event.type == SDL_EVENT_QUIT)
                return FieldExit::Quit;
            if(tool.mode && event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                auto sc=event.key.scancode;
                if(sc==SDL_SCANCODE_F12) return FieldExit::Quit;
                if(sc==SDL_SCANCODE_F6 && tool.field()) { view.collision=!view.collision; continue; }
                if(sc==SDL_SCANCODE_F7) { view.fly=!view.fly; mouse.set(false); continue; }
                if(view.fly) continue;
            }
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_RIGHT))
                mouse.set(false);
            if (saveMenu.step==SaveMenu::Closed && !prompt && camp.mode==Camp::Closed && script.pages.empty()) {
                if (event.type == SDL_EVENT_MOUSE_WHEEL ||
                    (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT))
                    view.rig.fixed = false;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT)
                    mouse.set(true);
                if (event.type == SDL_EVENT_MOUSE_MOTION && mouse.held)
                    player.adjust(event.motion.xrel * .004f, -event.motion.yrel * .004f, 0);
                if (event.type == SDL_EVENT_MOUSE_WHEEL)
                    player.adjust(0, 0, event.wheel.y * (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? 2.f : -2.f));
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && field_key(event.key.key))
                return FieldExit::Title;
        }
        if(quit) return FieldExit::Quit;
        auto now = SDL_GetTicksNS();
        float dt = std::min(.1f, float(now - prev) * 1e-9f);
        prev = now;
        if(saveMenu.step!=SaveMenu::Closed) {
            mouse.set(false);
            saveMenu.draw(r,font);
            SDL_RenderPresent(r);
            SDL_Delay(8);
            continue;
        }
        if(view.fly) {
            auto k=SDL_GetKeyboardState(nullptr);
            auto& cam=view.inspection;
            cam.angle+=(k[SDL_SCANCODE_RIGHT]-k[SDL_SCANCODE_LEFT])*dt*1.6f;
            cam.pitch=std::clamp(cam.pitch+(k[SDL_SCANCODE_UP]-k[SDL_SCANCODE_DOWN])*dt*1.6f,-1.54f,1.54f);
            float speed=dt*(isTown(room.area)?3.f:22.f)*(k[SDL_SCANCODE_LSHIFT]?4.f:1.f);
            float f=(k[SDL_SCANCODE_W]-k[SDL_SCANCODE_S])*speed,d=(k[SDL_SCANCODE_D]-k[SDL_SCANCODE_A])*speed;
            cam.eye.x+=f*std::sin(cam.angle)+d*std::cos(cam.angle);
            cam.eye.z+=d*std::sin(cam.angle)-f*std::cos(cam.angle);
            cam.eye.y+=speed*(k[SDL_SCANCODE_E]-k[SDL_SCANCODE_Q]);
            view.render(r,room,player,pilot,0,nullptr,script.pages.empty()?nullptr:&script.pages.front());
            continue;
        }
        if (!script.pages.empty()) {
            view.render(r, room, player, pilot, dt, nullptr, &script.pages.front());
            // SENTO func_0051D7E0 states 0x13/0x14. Respect script music overrides.
            if(script.pages.front().menu==&roaming && !resultSong && roaming.step==BattleMenu::Pending &&
               (roaming.won() || roaming.defeated()) && sound::currentMusic()==battleSong) {
                resultSong=roaming.defeated()?39:battleSong==29?37:38;
                sound::music(resultSong);
            }
            continue;
        }
        if(camp.mode!=Camp::Closed) {
            mouse.set(false);
            view.render(r,room,player,pilot,dt);
            continue;
        }
        if(prompt) {
            view.render(r,room,player,pilot,dt,nullptr,&*prompt);
            continue;
        }
        auto k = prefs::held(SDL_GetKeyboardState(nullptr));
        uint16_t buttons = 0;
        if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])
            buttons |= 0x1000;
        if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])
            buttons |= 0x4000;
        if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT])
            buttons |= 0x8000;
        if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT])
            buttons |= 0x2000;
        if (k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT])
            buttons |= 0x80;
        if (k[SDL_SCANCODE_E] || k[SDL_SCANCODE_Q] || k[SDL_SCANCODE_I] || k[SDL_SCANCODE_K] ||
            k[SDL_SCANCODE_MINUS] || k[SDL_SCANCODE_EQUALS]) view.rig.fixed = false;
        if (view.rig.fixed) player.yaw = FieldCamera::heading(room, player.pos) + 3.14159265f;
        player.adjust((int(k[SDL_SCANCODE_E]) - int(k[SDL_SCANCODE_Q])) * dt * 1.9f,
                      (int(k[SDL_SCANCODE_I]) - int(k[SDL_SCANCODE_K])) * dt * 1.1f,
                      (int(k[SDL_SCANCODE_MINUS]) - int(k[SDL_SCANCODE_EQUALS])) * dt * 18.f);
        int lastMotion=player.motion;
        float last=player.animation_time;
        if(moveField(buttons,dt)) {
            if(quit) return FieldExit::Quit;
            prev=SDL_GetTicksNS();
            continue;
        }
        if(flight!=Flight::Ground) {
            view.render(r,room,player,pilot,dt);
            continue;
        }
        auto cue=gaitSound(isTown(player.area),player.motion,camp.unit.parts[5],
                           lastMotion==player.motion?last:0.f,player.animation_time,room.clips.at(player.motion).duration);
        sound::hover(cue==0x10d);
        if(cue && cue!=0x10d) sound::play(cue);
        if (prisonUpdate(dt) || events()) prev = SDL_GetTicksNS();
        else if(room.area==4 && script.pages.empty() && encounters.advance(room,player,player.distanceMoved)) {
            startBattle(encounters,player.terrain);
            prev=SDL_GetTicksNS();
            continue;
        }
        if (quit) return FieldExit::Quit;
        view.render(r, room, player, pilot, dt, SDL_GetTicks() < until ? notice : nullptr);
    }
}
