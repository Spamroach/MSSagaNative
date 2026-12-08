#pragma once
#include <filesystem>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

// US glb_yadoya rows 0..13 joined to the BMAP map directory.
// Only rooms supported by the native town loader can be resumed.
struct TownFacility { unsigned area,actor,map; bool supported; };
inline constexpr TownFacility townFacilities[]{
    {17501,78,10,true},{17545,98,32,true},{17611,112,65,true},{17711,188,115,true},
    {17743,207,131,true},{17785,219,152,true},{17817,238,168,true},{17845,250,182,false},
    {17907,278,213,false},{17925,141,221,false},{17933,307,225,false},{17939,12,228,true},
    {17943,141,230,true},{17945,212,231,false}
};
inline int facilityRow(unsigned area) {
    for(int i=0;i<14;++i) if(townFacilities[i].supported && townFacilities[i].area==area) return i;
    return -1;
}
inline bool miningBase(unsigned area) { return area>=17981 && area<=17999 && (area&1); }
inline bool siegeFight(unsigned id) { return id>=1525 && id<=1538; }
inline unsigned siegeBit(unsigned id) { return 1u<<(id-1525); }
inline bool mineFight(unsigned id) { return (id>=1321 && id<=1329) || (id>=1331 && id<=1334); }
inline unsigned mineBit(unsigned id) { return 1u<<(id-1321); }
inline bool allianceBase(unsigned area) { return area==18041; }
inline bool taiga(unsigned area) { return area>=18191 && area<=18195 && (area&1); }
inline bool taigaFight(unsigned id) { return id>=1503 && id<=1508; }
inline bool dn10(unsigned area) { return area>=18179 && area<=18183 && (area&1); }
inline bool dn24Fight(unsigned id) { return (id>=1764 && id<=1766) || id==1768; }
inline bool ravineFight(unsigned id) { return id>=1338 && id<=1347; }
inline bool wyvern(unsigned area) { return area>=18001 && area<=18023 && (area&1); }
inline bool dn24(unsigned area) { return area==7 || (area>=18649 && area<=18653 && (area&1)); }
inline bool dn23(unsigned area) { return area>=18639 && area<=18645 && (area&1); }
inline bool pirateBase(unsigned area) { return area>=18025 && area<=18039 && (area&1); }
inline bool dn13(unsigned area) { return area>=18197 && area<=18257 && (area&1); }
inline bool fortVerde(unsigned area) { return area>=18173 && area<=18177 && (area&1); }
inline bool moonArk(unsigned area) { return area>=17953 && area<=17979 && (area&1); }

inline bool storyDungeon(unsigned area) { return allianceBase(area) || wyvern(area) || (area!=7 && dn24(area)) || miningBase(area) || taiga(area) || dn10(area) || dn23(area) || moonArk(area) || fortVerde(area) || dn13(area) || pirateBase(area); }
inline bool contactCleared(unsigned area,unsigned stage) {
    return stage>=(miningBase(area)?71:dn10(area)?60:dn23(area)?(area==18641?54:57):pirateBase(area)?(area==18039?47:46):area==18199?35:dn13(area)?33:fortVerde(area)?24:moonArk(area)?17:4);
}

