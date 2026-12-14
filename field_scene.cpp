#include "field_scene.h"
#include "battle.h"
#include "cinema.h"
#include <bit>
#include <iostream>
#include <algorithm>
#include <DirectXMath.h>
#include <cmath>
#include <cstring>
#include <map>
#include <span>
#include <source_location>
#include <stdexcept>
#include <string>

namespace field {
namespace {
using View = std::span<const uint8_t>;
void valid(bool ok, std::source_location source = std::source_location::current()) {
    if (!ok)
        throw std::runtime_error("Invalid G System 01 room data in " + std::string(source.function_name()) +
                                 " at line " + std::to_string(source.line()));
}
View slice(View v, size_t p, size_t n, std::source_location caller=std::source_location::current()) {
    if(p>v.size() || n>v.size()-p) throw std::runtime_error("Invalid slice "+std::to_string(p)+" + "+
        std::to_string(n)+" of "+std::to_string(v.size())+" at "+caller.file_name()+" "+std::to_string(caller.line()));
    return v.subspan(p, n);
}
template <class T> T get(View v, size_t p, std::source_location caller=std::source_location::current()) {
    T value;
    std::memcpy(&value, slice(v, p, sizeof(T),caller).data(), sizeof(T));
    return value;
}
unsigned word(View v, size_t p) { return get<uint32_t>(v, p); }
float real(View v, size_t p,std::source_location loc=std::source_location::current()) {
    float f = get<float>(v, p);
    valid(std::isfinite(f) && std::abs(f) < 1e7f,loc);
    return f;
}
std::vector<View> chunks(View v, unsigned type) {
    std::vector<View> result;
    for (size_t p = 0; p < v.size();) {
        size_t n = word(v, p + 4);
        auto data = slice(v, p + 12, n);
        if (word(v, p) == type)
            result.push_back(data);
        p += 12 + n;
    }
    return result;
}
View child(View v, unsigned type, std::source_location source=std::source_location::current()) {
    auto list = chunks(v, type);
    valid(list.size() == 1,source);
    return list.front();
}
std::string name(View v) { return {v.begin(), std::find(v.begin(), v.end(), 0)}; }

// Same indexed GIF transfer layout used by tools/suit_renderware.py.
Atlas raster(View native) {
    auto structs = chunks(native, 1);
    valid(structs.size() == 2);
    auto parts = chunks(structs[1], 1);
    valid(parts.size() == 2);
    auto h = parts[0], data = parts[1];
    unsigned w = word(h, 0), height = word(h, 4), depth = word(h, 8);
    if (depth==32 && w && height && w<=1024 && height<=1024) {
        auto pixels=slice(data,80,4ull*w*height);
        Atlas image{w,height,Bytes(pixels.begin(),pixels.end())};
        for (size_t i=3;i<image.rgba.size();i+=4) image.rgba[i]=uint8_t(std::min(255,2*int(image.rgba[i])));
        return image;
    }
    valid(w && height && w <= 1024 && height <= 1024 && (depth == 4 || depth == 8));
    size_t pal = word(h, 48), pitch = 2ull * word(data, 32);
    auto indices = slice(data, 80, pal >= 80 ? pal - 80 : 0);
    auto palette = slice(data, pal + 80, 4u << depth);
    Atlas image{w, height, Bytes(4ull * w * height)};
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < w; ++x) {
            unsigned sx = x ^ ((((y >> 1) ^ (y >> 2)) & 1) << 2);
            size_t address = (y & ~3u) * pitch + (y & 1) * 2 * pitch + ((sx & 7) | ((sx >> 1) & ~7u)) * 4 +
                             ((sx >> 3) & 1) * 2 + ((y >> 1) & 1);
            unsigned index;
            if (depth == 4)
                index = (get<uint8_t>(indices, address / 2) >> ((address & 1) * 4)) & 15;
            else {
                index = get<uint8_t>(indices, address);
                index = (index & 0xe7) | ((index & 8) << 1) | ((index & 16) >> 1);
            }
            auto* dst = image.rgba.data() + 4 * (size_t(y) * w + x);
            std::memcpy(dst, palette.data() + index * 4, 4);
            dst[3] = static_cast<uint8_t>(std::min(255, int(dst[3]) * 2));
        }
    return image;
}

void strips(std::vector<Triangle>& triangles, View block, unsigned material, std::span<const uint16_t> joints = {}, bool textured=true) {
    size_t cursor = 0;
    valid((word(block, 0) >> 28) == 6);
    block = slice(block, 0, 16 + (word(block, 0) & 65535) * 16);
    std::array<View, 4> attrs{};
    for (size_t at = 8; at < block.size();) {
        unsigned op = get<uint8_t>(block, at + 3), count = get<uint8_t>(block, at + 2);
        if (!count)
            count = 256;
        at += 4;
        int slot = -1;
        if (op == 0x68)
            slot = 0;
        if (op == 0x64)
            slot = 1;
        if (op == 0x6e)
            slot = 2;
        if (op == 0x6a)
            slot = 3;
        if (slot >= 0) {
            constexpr unsigned stride[]{12, 8, 4, 3};
            size_t bytes = count * stride[slot];
            attrs[slot] = slice(block, at, bytes);
            at += (bytes + 3) & ~size_t(3);
        } else if (op == 0x14 || op == 0x15 || op == 0x17) {
            size_t vertices = attrs[0].size() / 12;
            valid(vertices >= 3 && attrs[1].size() == 8 * vertices && attrs[2].size() == 4 * vertices);
            Vertex prev{}, last{};
            for (size_t i = 0; i < vertices; ++i) {
                auto p = i * 12;
                auto color = attrs[2].subspan(4 * i, 4);
                // Some retail strips have undefined UVs on repeated vertices.
                // Never feed a non-finite or out-of-range coordinate to the CPU sampler.
                auto uv=[&](int component,float previous) {
                    if(!textured) return 0.f;
                    float value=get<float>(attrs[1],8*i+4*component);
                    return std::isfinite(value) && std::abs(value)<1e7f?value:previous;
                };
                Vertex next{{real(attrs[0], p), real(attrs[0], p + 4), real(attrs[0], p + 8)},
                            uv(0,last.u),uv(1,last.v),
                            color[0],
                            color[1],
                            color[2]};
                next.alpha=color[3];
                if(!attrs[3].empty()) {
                    valid(attrs[3].size()==3*vertices);
                    for(int k=0;k<3;++k) next.normal[k]=get<int8_t>(attrs[3],3*i+k);
                }
                if (!joints.empty()) { valid(cursor < joints.size()); next.joint = joints[cursor++]; }
                if (i >= 2)
                    triangles.push_back({prev, last, next, material});
                prev = last;
                last = next;
            }
            attrs = {};
        } else
            valid(op == 0 || op == 1 || op == 4 || op == 5 || op == 0x11);
    }
}

void sectors(Room& room, View tree, const std::vector<unsigned>& materials, int depth) {
    valid(depth < 64);
    for (auto branch : chunks(tree, 10))
        sectors(room, branch, materials, depth + 1);
    for (auto sector : chunks(tree, 9)) {
        auto ext = child(sector, 3), mesh = child(ext, 0x50e), native = child(ext, 0x510);
        if (word(mesh, 4) == 0)
            continue;
        valid(word(mesh, 0) == 1 && word(native, 12) == 4);
        size_t offset = 16;
        for (unsigned i = 0; i < word(mesh, 4); ++i) {
            unsigned id = word(mesh, 16 + 8ull * i), length = word(native, offset);
            valid(id < materials.size() && word(native, offset + 4) == 1);
            strips(room.triangles, slice(native, offset + 8, length), materials[id]);
            offset += 8ull + length;
        }
    }
}

std::map<std::string, unsigned> load_textures(Room& room, View dictionary) {
    std::map<std::string, unsigned> ids;
    for (auto tex : chunks(dictionary, 21)) {
        ids[name(chunks(tex, 2).at(0))] = static_cast<unsigned>(room.textures.size());
        room.textures.push_back(raster(tex));
        // Several retail sky panels end at the edge of the original camera
        // framing. Extend their upper edge color into uncovered widescreen
        // pixels without adding geometry that can block the field camera.
        auto key=name(chunks(tex,2).at(0));
        if(isTown(room.area) && (key=="t_m01013" || key=="t_a03007" || key=="t_b01047" ||
            key=="t_b02134" || key=="t_b03234" || key=="t_d01012" || key=="t_f01027" || key=="t_e01007")) {
            auto& image=room.textures.back();
            for(unsigned c=0;c<3;++c) {
                unsigned sum=0;
                for(unsigned x=0;x<image.width;++x) sum+=image.rgba[x*4+c];
                room.background[c]=uint8_t(sum/image.width);
            }
        }
    }
    return ids;
}
std::vector<unsigned> material_list(Room& room,View world, const std::map<std::string, unsigned>& ids) {
    std::vector<unsigned> materials;
    for (auto mat : chunks(child(world, 8), 7)) {
        if(chunks(mat,6).empty()) {
            auto color=slice(child(mat,1),4,4);
            materials.push_back(unsigned(room.textures.size()));
            room.textures.push_back({1,1,Bytes(color.begin(),color.end())});
        } else {
            auto key=name(chunks(child(mat, 6), 2).at(0));
            if(!ids.contains(key)) throw std::runtime_error("Missing material texture "+key);
            materials.push_back(ids.at(key));
        }
    }
    return materials;
}
Clip animation(View mdl, bool event = false) {
    auto data = child(word(mdl,0) == 27 ? mdl : slice(mdl, 132, word(mdl, 120)), 27);
    unsigned count = word(data, 8);
    valid(word(data, 0) == 256 && word(data, 4) == 1 && data.size() == 20ull + 36ull * count);
    Clip clip{real(data, 16), {}};
    valid(clip.duration > 0);
    std::vector<size_t> owners;
    for (size_t i = 0; i < count; ++i) {
        size_t p = 20 + i * 36;
        Key key{real(data, p),
                {real(data, p + 4), real(data, p + 8), real(data, p + 12), real(data, p + 16)},
                {real(data, p + 20), real(data, p + 24), real(data, p + 28)}};
        size_t track;
        if (key.time == 0) {
            track = clip.tracks.size();
            clip.tracks.emplace_back();
        } else {
            unsigned previous = word(data, p + 32);
            valid(previous % 36 == 0 && previous / 36 < i);
            track = owners[previous / 36];
        }
        clip.tracks[track].push_back(key);
        owners.push_back(track);
    }
    valid(event ? !clip.tracks.empty() : clip.tracks.size() == 43);
    return clip;
}

void load_suit(Room& room, const std::filesystem::path& archive, const std::filesystem::path& mods, bool zaku = false,std::span<const unsigned> custom={},std::span<const uint8_t> colors={}) {
    int base = int(room.rig.size());
    auto skeleton = load_asset(archive, mods, 983);
    auto frames = child(child(skeleton.bytes, 16), 14);
    auto records = child(frames, 1);
    auto extensions = chunks(frames, 3);
    std::map<unsigned, int> tag_bones, tag_tracks;
    for (size_t i = 0; i < extensions.size(); ++i) {
        int parent = get<int32_t>(records, 4 + 56 * i + 48);
        valid(parent >= -1 && parent < int(i));
        auto animation_data = chunks(extensions[i], 0x11e);
        int track = -1;
        if (!animation_data.empty()) {
            auto h = animation_data.front();
            unsigned tag = word(h, 4);
            for (unsigned j = 0; j < word(h, 8); ++j)
                tag_tracks[word(h, 20 + 12 * j)] = int(word(h, 24 + 12 * j));
            tag_bones[tag] = base + int(i);
            track = tag_tracks.at(tag);
            valid(track >= 0 && track < 43);
        }
        room.rig.push_back({parent < 0 ? -1 : base + parent, track});
    }
    // US SLUS D_00286080, body/legs/arms/shoulders for glbdata units 0 and 166.
    // Zaku I has no right shoulder component. Both units use palette zero.
    constexpr unsigned gmFiles[]{984,1023,1101,1062,1179,1140};
    constexpr unsigned zakuFiles[]{2388,2427,2505,2466,10110};
    auto attach = [&](View model, View dictionary, bool light) {
        auto ids = load_textures(room, child(dictionary, 22));
        auto clump = child(model, 16);
        auto frames = child(clump, 14);
        auto tags = chunks(frames, 3), geometries = chunks(child(clump, 26), 15);
        for (auto atomic : chunks(clump, 20)) {
            auto item = child(atomic, 1), geom = geometries.at(word(item, 4));
            unsigned frame = word(item, 0);
            unsigned tag = word(child(tags.at(frame), 0x11e), 4);
            if (light) {
                // The light meshes are local to their animated head / body
                // parents. The shared skeleton omits the light nodes.
                auto nodes = child(frames, 1);
                valid(frame < word(nodes, 0) && (tag==160 || tag==161));
                unsigned parent = word(nodes, 4 + 56ull * frame + 48);
                valid(parent < frame);
                tag = word(child(tags.at(parent), 0x11e), 4);
            }
            auto& part = room.suit.emplace_back(Part{tag_bones.at(tag), {}});
            auto materials = material_list(room,geom, ids);
            auto ext = child(geom, 3), mesh = child(ext, 0x50e), nat = child(ext, 0x510);
            size_t offset = 16;
            for (unsigned i = 0; i < word(mesh, 4); ++i) {
                unsigned n = word(nat, offset);
                unsigned mat=materials.at(word(mesh,16+8ull*i));
                strips(part.triangles,slice(nat,offset+8,n),mat,{},room.textures[mat].rgba.size()!=4);
                offset += 8ull + n;
            }
            // MakeMS_SceneSetModel binds the viewer lights separately from the body.
            // Their lit TXD carries the full brightness even as the head turns.
            if(light && ((room.transparentBackground && room.area==0x5740d8) || room.area==18819)) {
                part.pass.vertexColor=true;
                for(auto& t:part.triangles) for(auto v:{&t.a,&t.b,&t.c}) {
                    v->normal={};
                    v->r=v->g=v->b=255;
                }
            }
        }
    };
    size_t piece=0;
    for (unsigned index : !custom.empty()?custom:zaku ? std::span<const unsigned>(zakuFiles) : std::span<const unsigned>(gmFiles)) {
        // US TMAP D_00591D18 stores model and base TXD. Each part has
        // 38 complete texture dictionaries. The light mesh stays separate.
        unsigned color=colors.empty()?0:colors[piece++];
        valid(color<38);
        auto raw = load_asset(archive, mods, index), txd = load_asset(archive, mods, index + 1 + color);
        View file = raw.bytes;
        if (word(file, 0) != 0x47524d) {
            attach(file, txd.bytes, false);
            continue;
        }
        unsigned count = word(file, 8);
        auto member = [&](unsigned i) {
            valid(i < count);
            unsigned start = word(file, 12 + 4ull * i);
            valid(start >= 12ull + 4ull * count);
            return slice(file, start, word(file, start - 4));
        };
        attach(member(0), txd.bytes, false);
        // LDMS_LightModelDisp, D_00286608. Shining's entry is 1,3,0:
        // two lit mesh/TXD pairs followed by both dark variants.
        constexpr unsigned shiningBody=8004; // D_00286080[30], c031bddf
        if ((count==5 || (count==9 && index==shiningBody)) && (index==gmFiles[0] || index==zakuFiles[0] ||
                                       (!custom.empty() && index==custom.front()))) {
            attach(member(1), member(2), true);
            if(count==9) attach(member(3), member(4), true);
        }
    }
}

// D_00286080 indexes the body, legs, right/left arms and right/left armor.
void loadBuild(Room& room,const std::filesystem::path& archive,const std::filesystem::path& mods,
               const uint16_t* parts,bool ally=false,const Story::Paint* paint=nullptr,const SuitExtras* extra=nullptr) {
    if(!parts) { load_suit(room,archive,mods,ally); return; }
    constexpr unsigned files[]={
#include "battle_parts.inl"
    };
    std::vector<unsigned> models;
    std::vector<uint8_t> colors;
    for(int slot:{0,5,3,4,1,2}) if(parts[slot]!=0xffff) {
        valid(parts[slot]<268 && parts[slot]<std::size(files));
        models.push_back(files[parts[slot]]);
        colors.push_back(paint?paint->at(slot):0);
    }
    valid(!models.empty());
    if(extra && *extra!=SuitExtras{}) {
        const auto tmap=load_asset(archive,mods,6).bytes;
        for(int i=0;i<10;++i) if(extra->model[i]) {
            auto p=(i<4?0x592418:0x592510)-0x516a80+4*(extra->model[i]-1);
            auto model=get<uint16_t>(tmap,p),txd=get<uint16_t>(tmap,p+2);
            if(model==0xffff || !model || txd!=model+1) continue;
            models.push_back(model);
            colors.push_back(paint?paint->at(extra->channel[i]):0);
        }
    }
    load_suit(room,archive,mods,ally,models,colors);
}

#include "encounter_model.inl"

// GM_SetDGMap / func_00545EC0. G System 01 has three room transforms,
// then an MRG of untextured RenderWare models in the DGM member.
void load_minimap(Room& room,View dgm) {
    using namespace DirectX;
    bool outdoor=word(dgm,0)==0x4d4746;
    valid(outdoor || word(dgm,0)==0x4d4744);
    unsigned floor=fortVerde(room.area)?(room.area-18173)/2:moonArk(room.area)?(room.area-17953)/2:room.area==7?0:room.area-1;
    // DN13 uses one DGM for A01-A05 and a separate 26-map set for A06-A31.
    unsigned header=outdoor?8:moonArk(room.area)?340:room.area==7?100:76;
    if(miningBase(room.area)) { floor=(room.area-17981)/2; header=244; }
    if(wyvern(room.area)) { floor=(room.area-18001)/2; header=292; }
    if(tunnel(room.area)) {
        unsigned i=(room.area-18069)/2;
        bool lower=i>=2 && i<14;
        floor=lower?i-2:i>=14?i-12:i;
        header=lower?292:100;
    }
    if(allianceBase(room.area)) { floor=(room.area-18041)/2; header=340; }
    if(taiga(room.area)) { floor=(room.area-18191)/2; header=76; }
    if(dn11(room.area)) { floor=(room.area-18185)/2; header=76; }
    if(dn10(room.area)) { floor=(room.area-18179)/2; header=76; }
    if(dn24(room.area) && room.area!=7) { floor=(room.area-18647)/2; header=100; }
    if(lostCity(room.area)) { floor=(room.area-18101)/2; header=4+36*24; }
    if(dn25(room.area)) { floor=(room.area-18657)/2; header=124; }
    if(dn23(room.area)) { floor=(room.area-18639)/2; header=100; }
    if(pirateBase(room.area)) {
        floor=(room.area-18025)/2;
        header=4+24*8;
    }
    if(dn13(room.area)) {
        bool inner=room.area>=18207;
        floor=(room.area-(inner?18207:18197))/2;
        header=4+24*(inner?26:5);
    }
    valid(header<=dgm.size());
    auto data=dgm.subspan(header);
    valid(word(data,0)==0x47524d && word(data,8)>=23);
    auto model=[&](unsigned index,std::vector<Triangle>& out) {
        size_t at=word(data,12+4*index);
        auto clump=child(slice(data,at,12ull+word(data,at+4)),16);
        auto frames=child(child(clump,14),1);
        std::vector<XMMATRIX> transforms;
        for (unsigned j=0;j<word(frames,0);++j) {
            size_t p=4+56ull*j;
            auto row=[&](size_t k,float w){
                return XMVectorSet(real(frames,p+k),real(frames,p+k+4),real(frames,p+k+8),w);
            };
            XMMATRIX local(row(0,0),row(12,0),row(24,0),row(36,1));
            int parent=get<int32_t>(frames,p+48);
            valid(parent>=-1 && parent<int(j));
            transforms.push_back(parent<0?XMMatrixIdentity():local*transforms.at(parent));
        }
        auto geometries=chunks(child(clump,26),15);
        for (auto atomic:chunks(clump,20)) {
            auto item=child(atomic,1),geom=geometries.at(word(item,4));
            auto ext=child(geom,3),mesh=child(ext,0x50e),nat=child(ext,0x510);
            size_t first=out.size(),off=16;
            for (unsigned i=0;i<word(mesh,4);++i) {
                unsigned n=word(nat,off);
                // Untextured DGM strips leave UV storage uninitialized.
                strips(out,slice(nat,off+8,n),0,{},false);
                off+=8ull+n;
            }
            for (size_t i=first;i<out.size();++i)
                for (auto v:{&out[i].a,&out[i].b,&out[i].c}) {
                    auto point=XMVector3TransformCoord(XMVectorSet(v->p.x,v->p.y,v->p.z,1),transforms.at(word(item,0)));
                    v->p={XMVectorGetX(point),0,XMVectorGetZ(point)};
                }
        }
        valid(!out.empty());
    };
    auto& m=room.minimap;
    model(0,m.arrow);
    if(outdoor) {
        model(12,m.floor);
        for(auto& t:m.floor) for(auto* v:{&t.a,&t.b,&t.c}) {
            v->p.x=3590.f+v->p.x*1624.318f;
            v->p.z=2290.f+v->p.z*1402.7232f;
        }
        return;
    }
    model(1,m.entrance);
    valid(20+floor<word(data,8));
    model(20+floor,m.floor);
    auto q=4+24*floor+8;
    float x=real(dgm,q),y=real(dgm,q+4),z=real(dgm,q+8),w=real(dgm,q+12);
    m.rotation=std::atan2(2*(w*y+x*z),1-2*(x*x+y*y));
}

// Static pose of the exit door. Unlike the baked world sectors, this clump
// stores ordinary indexed triangles and local-to-parent frame matrices.
void add_clump(Room& room,View clump,const std::map<std::string,unsigned>& ids,DirectX::XMMATRIX anchor,bool replaceRoot=false) {
    using namespace DirectX;
    auto frames = child(child(clump, 14), 1);
    std::vector<XMMATRIX> matrices;
    for (unsigned i = 0; i < word(frames, 0); ++i) {
        size_t p = 4 + i * 56ull;
        auto row = [&](int k, float w) {
            size_t a = p + k * 12;
            return XMVectorSet(real(frames, a), real(frames, a + 4), real(frames, a + 8), w);
        };
        XMMATRIX local(row(0, 0), row(1, 0), row(2, 0), row(3, 1));
        int parent = get<int32_t>(frames, p + 48);
        valid(parent >= -1 && parent < int(i));
        // WG1 positions the root from the MDL. Its exported frame still
        // contains the authoring pivot (-300 Z for every terrain sector).
        matrices.push_back(parent<0 && replaceRoot ? anchor : local*(parent<0 ? anchor : matrices[parent]));
    }
    auto geometries = chunks(child(clump, 26), 15);
    for (auto atomic : chunks(clump, 20)) {
        auto item = child(atomic, 1), geom = geometries.at(word(item, 4)), data = child(geom, 1);
        auto transform = matrices.at(word(item, 0));
        auto materials = material_list(room,geom, ids);
        unsigned count = word(data, 8), tri_count = word(data, 4);
        // DN02 emitter nodes have a frame and an empty geometry record.
        if(!count && !tri_count && !word(data,0)) continue;
        if(word(data,0)&0x1000000) {
            auto ext=child(geom,3),mesh=child(ext,0x50e),nat=child(ext,0x510);
            size_t at=16;
            for(unsigned k=0;k<word(mesh,4);++k) {
                size_t first=room.triangles.size();
                auto block=slice(nat,at+8,word(nat,at));
                auto mat=materials.at(word(mesh,16+8*k));
                bool textured=room.textures[mat].rgba.size()!=4;
                if(word(nat,at+4)) strips(room.triangles,block,mat,{},textured);
                else {
                    // Render skinned geometry in its bind pose. Skip REF weight packets.
                    for(size_t p=0;p<block.size();) {
                        auto tag=word(block,p),kind=tag>>28,count=tag&65535;
                        if(kind==3) { p+=16; continue; }
                        valid(kind==1 || kind==6);
                        auto packet=slice(block,p,16ull*(1+count));
                        if(count) {
                            Bytes bytes(packet.begin(),packet.end());
                            bytes[3]=0x60;
                            strips(room.triangles,bytes,mat,{},textured);
                        }
                        p+=packet.size();
                        if(kind==6) break;
                    }
                }
                at+=8+word(nat,at);
                for(size_t j=first;j<room.triangles.size();++j) {
                    auto& t=room.triangles[j];
                    for(auto* v:{&t.a,&t.b,&t.c}) {
                        auto p=XMVector3TransformCoord(XMVectorSet(v->p.x,v->p.y,v->p.z,1),transform);
                        v->p={XMVectorGetX(p),XMVectorGetY(p),XMVectorGetZ(p)};
                    }
                }
            }
            continue;
        }
        valid((word(data, 0)==0x1000f || word(data,0)==0x1003f || word(data,0)==0x1004f) && word(data,12)==1);
        size_t uv = 16 + 4ull * count, faces = uv + 8ull * count, positions = faces + 8ull * tri_count + 24;
        std::vector<Vertex> vertices;
        for (unsigned i = 0; i < count; ++i) {
            size_t p = positions + i * 12;
            auto xyz = XMVector3TransformCoord(
                XMVectorSet(real(data, p), real(data, p + 4), real(data, p + 8), 1), transform);
            auto col = slice(data, 16 + i * 4, 4);
            vertices.push_back({{XMVectorGetX(xyz), XMVectorGetY(xyz), XMVectorGetZ(xyz)},
                                real(data, uv + i * 8),
                                real(data, uv + i * 8 + 4),
                                col[0],
                                col[1],
                                col[2]});
        }
        for (unsigned i = 0; i < tri_count; ++i) {
            size_t p = faces + i * 8;
            room.triangles.push_back(
                {vertices.at(get<uint16_t>(data, p + 2)), vertices.at(get<uint16_t>(data, p)),
                 vertices.at(get<uint16_t>(data, p + 6)), materials.at(get<uint16_t>(data, p + 4))});
        }
    }
}
void add_door(Room& room, View mdl,const std::map<std::string,unsigned>* shared=nullptr) {
    using namespace DirectX;
    size_t tex_start = 132ull + word(mdl, 120), tex_size = word(mdl, 124);
    valid(tex_size || shared);
    auto ids = tex_size?load_textures(room, child(slice(mdl, tex_start, tex_size), 22)):*shared;
    auto clump = child(slice(mdl, tex_start + tex_size, word(mdl, 128)), 16);
    auto anchor = XMMatrixRotationRollPitchYaw(real(mdl, 60), real(mdl, 64), real(mdl, 68)) *
                  XMMatrixTranslation(real(mdl, 48), real(mdl, 52), real(mdl, 56));
    add_clump(room,clump,ids,anchor,room.area==4);
}

void world(Room& room, View mdl, std::map<std::string,unsigned> shared={}) {
    unsigned txd_size = word(mdl, 124);
    auto ids = load_textures(room, child(slice(mdl, 132, txd_size), 22));
    ids.merge(shared);
    auto world = child(slice(mdl, 132ull + txd_size, word(mdl, 128)), 11);
    sectors(room, world, material_list(room,world, ids), 0);
    // Marie's backdrop is only an arc. Continue its open edges beyond the
    // retail camera framing using the same UVs, then fade into the clear color.
    if(room.area==5 && ids.contains("t_m01013")) {
        unsigned sky=ids.at("t_m01013");
        std::vector<Vertex> rim;
        float top=-1e6f,bottom=1e6f;
        for(auto& t:room.triangles) if(t.texture==sky)
            for(auto v:{t.a,t.b,t.c}) {
                top=std::max(top,v.p.y);
                bottom=std::min(bottom,v.p.y);
            }
        for(auto& t:room.triangles) if(t.texture==sky)
            for(auto v:{t.a,t.b,t.c}) if(std::abs(v.p.y-top)<.01f) rim.push_back(v);
        std::sort(rim.begin(),rim.end(),[](auto a,auto b){return a.p.x<b.p.x;});
        auto quad=[&](Vertex a,Vertex b,Vertex c,Vertex d,unsigned texture) {
            room.triangles.push_back({a,b,c,texture});
            room.triangles.push_back({c,b,d,texture});
        };
        if(rim.size()>=2 && top>bottom) {
            auto side=[&](Vertex start,float du) {
                auto end=start;
                end.p.z+=60;
                end.u+=du;
                auto a=start,b=end;
                a.p.y=b.p.y=bottom;
                a.v=b.v=.998f;
                quad(start,end,a,b,sky);
                return end;
            };
            auto left=side(rim.front(),-1),right=side(rim.back(),1);
            rim.insert(rim.begin(),left);
            rim.push_back(right);
            // Fade the vertex-lit rim to the background without stretching clouds.
            auto white=unsigned(room.textures.size());
            room.textures.push_back({1,1,{255,255,255,255}});
            for(auto& v:rim) {
                v.r=uint8_t(room.background[0]*v.r/255);
                v.g=uint8_t(room.background[1]*v.g/255);
                v.b=uint8_t(room.background[2]*v.b/255);
            }
            for(size_t i=1;i<rim.size();++i) {
                auto a=rim[i-1],b=rim[i];
                if(a.p.x==b.p.x && a.p.z==b.p.z) continue;
                auto c=a,d=b;
                for(auto v:{&c,&d}) {
                    v->p.y+=18;
                    v->r=room.background[0]; v->g=room.background[1]; v->b=room.background[2];
                }
                quad(a,b,c,d,white);
            }
        }
    }
}
} // namespace

