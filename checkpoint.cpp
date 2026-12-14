#define NOMINMAX
#include <windows.h>
#include "checkpoint.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <bit>
#include <cstring>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>

namespace fs = std::filesystem;
namespace {
// Windows x64, little endian. The signature includes format version and map ID.
constexpr char signatures[][12] = {"MSPC1-01CF", "MSPC1-01D0", "MSPC1-01D1", "MSPC1-0000", "MSPC1-00E3"};
// DN01A01..14 are consecutive MAP IDs beginning at 236.
void mapTag(char (&tag)[12],unsigned area) {
    int facility=facilityRow(area);
    if(facility<0 && !storyDungeon(area)) {
        std::memcpy(tag,signatures[area-1],sizeof tag);
        return;
    }
    std::memcpy(tag,"MSPC1-0000",11);
    unsigned id=facility>=0?townFacilities[facility].map:dn25(area)?583+(area-18657)/2:dn24(area)?579+(area-18647)/2:dn23(area)?575+(area-18639)/2:236+(area-17953)/2; // DN09 starts at MAP 346.
    for(int k=9;k>=6;--k,id>>=4) tag[k]="0123456789ABCDEF"[id&15];
}
struct Record {
    char tag[12], name[12];
    float x, y, z, yaw, facing;
    float pitch, distance;
    uint32_t hash;
};
static_assert(sizeof(Record) == 56 && offsetof(Record, hash) == 52);
uint32_t checksum(const Record& r, size_t length = sizeof(Record) - sizeof(uint32_t)) {
    auto bytes = reinterpret_cast<const unsigned char*>(&r);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < length; ++i)
        h = (h ^ bytes[i]) * 16777619u;
    return h;
}
static_assert(sizeof(FieldInventory)==96+983);
uint32_t saveHash(const Record& r,const FieldInventory& inventory,const Story* story=nullptr,size_t length=sizeof(Story)) {
    auto h=checksum(r);
    for(auto byte:inventory.flags) h=(h^byte)*16777619u;
    for(auto byte:inventory.items) h=(h^byte)*16777619u;
    if(story) for(size_t i=0;i<length;++i) h=(h^reinterpret_cast<const uint8_t*>(story)[i])*16777619u;
    return h;
}
bool valid(const Checkpoint& c,bool legacy=false,bool beforeDom=false,bool beforeLiFang=false) {
    auto& s=c.story;
    if((s.fortressCampaign() && s.stage>=248) && !(s.dkProgress&Story::RavenDefeated)) return false;
    if((s.stage==250 || s.stage==253) && s.clearedForts()<2) return false;
    if((s.stage==255 || s.stage==256 || s.stage==257 || s.stage==261 || s.stage==266 || s.stage==269) && s.clearedForts()!=4) return false;
    if((s.stage>=258 && s.stage<=260) || (s.stage>=261 && !(s.dkProgress&Story::EisengradGuard))) return false;
    if(s.stage==267 || s.stage==268 || ((s.stage>=269)!=bool(s.hangarProgress&hangarBit(1561)))) return false;
    if(s.hangarProgress && (s.stage<266 || (s.hangarProgress&~Story::hangarMask))) return false;
    if(s.dkProgress && (!s.fortressCampaign() || !(s.dkProgress&1u) ||
       (s.dkProgress>>29) || ((s.dkProgress&Story::EisengradGuard) && s.stage<257) || ((s.dkProgress&Story::VerdeScene) && !(s.dkProgress&Story::VerdeWarning)) ||
       ((s.dkProgress&Story::ReznerDefeated) && (s.dkProgress&0x3f000u)!=0x3f000u) ||
       ((s.dkProgress&Story::AkterDefeated) && (s.dkProgress&0xfc0010u)!=0xfc0010u) ||
       ((s.dkProgress&Story::VerdeDefeated) && (s.dkProgress&0xf80u)!=0xf80u) ||
       ((s.dkProgress&0xf80u) && !(s.dkProgress&Story::VerdeScene)) ||
       ((s.dkProgress&0x3f000u) && !(s.dkProgress&Story::Ambush)) ||
       (s.dkProgress>15 && s.stage<249))) return false;
    if(!s.fortressCampaign() && s.gawBerth!=Story{}.gawBerth) return false;
    auto [gx,gy,gz]=s.gawBerth;
    if(!(gx>=0 && gx<8400 && gz>=0 && gz<4800 && gy>=-99999 && gy<=99999)) return false;
    if(s.system04Wins & ~0x7ffu || (s.stage<190 && s.system04Wins) ||
       (s.stage==190 && (s.system04Wins & ~15u)) ||
       ((s.system04Wins & 0x780u)==0x780u)!=(s.stage>=192)) return false;
    if(s.system04Switch>1 || (s.system04Switch && s.stage<188) || (s.stage>=189 && !s.system04Switch)) return false;
    if(s.tunnelDoor>1 || (s.tunnelDoor && s.stage<180)) return false;
    for(int id=0;id<11;++id) {
        uint64_t used=0;
        unsigned positions[5]{};
        for(auto& mount:s.added[id]) {
            if(!mount.valid()) return false;
            if(!mount.item) continue;
            if(id==5 || (id==10 && !s.vargasReturned()) || (id==9 && !s.bazuliJoined()) || (used&(uint64_t(1)<<(mount.origin-1))) ||
               s.reservedGear(mount.item)>c.inventory.items[mount.item] ||
               ++positions[mount.position]>(mount.position==1?2u:1u)) return false;
            used|=uint64_t(1)<<(mount.origin-1);
        }
        for(int k=0;k<6;++k) if(auto cell=s.layout[id][k]) {
            if(cell>64 || (used&(uint64_t(1)<<(cell-1)))) return false;
            used|=uint64_t(1)<<(cell-1);
            if(k>=4 && s.owner[k-4]!=Story::ownerCode(id)) return false;
            auto& b=s.garage.pilot[id];
            if(k<4 && b.present() && (b.templateId()==SuitBuild::fromStock || (b.detached()&(1u<<k)))) return false;
        }
    }
    if(!s.garage.valid() || (s.garage.sniperSlot && !s.sniperStored()) ||
       (s.garage.gundamSlot && !s.gundamStored())) return false;
    // Retail maxima: 1100 body, 400 legs, four 400 options, 960 HP tuning.
    for(size_t i=0;i<s.suitNames.size();++i) {
        const auto& colors=s.paint[i];
        for(size_t j=0;j<colors.size();++j)
            if(colors[j]>=38 || (i>=11 && j>=8 && colors[j])) return false;
        const auto& label=s.suitNames[i];
        if(label==Story::SuitName{} && colors==Story::Paint{}) continue;
        if(!(i<11?s.garage.pilot[i]:s.garage.stock[i-11]).present()) return false;
        if(label==Story::SuitName{}) continue;
        bool ended=false, visible=false;
        for(unsigned char ch:label) {
            if(!ch) { ended=true; continue; }
            if(ended || !(ch>=32 && ch<=126 || (ch>=0xa1 && ch<=0xa4) || ch==0xde || ch==0xdf)) return false;
            if(ch!=' ') visible=true;
        }
        if(!visible) return false;
    }
    auto hpLimit=[&](int pilot){return s.garage.pilot[pilot].present()?4060:1000;};
    std::array<unsigned,412> fitted{};
    auto owns=[&](const SuitBuild& b) {
        if(b.present()) for(auto id:b.parts) if(id!=SuitBuild::empty && ++fitted[id]>c.inventory.items[id]) return false;
        return true;
    };
    for(auto& b:s.garage.pilot) if(!owns(b)) return false;
    for(auto& b:s.garage.stock) if(!owns(b)) return false;
    for(auto level:s.attackLevel) if(level>8) return false;
    for(auto level:s.mobilityLevel) if(level>8) return false;
    for(auto& g:s.growth) {
        if(g.level>50 || g.high>76) return false;
        for(auto gain:g.gains) if(gain>1000) return false;
    }
    if(s.stage>=135 && wyvern(c.area)) return false;
    if(s.fritzAway() && (!s.reserve || c.inventory.items[933]!=1)) return false;
    if(s.dn24Switch>1 || (s.dn24Switch && s.stage<109) || (s.stage>=110 && !s.dn24Switch)) return false;
    if(s.taigaDoor>1 || (s.taigaDoor && s.stage<148) || s.thirdSlot>7 || (s.thirdSlot==7 && !s.vargasReturned()) || (s.thirdSlot==6 && !s.bazuliJoined()) || (s.thirdSlot==5 && !s.halRejoined()) || (s.thirdSlot==4 && !s.liFangJoined())) return false;
    if(s.stage>=132 && !beforeLiFang) {
        if(s.liFangHp>hpLimit(6) || s.liFangUpgrade>8) return false;
    } else if(s.thirdSlot==4 || s.liFangHp!=0xffff || s.liFangExp || s.liFangUpgrade) return false;
    if(!s.gavengerJoined() && s.thirdSlot==2) return false;
    if(!s.reznerJoined() && s.thirdSlot==3) return false;
    if(s.stage>=81) {
        if(s.reznerHp>hpLimit(7) || s.reznerUpgrade>8 || s.siegeWins>0x7fff) return false;
    } else if(s.reznerHp!=0xffff || s.reznerExp || s.reznerUpgrade || s.siegeWins || s.thirdSlot==3) return false;
    if((s.siegeWins&Story::siegeActive) && s.stage<83) return false;
    if((s.siegeWins&Story::siegeWave) && !(s.siegeWins&Story::siegeActive)) return false;
    if(s.stage>=81 && ((s.siegeWins&Story::siegeWave)==Story::siegeWave)!=(s.stage>=84)) return false;
    if(s.stage>=71 && !beforeDom) {
        if(s.gavengerHp>hpLimit(4) || s.gavengerUpgrade>8) return false;
    } else if(s.gavengerHp!=0xffff || s.gavengerExp || s.gavengerUpgrade || s.thirdSlot==2) return false;
    if(!s.tremmieJoined() && s.thirdSlot==1) return false;
    if(s.stage>=60 && !legacy) {
        if(s.tremmieHp>hpLimit(3) || s.tremmieUpgrade>8) return false;
    } else if(s.tremmieHp!=0xffff || s.tremmieExp || s.tremmieUpgrade || s.thirdSlot) return false;
    if(s.samniaSeen>1 || (s.samniaSeen && s.stage<65)) return false;
    auto flags=c.story.system02;
    if(flags>7 || (flags && c.story.stage<53) || ((flags&Story::ExitDoor) && !(flags&Story::SwitchOn)) ||
       ((flags&Story::SwitchOn) && !(flags&Story::CardDoor))) return false;
    if(c.story.bountyPaid>1 || (c.story.bountyPaid && c.story.stage<52)) return false;
    if(c.story.dockSeen>1 || (c.story.dockSeen && c.story.stage<41)) return false;
    if(c.story.legacyCredits || c.story.credits>Story::maxCredits) return false;
    if(c.story.aeonActive() ? (c.story.aeonHp>hpLimit(1) || c.story.aeonUpgrade>8) :
        (c.story.aeonHp!=0xffff || c.story.aeonExp || c.story.aeonUpgrade)) return false;
    if((s.cityWins & ~(63u|Story::cityCard|Story::citySwitch)) || (s.cityWins && s.stage<205)) return false;
    if(s.worldVisits>3 || ((s.worldVisits&2) && s.stage<198) ||
       ((s.worldVisits==3)!=(s.stage>=199))) return false;
    if(s.vargasReturned() ? (!s.garage.pilot[10].present() || s.vargasHp>hpLimit(10) || s.vargasUpgrade>8) :
        (s.vargasHp!=0xffff || s.vargasUpgrade)) return false;
    if(s.bazuliJoined() ? (s.bazuliHp>hpLimit(9) || s.bazuliUpgrade>8) :
        (s.bazuliHp!=0xffff || s.bazuliUpgrade)) return false;
    if(c.story.stage<25 ? (c.story.halHp!=0xffff || c.story.halExp || c.story.halUpgrade) :
        (c.story.verdeWins!=31 || c.story.halHp>hpLimit(8) || c.story.halUpgrade>8)) return false;
    if(c.story.verdeWins>31 || (c.story.verdeWins && c.story.stage<24)) return false;
    if(c.story!=Story{} && (!c.fullStock || (c.story.stage!=4 && (c.story.stage<6 || (c.story.stage>8 && c.story.stage!=10 && c.story.stage!=12 && c.story.stage!=13 && c.story.stage!=15 && c.story.stage!=16 && c.story.stage!=18 && c.story.stage!=20 && c.story.stage!=22 && c.story.stage!=23 && c.story.stage!=24 && c.story.stage!=26 && c.story.stage!=28 && c.story.stage!=29 && c.story.stage!=30 && c.story.stage!=31 && c.story.stage!=33 && c.story.stage!=35 && c.story.stage!=39 && c.story.stage!=41 && c.story.stage!=44 && c.story.stage!=45 && c.story.stage!=46 && c.story.stage!=47 && c.story.stage!=52 && c.story.stage!=53 && c.story.stage!=54 && c.story.stage!=55 && c.story.stage!=57 && c.story.stage!=60 && c.story.stage!=61 && c.story.stage!=62 && c.story.stage!=64 && c.story.stage!=65 && c.story.stage!=67 && c.story.stage!=69 && c.story.stage!=70 && c.story.stage!=71 && c.story.stage!=73 && c.story.stage!=79 && c.story.stage!=80 && c.story.stage!=81 && c.story.stage!=82 && c.story.stage!=83 && c.story.stage!=84 && c.story.stage!=86 && (c.story.stage<87 || (c.story.stage==93 || c.story.stage==99 || (c.story.stage>100 && c.story.stage!=105 && c.story.stage!=108 && c.story.stage!=109 && c.story.stage!=110 && c.story.stage!=113 && c.story.stage!=118 && c.story.stage!=119 && (c.story.stage<122 || c.story.stage>126) && (c.story.stage<128 || (c.story.stage>133 && c.story.stage!=135 && c.story.stage!=138 && c.story.stage!=139 && c.story.stage!=146 && c.story.stage!=147 && c.story.stage!=148 && c.story.stage!=150 && c.story.stage!=151 && c.story.stage!=153 && c.story.stage!=154 && c.story.stage!=156 && c.story.stage!=157 && c.story.stage!=160 && c.story.stage!=168 && c.story.stage!=169 && c.story.stage!=170 && c.story.stage!=174 && c.story.stage!=176 && c.story.stage!=178 && c.story.stage!=179 && c.story.stage!=180 && c.story.stage!=181 && c.story.stage!=183 && c.story.stage!=187 && c.story.stage!=188 && c.story.stage!=189 && c.story.stage!=190 && c.story.stage!=191 && c.story.stage!=192 && c.story.stage!=194 && c.story.stage!=195 && c.story.stage!=198 && c.story.stage!=199 && c.story.stage!=201 && c.story.stage!=203 && c.story.stage!=204 && c.story.stage!=205 && c.story.stage!=206 && c.story.stage!=208 && c.story.stage!=209 && c.story.stage!=211 && c.story.stage!=213 && c.story.stage!=214 && !c.story.fortressCampaign())))))))) || c.story.companion!=2 || (!c.story.hp && (!c.story.halActive() || !c.story.halHp) && (!c.story.aeonActive() || !s.thirdHp()) && (!c.story.fritzHp || c.story.reserve || c.story.fritzHp==0xffff)))) return false;
    if((c.story.stage>=8 && c.inventory.items[932]!=(c.story.stage>=15?0:1)) || (c.story.stage<8 && c.inventory.items[932])) return false;
    if(c.story.fritzUpgrade>8 || c.story.reserve>1 || (c.story.fritzHp!=0xffff && c.story.fritzHp>hpLimit(2))) return false;
    for(int i=0;i<2;++i) if((s.owner[i]>2 && (s.owner[i]>12 || (s.owner[i]==12 && !s.vargasReturned()) || (s.owner[i]==11 && !s.bazuliJoined()) || s.owner[i]==4 || s.owner[i]==7 || !s.garage.pilot[Story::ownerPilot(s.owner[i])].present())) || (c.story.owner[i] && !c.inventory.items[Story::weapon[i]])) return false;
    if(c.durability>8 || (!c.fullStock && c.durability)) return false;
    for(auto count:c.inventory.items) if(count>99) return false;
    if (!(c.pitch >= -1.15f && c.pitch <= .08f && c.distance >= 15 && c.distance <= 44)) return false;
    if (c.area < 1 || (c.area==5 && s.stage!=213 && !(s.fortressCampaign() && s.stage>=249)) || (c.area>5 && (facilityRow(c.area)>=0?s.stage<6:tunnel(c.area)?s.stage<180:allianceBase(c.area)?(s.stage<156 || (c.area!=18041 && c.area!=18059 && c.area!=18049) || (c.area==18049 && s.stage<168)):wyvern(c.area)?c.story.stage<129:lostCity(c.area)?(c.area!=18135 || s.stage<205):dn25(c.area)?(c.area!=18659 || s.stage<188):dn24(c.area)?(c.area!=18649 || c.story.stage<108):miningBase(c.area)?c.story.stage<70:taiga(c.area)?(c.area!=18195 || c.story.stage<148):dn11(c.area)?(c.area!=18189 || !s.fortressCampaign()):dn10(c.area)?c.story.stage<6:dn23(c.area)?(c.story.stage<6 || (c.area>=18643 && !(flags&Story::CardDoor)) || (c.area==18645 && !(flags&Story::ExitDoor))):pirateBase(c.area)?c.story.stage<45:dn13(c.area)?(c.story.stage<31 || (c.area>18197 && c.story.stage<33)):fortVerde(c.area)?c.story.stage<23:(!moonArk(c.area) || c.story.stage<16))) || (c.area==4 && c.story.stage<6) || c.pilot.empty() || c.pilot.size() > 12 ||
        c.pilot.find_first_not_of(' ') == std::string::npos ||
        std::any_of(c.pilot.begin(), c.pilot.end(), [](unsigned char b){ return b < 32; }))
        return false;
    for (float v : {c.x, c.y, c.z, c.yaw, c.facing})
        if (!std::isfinite(v) || std::abs(v) > 1e6f) return false;
    return true;
}
}

