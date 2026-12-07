#include "sound.h"
#include <fstream>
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

struct Player {
    Controls controls;
    unsigned terrain{};
    float risk{},distanceMoved{};
    Point pos;
    float pitch = -.34f, distance = 25.5f;
    float yaw, facing = 3.14159265f, animation_time = 0;
    int motion = 0;
    std::vector<FmapHitFace> faces;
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
            for (int i = 0; i < 3; ++i)
                copy.vtx[i] = {face.vertices[i][0], face.vertices[i][1]};
            std::copy(face.plane.begin(), face.plane.end(), copy.plane);
            return copy;
    }
    unsigned trigger(const Room& room) {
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
        for (const auto& face : room.floor) faces.push_back(convert(face));
        if(step(0,0)) return;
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
            if(next<obj.reach*obj.reach && next<x*x+z*z) return false;
        }
        float best = -1e6f;
        for (auto& face : faces) {
            if (!controls.func_00521B88(point, &face))
                continue;
            float y = controls.func_00521B50(point, &face);
            if (std::abs(y - pos.y) <= 2.f && y>best) {
                best=y; terrain=face.terrain;
            }
        }
        if (best == -1e6f)
            return false;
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
        int steps = std::max(1, int(std::ceil(std::hypot(dx, dz) / 0.3f)));
        dx /= steps;
        dz /= steps;
        for (int i = 0; i < steps; ++i) {
            if (!step(dx, dz)) {
                step(dx, 0);
                step(0, dz);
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
        if(page && isTown(room.area) && page->camera.mode==1) {
            for(auto& m:room.markers) if(m.id==unsigned(page->camera.marker)) {
                Point target=player.pos;
                if(room.area==17505) target={0,1.f,-2.2f};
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
                        room.area==17505?330.f:room.area==17515?320.f:room.area==17939?440.f:room.area==17941?365.f:700.f,.1f};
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
#include "camp.inl"
#include "town.inl"

// The US sento image supplies
// the gradient, sprite positions, texture IDs and digit UVs.
struct Vanguard {
    using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
    SDL_Renderer* r;
    Bytes overlay;
    std::array<SDL_Texture*,80> slots{};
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
        upload(0, read_picture(load_asset(archive,mods,0x1ea).bytes,true));
        upload(1,read_picture(load_asset(archive,mods,492).bytes,true));
        auto win = load_asset(archive,mods,0x2a2);
        for (unsigned i : {1u,2u,3u,4u,5u,6u}) upload(half(0x5c7ff8-0x516a80+i*4),read_merged_picture(win.bytes,i));
        auto effects=load_asset(archive,mods,0x3d6);
        for(unsigned i=2;i<=5;++i) upload(50+i,read_merged_picture(effects.bytes,i));
    }
#include "battle_hud.inl"
    void draw(SDL_Texture* font, const std::string& pilot, Combatant player,bool partner=false) {
        if(!partner) rear();
        auto rect = [partner](float x,float y,float w,float h) {
            return SDL_FRect{inset+(5+x+(partner?169:0))*1.25f,(336+y)*(480.f/448),w*1.25f,h*(480.f/448)};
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
            auto* t = slots.at(partner && half(tex)==0?1:half(tex));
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
CameraPose battleCamera(const BattleStage& stage,const TurnHit& hit,float seconds) {
    using namespace DirectX;
    bool receive=!hit.melee() && seconds>=.98f;
    bool ally=!hit.melee() && (receive ? hit.target==0 : hit.actor==0);
    auto& shot=stage.shots[hit.enemyRush()?3:hit.melee()?0:ally?2:1];
    float progress=hit.counter || receive?1.f:std::min(1.f,seconds*30/shot.frames);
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
struct Viewport {
    FieldCamera rig;
    double effectTicks=0;
    FieldInventory inventory;
    std::unique_ptr<Camp> camp;
    unsigned opening{};
    float lidTime{};
    std::unique_ptr<Room> arena;
    std::unique_ptr<Cinema> soldier, pilotSeat;
    std::unique_ptr<Cinema> tristan,fritz,radio;
    int radioActor{};
    float radioFrame{};
    std::unique_ptr<Cinema> staged;
    std::vector<HudTexture> titleLayers;
    std::unique_ptr<Cinema> monitor;
    int monitorMotion{},monitorPreset{};
    float monitorTime{};
    int tristanPreset=-1,fritzPreset=-1;
    std::unique_ptr<Viewport> splitView;
    Uint64 seatStart{};
    int lastMessage{};
    float battleTime{};
    bool traceShot=false;
    std::unique_ptr<FieldHud> fieldHud;
    std::unique_ptr<Vanguard> hud;
    std::filesystem::path archive, mods;
    const char* capture = nullptr;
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

    void triangle(Screen a, Screen b, Screen c, const Atlas& tex, float farClip, MaterialPass pass) {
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
        if(camp && camp->mode!=Camp::Closed && !page && !film) {
            camp->draw(fieldRoom.area);
            present(r);
            return;
        }
        bool combat = page && page->inBattle;
        bool storySeat=page && (page->messageId==31 || (page->messageId>=47 && page->messageId<=54));
        bool call=page && !film && ((moonArk(fieldRoom.area) && page->messageId>=155 && page->messageId<=170) || (fieldRoom.area==4 && ((page->messageId>=58 && page->messageId<=67) || (page->messageId>=92 && page->messageId<=103) || (page->messageId>=118 && page->messageId<=122) || (page->messageId>=125 && page->messageId<=139))));
        if(call) {
            int id=page->messageId;
            int actor=id>=163?(id%2?1:39):id==161?3:id>=155?(id==155 || id==157?3:1):id>=125?(id==126 || id==130 || id==132?3:id==129 || id==135 || id==137 || id==139?47:1):
                      id>=100?(id==100 || id==102 || id==119 || id==121?3:1):id>=92?(id==93 || id==94 || id==96 || id==99?3:1):
                      id==58?1:(id&1) && id!=67?3:12;
            if(!radio || radioActor!=actor) {
                radioActor=actor;
                radio=std::make_unique<Cinema>(archive,mods,actor==1?9:actor==3?11:actor==47?21:actor==39?8:16,
                    actor==1?18:actor==3?9:actor==39?22:0,actor==1?5852:actor==3?6024:actor==47?9550:actor==39?8948:6803);
                radioFrame=0;
            }
            radio->sample(radioFrame);
            radioFrame=std::fmod(radioFrame+dt*30.f,float(radio->frames));
            film=radio.get();
        } else radio.reset();
        bool cockpit=call || storySeat || (page && !combat && page->messageId>=24 && page->messageId<=26);
        bool split=cockpit && (page->messageId==26 || (page->messageId>=50 && page->messageId<=53));
        bool insetView=page && !film && !combat && page->stage.monitor>=0;
        if(insetView) {
            bool useFritz=!page->stage.marker;
            int motion=useFritz?page->stage.motion:page->stage.pilotMotion;
            int preset=page->seats.at(page->stage.monitor);
            if(!monitor || monitorPreset!=preset || monitorMotion!=motion) {
                monitor=std::make_unique<Cinema>(archive,mods,useFritz?11:9,preset,motion);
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
        if (combat && !arena) arena = std::make_unique<Room>(load_first_arena(archive,mods,wild?&menu->setup:nullptr));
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
        bool partnerFocus=paired && (hit?(hit->target==1 || (!hit->healing() && hit->actor==1)):menu->actor==1);
        Point gm=partnerFocus?room.stage.partner:room.stage.ally, foe=wild?room.stage.positions.at(menu->focus()):room.stage.enemy;
        if (closeRange) {
            // Move to the 15-unit contact distance and stay there for the counter.
            float dx=foe.x-gm.x,dz=foe.z-gm.z;
            // Turn slot 3 is four ticks into the sixteen-tick approach.
            float approach=hit->counter?std::clamp((hit->duration()-phase)/.6f,0.f,1.f):
                std::clamp((phase*30.f-(hit->enemyRush()?5.f:10.f))/16.f,0.f,1.f);
            if(hit->hp && !hit->counter && (menu->action+1>=menu->turn.hits.size() ||
               !menu->turn.hits[menu->action+1].counter))
                approach=std::min(approach,std::clamp((hit->duration()-phase)/.4f,0.f,1.f));
            float f=approach*(1.f-15.f/std::hypot(dx,dz));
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
                    if(!menu->shownHp(n)) anchor=XMMatrixTranslation(0,-1000,0);
                    activeClip=&baseClip; time=battleTime;
                    if(hit && n==menu->focus() && hit->delta<0 && hit->actor<6 && phase>=hit->contact()) {
                        float t=phase-hit->contact();
                        if(t<.35f) anchor=XMMatrixRotationX(-.14f*std::sin(t*9))*anchor;
                    }
                }
            } else if (combat && (i==0 || i==room.stage.secondRig || (paired && i==room.stage.partnerRig))) {
                bool enemy=i==room.stage.secondRig;
                bool partner=paired && i==room.stage.partnerRig;
                bool active=enemy || partner==partnerFocus;
                auto pos=enemy?foe:active?gm:partner?room.stage.partner:room.stage.ally;
                float facing=wild?std::atan2(foe.x-pos.x,foe.z-pos.z):enemy?0.f:XM_PI;
                activeClip=&baseClip;
                time=battleTime;
                if (hit && active) {
                    bool attacking=enemy==(hit->actor>=6);
                    if(closeRange) facing=std::atan2(foe.x-gm.x,foe.z-gm.z)+(enemy?XM_PI:0.f)-(enemy==hit->enemyRush()?1.f/30:0.f);
                    if (attacking && closeRange) {
                        if(phase<1.6f || hit->hp) {
                            activeClip=&room.turnClips[hit->item==550?(hit->counter?1:5):0];
                            time=std::min(hit->counter?phase:phase*40/41,activeClip->duration);
                        }
                    } else if (attacking && (hit->actor==8 || hit->item==478) && phase<1.45f) {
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
                if(paired && !menu->allyShown(partner).hp && !(hit && active && !hit->hp && hit->target<6))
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
                    float end=activeClip==&room.turnClips[2]?hit->contact()+activeClip->duration:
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
        }
        if(town) staged->townPilot(player.pos,player.facing,player.motion,player.animation_time,dt,pose);
        else if(staged) {
            staged->expression(archive,mods,page->stage.face[1],dt);
            staged->stageActor(archive,mods,page->stage.motion,dt,pose);
        }
        auto poseCamera = film ? CameraPose{{},0,0,256.f/std::tan(room.fov*XM_PI/360.f),film->nearClip} : combat ? CameraPose{room.eye,room.stage.heading,room.stage.pitch,
            256.f/std::tan(room.fov*XM_PI/360.f),room.stage.nearClip} : rig.pose(room, player, page, dt);
        if(wild) poseCamera={{-20,19,54},.29f,-.26f,420.f,1.f};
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
            std::fill(pixels.begin(), pixels.end(), 0xff151010u);
            std::fill(depth.begin(), depth.end(), 0.f);
            float c = std::cos(poseCamera.angle), s = std::sin(poseCamera.angle),
                  cp = std::cos(poseCamera.pitch), sp = std::sin(poseCamera.pitch);
            auto camera = [&](const Vertex& v) {
                if (film) {
                    auto vec=XMVector3TransformCoord(XMVectorSet(v.p.x,v.p.y,v.p.z,1),pose.at(v.joint-1));
                    return CamVertex{XMVectorGetX(vec),XMVectorGetY(vec),-XMVectorGetZ(vec),v.u,v.v,float(v.r),float(v.g),float(v.b),float(v.alpha)};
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
                             project(poly[i], poseCamera.focal), room.textures[t.texture],poseCamera.farClip,pass);
            };
            for (const auto& t : room.triangles) {
                if(!staged || !t.a.joint) { draw_triangle(t); continue; }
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
        check(SDL_SetRenderDrawColor(r, 0, 0, 0, 255));
        check(SDL_RenderClear(r));
        SDL_FRect dst{0, 0, fieldWidth, 480};
        if (split) {
            // CPT layout 2 uses a slanted divider from x=288 to 224 in a 512-wide raster.
            float top=fieldWidth/2+40, bottom=fieldWidth/2-40;
            auto panel=[&](SDL_Texture* texture,float x0,float x1,float x2,float x3,float cx) {
                auto vertex=[&](float x,float y) {
                    return SDL_Vertex{{x,y},{1,1,1,1},{.5f+(x-cx)/fieldWidth,y/480}};
                };
                SDL_Vertex vertices[]={vertex(x0,0),vertex(x1,0),vertex(x2,480),vertex(x3,480)};
                int indices[]={0,1,2,0,2,3};
                check(SDL_RenderGeometry(r,texture,vertices,4,indices,6));
            };
            panel(frame.get(),0,top-1,bottom-1,0,top/2);
            panel(splitView->frame.get(),top+1,fieldWidth,fieldWidth,bottom+1,(bottom+fieldWidth)/2);
        } else check(SDL_RenderTexture(r, frame.get(), nullptr, &dst));
        if(insetView) {
            // CPT_OpenMonitor uses a 171 x 145 subraster with a two-pixel frame.
            constexpr int x[]={8,168,329},y[]={16,149,283};
            int k=page->stage.position;
            if(k<0 || k>=9) throw std::runtime_error("Invalid cockpit monitor position");
            SDL_FRect border{inset+x[k%3]*1.25f,y[k/3]*1.25f,175*1.25f,149*1.25f};
            check(SDL_SetRenderDrawColor(r,0,64,56,255));
            check(SDL_RenderFillRect(r,&border));
            SDL_FRect dest{border.x+2.5f,border.y+2.5f,171*1.25f,145*1.25f};
            float w=height*171.f/145.f;
            SDL_FRect src{(width-w)*.5f,0,w,float(height)};
            check(SDL_RenderTexture(r,splitView->frame.get(),&src,&dest));
        }
        check(SDL_SetRenderDrawColor(r, 12, 20, 30, 218));
        check(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND));
        if(film && !cockpit) {
            // ESEF_ScreenEffectStart: the active letterbox leaves 344 of 448 lines.
            SDL_FRect picture{0,56,fieldWidth,368};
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
                        quad[k].position={k%2?fieldWidth:0.f,k>=2?424.f:56.f};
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
        if (combat) {
            auto c = room.stage.filter;
            check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_ADD));
            check(SDL_SetRenderDrawColor(r,c[0],c[1],c[2],c[3]));
            check(SDL_RenderFillRect(r,nullptr));
            check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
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
                if(paired) hud->draw(font,"Fritz",menu->allyShown(1),true);
            }
        } else if (!page && !film && (room.area<=4 || room.area==7 || moonArk(room.area))) {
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
        if (film && !cockpit) {
            check(SDL_SetRenderDrawColor(r,0,0,0,255));
            SDL_FRect bars[]={{0,0,fieldWidth,56},{0,424,fieldWidth,56}};
            check(SDL_RenderFillRects(r,bars,2));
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
            bool tutorial = page->messageId == 20 || page->messageId == 21;
            float w = page->inBattle ? 504.f : page->messageId == 24 ? 505.f : page->actor == 1 ? 324.f : 460.f;
            float left = inset + (page->inBattle ? 68.f : page->actor == 1 ? 630.f - w : 10.f);
            float top = page->inBattle ? 17.f : tutorial ? 176.f : 327.f;
            bool itemText=page->messageId>=4719 && page->messageId<=4726;
            float panelHeight = tutorial ? 126.f : (itemText?24.f:50.f) + 25.f * float(page->lines.size());
            SDL_FRect panel{left, top, w, panelHeight};
            check(SDL_SetRenderDrawColor(r, 17, 26, 66, 245));
            check(SDL_RenderFillRect(r, &panel));
            SDL_FRect inside{left+4, top+4, w-8, panelHeight-8};
            check(SDL_SetRenderDrawColor(r, 3, 12, 28, 225));
            check(SDL_RenderFillRect(r, &inside));
            check(SDL_SetTextureColorMod(font, 100, 191, 230));
            draw_font_g22(r, font, {left+10, top+11, 11.25f, 23.5f}, page->speaker);
            float y = top+(itemText?11:37);
            for (size_t i = 0; i < page->lines.size(); ++i) {
                const auto& line = page->lines[i];
                float cell = std::min(11.25f,(w-38.f)/std::max(1.f,float(line.size())));
                for (size_t j = 0; j < line.size(); ++j) {
                    bool color = (!page->choices.empty() && i==page->choices.at(page->selection)) ||
                                 (i < page->yellow.size() && page->yellow[i][j]);
                    check(SDL_SetTextureColorMod(font, 255, 255, color ? 0 : 255));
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
    Arrival entry = resume ? Arrival{resume->area, 0} : opening_transfer(archive, mods);
    auto cellAt=[](float x,float z) {
        return std::clamp(int(x/600),0,13)+14*std::clamp(int(z/600),0,7);
    };
    Room room = entry.area==4?load_overworld(archive,mods,cellAt(resume->x,resume->z)):load_room(archive, mods, entry,resume && resume->story.stage>=(moonArk(entry.area)?17:4));
    if(entry.area==4) {
        Controls controls{};
        room.start={resume->x,resume->y,resume->z};
        if(std::none_of(room.floor.begin(),room.floor.end(),[&](const Face& f){
            auto face=Player::convert(f);
            float p[]={resume->x,resume->y,resume->z};
            return controls.func_00521B88(p,&face) && std::abs(controls.func_00521B50(p,&face)-resume->y)<=.01f;
        })) return FieldExit::InvalidSave;
    }
    Player player(room);
    if (resume && !player.restore(*resume)) return FieldExit::InvalidSave;
    DungeonEvents script(archive, mods, pilot, resume != nullptr);
    Viewport view(r, font);
    view.archive = archive;
    view.mods = mods;
    view.rig.fixed = !resume || resume->mapCamera;
    if(resume) {
        view.inventory=resume->inventory;
        script.durability=resume->durability;
        script.restoreStory(resume->story);
    }
    view.camp=std::make_unique<Camp>(r,font,script.gameData(),view.inventory,script.durability,pilot,
                                    resume && resume->fullStock);
    auto& camp=*view.camp;
    camp.story=&script.story;
    TownVisit visit;
    std::optional<Page> prompt;
    bool confirmSave=false;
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
            if (e.type==SDL_EVENT_QUIT) { quit=true; return true; }
            if (e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                (e.key.key==SDLK_ESCAPE || e.key.key==SDLK_RETURN)) return true;
        }
        return false;
    };
    auto playCard=[&](int id) {
        Bytes source;
        if(id>=123) source=load_asset(archive,mods,id==193?25631:25579).bytes;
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
        Cinema scene(archive,mods,i>=15?i+7:i>=11?i+6:i>=8?i+5:i);
        Bytes townText;
        if(i>=8) townText=load_asset(archive,mods,i>=17?25631:i>=15?25475:i>=11?25579:25631).bytes;
        std::vector<Page> lines;
        for (auto cue:scene.cues) {
            if (cue.start>=cue.end || cue.end>scene.frames) throw std::runtime_error("Invalid scene timing");
            if(i>=8) {
                auto text=DungeonEvents::townMessage(townText,cue.id,pilot);
                if(text.size()!=1 || cue.id!=(i==19?203:i==18?186:i==17?183:i==16?162:i==15?159:i==14?127:i==13?114:i==9?75:80)+int(lines.size()))
                    throw std::runtime_error("Unexpected workshop subtitle");
                lines.push_back(std::move(text.front()));
                continue;
            }
            lines.push_back(script.subtitle(cue.id,pilot));
            if (smoke && (cue.id!=(i==7?35:0)+verifiedCues++ || lines.back().lines.empty() ||
                (lines.back().speaker!="Fritz:" && lines.back().speaker!=pilot+":")))
                throw std::runtime_error("Unexpected intro dialogue");
        }
        bool testAudio=fullIntro && SDL_getenv("MSSAGA_TEST_AUDIO");
        auto audio=scene_audio(archive,mods,scene.sound,smoke && !testAudio);
        if (testAudio && (!audio || SDL_GetAudioStreamQueued(audio.get())<=0))
            throw std::runtime_error("Scene audio did not queue");
        for(auto& cue:scene.sounds) sound::preload(cue.id);
        size_t soundIndex=0;
        int drawn=0;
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
                if (i==4 && t==306) {
                    DirectX::XMFLOAT4X4 local;
                    XMStoreFloat4x4(&local,scene.cameraLocal);
                    std::cout.precision(9);
                    std::cout<<"REF cinema "<<scene.frames<<' '<<t;
                    for (auto& row:local.m) for (int k=0;k<3;++k) std::cout<<' '<<row[k];
                    std::cout<<std::endl;
                }
                if(shots && i==19 && t==546) view.capture="aeon-wakes.bmp";
                if(shots && i==18 && t==15) view.capture="rescue-arrival.bmp";
                if(shots && i==18 && t==896) view.capture="rescue-departure.bmp";
                if(shots && i==15 && t==265) view.capture="ark-contact.bmp";
                if(shots && i==16 && !t) view.capture="ark-charge.bmp";
                if(i==1 && t==330) {
                    if(shots) view.capture="intro-logo.bmp";
                } else if (t==(i>=5?scene.frames/2:i==4?306:i==1 || i==2?600:390)) {
                    if (shots) view.capture=name.c_str();
                } else if (!fullIntro && !first && t!=0 && t!=scene.frames-1) { ++t; continue; }
            }
            view.render(r,room,player,pilot,frame,nullptr,subtitle,0,&scene);
            ++drawn;
            if (smoke) {
                if (testAudio && t==0) check(SDL_ResumeAudioStreamDevice(audio.get()));
                ++t;
                continue;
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
    if (!resume) {
        if (playCard(22) && playCard(23))
            for (int i=0;i<4;++i) if (!playScene(i)) break;
        if (quit) return FieldExit::Quit;
    }
    // Script command 1f c0 35. The PCSX2 references retain AFS 16929
    // through the cockpit dialogue and the first practice turn.
    sound::music(room.area==4?45:script.story.stage>=4?22:0x35);
    struct StopHover { ~StopHover() { sound::hover(false); } } stopHover;
    WorldEncounters encounters;
    auto enterWorld=[&](unsigned gate=3523) {
        encounters={};
        auto next=load_overworld(archive,mods,gate==3537?28:(gate==3534 || gate==3500)?15:14,gate);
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
    int requestedChoice=0,answer=-1;
    auto storyTalk=[&](unsigned file,int first,int last,BattleMenu* aftermath=nullptr) {
        auto text=load_asset(archive,mods,file);
        auto oldPos=player.pos;
        auto oldFacing=player.facing;
        bool natalie=file==25579 && first==104;
        bool ox=first==140 || (first>=229 && first<=240);
        bool bedroom=first==204;
        bool staged=(file==25631 && !aftermath) || natalie || ox;
        auto cell=room.worldCell;
        if(staged) {
            auto marker=[&](unsigned id) {
                for(auto m:room.markers) if(m.id==id) return m;
                throw std::runtime_error("Missing workshop marker");
            };
            auto hero=marker(bedroom?4754:ox?4755:natalie || first==68?4753:4756),friendPos=marker(bedroom?4755:ox?4756:natalie?4755:first==68?4754:4757);
            player.pos=hero.pos; player.facing=hero.yaw;
            FieldObject guest{};
            guest.id=natalie?51:3; guest.modelFile=natalie?19833:19788; guest.idleFile=natalie?24666:first==68?20906:20886;
            guest.pos=friendPos.pos; guest.yaw=friendPos.yaw;
            room.objects.push_back(guest);
            if(bedroom) {
                auto bed=marker(4753);
                FieldObject aeon{};
                aeon.id=2; aeon.modelFile=19787; aeon.idleFile=20807;
                aeon.pos=bed.pos; aeon.yaw=bed.yaw;
                room.objects.push_back(aeon);
            }
            room.worldCell=first;
            view.staged.reset();
        }
        for(int id=first;id<=last && !quit;++id) {
            auto pages=DungeonEvents::townMessage(text.bytes,id,pilot);
            if(pages.empty()) throw std::runtime_error("Missing story dialogue");
            for(auto& page:pages) {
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
                std::string name="story"+std::to_string(id)+".bmp";
                if(natalie && id>=112) {
                    for(auto& mark:room.markers) if(mark.id==4754) player.pos=mark.pos;
                    player.facing=std::atan2(room.objects.back().pos.x-player.pos.x,room.objects.back().pos.z-player.pos.z);
                }
                if(staged) page.camera={1,bedroom?4757:ox?4758:natalie?(id>=112?4758:id==107 || id==108?4757:4756):first==68?4755:4758,12,85,0};
                if(bedroom) {
                    // scripttm member 1, camera commands 1603 through 2209.
                    page.camera.marker=id<208?4757:id<212?4758:id<=214?4756:id<222?4757:id==222?4759:4758;
                    page.camera.offset=id==213?1:3;
                }
                if(shots && &page==&pages.front() && (id==58 || id==59 || id==60 || id==68 || id==69 || id==87 || id==94 || id==101 || id==104 || id==107 || id==112 || id==119 || id==129 || id==142 || id==155 || id==176 || id==182 || id==194 || id==201 || id==204 || id==208 || id==212 || id==213 || id==217 || id==219 || id==222 || id==227 || id==229 || id==238 || id==240)) view.capture=name.c_str();
                if(!page.choices.empty() && smoke) {
                    if(page.choices.size()!=2) throw std::runtime_error("Ox choices");
                    if(requestedChoice) page.moveChoice(1);
                    if(shots) view.capture=requestedChoice?"ox-refuse.bmp":"ox-accept.bmp";
                }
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
                           (e.key.key==SDLK_RETURN || e.key.key==SDLK_SPACE || e.key.key==SDLK_X)) advance=true;
                    }
                    if(!advance) SDL_Delay(16);
                } while(!advance);
                if(!page.choices.empty()) answer=int(page.selection);
                sound::play(0x13c);
            }
        }
        if(staged) {
            player.pos=oldPos; player.facing=oldFacing;
            room.objects.pop_back();
            if(bedroom) room.objects.pop_back();
            room.worldCell=cell;
            view.staged.reset();
        }
        std::cout<<"Story dialogue "<<first<<" "<<last<<std::endl;
    };
    BattleMenu roaming;
    BattleSetup initialTeam;
    uint32_t encounterSeed{};
    auto restartBattle=[&] {
        roaming={};
        roaming.setup=initialTeam;
        roaming.actor=initialTeam.player.hp?0:1;
        roaming.seed=encounterSeed;
        roaming.target=4;
        roaming.cycle(1);
    };
    auto startBattle=[&](const WorldEncounters& roll,unsigned attr) {
        constexpr unsigned terrain[]{0,1,2,3,4,5,6,7,1,2,5,6};
        std::array<unsigned,5> roster;
        std::copy(roll.members.begin(),roll.members.end(),roster.begin());
        initialTeam=firstBattle(script.gameData(),{},roster,script.durability,attr==41?41:terrain[attr>=12?attr-4:attr],&script.story);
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
        sound::hover(false);
        sound::play(0x105);
    };
    auto events = [&] {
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
        unsigned id = player.trigger(room);
        if (id == active) return false;
        active = id;
        if (!id) return false;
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
            if(route.destination.area==4) {
                enterWorld(route.destination.marker);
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
            auto next = load_room(archive, mods, route.destination,script.story.stage>=(moonArk(route.destination.area)?17:4));
            if(room.area==4 && next.area==1) sound::music(22);
            if(next.area>=5) view.rig.fixed=true;
            Player arriving(next);
            room = std::move(next);
            arriving.pitch = player.pitch;
            arriving.distance = player.distance;
            player = std::move(arriving);
            view.rig.arm = player.distance;
            active = player.trigger(room);
            fade(false);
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
    if(resume && script.story.stage==18) {
        rescue();
        if(quit) return FieldExit::Quit;
    }
    auto field_key = [&](SDL_Keycode key) {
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
                if (pad && menu->input(pad)) {
                    if(menu==&roaming) {
                        if(menu->won()) {
                            auto& state=script.story;
                            state.hp=uint16_t(menu->turn.player.hp);
                            view.inventory.items[852]=uint8_t(menu->setup.stock[0]);
                            view.inventory.items[858]=uint8_t(menu->setup.stock[1]);
                            if(menu->setup.paired()) {
                                state.fritzHp=uint16_t(menu->turn.partner.hp);
                                if(state.fritzHp) state.fritzExp=uint16_t(std::min(65535u,state.fritzExp+menu->setup.experience));
                            }
                            if(state.hp) state.experience=uint16_t(std::min(65535u,state.experience+menu->setup.experience));
                            state.credits=uint16_t(std::min(65535u,state.credits+menu->setup.credits));
                            if(room.area==17973 && state.stage==18 && menu->setup.terrain==41) {
                                storyTalk(25631,176,182,menu);
                                if(!quit) rescue();
                            }
                            camp.refresh();
                        } else if(menu->step==BattleMenu::Pending && confirm) {
                            restartBattle();
                            return false;
                        }
                        script.pages.pop_front();
                        view.arena.reset();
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
                }
            } else if (confirm) {
                bool arkLine=script.pages.front().dialogueArena==&roaming;
                bool wasBattle=script.pages.front().inBattle;
                script.advance(pilot);
                if(arkLine && !script.pages.empty() && script.pages.front().menu==&roaming) script.finishArkIntro();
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
            if(isTown(room.area)) { visit.input(key,accept,camp,prompt); return false; }
            if(key==SDLK_Z || key==SDLK_ESCAPE) { sound::play(0xfe); prompt.reset(); confirmSave=false; }
            else if(accept) {
                if(confirmSave) {
                    confirmSave=false;
                    bool saved=slot.write(checkpoint());
                    sound::play(saved?0x103:0xff);
                    prompt->lines={saved?"Game saved.":"Unable to save the game."};
                } else { sound::play(0x13c); prompt.reset(); }
            }
            return false;
        }
        if(key==SDLK_M || camp.mode!=Camp::Closed) {
            sound::hover(false);
            camp.load(archive,mods);
            camp.input(key);
            return false;
        }
        if(accept) {
            auto obj=player.nearby(room);
            if(!obj) return false;
            sound::hover(false);
            auto& page=prompt.emplace();
            if(isTown(room.area)) {
                bool marie=room.area==17939 && obj->id==12 && script.story.stage==20;
                visit.open(archive,mods,*obj,room.area,camp,page,marie?202:0);
                return false;
            }
            page.speaker=obj->chest()?"Treasure Chest":"Save Point";
            if(!obj->chest()) {
                sound::play(0x104);
                confirmSave=true;
                page.lines={"Save here and replace the checkpoint?", "Confirm to save. Cancel to go back."};
            } else if(view.inventory.opened(obj->id)) page.lines={"The chest is empty."};
            else if(obj->key && !view.inventory.items.at(obj->key)) page.lines={"The chest is locked."};
            else if(obj->message==4724) {
                auto& money=script.story.credits;
                if(obj->quantity>65535u-money) page.lines={"Credit limit reached."};
                else {
                    page=script.itemMessage(obj->message,{},obj->quantity);
                    money=uint16_t(money+obj->quantity);
                    unsigned bit=obj->id-2000;
                    view.inventory.flags.at(bit/8)|=uint8_t(1u<<(bit%8));
                    view.opening=obj->id;
                    view.lidTime=0;
                    sound::play(0x10a);
                }
            }
            else if(view.inventory.collect(obj->id,obj->item,obj->quantity)) {
                sound::play(0x10a);
                view.opening=obj->id;
                view.lidTime=0;
                camp.refresh();
                page=script.itemMessage(obj->message,obj->name,obj->quantity);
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
            if(room.area>=5 && !moonArk(room.area)) { notice="Save on the world map"; until=SDL_GetTicks()+2500; return false; }
            bool saved=slot.write(checkpoint());
            sound::play(saved?0x103:0xff);
            notice = saved ? "Checkpoint saved" : "Could not save checkpoint";
            until = SDL_GetTicks() + 2500;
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
        int residents=0,merchants=0,rooms=0,transfers=0;
        for(unsigned file=17489;file<=17943;file+=2) {
            unsigned area=file==17669?6:file==17937?5:file;
            if(!isTown(area) || area==17515) continue;
            std::cout<<"Checking town "<<file<<std::endl;
            auto test=load_room(archive,mods,{area,0},true);
            Player guest(test);
            Cinema scene(archive,mods,test,0);
            std::vector<DirectX::XMMATRIX> bones;
            scene.townPilot(guest.pos,guest.facing,0,0,frame,bones);
            ++rooms;
            for(auto route:test.routes) {
                if(route.destination.area==4) continue;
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
                if(!reachable) throw std::runtime_error("No interaction point for "+std::to_string(obj.id));
                TownVisit probe;
                Page page;
                probe.open(archive,mods,obj,area,camp,page);
                ++residents;
                if(!probe.stock.empty()) ++merchants;
            }
        }
        if(rooms!=44 || residents!=37 || merchants!=4) throw std::runtime_error("Town coverage");
        std::cout<<"Town audit "<<rooms<<" "<<residents<<" "<<merchants<<" "<<transfers<<std::endl;
        auto routes=room.routes;
        for(auto route:routes) if(route.destination.area>=5 && route.id!=3534 && route.id!=3500) {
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
                while(prompt && !visit.trading) field_key(SDLK_RETURN);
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
                auto interactArk=[&](unsigned id) {
                    auto it=std::find_if(room.objects.begin(),room.objects.end(),[&](auto& o){return o.id==id;});
                    if(it==room.objects.end()) throw std::runtime_error("Missing Ark object");
                    bool found=false;
                    for(int i=0;i<32 && !found;++i) {
                        player.facing=i*.19634954f;
                        player.pos={it->center.x-.85f*it->reach*std::sin(player.facing),it->center.y,
                                    it->center.z-.85f*it->reach*std::cos(player.facing)};
                        found=player.step(0,0) && player.nearby(room)==&*it;
                    }
                    if(!found) throw std::runtime_error("Missing interaction position "+std::to_string(id));
                    field_key(SDLK_RETURN);
                    if(!prompt) throw std::runtime_error("Missing interaction prompt");
                };
                interactArk(2700);
                if(!confirmSave) throw std::runtime_error("Moon Ark station");
                field_key(SDLK_RETURN);
                if(slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Moon Ark station save");
                field_key(SDLK_RETURN);
                if(shots) view.capture="moon-station.bmp";
                view.render(r,room,player,pilot,frame);
                if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Moon Ark save");
                crossGate(3001,17957);
                interactArk(2155);
                if(!prompt || !view.inventory.opened(2155) || !view.inventory.items[477]) throw std::runtime_error("Moon Ark chest");
                if(shots) view.capture="moon-box.bmp";
                view.render(r,room,player,pilot,frame,nullptr,&*prompt);
                field_key(SDLK_RETURN);
                crossGate(3001,17955);
                crossGate(3002,17959); crossGate(3003,17961); crossGate(3004,17967);
                crossGate(3007,17969);
                interactArk(2161);
                if(view.inventory.opened(2161)) throw std::runtime_error("Locked chest");
                field_key(SDLK_RETURN);
                crossGate(3009,17975); crossGate(3010,17977); crossGate(3011,17979);
                auto moneyBefore=script.story.credits;
                interactArk(2162); field_key(SDLK_RETURN);
                interactArk(2162); field_key(SDLK_RETURN);
                if(script.story.credits!=moneyBefore+10000 || !view.inventory.opened(2162))
                    throw std::runtime_error("Moon Ark credit chest");
                crossGate(3011,17977); crossGate(3010,17975); crossGate(3009,17969);
                crossGate(3008,17971);
                auto arkKeys=[&](std::initializer_list<SDL_Keycode> seq) { for(auto k:seq) field_key(k); };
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
                        } else arkKeys({SDLK_RETURN,SDLK_UP,SDLK_RETURN,SDLK_RETURN});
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
                for(int choice:{0,1}) {
                    requestedChoice=choice;
                    script.restoreStory(summoned);
                    crossGate(3534,17489); crossGate(2803,17501); crossGate(2812,17505);
                    if(script.story.stage!=23 || answer!=choice) throw std::runtime_error("Ox reply");
                    crossGate(2812,17501); crossGate(2803,17489); crossGate(3534,4);
                    if(!slot.write(checkpoint()) || slot.read(worldStatus)!=checkpoint()) throw std::runtime_error("Ox save");
                }
                script.restoreStory(beforeArk.story);
                view.inventory=beforeArk.inventory;
                camp.order=beforeArkOrder;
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
        script.story=beforeFight.story;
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
        keys({SDLK_Z,SDLK_DOWN,SDLK_RETURN,SDLK_DOWN});
        campFrame("fritz-status.bmp");
        keys({SDLK_Z,SDLK_DOWN,SDLK_RETURN,SDLK_RIGHT,SDLK_RETURN});
        if(!script.story.reserve) throw std::runtime_error("Reserve assignment");
        keys({SDLK_RETURN,SDLK_LEFT,SDLK_RETURN,SDLK_M});
        if(script.story.reserve || camp.mode!=Camp::Closed) throw std::runtime_error("Active assignment");
        view.render(r,room,player,pilot,0.f);
        startBattle(probe,walker.terrain);
        if(!initialTeam.paired() || initialTeam.choice(0,2).item!=478 || initialTeam.choice(1,1).item!=550)
            throw std::runtime_error("Loadout did not reach battle");
        unsigned acted=0;
        for(int round=0;round<12 && !roaming.won();++round) {
            roaming.tick(.2f);
            if(!round) {
                keys({SDLK_RETURN,SDLK_RETURN,SDLK_RETURN,SDLK_Z});
                if(roaming.actor || roaming.queued.actor!=255) throw std::runtime_error("Order cancellation");
                roaming.tick(.2f);
            }
            if(roaming.setup.player.hp) keys({SDLK_RETURN,SDLK_UP,SDLK_RETURN,SDLK_RETURN});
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
        script.story=stockParty.story;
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
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_RIGHT))
                mouse.set(false);
            if (!prompt && camp.mode==Camp::Closed && script.pages.empty()) {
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
        if (!script.pages.empty()) {
            view.render(r, room, player, pilot, dt, nullptr, &script.pages.front());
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
        auto last=player.motion==1?player.animation_time:0.f;
        player.move(buttons, dt);
        sound::hover(player.motion==2);
        if(player.motion==1 && int(last*2)!=int(player.animation_time*2)) sound::play(0x10c);
        if (events()) prev = SDL_GetTicksNS();
        else if(room.area==4 && script.pages.empty() && encounters.advance(room,player,player.distanceMoved)) {
            startBattle(encounters,player.terrain);
            prev=SDL_GetTicksNS();
            continue;
        }
        if (quit) return FieldExit::Quit;
        view.render(r, room, player, pilot, dt, SDL_GetTicks() < until ? notice : nullptr);
    }
}