// Execute the terminal map transfer of e000101scr. Earlier scene commands
// require the event actor and battle systems and are skipped in this preview.
Arrival opening_transfer(const std::filesystem::path& archive, const std::filesystem::path& mods) {
    auto asset = load_asset(archive, mods, 17220);
    View data = asset.bytes;
    valid(word(data, 0) == 0x47524d && word(data, 4) == data.size() && word(data, 8) == 4);
    size_t start = word(data, 16), end = word(data, 20);
    valid(start <= end && end - start >= 21 && word(data, end - 4) == 1);
    auto tail = slice(data, end - 21, 17);
    auto literal = [&](unsigned p) {
        valid((tail[p] & 0xe0) == 0xc0);
        return ((tail[p] & 31u) << 8) | tail[p + 1];
    };
    valid(tail[0] == 0x21 && literal(1) == 0x2e && literal(7) == 0 &&
          tail[9] == 0x29 && tail[10] == 0x16 && literal(11) == 1 && tail[13] == 0x7f);
    unsigned map = literal(3);
    valid(map >= 0x1cf && map <= 0x1d1);
    return {map - 0x1ce, literal(5)};
}

#include "cinema.inl"

// SEC_StartCameraTest uses the same 44-byte records as retail SENTO.
// The US STEST copy starts at 0xf6648 and has 360 slots including empty records.
BattleShot test_camera(const std::filesystem::path& archive,const Bytes& module,unsigned id) {
    valid(id<360);
    View s=module;
    size_t p=0xf6648+44*id;
    BattleShot shot{};
    auto file=get<uint16_t>(s,p);
    valid(file>=730 && file<=981);
    shot.path=animation(load_asset(archive,{},file).bytes,true);
    shot.origin={real(s,p+4),real(s,p+8),real(s,p+12)};
    shot.rotation=get<std::array<float,4>>(s,p+16);
    shot.focal=256.f/std::tan(real(s,p+32)*3.14159265f/360.f);
    shot.nearClip=float(get<int16_t>(s,p+36));
    shot.farClip=float(get<int16_t>(s,p+38));
    shot.frames=float(word(s,p+40));
    valid(shot.frames>0 && shot.path.tracks.size()==1 && shot.focal>0);
    return shot;
}
static void readLightFilter(Room& room,View lfd) {
    valid(lfd.size()>=40);
    valid(word(lfd,0)==0x44464c && lfd[36]==2 && lfd[37]<=1);
    valid(word(lfd,4)==word(lfd,8) && word(lfd,12)==word(lfd,16));
    room.stage.filterBottom = get<std::array<uint8_t,4>>(lfd,12);
    room.stage.filter = get<std::array<uint8_t,4>>(lfd,4);
}