SaveSlot::SaveSlot(bool smoke) : temporary(smoke) {
    if (smoke) {
        auto dir = fs::temp_directory_path() / ("MSSaga-test-" + std::to_string(std::random_device{}()));
        if (!fs::create_directory(dir)) throw std::runtime_error("Cannot isolate save test");
        file = dir / "checkpoint.sav";
    } else if (char* dir = SDL_GetPrefPath("MSSaga", "MSSagaPC")) {
        file = fs::path(reinterpret_cast<const char8_t*>(dir)) / "checkpoint.sav";
        SDL_free(dir);
    }
}
SaveSlot SaveSlot::entry(unsigned card,unsigned index) const {
    if(card>=2 || index>=16) throw std::out_of_range("Memory card entry");
    // Preserve existing checkpoints as card 1, file 01.
    if(file.empty() || (!card && !index)) return SaveSlot(file);
    return SaveSlot(file.parent_path()/("card"+std::to_string(card+1)+"-file"+std::to_string(index+1)+".sav"));
}
SaveSlot::~SaveSlot() {
    if (!temporary) return;
    std::error_code ec;
    for(unsigned c=0;c<2;++c) for(unsigned i=0;i<16;++i)
        fs::remove(entry(c,i).path(),ec);
    fs::remove(file.parent_path(), ec);
}
bool SaveSlot::write(const Checkpoint& c) const {
    if (file.empty() || !valid(c)) return false;
    Record r{{}, {}, c.x, c.y, c.z, c.yaw, c.facing, c.pitch, c.distance, 0};
    mapTag(r.tag,c.area);
    // V6/V7 include the starting stock. Byte 11 was reserved after the map tag.
    r.tag[4] = c.fullStock ? (c.mapCamera?'7':'6') : (c.mapCamera?'5':'4');
    r.tag[11]=char(c.durability);
    std::copy(c.pilot.begin(), c.pilot.end(), r.name);
    bool extended=c.story!=Story{};
    bool hasTp=c.story.spentTp!=Story{}.spentTp;
    bool hangar=c.story.hangarProgress!=0;
    bool road=c.story.dkProgress!=0;
    bool berth=c.story.fortressCampaign();
    bool city=c.story.cityWins!=0;
    bool visits=c.story.worldVisits!=0;
    bool returned=c.story.vargasReturned();
    bool escaping=c.story.stage>=190;
    bool recruited=c.story.bazuliJoined();
    bool named=c.story.suitNames!=Story{}.suitNames || c.story.paint!=Story{}.paint;
    bool equipped=c.story.added!=Story{}.added;
    bool positioned=c.story.tunnelDoor || c.story.layout!=Story{}.layout;
    bool builds=c.story.garage!=Garage{};
    bool grown=c.story.menuRng!=1 || c.story.attackLevel!=Story{}.attackLevel || c.story.mobilityLevel!=Story{}.mobilityLevel ||
        c.story.growth!=Story{}.growth || c.story.otherExp!=Story{}.otherExp;
    size_t storyBytes=hangar?sizeof(Story):road?offsetof(Story,hangarProgress):berth?offsetof(Story,dkProgress):city?offsetof(Story,gawBerth):visits?offsetof(Story,cityWins):returned?offsetof(Story,worldVisits):escaping?offsetof(Story,vargasHp):recruited?offsetof(Story,system04Wins):named?offsetof(Story,bazuliHp):equipped?offsetof(Story,suitNames):positioned?offsetof(Story,added):builds?offsetof(Story,layout):grown?offsetof(Story,garage):hasTp?offsetof(Story,growth):offsetof(Story,spentTp);
    if(extended) r.tag[4]=hangar?(c.mapCamera?'9':'8'):road?(c.mapCamera?'z':'y'):berth?(c.mapCamera?'x':'w'):city?(c.mapCamera?'v':'u'):visits?(c.mapCamera?'t':'s'):returned?(c.mapCamera?'r':'q'):escaping?(c.mapCamera?'p':'o'):recruited?(c.mapCamera?'n':'m'):named?(c.mapCamera?'l':'k'):equipped?(c.mapCamera?'j':'i'):positioned?(c.mapCamera?'h':'g'):builds?(c.mapCamera?'f':'e'):grown?(c.mapCamera?'d':'c'):hasTp?(c.mapCamera?'b':'a'):(c.mapCamera?'Z':'Y');
    r.hash = saveHash(r,c.inventory,extended?&c.story:nullptr,storyBytes);
    auto tmp = file;
    tmp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&r), sizeof r);
    out.write(reinterpret_cast<const char*>(&c.inventory),sizeof c.inventory);
    if(extended) out.write(reinterpret_cast<const char*>(&c.story),storyBytes);
    out.close();
    if (out && MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(tmp.c_str());
    return false;
}
std::optional<Checkpoint> SaveSlot::read(std::string& status) const {
    status = "Cannot access checkpoint.";
    if (file.empty()) return {};
    std::error_code ec;
    if (!fs::exists(file, ec)) {
        if (!ec) status = "No checkpoint yet. Press F5 in G System 01 to save.";
        return {};
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    status = "Damaged or incompatible checkpoint.";
    Record r{};
    constexpr size_t prefix = offsetof(Record, pitch);
    if (!in.read(reinterpret_cast<char*>(&r), prefix)) return {};
    FieldInventory inventory{};
    Story story;
    bool hangar=r.tag[4]=='8' || r.tag[4]=='9';
    bool road=hangar || r.tag[4]=='y' || r.tag[4]=='z';
    bool berth=road || r.tag[4]=='w' || r.tag[4]=='x';
    bool city=berth || r.tag[4]=='u' || r.tag[4]=='v';
    bool visits=city || r.tag[4]=='s' || r.tag[4]=='t';
    bool returned=visits || r.tag[4]=='q' || r.tag[4]=='r';
    bool escaping=returned || r.tag[4]=='o' || r.tag[4]=='p';
    bool recruited=escaping || r.tag[4]=='m' || r.tag[4]=='n';
    bool named=recruited || r.tag[4]=='k' || r.tag[4]=='l';
    bool equipped=named || r.tag[4]=='i' || r.tag[4]=='j';
    bool positioned=equipped || r.tag[4]=='g' || r.tag[4]=='h';
    bool builds=positioned || r.tag[4]=='e' || r.tag[4]=='f';
    bool grown=builds || r.tag[4]=='c' || r.tag[4]=='d';
    bool hasTp=grown || r.tag[4]=='a' || r.tag[4]=='b';
    bool cannon=hasTp || r.tag[4]=='Y' || r.tag[4]=='Z';
    bool gyan=cannon || r.tag[4]=='W' || r.tag[4]=='X';
    bool dom=gyan || r.tag[4]=='U' || r.tag[4]=='V';
    bool samnia=dom || r.tag[4]=='S' || r.tag[4]=='T';
    bool tremmie=samnia || r.tag[4]=='Q' || r.tag[4]=='R';
    bool system02=tremmie || r.tag[4]=='O' || r.tag[4]=='P';
    bool bounty=system02 || r.tag[4]=='M' || r.tag[4]=='N';
    bool dock=bounty || r.tag[4]=='K' || r.tag[4]=='L';
    bool modern=dock || r.tag[4]=='I' || r.tag[4]=='J';
    bool hal=modern || r.tag[4]=='G' || r.tag[4]=='H';
    bool defenders=hal || r.tag[4]=='E' || r.tag[4]=='F';
    bool party=defenders || r.tag[4]=='C' || r.tag[4]=='D';
    size_t storyBytes=hangar?sizeof(Story):road?offsetof(Story,hangarProgress):berth?offsetof(Story,dkProgress):city?offsetof(Story,gawBerth):visits?offsetof(Story,cityWins):returned?offsetof(Story,worldVisits):escaping?offsetof(Story,vargasHp):recruited?offsetof(Story,system04Wins):named?offsetof(Story,bazuliHp):equipped?offsetof(Story,suitNames):positioned?offsetof(Story,added):builds?offsetof(Story,layout):grown?offsetof(Story,garage):hasTp?offsetof(Story,growth):cannon?offsetof(Story,spentTp):gyan?offsetof(Story,liFangHp):dom?offsetof(Story,reznerHp):samnia?offsetof(Story,gavengerHp):tremmie?offsetof(Story,samniaSeen):system02?offsetof(Story,tremmieHp):bounty?offsetof(Story,system02):dock?offsetof(Story,bountyPaid):modern?offsetof(Story,dockSeen):hal?offsetof(Story,aeonHp):defenders?offsetof(Story,halHp):party?offsetof(Story,verdeWins):offsetof(Story,fritzHp);
    bool progress=party || r.tag[4]=='A' || r.tag[4]=='B';
    bool stock=progress || r.tag[4]=='6' || r.tag[4]=='7';
    auto durability=uint8_t(stock?r.tag[11]:0);
    bool extended=stock || r.tag[4]=='4' || r.tag[4]=='5';
    bool mapCamera = r.tag[4]=='9' || r.tag[4]=='z' || r.tag[4]=='x' || r.tag[4]=='v' || r.tag[4]=='t' || r.tag[4]=='r' || r.tag[4]=='p' || r.tag[4]=='n' || r.tag[4]=='l' || r.tag[4]=='j' || r.tag[4]=='h' || r.tag[4]=='f' || r.tag[4]=='d' || r.tag[4]=='b' || r.tag[4]=='Z' || r.tag[4]=='X' || r.tag[4]=='V' || r.tag[4]=='T' || r.tag[4]=='R' || r.tag[4]=='P' || r.tag[4]=='N' || r.tag[4]=='L' || r.tag[4]=='J' || r.tag[4]=='H' || r.tag[4]=='F' || r.tag[4]=='D' || r.tag[4]=='B' || r.tag[4] == '3' || r.tag[4]=='5' || r.tag[4]=='7';
    if (r.tag[4] == '1') {
        uint32_t oldHash;
        if (!in.read(reinterpret_cast<char*>(&oldHash), 4) || oldHash != checksum(r, prefix)) return {};
        r.pitch = -.34f;
        r.distance = 25.5f;
    } else if (r.tag[4] == '2' || mapCamera || extended) {
        if (!in.read(reinterpret_cast<char*>(&r) + prefix, sizeof r - prefix)) return {};
        if(extended && !in.read(reinterpret_cast<char*>(&inventory),sizeof inventory)) return {};
        if(progress && !in.read(reinterpret_cast<char*>(&story),storyBytes)) return {};
        if(r.hash!=(extended?saveHash(r,inventory,progress?&story:nullptr,storyBytes):checksum(r))) return {};
        if(progress && !modern) {
            story.credits=story.legacyCredits;
            story.legacyCredits=0;
        }
        r.tag[4] = '1';
        if(stock) r.tag[11]=0;
    } else return {};
    if (in.peek() != EOF) return {};
    unsigned area = 1;
    while (area <= std::size(signatures) && std::memcmp(r.tag, signatures[area - 1], sizeof r.tag)) ++area;
    if(area>std::size(signatures)) {
        area=0;
        for(auto& site:townFacilities) if(site.supported) {
            char tag[12]{};
            mapTag(tag,site.area);
            if(!std::memcmp(tag,r.tag,sizeof tag)) { area=site.area; break; }
        }
        for(unsigned file=17953;file<=18665;file+=2) {
            if(!storyDungeon(file)) continue;
            char tag[12]{};
            mapTag(tag,file);
            if(!std::memcmp(tag,r.tag,sizeof tag)) { area=file; break; }
        }
    }
    Checkpoint c{std::string(r.name, strnlen(r.name, sizeof r.name)), r.x, r.y, r.z, r.yaw, r.facing, area, r.pitch, r.distance, mapCamera,inventory,stock,durability,story};
    if (!valid(c,!tremmie,!dom,!cannon)) return {};
    status = area==5 || area==17939 || area==17943?"MARIE":facilityRow(area)>=0?"TOWN":wyvern(area)?"WYVERN RAVINE / "+std::to_string(1+(area-18001)/2):area==18135?"LOST CITY / 18":area==18659?"G SYSTEM 04 / 2":area==18649?"DN24 / 2":miningBase(area)?"MINING BASE / "+std::to_string(1+(area-17981)/2):taiga(area)?"FORT TAIGA / "+std::to_string(1+(area-18191)/2):dn11(area)?"DN11 / 3":dn10(area)?"DN10 / "+std::to_string(1+(area-18179)/2):dn23(area)?"G SYSTEM 02 / "+std::to_string(1+(area-18639)/2):pirateBase(area)?"PIRATE BASE / "+std::to_string(1+(area-18025)/2):dn13(area)?"EISENGRAD / "+std::to_string(1+(area-18197)/2):fortVerde(area)?"FORT VERDE / "+std::to_string(1+(area-18173)/2):moonArk(area)?"MOON ARK / "+std::to_string(1+(area-17953)/2):area==4?"WORLD MAP":"G SYSTEM 01 / " + std::to_string(area);
    return c;
}
void SaveSlot::test_storage() const {
    if (!temporary) throw std::logic_error("Storage tests require a disposable slot");
    std::string status;
    Checkpoint c{"Twelve Chars", 1, 2, 3, 4, 5};
    if (read(status) || !write(c) || read(status) != c)
        throw std::runtime_error("Checkpoint round trip failed");
    auto fixed = c;
    fixed.mapCamera = true;
    fixed.inventory.collect(2416,852,3);
    if (!write(fixed) || read(status) != fixed || !write(c)) throw std::runtime_error("Map camera save failed");
    auto invalid = c;
    invalid.x = std::numeric_limits<float>::quiet_NaN();
    if (write(invalid) || read(status) != c)
        throw std::runtime_error("Bad position replaced a valid checkpoint");
    Record r{};
    std::ifstream(file, std::ios::binary).read(reinterpret_cast<char*>(&r), sizeof r);
    auto reject = [&](size_t size) {
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(&r), size);
        if (read(status)) throw std::runtime_error("Accepted invalid checkpoint");
    };
    reject(8);
    ++r.hash;
    reject(sizeof r);
    r.tag[4] = '9';
    r.hash = checksum(r);
    reject(sizeof r);
    for(char version:{'2','3'}) {
        r.tag[4]=version;
        r.hash=checksum(r);
        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(&r),sizeof r);
        auto legacy=c;
        legacy.mapCamera=version=='3';
        if(read(status)!=legacy) throw std::runtime_error("Camera checkpoint migration failed");
    }
    for(char version:{'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O','P','Q','R','S','T','U','V','W','X'}) {
        Checkpoint old=c;
        old.fullStock=true;
        old.mapCamera=version=='X' || version=='B' || version=='D' || version=='F' || version=='H' || version=='J' || version=='L' || version=='N' || version=='P' || version=='R' || version=='T' || version=='V';
        old.story={4,75,10,218,2};
        r.tag[4]=version;
        if(version>='I') { old.story.legacyCredits=0; old.story.credits=218; }
        size_t n=version>='W'?offsetof(Story,liFangHp):version>='U'?offsetof(Story,reznerHp):version>='S'?offsetof(Story,gavengerHp):version>='Q'?offsetof(Story,samniaSeen):version>='O'?offsetof(Story,tremmieHp):version>='M'?offsetof(Story,system02):version>='K'?offsetof(Story,bountyPaid):version>='I'?offsetof(Story,dockSeen):version>='G'?offsetof(Story,aeonHp):version>='E'?offsetof(Story,halHp):version>='C'?offsetof(Story,verdeWins):offsetof(Story,fritzHp);
        r.hash=saveHash(r,old.inventory,&old.story,n);
        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(&r),sizeof r)
            .write(reinterpret_cast<const char*>(&old.inventory),sizeof old.inventory)
            .write(reinterpret_cast<const char*>(&old.story),n);
        old.story.legacyCredits=0;
        old.story.credits=218;
        if(read(status)!=old) throw std::runtime_error("Companion save migration");
        if(version=='W' || version=='X') {
            auto joined=old;
            auto& s=joined.story;
            s.stage=132; s.verdeWins=31; s.halHp=1; s.aeonHp=100; s.tremmieHp=270;
            s.gavengerHp=380; s.thirdSlot=2; s.samniaSeen=1; s.reznerHp=100;
            s.siegeWins=Story::siegeActive|Story::siegeWave;
            s.dn24Switch=1; s.reserve=1; joined.inventory.items[933]=1;
            r.hash=saveHash(r,joined.inventory,&s,n);
            std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(&r),sizeof r)
                .write(reinterpret_cast<const char*>(&joined.inventory),sizeof joined.inventory)
                .write(reinterpret_cast<const char*>(&s),n);
            if(read(status)!=joined) throw std::runtime_error("Legacy Ravine save");
            s.thirdSlot=4; s.liFangHp=420; s.liFangExp=1000;
            if(!write(joined) || read(status)!=joined) throw std::runtime_error("Guncannon save");
            auto bad=joined;
            bad.story.stage=129;
            if(write(bad)) throw std::runtime_error("Premature Li Fang");
            bad.story.stage=134;
            if(write(bad)) throw std::runtime_error("Mid-battle Apsalus save");
            bad.story.stage=135;
            bad.area=4;
            if(write(bad)) throw std::runtime_error("Departed Li Fang in active slot");
            bad.story.thirdSlot=2;
            bad.area=18023;
            if(write(bad)) throw std::runtime_error("Post-battle Ravine checkpoint");
            bad.area=4;
            if(!write(bad) || read(status)!=bad || !write(joined))
                throw std::runtime_error("Post-battle world save");
            bad=joined; bad.story.liFangUpgrade=9;
            if(write(bad)) throw std::runtime_error("Invalid Guncannon upgrade");
            bad=joined; bad.story.hp=bad.story.liFangHp=0;
            if(write(bad) || read(status)!=joined) throw std::runtime_error("Invalid Ravine party");
        }
        if(version=='U' || version=='V') {
            auto joined=old;
            auto& s=joined.story;
            s.stage=80; s.verdeWins=31; s.halHp=1; s.aeonHp=100; s.tremmieHp=270;
            s.gavengerHp=380; s.thirdSlot=2; s.samniaSeen=1;
            r.hash=saveHash(r,joined.inventory,&s,n);
            std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(&r),sizeof r)
                .write(reinterpret_cast<const char*>(&joined.inventory),sizeof joined.inventory)
                .write(reinterpret_cast<const char*>(&s),n);
            if(read(status)!=joined) throw std::runtime_error("Legacy siege save");
            s.stage=81; s.thirdSlot=3; s.reznerHp=100;
            if(!write(joined) || read(status)!=joined) throw std::runtime_error("Gyan save");
            auto bad=joined;
            bad.story.stage=80;
            if(write(bad)) throw std::runtime_error("Premature Rezner");
            bad=joined;
            bad.story.siegeWins=Story::siegeActive;
            if(write(bad)) throw std::runtime_error("Early siege wave");
            bad=joined;
            bad.story.stage=83;
            bad.story.siegeWins=Story::siegeWave;
            if(write(bad)) throw std::runtime_error("Untriggered siege wins");
            bad.story.stage=84;
            bad.story.siegeWins=Story::siegeActive|siegeBit(1532);
            if(write(bad)) throw std::runtime_error("Incomplete siege clear");
            bad=joined;
            bad.story.reznerUpgrade=9;
            if(write(bad)) throw std::runtime_error("Invalid Gyan upgrade");
            bad=joined;
            bad.story.hp=bad.story.reznerHp=0;
            bad.story.reserve=1;
            if(write(bad) || read(status)!=joined) throw std::runtime_error("Invalid Gyan party");
        }
        if(version=='S' || version=='T') {
            auto joined=old;
            auto& s=joined.story;
            s.stage=73; s.verdeWins=31; s.halHp=1; s.aeonHp=100; s.tremmieHp=270;
            s.thirdSlot=1; s.samniaSeen=1;
            r.hash=saveHash(r,joined.inventory,&s,n);
            std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(&r),sizeof r)
                .write(reinterpret_cast<const char*>(&joined.inventory),sizeof joined.inventory)
                .write(reinterpret_cast<const char*>(&s),n);
            if(read(status)!=joined) throw std::runtime_error("Legacy Mining Base save");
            s.gavengerHp=380; s.thirdSlot=2; s.gavengerExp=220;
            if(!write(joined) || read(status)!=joined) throw std::runtime_error("Dom save");
            auto bad=joined;
            bad.story.thirdSlot=3;
            if(write(bad)) throw std::runtime_error("Unknown reserve");
            bad=joined;
            bad.story.stage=70;
            if(write(bad)) throw std::runtime_error("Premature Gavenger");
            bad=joined;
            bad.story.gavengerUpgrade=9;
            if(write(bad)) throw std::runtime_error("Invalid Dom upgrade");
            bad=joined;
            bad.story.hp=bad.story.gavengerHp=0;
            bad.story.reserve=1;
            if(write(bad) || read(status)!=joined) throw std::runtime_error("Inactive reserves counted as surviving");
        }
        if(version=='O' || version=='P') {
            auto joined=old;
            joined.story.stage=60;
            joined.story.verdeWins=31;
            joined.story.halHp=1;
            joined.story.aeonHp=100;
            r.hash=saveHash(r,joined.inventory,&joined.story,n);
            std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(&r),sizeof r)
                .write(reinterpret_cast<const char*>(&joined.inventory),sizeof joined.inventory)
                .write(reinterpret_cast<const char*>(&joined.story),n);
            if(read(status)!=joined) throw std::runtime_error("Legacy stage 60 save");
            joined.story.tremmieHp=270;
            joined.story.tremmieExp=160;
            joined.story.thirdSlot=1;
            if(!write(joined) || read(status)!=joined) throw std::runtime_error("Fourth pilot save");
            auto bad=joined;
            bad.story.thirdSlot=2;
            if(write(bad)) throw std::runtime_error("Invalid party selection");
            bad=joined;
            bad.story.stage=57;
            if(write(bad)) throw std::runtime_error("Premature recruit");
            bad=joined;
            bad.story.hp=bad.story.tremmieHp=0;
            bad.story.reserve=1;
            if(write(bad) || read(status)!=joined) throw std::runtime_error("Inactive pilot counted as surviving");
        }
        old.story.credits=999500;
        old.story.addCredits(1000);
        if(old.story.credits!=999999 || !write(old) || read(status)!=old)
            throw std::runtime_error("Credit ceiling persistence");
        old.story.credits=1000000;
        if(write(old)) throw std::runtime_error("Accepted invalid balance");
        old.story.credits=218;
        old.story.owner[0]=2;
        if(write(old)) throw std::runtime_error("Accepted missing equipment");
    }
    r.tag[4] = '1';
    constexpr size_t prefix = offsetof(Record, pitch);
    auto oldHash = checksum(r, prefix);
    std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(&r), prefix)
        .write(reinterpret_cast<const char*>(&oldHash), 4);
    if (read(status) != c) throw std::runtime_error("Legacy checkpoint failed");
    auto tp=c;
    tp.fullStock=true;
    tp.story={4,75,10,0,2};
    tp.story.spentTp[2]=2;
    if(!write(tp) || read(status)!=tp) throw std::runtime_error("Saved TP expenditure");
    tp.story.growth[0]={1,16,{50,70,40,55,30,60}};
    tp.story.experience=12;
    tp.story.attackLevel[2]=2;
    tp.story.mobilityLevel[0]=1;
    for(bool fixed:{true,false}) {
        tp.mapCamera=fixed;
        if(!write(tp) || read(status)!=tp) throw std::runtime_error("Pilot growth save");
    }
    fs::remove(file);
}
