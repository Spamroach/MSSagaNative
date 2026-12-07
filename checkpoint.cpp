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
constexpr char signatures[][12] = {"MSPC1-01CF", "MSPC1-01D0", "MSPC1-01D1", "MSPC1-0000"};
// DN01A01..14 are consecutive MAP IDs beginning at 236.
void mapTag(char (&tag)[12],unsigned area) {
    if(!moonArk(area)) {
        std::memcpy(tag,signatures[area-1],sizeof tag);
        return;
    }
    std::memcpy(tag,"MSPC1-0000",11);
    unsigned id=236+(area-17953)/2;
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
bool valid(const Checkpoint& c) {
    if(c.story!=Story{} && (!c.fullStock || (c.story.stage!=4 && (c.story.stage<6 || (c.story.stage>8 && c.story.stage!=10 && c.story.stage!=12 && c.story.stage!=13 && c.story.stage!=15 && c.story.stage!=16 && c.story.stage!=18 && c.story.stage!=20 && c.story.stage!=22 && c.story.stage!=23))) || c.story.companion!=2 || (!c.story.hp && (!c.story.fritzHp || c.story.reserve || c.story.fritzHp==0xffff)))) return false;
    if((c.story.stage>=8 && c.inventory.items[932]!=(c.story.stage>=15?0:1)) || (c.story.stage<8 && c.inventory.items[932])) return false;
    if(c.story.fritzUpgrade>8 || c.story.reserve>1 || (c.story.fritzHp!=0xffff && c.story.fritzHp>1000)) return false;
    for(int i=0;i<2;++i) if(c.story.owner[i]>2 || (c.story.owner[i] && !c.inventory.items[Story::weapon[i]])) return false;
    if(c.durability>8 || (!c.fullStock && c.durability)) return false;
    for(auto count:c.inventory.items) if(count>99) return false;
    if (!(c.pitch >= -1.15f && c.pitch <= .08f && c.distance >= 15 && c.distance <= 44)) return false;
    if (c.area < 1 || (c.area>4 && (!moonArk(c.area) || c.story.stage<16)) || (c.area==4 && c.story.stage<6) || c.pilot.empty() || c.pilot.size() > 12 ||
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
SaveSlot::~SaveSlot() {
    if (!temporary) return;
    std::error_code ec;
    fs::remove(file, ec);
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
    if(extended) r.tag[4]=c.mapCamera?'D':'C';
    r.hash = saveHash(r,c.inventory,extended?&c.story:nullptr);
    auto tmp = file;
    tmp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&r), sizeof r);
    out.write(reinterpret_cast<const char*>(&c.inventory),sizeof c.inventory);
    if(extended) out.write(reinterpret_cast<const char*>(&c.story),sizeof c.story);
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
    bool party=r.tag[4]=='C' || r.tag[4]=='D';
    size_t storyBytes=party?sizeof(Story):offsetof(Story,fritzHp);
    bool progress=party || r.tag[4]=='A' || r.tag[4]=='B';
    bool stock=progress || r.tag[4]=='6' || r.tag[4]=='7';
    auto durability=uint8_t(stock?r.tag[11]:0);
    bool extended=stock || r.tag[4]=='4' || r.tag[4]=='5';
    bool mapCamera = r.tag[4]=='D' || r.tag[4]=='B' || r.tag[4] == '3' || r.tag[4]=='5' || r.tag[4]=='7';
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
        r.tag[4] = '1';
        if(stock) r.tag[11]=0;
    } else return {};
    if (in.peek() != EOF) return {};
    unsigned area = 1;
    while (area <= 4 && std::memcmp(r.tag, signatures[area - 1], sizeof r.tag)) ++area;
    if(area>4) {
        for(unsigned file=17953;file<=17979;file+=2) {
            char tag[12]{};
            mapTag(tag,file);
            if(!std::memcmp(tag,r.tag,sizeof tag)) { area=file; break; }
        }
    }
    Checkpoint c{std::string(r.name, strnlen(r.name, sizeof r.name)), r.x, r.y, r.z, r.yaw, r.facing, area, r.pitch, r.distance, mapCamera,inventory,stock,durability,story};
    if (!valid(c)) return {};
    status = moonArk(area)?"MOON ARK / "+std::to_string(1+(area-17953)/2):area==4?"WORLD MAP":"G SYSTEM 01 / " + std::to_string(area);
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
    for(char version:{'A','B'}) {
        Checkpoint old=c;
        old.fullStock=true;
        old.mapCamera=version=='B';
        old.story={4,75,10,218,2};
        r.tag[4]=version;
        constexpr size_t n=offsetof(Story,fritzHp);
        r.hash=saveHash(r,old.inventory,&old.story,n);
        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(&r),sizeof r)
            .write(reinterpret_cast<const char*>(&old.inventory),sizeof old.inventory)
            .write(reinterpret_cast<const char*>(&old.story),n);
        if(read(status)!=old) throw std::runtime_error("Companion save migration");
        old.story.owner[0]=2;
        if(write(old)) throw std::runtime_error("Accepted missing equipment");
    }
    r.tag[4] = '1';
    constexpr size_t prefix = offsetof(Record, pitch);
    auto oldHash = checksum(r, prefix);
    std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(&r), prefix)
        .write(reinterpret_cast<const char*>(&oldHash), 4);
    if (read(status) != c) throw std::runtime_error("Legacy checkpoint failed");
    fs::remove(file);
}