static void arenaLighting(Room& room,View pack) {
    readLightFilter(room,slice(pack,word(pack,40),40));
    for (auto& t : room.triangles) for (auto* v : {&t.a,&t.b,&t.c}) {
        auto brighten = [](uint8_t c) { return uint8_t(std::min(255,2*int(c))); };
        v->r = brighten(v->r); v->g = brighten(v->g); v->b = brighten(v->b);
    }
}

Room load_village_snow(const std::filesystem::path& archive,const std::filesystem::path& mods,
                       const SuitBuild& build,const Story::Paint& paint,const SuitExtras& extras) {
    // Scriptb07, map 670. The snowfield MDL is AFS 18830 member 0.
    Room room{};
    room.area=0x10000+7;
    auto pack=load_asset(archive,mods,18830);
    View data=pack.bytes;
    valid(word(data,0)==0x47524d && word(data,8)==8);
    world(room,slice(data,word(data,12),word(data,16)-word(data,12)));
    auto npc=slice(data,word(data,32),word(data,36)-word(data,32));
    valid(word(npc,0)==0x43504e && get<uint16_t>(npc,52)==4753 && get<uint16_t>(npc,80)==4754);
    room.start={real(npc,56),real(npc,60),real(npc,64)};
    room.yaw=real(npc,72);
    room.eye={real(npc,84),real(npc,88),real(npc,92)};
    arenaLighting(room,data);
    loadBuild(room,archive,mods,build.parts.data(),false,&paint,&extras);
    room.clips[0]=animation(load_asset(archive,mods,0x3e58).bytes);
    return room;
}

