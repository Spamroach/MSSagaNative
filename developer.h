#pragma once
#include "field_scene.h"
#include <algorithm>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <set>

namespace dev {
enum Mode { Off, Map, Battle, Scene, Music, Effect, StoryTest, Camera };
inline constexpr const wchar_t* names[]={L"Off",L"Map explorer",L"Battle simulator",L"Cutscene viewer",L"Music and jingles",L"Sound effects",L"Story stage",L"Battle camera"};
struct Request {
    int mode=Off, id=0, option=0, party=0;
    bool probe=false;
    bool field() const { return mode==Map || mode==StoryTest; }
};
inline Request request;
struct Choice { int id; std::wstring text; };
inline unsigned half(const Bytes& b,size_t p) { return b.at(p)|(unsigned(b.at(p+1))<<8); }
inline unsigned word(const Bytes& b,size_t p) { return half(b,p)|(half(b,p+2)<<16); }
// Read exports directly from the unrelocated SN Systems module. Never execute guest code.
inline unsigned symbol(const Bytes& b,std::string_view name) {
    if(word(b,0)!=0x31524e53 || word(b,44)!=b.size()) throw std::runtime_error("Invalid SNR1 test module");
    for(size_t i=0,p=word(b,12);i<word(b,16);++i,p+=12) {
        size_t n=word(b,p);
        if(b.at(p+10)==2 && n<b.size() && name.size()<b.size()-n && !b[n+name.size()] &&
           std::equal(name.begin(),name.end(),b.begin()+n) && word(b,p+4)<b.size()) return word(b,p+4);
    }
    throw std::runtime_error("Missing developer export "+std::string(name));
}
inline std::array<uint16_t,5> team(const Bytes& data,unsigned id) {
    if(id>=half(data,28)) throw std::runtime_error("Unknown formation");
    std::array<uint16_t,5> result{};
    for(int i=0;i<5;++i) result[i]=uint16_t(half(data,2796+20*half(data,26)+12*id+2+2*i));
    return result;
}
// HAICHI names are (relocated string pointer, map number). Some numbers
// are absent, so join by map number, never the row index.
inline void mapNames(std::vector<Choice>& out,const Bytes& b) {
    size_t files=symbol(b,"FMAP_glb_map2fileId"),namesAt=symbol(b,"num2mapname");
    auto reloc=word(b,4);
    for(size_t j=0;j<word(b,8);++j) {
        size_t p=reloc+12*j, off=word(b,p);
        if(off<namesAt || off>=namesAt+710*8 || (off-namesAt)%8 || word(b,p+4)!=2) continue;
        unsigned number=word(b,off+4);
        if(number>=657) continue;
        unsigned file=half(b,files+number*2);
        unsigned area=file==17355?4:file==17937?5:file==17669?6:file==18647?7:
            file==18407?1:file==18409?2:file==18411?3:file;
        auto it=std::find_if(out.begin(),out.end(),[&](auto& t){return unsigned(t.id)==area;});
        if(it==out.end()) continue;
        std::wstring code;
        for(size_t q=word(b,p+8);b.at(q) && code.size()<32;++q)
            if(b[q]>32 && b[q]<127) code+=wchar_t(b[q]);
        auto split=code.find_last_of(L'_');
        if(split!=code.npos) code.erase(0,split+1);
        it->text+=std::format(L"   /   {} ({})",code,number);
    }
}
inline std::vector<Choice> choices(int mode,const std::filesystem::path& archive) {
    std::vector<Choice> out;
    if(mode==Map || mode==StoryTest) {
        out={{4,L"World map   /   G System 01 coast"},{1,L"G System 01   /   Room 1"},{2,L"G System 01   /   Room 2"},{3,L"G System 01   /   Room 3"},{5,L"Orphanage"},{6,L"Desert town"},{7,L"Ravine"}};
        for(unsigned a=17489;a<=18665;a+=2) {
            if(!field::isTown(a) && !storyDungeon(a)) continue;
            auto group=field::angelia(a)?L"Angelia":field::eisengrad(a)?L"Eisengrad":field::tohai(a)?L"Tohai":
                field::portMarley(a)?L"Port Marley":field::blackMarket(a)?L"Black Market":field::unicorn(a)?L"Unicorn Headquarters":field::village(a)?L"Abandoned Village":field::falldust(a)?L"Falldust":
                miningBase(a)?L"Mining base":fortVerde(a)?L"Fort Verde":moonArk(a)?L"Moon Ark":taiga(a)?L"Taiga":
                dn25(a)?L"G System 04":tunnel(a)?L"Underground Tunnel":allianceBase(a)?L"Alliance base":pirateBase(a)?L"Pirate base":wyvern(a)?L"Wyvern":field::isTown(a)?L"Town interior":L"Dungeon";
            out.push_back({int(a),std::format(L"{}   /   {}",group,a)});
        }
        if(std::filesystem::is_regular_file(archive)) mapNames(out,load_asset(archive,{},8).bytes);
    } else if(mode==Scene) {
        for(int i=0;i<=49;++i) if(i!=30 && i!=48) {
            auto label=i<=3?L"Opening":i<=7?L"G System 01":i<=10?L"Marie":i==11?L"Orphanage fire":i<=14?L"Orphanage":
                i<=18?L"Moon Ark":i==19?L"Bedroom":i<=21?L"Fort Verde":i==22?L"Zock":i==23?L"System 02":i==24?L"Xamel":
                i<=27?L"Hal rescue":i<=29?L"Gaw":i==40?L"Alliance base":i==46?L"Diggins broadcast":i==47?L"Gaw arrival":i==49?L"DN11 courtyard":L"Story";
            out.push_back({i,std::format(L"{:02}   /   {}",i,label)});
        }
    } else if(mode==Camera) {
        auto b=load_asset(archive,{},9).bytes;
        symbol(b,"SEC_StartCameraTest");
        for(int i=0;i<360;++i) {
            auto p=0xf6648+44*i;
            unsigned file=half(b,p);
            if(file==65535 || !file) continue;
            out.push_back({i,std::format(L"Shot {:03}   /   {}   /   {} frames",i,half(b,p+2)?L"Relative":L"World",word(b,p+40))});
        }
    } else if(mode==Battle) {
        auto data=load_asset(archive,{},17356).bytes;
        size_t pos=word(data,12+12*4);
        if(word(data,pos)!=0x434e45) throw std::runtime_error("Invalid world encounter table");
        Bytes enc(data.begin()+pos,data.end());
        std::set<unsigned> teams;
        for(unsigned j=0;j<10*half(enc,26);++j) {
            auto t=half(enc,2796+2*j);
            if(t!=65535) teams.insert(t);
        }
        for(auto t:teams) {
            std::wstring members;
            for(auto n:team(enc,t)) members+=n==65535?L"  -":std::format(L"  {}",n);
            out.push_back({int(t),std::format(L"Team {:03}   /  {}",t,members)});
        }
    } else if(mode==Music || mode==Effect) {
        auto b=load_asset(archive,{},10).bytes;
        // English labels keyed to SndTest nameTbl, including silent placeholders.
        static constexpr const wchar_t* tracks[]={
            L"Opening", L"Early field", L"Late field", L"Sky", L"Moon",
            L"Home town", L"Port", L"Military city", L"Pirate hideout", L"Desert town",
            L"Chinese town", L"American town", L"Underground city", L"Hidden village", L"Arena",
            L"Old military facility", L"Eisengrad army", L"Guardians", L"Forest", L"Cave",
            L"Mountains", L"Snowy mountains", L"Legacy of the past", L"Fort assault", L"Base showdown",
            L"Danger zone", L"Unknown base", L"Moon base", L"Moon depths", L"Normal battle",
            L"Midboss", L"Boss", L"Eisengrad army", L"Black Gundam", L"Final battle I",
            L"Final battle II", L"Event battle", L"Victory I", L"Victory II", L"Game over",
            L"Midgame field", L"Title", L"Credits", L"Peace", L"Fun",
            L"Joy", L"Sadness", L"Farewell", L"Foreboding", L"Battle begins",
            L"Rival A", L"Rival B", L"Approaching fear", L"Emergency", L"Briefing",
            L"Nightmare", L"Memories", L"Everyday scene", L"Ending", L"Sage's house",
            L"Flashback", L"Music", L"Music", L"Music", L"Music",
            L"Music", L"Music", L"Music", L"Music", L"Inn",
            L"Key item", L"Party member", L"Quest complete",
        };
        static constexpr const wchar_t* effects[]={
            L"Cursor", L"Confirm", L"Cancel", L"Warning", L"Equip part",
            L"Level up", L"Credits", L"Save or load complete", L"Communication point", L"Battle start",
            L"Tristan footsteps", L"Wooden door", L"Metal door", L"Automatic door", L"Dungeon chest",
            L"Item received", L"Suit footsteps", L"Suit hover loop", L"Machine gun", L"Shotgun",
            L"Missile", L"Bazooka", L"Beam pistol", L"Beam rifle", L"Beam cannon",
            L"Slash", L"Thrust", L"Heat rod", L"Suit technique", L"Impact explosion",
            L"Impact", L"Slash hit", L"Thrust hit", L"Heat rod short", L"Melee hit",
            L"Defeat explosion", L"Ranged guard", L"Melee guard", L"Stat boost", L"Stat loss",
            L"Recovery", L"Suit drive", L"Suit landing", L"Charge", L"EN recovery",
            L"HP recovery", L"Revive", L"Bomb hit", L"Acid hit", L"Heat hit",
            L"Short circuit", L"Shock hit", L"Stun hit", L"Confusion", L"Open menu",
            L"Manor door", L"Town chest", L"Large suit attack", L"Elevator running", L"Elevator stop",
            L"Suit elevator loop", L"Suit elevator stop", L"Cut in", L"Cut out", L"Advance dialogue",
            L"Guard effect",
        };
        unsigned files=symbol(b,"sndFileTbl");
        if(mode==Music) for(int i=1;i<=72;++i) {
            auto file=half(b,files+2*i);
            if(file!=65535) out.push_back({i,std::format(L"{:02}   /   {}   /   AFS {}",i,tracks[i],file)});
        } else for(int i=252;i<=317;++i) {
            bool silent=i==272 || i==279 || i==285 || i==288 || i==289 || i==294;
            out.push_back({i,std::format(L"0x{:03X}   /   {}{}",i,effects[i-252],silent?L" (silent)":L"")});
        }
    }
    return out;
}
inline void validate(const std::filesystem::path& archive) {
    auto& r=request;
    if(!r.mode) return;
    auto list=choices(r.mode,archive);
    if(std::none_of(list.begin(),list.end(),[&](const Choice& c){return c.id==r.id;}) ||
       ((r.mode==Battle || r.mode==Camera) && (r.option<1 || r.option>7 || r.party<0 || r.party>2)) ||
       (r.mode==StoryTest && (r.option<1 || r.option>156))) throw std::runtime_error("Invalid developer test selection");
    if(r.field()) symbol(load_asset(archive,{},8).bytes,"FMAP_haichi");
    if(r.mode==Battle) {
        auto b=load_asset(archive,{},9).bytes;
        symbol(b,"STST_StartSentoTest"); symbol(b,"SEC_StartCameraTest");
    }
    if(r.mode==Music || r.mode==Effect) symbol(load_asset(archive,{},10).bytes,"SndTest_Start");
}
}