struct FieldInventory {
    // Closed/open subset of event banks 0x60..0x62, indexed by ID - 2000.
    std::array<uint8_t,96> flags{};
    std::array<uint8_t,983> items{};
    bool opened(unsigned id) const { return (flags.at((id-2000)/8) & (1u<<((id-2000)%8)))!=0; }
    bool collect(unsigned id,unsigned item,unsigned count) {
        if(opened(id) || !count || count>99u-items.at(item)) return false;
        items[item]+=uint8_t(count);
        flags.at((id-2000)/8)|=uint8_t(1u<<((id-2000)%8));
        return true;
    }
    bool operator==(const FieldInventory&) const = default;
};
struct Story {
    uint16_t stage=1,hp=0,experience=0,legacyCredits=0,companion=0xffff;
    // A/B checkpoints end before these fields. A missing companion HP means full.
    uint16_t fritzHp=0xffff, fritzExp{}, fritzUpgrade{}, reserve{};
    std::array<uint16_t,2> owner{}; // Machine Gun, Iron Axe. 0 = bag, 1 = GM, 2 = Zaku I.
    // Bits 0..4 correspond to scriptdi vars 0x24, 0x32, 0x25, 0x21, 0x28.
    uint16_t verdeWins{};
    uint16_t halHp=0xffff, halExp{}, halUpgrade{};
    uint16_t aeonHp=0xffff, aeonExp{}, aeonUpgrade{};
    uint32_t credits=200;
    uint32_t dockSeen{}; // Scripttb variable 38, added after I/J saves.
    uint32_t bountyPaid{}; // Scripttb variable 39, added after K/L saves.
    uint32_t system02{}; // Scriptdw array bits 99[14], 100[24], 99[58].
    uint16_t tremmieHp=0xffff, tremmieExp{}, tremmieUpgrade{}, thirdSlot{};
    uint32_t samniaSeen{}; // Scripttd variable 54.
    uint16_t gavengerHp=0xffff, gavengerExp{}, gavengerUpgrade{}, dn24Switch{}; // Previously reserved. Scriptdx 100[25] and 99[59].
    uint16_t reznerHp=0xffff, reznerExp{}, reznerUpgrade{}, siegeWins{};
    uint16_t liFangHp=0xffff, liFangExp{}, liFangUpgrade{}, taigaDoor{}; // Scriptdl event array 99[8], previously reserved.
    // Native a/b saves append TP expenditure by pilot. Y/Z records end here.
    std::array<uint16_t,12> spentTp{};
    int currentTp(unsigned pilot,int maximum) const {
        return spentTp.at(pilot)<maximum ? maximum-spentTp[pilot] : 0;
    }
    static constexpr uint16_t siegeActive=0x4000, siegeWave=0x3f80;
    bool vargasJoined() const { return stage>=108 && stage<138; }
    bool halRejoined() const { return stage>=147; }
    bool gundamStored() const { return stage>=146; }
    bool sniperStored() const { return stage>=138; }
    bool reznerJoined() const { return (stage>=81 && stage<85) || stage>=151; }
    bool gavengerJoined() const { return stage>=71; }
    enum : uint32_t { CardDoor=1, SwitchOn=2, ExitDoor=4 };
    static constexpr uint32_t maxCredits=999999;
    void addCredits(unsigned amount) {
        credits=amount>maxCredits-credits?maxCredits:credits+amount;
    }
    bool liFangJoined() const { return stage>=132 && stage<=134; }
    bool fritzAway() const { return stage==118 || stage==119 || (stage>=122 && stage<=126) || (stage>=128 && stage<=156); }
    bool tremmieJoined() const { return stage>=60; }
    bool aeonActive() const { return stage>=30; }
    bool thirdActive() const { return halActive() || aeonActive(); }
    unsigned thirdId() const { return thirdSlot==5?8:thirdSlot==4?6:thirdSlot==3?7:thirdSlot==2?4:thirdSlot?3:aeonActive()?1:8; }
    uint16_t& thirdHp() { return thirdSlot==5?halHp:thirdSlot==4?liFangHp:thirdSlot==3?reznerHp:thirdSlot==2?gavengerHp:thirdSlot?tremmieHp:aeonActive()?aeonHp:halHp; }
    uint16_t& thirdExp() { return thirdSlot==5?halExp:thirdSlot==4?liFangExp:thirdSlot==3?reznerExp:thirdSlot==2?gavengerExp:thirdSlot?tremmieExp:aeonActive()?aeonExp:halExp; }
    uint16_t& thirdUpgrade() { return thirdSlot==5?halUpgrade:thirdSlot==4?liFangUpgrade:thirdSlot==3?reznerUpgrade:thirdSlot==2?gavengerUpgrade:thirdSlot?tremmieUpgrade:aeonActive()?aeonUpgrade:halUpgrade; }
    uint16_t thirdHp() const { return thirdSlot==5?halHp:thirdSlot==4?liFangHp:thirdSlot==3?reznerHp:thirdSlot==2?gavengerHp:thirdSlot?tremmieHp:aeonActive()?aeonHp:halHp; }
    uint16_t thirdUpgrade() const { return thirdSlot==5?halUpgrade:thirdSlot==4?liFangUpgrade:thirdSlot==3?reznerUpgrade:thirdSlot==2?gavengerUpgrade:thirdSlot?tremmieUpgrade:aeonActive()?aeonUpgrade:halUpgrade; }
    bool halActive() const { return stage==25 || stage==26; }
    static constexpr unsigned weapon[2]{478,550};
    bool operator==(const Story&) const = default;
};
static_assert(sizeof(Story)==112 && offsetof(Story,spentTp)==88 && offsetof(Story,liFangHp)==80 && offsetof(Story,reznerHp)==72 && offsetof(Story,gavengerHp)==64 && offsetof(Story,samniaSeen)==60 && offsetof(Story,tremmieHp)==52 && offsetof(Story,system02)==48 && offsetof(Story,bountyPaid)==44 && offsetof(Story,dockSeen)==40 && offsetof(Story,credits)==36 && offsetof(Story,aeonHp)==30 && offsetof(Story,halHp)==24 && offsetof(Story,verdeWins)==22 && offsetof(Story,fritzHp)==10);
struct Checkpoint {
    std::string pilot;
    float x, y, z, yaw, facing;
    unsigned area = 3;
    float pitch = -.34f, distance = 25.5f;
    bool mapCamera = false;
    FieldInventory inventory{};
    bool fullStock=false;
    uint8_t durability{};
    Story story{};
    bool operator==(const Checkpoint&) const = default;
};

class SaveSlot {
    std::filesystem::path file;
    bool temporary;
    explicit SaveSlot(const std::filesystem::path& path) : file(path), temporary(false) {}
public:
    explicit SaveSlot(bool smoke);
    ~SaveSlot();
    SaveSlot(const SaveSlot&) = delete;
    SaveSlot& operator=(const SaveSlot&) = delete;
    std::optional<Checkpoint> read(std::string& status) const;
    bool write(const Checkpoint& save) const;
    SaveSlot entry(unsigned card,unsigned index) const;
    const std::filesystem::path& path() const { return file; }
    void test_storage() const;
};