Room load_garage(const std::filesystem::path& archive,const std::filesystem::path& mods,
                 const SuitBuild& build,const Story::Paint& paint,const SuitExtras& extras) {
    Room room{};
    room.area=0x5740d8;
    room.transparentBackground=true; room.background={0,0,0};
    loadBuild(room,archive,mods,build.parts.data(),false,&paint,&extras);
    room.clips[0]=animation(load_asset(archive,mods,0x3e58).bytes);
    // MSDispWindow_Open: ambient, key and fill in camera space.
    using namespace DirectX;
    auto direction=[](float x,float y,float z,float w){
        XMFLOAT3 v;
        XMStoreFloat3(&v,XMVector3Rotate(XMVectorSet(0,0,-1,0),XMVectorSet(x,y,z,w)));
        return Point{-v.x,v.y,-v.z};
    };
    room.lights[0]={{30/255.f,30/255.f,30/255.f},{}};
    room.lights[1]={{1,1,1},direction(-.304601f,-.365408f,.107238f,-.873038f)};
    room.lights[2]={{.502f,.502f,.502f},direction(.038691f,.461309f,.0201412f,.886166f)};
    return room;
}

Room load_first_arena(const std::filesystem::path& archive, const std::filesystem::path& mods,const BattleSetup* encounter) {
    Room room;
    unsigned terrain=encounter?encounter->terrain:42;
    room.area = 0x10000 + terrain;
    unsigned file=18815+2*terrain;
    auto desc = load_asset(archive, mods, file);
    valid(word(desc.bytes,0)==0x50414d && get<uint16_t>(desc.bytes,164)+0x43cb == file+1);
    auto pack = load_asset(archive, mods, file+1);
    valid(word(pack.bytes,0)==0x47524d && word(pack.bytes,8)==8);
    size_t start = word(pack.bytes,12), end = word(pack.bytes,16);
    valid(start < end);
    world(room, slice(pack.bytes,start,end-start));
    arenaLighting(room,pack.bytes);
    loadBuild(room,archive,mods,encounter?encounter->leadParts.data():nullptr,false,encounter?&encounter->leadPaint:nullptr,encounter?&encounter->extras[0]:nullptr);
    if(encounter && encounter->paired()) {
        room.stage.partnerRig=room.rig.size();
        loadBuild(room,archive,mods,encounter->partnerParts.data(),true,&encounter->partnerPaint,&encounter->extras[1]);
    }
    if(encounter && encounter->recruited()) {
        room.stage.thirdRig=room.rig.size();
        loadBuild(room,archive,mods,encounter->thirdParts.data(),true,&encounter->thirdPaint,&encounter->extras[2]);
    }
    room.stage.secondRig = room.rig.size();
    if(!encounter) load_suit(room,archive,mods,true);
    else {
        constexpr unsigned files[]={
#include "battle_parts.inl"
        };
        for(int i=0;i<5;++i) {
            if(encounter->opponents[i].id==0xffff) continue;
            auto& parts=encounter->units[i].parts;
            std::vector<unsigned> models;
            for(auto part:parts) if(part!=0xffff) {
                valid(part<std::size(files));
                models.push_back(files[part]);
            }
            valid(!models.empty());
            room.stage.roots[i]=room.rig.size();
            if(parts[0]<268) {
                load_suit(room,archive,mods,true,models);
                continue;
            }
            auto raw=load_asset(archive,mods,models.front());
            auto tex=load_asset(archive,mods,models.front()+1);
            View model=raw.bytes;
            auto ids=load_textures(room,child(tex.bytes,22));
            View eye;
            if(word(model,0)==0x47524d) {
                // Gogg references its lamp textures from the main clump as well.
                if(word(model,8)==3 && (parts[0]==288 || parts[0]==293 || parts[0]==295 || parts[0]==297 || parts[0]==300 || parts[0]==315)) {
                    eye=slice(model,word(model,16),word(model,word(model,16)-4));
                    auto lights=load_textures(room,child(model.subspan(word(model,20)),22));
                    ids.merge(lights);
                    if(parts[0]==297) {
                        // Zock's main clump references e034bd03 from the adjacent dictionary.
                        auto shared=load_asset(archive,mods,16163);
                        auto extra=load_textures(room,child(shared.bytes,22));
                        ids.merge(extra);
                    }
                }
                auto start=word(model,12);
                model=slice(model,start,word(model,start-4));
            }
            auto first=room.triangles.size();
            add_clump(room,child(model,16),ids,DirectX::XMMatrixIdentity());
            if(!eye.empty()) add_clump(room,child(eye,16),ids,DirectX::XMMatrixIdentity());
            auto& part=room.suit.emplace_back(Part{int(room.rig.size()),{}});
            room.rig.push_back({-1,-1});
            part.triangles.assign(room.triangles.begin()+first,room.triangles.end());
            room.triangles.resize(first);
        }
    }
    // Both live HAnim interpolators in the command scene use btlresi1 member 0.
    auto resident=load_asset(archive,mods,15959);
    auto& b=resident.bytes;
    valid(word(b,0)==0x47524d && word(b,8)==22);
    room.clips[0]=animation(slice(b,word(b,12),12ull+word(b,word(b,12)+4)));
    // Captured HAnim clips for Knuckle, Iron Axe, flinch and the ranged action.
    constexpr unsigned motionIds[]={16007,15986,15970,16014,16015,15998};
    for (int i=0;i<6;i++) room.turnClips[i]=animation(load_asset(archive,mods,motionIds[i]).bytes);
    // Slot 10: the knocked-out Zaku uses resident member 13.
    // Resident member 2 has a crouch, airborne extension and landing.
    auto retreat=word(b,12+2*4);
    room.turnClips[7]=animation(slice(b,retreat,12ull+word(b,retreat+4)));
    auto down=word(b,12+13*4);
    room.turnClips[6]=animation(slice(b,down,12ull+word(b,down+4)));
    auto overlay = load_asset(archive, mods, 4);
    View s = overlay.bytes;
    valid(word(s,0)==0x31524e53);
    // SES_GetModelStandPosition and SEC_SetCommandCamera. US sento SNR1
    // file offsets correspond to D_005950C0 and D_0059EAB8 respectively.
    auto point = [&](size_t p) { return Point{real(s,p),real(s,p+4),real(s,p+8)}; };
    room.stage.ally = point(0x7e640);
    room.stage.partner = point(0x7e640+12);
    room.stage.third = point(0x7e640+24);
    for(int i=0;i<5;++i) room.stage.positions[i]=point(0x7e640+(6+i)*12);
    room.stage.enemy = point(0x7e640 + 8*12);
    // SEC_StartEnshutsuCamera, D_0059EAB8. The tutorial captures use
    // 0x2e for the combined strike/counter and 0x71 for enemy fire.
    constexpr int cameras[]={0x2e,0x71,0x52,0x35};
    for(int i=0;i<4;++i) {
        size_t p=0x88038+44*cameras[i];
        auto& shot=room.stage.shots[i];
        shot.path=animation(load_asset(archive,mods,get<uint16_t>(s,p)).bytes,true);
        shot.origin=point(p+4);
        shot.rotation=get<std::array<float,4>>(s,p+16);
        shot.focal=256.f/std::tan(real(s,p+32)*3.14159265f/360.f);
        shot.nearClip=float(get<int16_t>(s,p+36));
        shot.farClip=float(get<int16_t>(s,p+38));
        shot.frames=float(word(s,p+40));
        valid(shot.frames>0 && shot.path.tracks.size()==1 && shot.focal>0);
    }
    constexpr size_t cam = 0x88038 + 0x9b * 44;
    room.eye = point(cam + 4);
    float x=real(s,cam+16), y=real(s,cam+20), z=real(s,cam+24), w=real(s,cam+28);
    room.stage.heading = std::atan2(2*(x*z+w*y), 2*(x*x+y*y)-1);
    room.stage.pitch = std::asin(std::clamp(2*(y*z-w*x),-1.f,1.f));
    room.stage.nearClip = float(get<int16_t>(s,cam+36));
    room.fov = real(s,cam+32);
    valid(room.fov > 0 && room.fov < 180 && room.stage.nearClip > 0);
    return room;
}

void read_camera(Room& room, const Bytes& data) {
    View map=data;
    valid(word(map,0)==0x50414d && word(map,12)==map.size() && map.size()>=172);
    room.eye={real(map,20),real(map,24),real(map,28)};
    room.fov=real(map,32);
    room.camera={map[16],map[17],real(map,36),real(map,40),real(map,116),real(map,120)};
    for (unsigned i=0;i<4;++i) {
        room.camera.a[i]=real(map,44+4*i);
        room.camera.b[i]=real(map,60+4*i);
    }
    valid((((room.camera.type==2 || room.camera.type==1) && room.camera.mode==1) || (room.area==4 && !room.camera.type && !room.camera.mode)) && room.fov>1 && room.fov<179);
}

void placeDigginsGaw(Room& room,const std::filesystem::path& archive,const std::filesystem::path& mods,bool flight,Point berth) {
    // Scriptwa member 0 PC 1712 LOCATE_SHIP. Use the same 3x3 sectors as WG1.
    valid(room.area==4);
    // Scriptwa member 0 PC 1808 and member 2 PC 14870 agree on the new berth.
    room.gawPosition=berth;
    if(room.gawLanded || room.gawFlight || (!flight &&
       (std::abs(room.worldCell%14-int(room.gawPosition.x/600))>1 ||
        std::abs(room.worldCell/14-int(room.gawPosition.z/600))>1))) return;
    auto pack=load_asset(archive,mods,25467); // FM_SP02
    View src=pack.bytes;
    valid(word(src,0)==0x47524d && word(src,8)==1);
    auto mdl=src.subspan(word(src,12));
    valid(word(mdl,0)==0x4c444d && get<uint16_t>(mdl,32)==741);
    auto start=132ull+word(mdl,120);
    auto length=word(mdl,124);
    auto ids=load_textures(room,child(slice(mdl,start,length),22));
    auto model=child(slice(mdl,start+length,word(mdl,128)),16);
    // Grounded MDL at gate 3542 in the original, before Cross starts takeoff.
    auto first=room.triangles.size();
    auto p=flight?Point{}:room.gawPosition;
    add_clump(room,model,ids,DirectX::XMMatrixTranslation(p.x,p.y,p.z),true);

    // FM_SP02 has black prelight and signed VIF normals. Unlike terrain it
    // needs the FMAP lights (func_0052E418, D_005790A0, slots 0 and 1).
    // Bake once for both renderers. The landed root and mesh have no rotation.
    auto fmap=load_asset(archive,mods,3);
    auto key=slice(fmap.bytes,0x5790a0-0x516a80,128);
    valid(key[1]==0x81 && key[65]==0);
    // Negative "at" of the live directional light at gate 3542 (wa69..75).
    auto light=DirectX::XMVectorSet(.31898412f,.76354861f,.56146479f,0);
    for(size_t i=first;i<room.triangles.size();++i) {
        auto& t=room.triangles[i];
        for(auto v:{&t.a,&t.b,&t.c}) {
            auto& n=v->normal;
            auto normal=DirectX::XMVector3Normalize(DirectX::XMVectorSet(n[0],n[1],n[2],0));
            float diffuse=std::max(0.f,DirectX::XMVectorGetX(DirectX::XMVector3Dot(normal,light)));
            auto shade=[&](int channel) {
                return uint8_t(std::min(255.f,key[114+channel]+key[50+channel]*diffuse));
            };
            if(flight) v->joint=1;
            v->r=shade(0); v->g=shade(1); v->b=shade(2);
        }
    }
    room.gawLanded=!flight;
    room.gawFlight=flight;
    if(flight) room.suit.clear();
}

Room load_overworld(const std::filesystem::path& archive,const std::filesystem::path& mods,int cell,unsigned marker,const SuitBuild* lead,const Story::Paint* paint,const SuitExtras* extra,bool flying) {
    Room room;
    room.area=4;
    auto desc=load_asset(archive,mods,17355);
    View map=desc.bytes;
    valid(word(map,0)==0x50414d && word(map,160)==0x8000e && cell>=-1 && cell<112);
    read_camera(room,desc.bytes);
    size_t gates=168+112*2;
    // func_005378D0 uses map object 3534, not its HIT polygon.
    size_t center=gates;
    while(center<gates+32*map[152] && get<uint16_t>(map,center)!=3534) center+=32;
    valid(center<gates+32*map[152] && !(get<uint16_t>(map,center+2)&2));
    room.angeliaCenter={real(map,center+4),real(map,center+8),real(map,center+12)};
    size_t gate=gates;
    while(gate<gates+32*map[152] && get<uint16_t>(map,gate)!=marker) gate+=32;
    valid(gate<gates+32*map[152]);
    room.start={real(map,gate+4),real(map,gate+8),real(map,gate+12)};
    room.yaw=real(map,gate+20);
    if(cell<0) cell=std::clamp(int(room.start.x/600),0,13)+14*std::clamp(int(room.start.z/600),0,7);
    room.worldCell=cell;
    for(int j=0;j<map[153];++j) {
        size_t p=gates+32*map[152]+36*j;
        unsigned file=get<uint16_t>(map,p+4)+17355;
        unsigned gateId=get<uint16_t>(map,p);
        unsigned area=(file==18171 || file==17893 || file==17945 || file==18657 || file==17829 || file==18069 || file==18099 || file==17919 || file==18041 || file==18049 || file==17803 || file==17719 || file==17771 || file==18001)?file:miningBase(file)?file:(dn11(file) || dn10(file) || taiga(file))?file:file==18639?file:gateId==3503?18025:gateId==3535?17531:gateId==3536?18197:fortVerde(file)?file:file==17953?17953:file==17489?17489:file==18407?1:file==17937?5:file==17669?6:file==18647?7:0;
        if(area) room.routes.push_back({gateId,{area,gateId==3536?3518u:unsigned(get<uint16_t>(map,p+6))}});
    }
    valid(room.routes.size()>=4);
    auto member=[](View pack,unsigned i) {
        valid(word(pack,0)==0x47524d && i<word(pack,8));
        size_t p=word(pack,12+4*i),end=i+1<word(pack,8)?word(pack,16+4*i):pack.size();
        return slice(pack,p,end-p);
    };
    auto common=load_asset(archive,mods,17356);
    load_minimap(room,member(common.bytes,10));
    // Scriptwa 8145 enables the world NPC, but FMAP 0x00578544 specifies color zero.
    auto npc=member(common.bytes,11);
    valid(word(npc,0)==0x43504e && get<uint16_t>(npc,48)>0 && get<uint16_t>(npc,58)==1883);
    auto approach=slice(npc,52,172);
    room.allianceApproach={{real(approach,24),real(approach,28),real(approach,32)},real(approach,20),1883};
    auto exit=slice(npc,52+172,172);
    valid(get<uint16_t>(npc,48)>=2 && get<uint16_t>(exit,6)==1884);
    room.allianceReturn={{real(exit,24),real(exit,28),real(exit,32)},real(exit,20),1884};
    auto follow=slice(npc,52+172*8,172);
    valid(get<uint16_t>(follow,6)==1891);
    room.akterFollowup={{real(follow,24),real(follow,28),real(follow,32)},real(follow,20),1891};
    auto boundary=slice(npc,52+172*9,172);
    valid(get<uint16_t>(boundary,6)==1892);
    room.unicornBoundary={{real(boundary,24),real(boundary,28),real(boundary,32)},real(boundary,20),1892};
    auto barrier=slice(npc,52+172*10,172);
    valid(get<uint16_t>(barrier,6)==1893);
    room.fortressBarrier={{real(barrier,24),real(barrier,28),real(barrier,32)},real(barrier,20),1893};
    for(unsigned i=0;i<get<uint16_t>(npc,50);++i) {
        auto rec=slice(npc,52+172*get<uint16_t>(npc,48)+28*i,28);
        if(get<uint16_t>(rec,0)==4753)
            room.unicornReturn={4753,{real(rec,4),real(rec,8),real(rec,12)},real(rec,20)};
    }
    valid(room.unicornReturn.id==4753);
    auto enc=member(common.bytes,12);
    valid(word(enc,0)==0x434e45 && word(enc,12)==17352);
    room.encounters.assign(enc.begin(),enc.end());
    auto dict=member(common.bytes,9);
    auto ids=load_textures(room,child(slice(dict,132,word(dict,124)),22));
    loadBuild(room,archive,mods,lead?lead->parts.data():nullptr,false,paint,extra);
    auto moves=load_asset(archive,mods,18412);
    for(int k=0;k<3;++k) room.clips[k]=animation(member(moves.bytes,2+k));
    for(int z=std::max(0,cell/14-1);z<=std::min(7,cell/14+1);++z)
    for(int x=std::max(0,cell%14-1);x<=std::min(13,cell%14+1);++x) {
        int file=get<int16_t>(map,168+2*(14*z+x));
        if(file<3) continue;
        auto tile=load_asset(archive,mods,17355+file);
        for(unsigned i=0;i<word(tile.bytes,8);++i) {
            auto m=member(tile.bytes,i);
            if(word(m,0)==0x4c444d && word(m,128)) add_door(room,m,&ids);
            if(word(m,0)!=0x544948) continue;
            for(int k=0;k<get<uint16_t>(m,60);++k) {
                auto rec=slice(m,64+56*k,56);
                Face face{};
                for(int j=0;j<3;++j) face.vertices[j]={real(rec,12+8*j),real(rec,16+8*j)};
                for(int j=0;j<4;++j) {
                    face.plane[j]=get<float>(rec,40+4*j);
                    valid(std::isfinite(face.plane[j]));
                }
                if(std::abs(face.plane[1])<1e-7f) continue;
                face.terrain=get<uint16_t>(rec,2);
                // FMAP func_0051D948: airborne kind 2 and touchdown kind 1.
                // The seven conditional landing triangles have !var84
                // (func_0052DF10), false by the time the Gaw is controllable.
                if(flying && (rec[1]==1 || rec[1]==2)) {
                    auto cond=get<uint16_t>(m,16);
                    valid((!cond || cond==0xb0c6) && !get<uint16_t>(m,18));
                    if(!cond) (rec[1]==1?room.landing:room.airspace).push_back(face);
                }
                if(rec[0]==1 && (!flying || rec[1]==0)) room.floor.push_back(face);
                if(get<uint16_t>(rec,0)==2 && get<uint16_t>(m,20)==0xffff) room.solid.push_back(face);
                if(rec[0]==8 || (rec[0]==4 && face.terrain==4744))
                    room.triggers.push_back({face,face.terrain,rec[0]});
            }
        }
    }
    valid((!room.floor.empty() || (flying && !room.airspace.empty())) && !room.triangles.empty());
    return room;
}

Room farewell_room(const std::filesystem::path& archive,const std::filesystem::path& mods,unsigned area) {
    // BT20A01 and BT02A01 share the eight-member battle map layout.
    Room room;
    valid(area==18855 || area==18819);
    room.area=area;
    auto pack=load_asset(archive,mods,area+1);
    View src=pack.bytes;
    valid(word(src,0)==0x47524d && word(src,8)==8);
    readLightFilter(room,slice(src,word(src,40),40));
    world(room,slice(src,word(src,12),word(src,16)-word(src,12)));
    auto npc=slice(src,word(src,32),word(src,36)-word(src,32));
    valid(word(npc,0)==0x43504e && get<uint16_t>(npc,48)==0);
    for(unsigned i=0;i<get<uint16_t>(npc,50);++i) {
        auto rec=slice(npc,52+28*i,28);
        room.markers.push_back({get<uint16_t>(rec,0),{real(rec,4),real(rec,8),real(rec,12)},real(rec,20)});
    }
    return room;
}

Room load_room(const std::filesystem::path& archive, const std::filesystem::path& mods, Arrival arrival,bool cleared,unsigned verdeWins,unsigned defeated,unsigned stage,bool siegeCutaway,const SuitBuild* lead,const Story::Paint* paint,const SuitExtras* extra,const Story* party) {
    valid((arrival.area >= 1 && arrival.area <= 7 && arrival.area!=4) || isTown(arrival.area) || storyDungeon(arrival.area));
    Room room;
    room.area = arrival.area;
    // dn18a01..03 each have a MAP descriptor followed by a scene archive.
    unsigned index = storyDungeon(room.area) || room.area==17515 || townInterior(room.area)?room.area:room.area==5?17937:room.area==6?17669:room.area==7?18647:18407 + 2 * (arrival.area - 1);
    auto desc = load_asset(archive, mods, index);
    View map = desc.bytes;
    valid(word(map, 0) == 0x50414d && word(map, 12) == map.size() && map.size() >= 172);
    valid(word(map, 160) == 0x10001 && get<uint16_t>(map, 164) + 0x43cbu == index + 1);
    read_camera(room,desc.bytes);
    // BMAP func_00532750 and the camera update. The lookup uses the first
    // matching map number, not the file number or the table's row index.
    auto overlay=load_asset(archive,mods,2);
    constexpr size_t files=0x59ef98-0x516a80, fogTable=0x588228-0x516a80;
    unsigned number=0;
    while(number<657 && get<uint16_t>(overlay.bytes,files+2*number)!=index) ++number;
    if(number<657) for(unsigned row=0;row<=756;++row) {
        auto rec=slice(overlay.bytes,fogTable+22*row,22);
        auto id=get<uint16_t>(rec,0);
        if(id!=number && id!=0xffff) continue;
        auto start=get<uint16_t>(rec,12);
        if(start && rec[10]==0 && room.camera.farPlane>1)
            room.fog={std::min(float(start),room.camera.farPlane-1),room.camera.farPlane,{rec[14],rec[15],rec[16]}};
        break;
    }
    if(room.fog.enabled()) room.background=room.fog.color;
    // These three MAPs have a single grid cell. The object table starts at 172.
    bool found = false;
    for (unsigned i = 0; i < map[152]; ++i) {
        auto obj = slice(map, 172 + 32 * i, 32);
        if (get<uint16_t>(obj, 0) == arrival.marker || (!arrival.marker && i==unsigned(room.area==5))) {
            room.start = {real(obj, 4), real(obj, 8), real(obj, 12)};
            room.yaw = real(obj, 20);
            found = true;
        }
    }
    // FMAP func_0051FF80 resolves fileNo relative to AFS entry 0x43cb.
    for (unsigned i = 0; i < map[153]; ++i) {
        auto ev = slice(map, 172 + 32 * map[152] + 36 * i, 36);
        unsigned file = get<uint16_t>(ev, 4) + 0x43cbu;
        unsigned dest = file >= 18407 && file <= 18411 && (file & 1) ? 1 + (file - 18407) / 2 : 0;
        if((moonArk(room.area) && moonArk(file)) || (fortVerde(room.area) && fortVerde(file)) ||
           (miningBase(room.area) && miningBase(file)) || (taiga(room.area) && taiga(file)) || (dn11(room.area) && dn11(file)) || (dn10(room.area) && dn10(file)) || (dn23(room.area) && dn23(file)) || (dn13(room.area) && dn13(file)) ||
           (pirateBase(room.area) && pirateBase(file) && get<uint16_t>(ev,0)!=3686)) dest=file;
        if((lostCity(room.area) && lostCity(file)) || (dn25(room.area) && dn25(file)) || (tunnel(room.area) && tunnel(file)) || (allianceBase(room.area) && allianceBase(file)) || (wyvern(room.area) && wyvern(file)) || (dn24(room.area) && dn24(file))) dest=file;
        if(room.area==18649 && file==18647) dest=7;
        if(isTown(room.area)) dest=file==17669?6:file==17937?5:townInterior(file)?file:0;
        if(room.area==18205 && file==17569) dest=file; // 3518 is only an arrival marker in town.
        if(room.area>=5 && file==17355) dest=4;
        unsigned gate=get<uint16_t>(ev,0),entry=get<uint16_t>(ev,6);
        // TN09 elevator HIT gates (BMAP 0xD7A/0xD7B) differ from the
        // paired MOV event IDs. Keep the destination marker from the map.
        if(diggins(room.area) && gate==3640) gate=3450;
        if(diggins(room.area) && gate==3644) gate=3451;
        if(tunnel(room.area) && (gate==3801 || gate==3802)) {
            // The lift MOV endpoints are below the walkable HIT floor.
            gate=3407+(room.area==18071?0:room.area==18073?1:room.area==18095?2:3);
            entry=gate%2?gate+1:gate-1;
        }
        room.routes.push_back({gate,{dest,entry}});
    }
    auto pack = load_asset(archive, mods, index + 1);
    View data = pack.bytes;
    unsigned count = word(data, 8);
    valid(word(data, 0) == 0x47524d && word(data, 4) == data.size() && count >= (index==17917?13u:14u) && count <= 64);
    auto member = [&](unsigned i) {
        valid(i < count);
        size_t a = word(data, 12 + i * 4), b = i+1<count?word(data, 16 + i * 4):data.size();
        valid(a <= b);
        return slice(data, a, b - a);
    };
    bool town=isTown(room.area);
    if(!town) loadBuild(room,archive,mods,lead?lead->parts.data():nullptr,false,paint,extra);
    for (int i = 0; i < 3; ++i)
        room.clips[i]=town?animation(member(i==0?6:3+i),true):animation(member(2+i));
    if(!town) load_minimap(room,member(8));
    if(dn11(room.area)) {
        auto lfd=member(9);
        readLightFilter(room,lfd);
        valid(lfd[37]==0);
    }
    // DN01 puts its HIT members before the room clump.
    unsigned scenery=town?8:10;
    if(moonArk(room.area)) while(scenery<count && word(member(scenery),0)==0x544948) ++scenery;
    auto mdl = member(scenery);
    valid(word(mdl, 0) == 0x4c444d);
    // A06 and A09 reference A01's dictionary. A06 also references d_b05015.
    std::map<std::string,unsigned> shared;
    auto importMine=[&](unsigned file) {
        auto pack=load_asset(archive,mods,file);
        View src=pack.bytes;
        auto model=src.subspan(word(src,52));
        for(auto tex:chunks(child(slice(model,132,word(model,124)),22),21)) {
            auto key=name(chunks(tex,2).at(0));
            if(key!="d_b01011" && !(room.area==17991 && (key=="d_b01005" || key=="d_b05015"))) continue;
            shared[key]=unsigned(room.textures.size());
            room.textures.push_back(raster(tex));
        }
    };
    if(room.area==17991 || room.area==17997) importMine(17982);
    if(room.area==17991) importMine(17990);
    world(room, mdl,std::move(shared));
    const bool hasDungeonProps=lostCity(room.area) || dn25(room.area) || miningBase(room.area) || taiga(room.area) || dn11(room.area) || dn10(room.area) || dn23(room.area) || dn24(room.area);
    if(hasDungeonProps) for(unsigned j=11;j<count && word(member(j),0)==0x4c444d;++j) {
        auto prop=member(j);
        unsigned id=get<uint16_t>(prop,32);
        if(id==0xffff) continue; // A04 PrtStd emitter clump
        size_t t=132+word(prop,120),size=word(prop,124);
        auto dict=slice(prop,t,size),body=slice(prop,t+size,word(prop,128));
        if((lostCity(room.area) && id>=3029 && id<=3043) || (id>=3267 && id<=3274) || id==3066 || id==3067 || (room.area==18187 && id==3068) || id==3069 || id==3070 || id==3071) {
            field_model(room,body,prop,dict,{real(prop,48),real(prop,52),real(prop,56)},-1,-1);
            room.effects.back().doorFlag=id;
        } else {
            // DN23 clumps already contain the MDL world placement in their root.
            auto ids=load_textures(room,child(dict,22));
            add_clump(room,child(body,16),ids,DirectX::XMMatrixIdentity());
        }
    }
    // FMAP updates separate water, sky and environmental models after
    // the BSP. Their clump roots already contain the authored transforms.
    if(!hasDungeonProps)
        for(unsigned j=scenery+1;j<count && word(member(j),0)==0x4c444d;++j) {
            auto prop=member(j);
            unsigned id=get<uint16_t>(prop,32);
            if(id<0x3000 || id>=0x3100 || !word(prop,124) || !word(prop,128)) continue;
            size_t t=132ull+word(prop,120),size=word(prop,124);
            auto ids=load_textures(room,child(slice(prop,t,size),22));
            add_clump(room,child(slice(prop,t+size,word(prop,128)),16),ids,DirectX::XMMatrixIdentity());
        }
    if (room.area==2 || room.area==3) add_door(room, member(11));
    for (unsigned j = town?9:moonArk(room.area)?10:11; j < (room.area>=5?count:count-2); ++j) {
        auto hit = member(j);
        if (word(hit, 0) != 0x544948) continue;
        for (unsigned i = 0; i < get<uint16_t>(hit, 60); ++i) {
            auto record = slice(hit, 64 + 56ull * i, 56);
            unsigned type = record[0];
            if (!(town && get<uint16_t>(record,0)==2 && get<uint16_t>(hit,20)==0xffff) && type != 1 && type != 4 && type != 8 && type != 32 && !((town || storyDungeon(room.area)) && type==16)) continue;
            Face face{};
            for (int k = 0; k < 3; ++k)
                face.vertices[k] = {real(record, 12 + 8 * k), real(record, 16 + 8 * k)};
            for (int k = 0; k < 4; ++k)
                face.plane[k] = real(record, 40 + 4 * k);
            if (std::abs(face.plane[1]) < 1e-7f) continue;
            if((lostCity(room.area) || dn25(room.area) || room.area==18175 || room.area==18653 || allianceBase(room.area) || miningBase(room.area) || taiga(room.area) || dn11(room.area) || dn10(room.area) || dn13(room.area) || pirateBase(room.area)) && type==1) face.terrain=get<uint16_t>(record,2);
            // Town type 16 polygons describe event/door placement. They
            // can span several rooms and bridge holes in the walking mesh.
            face.placementOnly=town && type==16;
            if (type == 2) room.solid.push_back(face);
            else if (type == 1 || type==16) room.floor.push_back(face);
            else room.triggers.push_back({face, get<uint16_t>(record, 2), type});
        }
    }
    Point dock{}; float dockYaw=0; bool parked=false;
    if(town) {
        // CmmvTalkEvent rows in msg_td0/msg_tm0. Only permanent residents
        // use the default line here. Guest appearances require story flags.
        bool desert=index<17937;
        unsigned mapId=index==17917?784:diggins(index)?206+(index-17893)/2:unicorn(index)?174+(index-17829)/2:village(index)?218+(index-17919)/2:falldust(index)?161+(index-17803)/2:tohai(index)?119+(index-17719)/2:portMarley(index)?25+(index-17531)/2:eisengrad(index)?44+(index-17569)/2:angelia(index)?4+(index-17489)/2:index==17515?17:desert?94+(index-17669)/2:227+(index-17937)/2;
        View directory=overlay.bytes;
        auto msg=load_asset(archive,mods,diggins(index)?25615:index==17945?25635:unicorn(index)?25611:village(index)?25619:falldust(index)?25607:tohai(index)?25599:blackMarket(index)?25603:portMarley(index)?25583:eisengrad(index)?25587:angelia(index) || index==17515?25579:desert?25595:25631);
        View data=msg.bytes;
        size_t begin=word(data,20),end=word(data,8)>3?word(data,24):data.size();
        valid(begin<=end && end<=data.size());
        const bool marieReturn=((index==17937 && (stage==213 || stage==214 || stage>=249)) || (index==17939 && (stage==214 || stage>=249))) && party;
        unsigned yardVariant=0;
        if(marieReturn) {
            // FMAP_getMapAreaNo and TMAP func_0053D0F0. For map 227 the
            // last threshold strictly below progress selects the 0x5f bank.
            auto tm=load_asset(archive,mods,6);
            constexpr unsigned base=0x516a80, areas=0x58ae20-base, table=0x58ccd8-base;
            valid(get<uint16_t>(tm.bytes,areas+14*2)<=mapId && get<uint16_t>(tm.bytes,areas+15*2)>mapId);
            for(unsigned v=0;v<6;++v) {
                int threshold=get<int16_t>(tm.bytes,table+12*12+2*v);
                if(threshold>=0 && threshold<int(stage)) yardVariant=v;
            }
            valid(yardVariant==(stage>=249?5:4));
        }
        for(unsigned j=9;j<count;++j) {
            auto npc=member(j);
            if(word(npc,0)!=0x43504e) continue;
            size_t markers=52+172ull*get<uint16_t>(npc,48);
            for(unsigned k=0;k<get<uint16_t>(npc,50);++k) {
                auto rec=slice(npc,markers+28ull*k,28);
                room.markers.push_back({get<uint16_t>(rec,0),{real(rec,4),real(rec,8),real(rec,12)},real(rec,20)});
            }
            for(unsigned k=0;k<get<uint16_t>(npc,48);++k) {
                auto n=slice(npc,52+172ull*k,172);
                FieldObject obj{};
                obj.id=get<uint16_t>(n,2);
                if((diggins(index) && obj.id>=2105 && obj.id<=2114) || (village(index) && obj.id>=2115 && obj.id<=2118) || (index==17945 && obj.id>=2145 && obj.id<=2149)) {
                    field_object(room,archive,mods,n);
                    continue;
                }
                // FMAP map E3 updates the eye light of 0x401, unit slot zero.
                // Its second NPC group has no dialogue or interaction radius.
                if(index==17937 && obj.id==0x401) {
                    dock={real(n,24),real(n,28),real(n,32)};
                    dockYaw=real(n,40);
                    parked=true;
                    continue;
                }
                if(index==17793 && (stage==105 || stage==118) && obj.id==11) {
                    obj.pos={real(n,24),real(n,28),real(n,32)};
                    obj.yaw=real(n,40);
                    obj.modelFile=19796; obj.idleFile=21558;
                    room.objects.push_back(obj);
                    room.contact={{obj.pos.x+real(n,48),obj.pos.y+real(n,52),obj.pos.z+real(n,56)},real(n,20),obj.id};
                    continue;
                }
                if((index==17899 && stage<=201 && obj.id==1953) ||
                   (index==17773 && stage==98 && obj.id==1938) || (index==17937 && stage==96 && obj.id==1973) || (index==17581 && stage==87 && obj.id==1923) || (index==17635 && stage==90 && obj.id==1926) ||
                   (index==17673 && obj.id==1929) || (index==17535 && obj.id==1918) || (index==17701 && obj.id==1928)) {
                    room.contact={{real(n,24)+real(n,48),real(n,28)+real(n,52),real(n,32)+real(n,56)},real(n,20),obj.id};
                    continue;
                }
                // CharaHaichiCheck uses the party for these rooms. Scripttj hides
                // Aeon at dawn and Tremmie is absent until the world reunion.
                // CharaHaichiCheck places each party member with a yard NPC.
                // Hal has no entry here. The assisted save only had Fritz and Vargas.
                bool companion=marieReturn && ((obj.id==2 && party->aeonActive()) ||
                    (obj.id==3 && party->companion==2 && !party->fritzAway()) ||
                    (obj.id==4 && party->tremmieJoined()) || (obj.id==10 && party->bazuliJoined()) ||
                    (obj.id==11 && party->vargasJoined()));
                bool visiting=companion || (index==17945 && stage>=198) ||
                    (stage>=179 && ((index==17923 && obj.id==4) || (index==17925 && obj.id==2)));
                if((obj.id<12 && !visiting && !(index==17607 && obj.id==9) && !(index==17535 && obj.id==2)) || obj.id>400) continue;
                for(size_t p=begin;p+20<=end;p+=20)
                    if(get<uint16_t>(data,p)==mapId && get<uint16_t>(data,p+2)==obj.id)
                        obj.message=get<uint16_t>(data,p+(marieReturn?8+2*yardVariant:index==17905 && obj.id==50 &&
                            (stage==208 || stage==209)?10:8));
                // TMAP service registrations, indexed by glb_shop row.
                int facility=facilityRow(index);
                const bool inn=facility>=0 && townFacilities[facility].actor==obj.id;
                if(inn && index!=17939) obj.message=0;
                if(mapId==114 && obj.id==178) { obj.shop=8; obj.message=4443; }
                if(mapId==113 && obj.id==186) { obj.shop=9; obj.message=4431; }
                if(mapId==104 && obj.id==212) { obj.shop=10; obj.message=4455; }
                if(mapId==24 && obj.id==76) { obj.shop=0; obj.message=4335; }
                // SLUS glb_garage + 10/+12, actor and map. Marie shares the inn.
                constexpr unsigned garageNpc[][2]={{100,32},{150,65},{187,115},{209,131},{220,151},{223,170}};
                for(int g=0;g<6;++g)
                    if(obj.id==garageNpc[g][0] && number==garageNpc[g][1]) obj.garage=g;
                if((!obj.message || obj.message==65535) && !inn && obj.garage<0) continue;
                obj.pos={real(n,24),real(n,28),real(n,32)};
                obj.center={obj.pos.x+real(n,48),obj.pos.y+real(n,52),obj.pos.z+real(n,56)};
                obj.yaw=real(n,40);
                obj.radius=real(n,12);
                obj.reach=real(n,20);
                if(companion && !arrival.marker) {
                    // Scripttm 4770..4945 leaves the actors at their last marks.
                    auto mark=[&](unsigned id) {
                        for(auto& m:room.markers) if(m.id==id) return m;
                        throw std::runtime_error("Missing Marie yard marker");
                    };
                    auto m=mark(obj.id==11?4765:obj.id==10?4761:4756+obj.id);
                    obj.center=obj.pos=m.pos;
                    obj.yaw=obj.id==2?0.f:obj.id==3?-3*DirectX::XM_PI/4:
                            obj.id==4?-DirectX::XM_PIDIV2:m.yaw;
                    if(obj.id==11) {
                        auto target=mark(4761).pos;
                        obj.yaw=std::atan2(target.x-obj.pos.x,target.z-obj.pos.z);
                    }
                }
                if((obj.message>=6056 && obj.message<=6058) || obj.message==5981 || (obj.message>=5743 && obj.message<=5747) || (obj.message>=4937 && obj.message<=4939) || (obj.message>=4786 && obj.message<=4790) || (obj.message>=5159 && obj.message<=5177)) {
                    // Readable shelves use NPC interaction volumes, without a visible actor.
                    room.objects.push_back(obj);
                    continue;
                }
                obj.modelFile=19782+get<uint16_t>(n,6)+(obj.id==12?3:0);
                if(companion || diggins(index) || index==17945 || (inn && index!=17939) || unicorn(index) || village(index) || falldust(index) || tohai(index) || blackMarket(index) || angelia(index) || eisengrad(index) || portMarley(index)) {
                    int idle=get<uint16_t>(n,62);
                    if(idle<5000 || idle>=10670) continue;
                    obj.modelFile=get<uint16_t>(directory,0x85306+2*(int(get<uint16_t>(n,6))-324));
                    obj.idleFile=get<uint16_t>(directory,0x88224+2*(idle-10670));
                } else switch(get<uint16_t>(n,62)) {
                case 5022: obj.idleFile=20207; break;
                case 5280: obj.idleFile=20368; break;
                case 5366: obj.idleFile=20437; break;
                case 5371: obj.idleFile=20441; break;
                case 5710: obj.idleFile=20672; break;
                case 6742: obj.idleFile=21642; break;
                default: continue;
                }
                room.objects.push_back(obj);
            }
        }
    }
    if(parked || (index==17599 && stage==144)) {
        // Scripttc 996-1008 selects the hangar display. Use the disc's c005
        // Gundam parts and bake the first idle sample into the town geometry.
        using namespace DirectX;
        constexpr unsigned parts[]{1920,1959,2037,1998,2115,2076};
        auto bay=std::find_if(room.markers.begin(),room.markers.end(),[](auto& m){return m.id==4753;});
        valid((parked || bay!=room.markers.end()) && room.rig.empty() && room.suit.empty());
        if(parked) loadBuild(room,archive,mods,lead?lead->parts.data():nullptr,false,paint,extra);
        else load_suit(room,archive,mods,false,parts);
        auto motion=load_asset(archive,mods,15959);
        auto start=word(motion.bytes,12);
        auto idle=animation(slice(motion.bytes,start,12ull+word(motion.bytes,start+4)));
        auto pos=parked?dock:bay->pos;
        auto root=XMMatrixScaling(.45f,.45f,.45f)*XMMatrixRotationY(parked?dockYaw:bay->yaw)*
                  XMMatrixTranslation(pos.x,pos.y,pos.z);
        std::vector<XMMATRIX> matrices;
        for(auto& bone:room.rig) {
            auto local=XMMatrixIdentity();
            if(bone.track>=0) {
                auto& key=idle.tracks.at(bone.track).front();
                local=XMMatrixRotationQuaternion(XMVectorSet(key.q[0],key.q[1],key.q[2],key.q[3]))*
                      XMMatrixTranslation(key.p.x,key.p.y,key.p.z);
            }
            matrices.push_back(local*(bone.parent<0?root:matrices.at(bone.parent)));
        }
        for(auto& part:room.suit) for(auto tri:part.triangles) {
            for(auto v:{&tri.a,&tri.b,&tri.c}) {
                auto p=XMVector3TransformCoord(XMVectorSet(v->p.x,v->p.y,v->p.z,1),matrices.at(part.bone));
                v->p={XMVectorGetX(p),XMVectorGetY(p),XMVectorGetZ(p)};
                v->r=v->g=v->b=225;
            }
            room.triangles.push_back(tri);
        }
        room.rig.clear();
        room.suit.clear();
    }
    if(room.area>=5 && !storyDungeon(room.area)) {
        valid(found && !room.floor.empty() && !room.triangles.empty());
        room.minimap.entry=room.start;
        return room;
    }
    // DN09 has separate NPC groups for the initial assault and later visits.
    if(room.area==18173 && cleared) room.worldCell=24; // invalidate the cached contact geometry
    if(lostCity(room.area)) room.worldCell=int((stage<<6)|(defeated&63u));
    if(dn25(room.area)) room.worldCell=int((stage<<11)|(defeated&0x7ffu));
    if(room.area==18653) room.worldCell=int(defeated&31u);
    if(room.area==18175) room.worldCell=int(verdeWins);
    if(pirateBase(room.area)) room.worldCell=int(defeated)+(cleared?64:0);
    unsigned group=count-2;
    if(tunnel(room.area)) {
        while(group>8 && word(member(group),0)!=0x43504e) --group;
        room.worldCell=stage>=181?181:180;
    }
    if(room.area==18197) room.worldCell=cleared?33:31;
    if(room.area==18199) room.worldCell=cleared?35:33;
    if(miningBase(room.area)) room.worldCell=int(defeated&0x3fffu)+(cleared?0x4000:0)+(room.area==17999 && stage==73?0x8000:0);
    if(allianceBase(room.area)) room.worldCell=int(defeated&0x7fffu);
    if(wyvern(room.area)) room.worldCell=int(defeated&1023u)+(stage>=130?1024:0);
    if(taiga(room.area)) room.worldCell=int(defeated&63u);
    if(dn11(room.area)) room.worldCell=party && party->dkProgress?4+int((party->dkProgress&15)>>1):0;
    if(dn10(room.area)) room.worldCell=int(defeated&31u)+(cleared?64:0);
    if(fortVerde(room.area) || taiga(room.area) || dn11(room.area) || dn10(room.area) || dn13(room.area)) while(group>10 && word(member(group-1),0)==0x43504e) --group;
    // DN11 A02, stage 247. Group 19 is the inactive 1482 visit.
    if(room.area==18187 && stage>=247 && stage<=255) {
        valid(group==19 && get<uint16_t>(member(group+1),58)==1500);
        ++group;
    }
    // Scriptdm member 1 selects the second NPC group on the siege visit.
    if(dn13(room.area) && room.area<=18205 && stage>=80 && stage<=84) {
        ++group;
        room.worldCell=(siegeCutaway?0x20000:0x10000)+int(defeated);
    }
    if(room.area==18205 && stage>=261 && party) { valid(group==26); group+=2; }
    if(dn13(room.area) && room.area>=18213 && stage>=266 && party)
        room.worldCell=0x40000+int(party->hangarProgress&0x3ffff);
    // Scriptdm member 1 at 38 selects group 2 for the return to Eisengrad.
    if(room.area==18203 && stage>=257 && party) {
        valid(group==20 && get<uint16_t>(member(group+2),58)==1545);
        group+=2;
        room.worldCell=0x30000+int(bool(party->dkProgress&Story::EisengradGuard));
    }
    auto npc = member(group);
    // The second NPC group contains the return patrols. Keep the base group
    // for chests, markers and door data, suppress its earlier encounters.
    if(stage>=249 && party && (room.area==18175 || room.area==18181)) {
        bool verde=room.area==18175;
        auto extraGroup=member(group+1);
        unsigned count=verde?5:6;
        if(verde?party->diVariable()==225:party->djVariable()==236) {
            for(unsigned i=0;i<count;++i) {
                auto actor=slice(extraGroup,52+172*i,172);
                unsigned id=get<uint16_t>(actor,6);
                valid(id==(verde?1454:1468)+i);
                if(party->dkProgress&fortressBit(id)) continue;
                room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                    real(actor,20)+real(member(7),64),id});
                encounter_model(room,archive,mods,id,room.defenders.back().center);
            }
            if(!verde && room.defenders.empty()) {
                auto actor=slice(extraGroup,52+172*6,172);
                valid(get<uint16_t>(actor,6)==1474);
                room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),1474};
            }
        }
        room.worldCell=256+int(party->dkProgress>>5);
    }
    // Scriptdi adds actor 1453 without removing the save station in group 17.
    if(room.area==18173 && stage>=249 && party && party->diVariable()==222) {
        auto actor=slice(member(group+1),52,172);
        valid(get<uint16_t>(actor,6)==1453);
        room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),1453};
    }
    if(miningBase(room.area) || taiga(room.area) || dn11(room.area) || dn10(room.area)) {
        size_t markers=52+172ull*get<uint16_t>(npc,48);
        for(unsigned k=0;k<get<uint16_t>(npc,50);++k) {
            auto rec=slice(npc,markers+28ull*k,28);
            room.markers.push_back({get<uint16_t>(rec,0),{real(rec,4),real(rec,8),real(rec,12)},real(rec,20)});
        }
    }
    valid(word(npc, 0) == 0x43504e && !room.floor.empty() && !room.triangles.empty());
    for (unsigned j=0;j<get<uint16_t>(npc,48);++j) {
        auto actor=slice(npc,52+172ull*j,172);
        unsigned model=get<uint16_t>(actor,6);
        if (((model>=2000 && model<2690) || (model>=2700 && model<2778)) &&
            !(get<uint16_t>(actor,4)&0x8000)) {
            field_object(room,archive,mods,actor);
            auto& prop=room.objects.back();
            prop.reach+=real(member(7),64);
            prop.radius+=real(member(7),64);
        }
        if((room.area==18135 && model==1203) || (dn23(room.area) && model==1229) || (room.area==18651 && model==1230) || (room.area==18663 && model==1231)) {
            field_object(room,archive,mods,actor);
            auto& sw=room.objects.back();
            sw.reach+=real(member(7),64);
            // FMAP_ChkID kind 12 loads FMeg064, AFS 0x637c.
            auto data=load_asset(archive,mods,0x637c);
            auto mdl=View(data.bytes).subspan(word(data.bytes,12));
            auto ids=load_textures(room,child(slice(mdl,132,word(mdl,124)),22));
            auto body=child(slice(mdl,132+word(mdl,124),word(mdl,128)),16);
            add_clump(room,body,ids,DirectX::XMMatrixRotationY(sw.yaw)*
                      DirectX::XMMatrixTranslation(sw.pos.x,sw.pos.y,sw.pos.z));
        }
        if(lostCity(room.area) && cityFight(model)) {
            if(siegeCutaway || (defeated&cityBit(model))) continue;
            // Contact volumes use NPC offsets. Keep the diamond at its actor origin.
            room.defenders.push_back({{real(actor,24)+real(actor,48),real(actor,28)+real(actor,52),
                                       real(actor,32)+real(actor,56)},real(actor,20)+real(member(7),64),model});
        }
        if(room.area==18167 && model==1407) {
            if(stage!=204) continue;
            room.contact={{real(actor,24)+real(actor,48),real(actor,28)+real(actor,52),
                           real(actor,32)+real(actor,56)},real(actor,20)+real(member(7),64),model};
        }
        if(dn25(room.area) && model>=1778 && model<=1789) {
            if(model==1778 && stage==189) {
                room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
                encounter_model(room,archive,mods,model,room.contact.center);
            } else if(dn25Fight(model) && stage>=(model<1783?190u:191u) && !(defeated&dn25Bit(model))) {
                room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                                          real(actor,20)+real(member(7),64),model});
                encounter_model(room,archive,mods,model,room.defenders.back().center);
            }
            continue;
        }
        if(dn23(room.area) && (model==1738 || model==1739)) {
            if(!cleared) room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
            continue;
        }
        if (model<1300 || model>=0x779 || (get<uint16_t>(actor,4)&0x8000)) continue;
        if(room.area==18023 && model==1337) {
            if(stage!=133) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                                      real(actor,20)+real(member(7),64),model});
        }
        if(tunnel(room.area) && model==1377 && stage==180)
            room.contact={{real(actor,24)+real(actor,48),real(actor,28)+real(actor,52),real(actor,32)+real(actor,56)},
                          real(actor,20)+real(member(7),64),model};
        if(allianceBase(room.area) && allianceFight(model)) {
            if(defeated&allianceBit(model)) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                real(actor,20)+real(member(7),64),model});
        }
        if(wyvern(room.area) && ravineFight(model)) {
            if((model==1347 && stage>=130) || (defeated&(1u<<(model-1338)))) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                                      real(actor,20)+real(member(7),64),model});
        }
        if(dn13(room.area) && room.area>=18213 && (hangarPatrol(model) || model==1561) && stage>=266 && party) {
            if(party->hangarProgress&hangarBit(model)) continue;
            // func_00524C68 touches pos + ofs. Keep the visible model at pos.
            room.defenders.push_back({{real(actor,24)+real(actor,48),real(actor,28)+real(actor,52),
                                       real(actor,32)+real(actor,56)},
                                      real(actor,20)+real(member(7),64),model});
        }
        if(room.area==18203 && model==1545 && party && stage>=257) {
            if(party->dkProgress&Story::EisengradGuard) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                                      real(actor,20)+real(member(7),64),model});
        }
        if(dn13(room.area) && siegeFight(model)) {
            if((defeated&siegeBit(model)) || (model>=1532 && !(defeated&Story::siegeActive))) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                real(actor,20)+real(member(7),64),model});
        }
        if(room.area==18203 && model==1539 && (siegeCutaway || stage!=83 || (defeated&Story::siegeActive))) continue;
        if(room.area==18203 && model==1539 && stage==83)
            room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
        if(room.area==18197 && model==1524) {
            if(stage==80) room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
            continue;
        }
        if((room.area==18197 && model==1522) || (room.area==18199 && model==1523)) {
            if(cleared) continue;
            room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
        }
        if(miningBase(room.area)) {
            if(mineFight(model) || (model==1335 && stage==73)) {
                if(model!=1335 && (defeated&mineBit(model))) continue;
                room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                    real(actor,20)+real(member(7),64),model});
            } else if(model==1330 || model==1320) {
                if((model==1330 && cleared) || (model==1320 && stage>=73)) continue;
                room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
                continue;
            } else if(model==1335) continue;
        }
        if(dn11(room.area)) {
            if((model==1497 && party && !party->dkProgress) || (model==1500 && stage==247 && party && !(party->dkProgress&Story::RavenDefeated)))
                room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
            if(dn11Fight(model)) {
                // Skip the shared encounter_model call as well as the contact.
                if(!party || !party->dkProgress || (party->dkProgress&roadBit(model))) continue;
                room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                    real(actor,20)+real(member(7),64),model});
            }
        }
        if(room.area==18195 && model==1502 && stage>=249 && party && party->dlVariable()==241)
            room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
        if(room.area==18193 && taigaFight(model)) {
            if(stage>=249 && party && (party->dkProgress&fortressBit(model))) continue;
            if(defeated&(1u<<(model-1503))) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                real(actor,20)+real(member(7),64),model});
        }
        if(dn10(room.area) && model>=1462 && model<=1467) {
            if(stage>=249) continue;
            if(model==1462 ? cleared : (defeated&(1u<<(model-1463)))) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                real(actor,20)+real(member(7),64),model});
        }
        if(pirateBase(room.area) && model>=1352 && model<=1358) {
            if(model==1352) {
                if(!cleared || (defeated&128u)) continue;
            } else if((cleared && (model==1356 || model==1358)) || (defeated & (1u<<(model-1353)))) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                real(actor,20)+real(member(7),64),model});
        }
        if(room.area==18653 && ((model==1767 && (stage==109 || stage==110)) ||
                               (model==1769 && stage==111))) {
            room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),model};
        }
        if(room.area==18653 && dn24Fight(model)) {
            if(defeated&(1u<<(model-1764))) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                real(actor,20)+real(member(7),64),model});
        }
        if(room.area==18175 && model>=1439 && model<=1443) {
            if(stage>=249) continue;
            if(verdeWins & (1u<<(model-1439))) continue;
            room.defenders.push_back({{real(actor,24),real(actor,28),real(actor,32)},
                real(actor,20)+real(member(7),64),model});
        }
        if(fortVerde(room.area) && model==1452) {
            if(cleared || stage>=247) continue;
            room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),1452};
        }
        if(model==1300 && moonArk(room.area)) {
            if(cleared) continue;
            room.contact={{real(actor,24),real(actor,28),real(actor,32)},real(actor,20)+real(member(7),64),1300};
        }
        if(cleared && model==1622) continue;
        encounter_model(room,archive,mods,model,{real(actor,24),real(actor,28),real(actor,32)});
    }
    if (room.area == 3 && !cleared) {
        // BMAP touch test. Player entry 0x44c supplies the additional radius.
        auto self = member(7);
        valid(word(self,0) == 0x43504e && get<uint16_t>(self,48) && get<uint16_t>(self,58) == 0x44c);
        auto actor = slice(npc,52,172);
        valid(get<uint16_t>(npc,48) == 1 && get<uint16_t>(actor,0) == 1 &&
              get<uint16_t>(actor,2) == 0x656 && get<uint16_t>(actor,6) == 0x656);
        room.contact = {{real(actor,24)+real(actor,48),real(actor,28)+real(actor,52),
                         real(actor,32)+real(actor,56)},real(actor,20)+real(self,64),get<uint16_t>(actor,6)};
    }
    size_t markers = 52 + 172ull * get<uint16_t>(npc, 48);
    for (unsigned i = 0; i < get<uint16_t>(npc, 50); ++i) {
        auto rec = slice(npc, markers + i * 28, 28);
        Marker marker{get<uint16_t>(rec, 0), {real(rec, 4), real(rec, 8), real(rec, 12)}, real(rec, 20)};
        room.markers.push_back(marker);
        if (!found && marker.id == arrival.marker) {
            room.start = marker.pos;
            room.yaw = marker.yaw;
            found = true;
        }
    }
    // Scriptb20 requests 1498, a road marker absent from the courtyard.
    // BMAP func_0052A3B8 returns NULL, leaving the initial zero transform.
    if(!found && room.area==18187 && stage==247 && arrival.marker==1498 &&
       party && (party->dkProgress&Story::RavenDefeated)) {
        room.start={};
        room.yaw=0;
        found=true;
    }
    room.minimap.entry=room.start;
    if (found) return room;
    throw std::runtime_error("Missing G System 01 arrival marker " + std::to_string(arrival.marker));
}
} // namespace field
