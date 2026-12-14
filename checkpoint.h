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
    {17743,207,131,true},{17785,219,152,true},{17817,238,168,true},{17845,250,182,true},
    {17907,278,213,true},{17925,141,221,true},{17933,307,225,false},{17939,12,228,true},
    {17943,141,230,true},{17945,212,231,false}
};
inline int facilityRow(unsigned area) {
    for(int i=0;i<14;++i) if(townFacilities[i].supported && townFacilities[i].area==area) return i;
    return -1;
}
inline bool miningBase(unsigned area) { return area>=17981 && area<=17999 && (area&1); }
inline bool hangarPatrol(unsigned id) { return (id>=1546 && id<=1560) || id==1562 || id==1563; }
inline unsigned hangarBit(unsigned id) { return 1u<<(id-1546); }
inline bool siegeFight(unsigned id) { return id>=1525 && id<=1538; }
inline unsigned siegeBit(unsigned id) { return 1u<<(id-1525); }
inline bool mineFight(unsigned id) { return (id>=1321 && id<=1329) || (id>=1331 && id<=1334); }
inline unsigned mineBit(unsigned id) { return 1u<<(id-1321); }
inline bool tunnel(unsigned area) { return (area&1) && area>=18069 && area<=18099; }
inline bool allianceBase(unsigned area) { return (area&1) && area>=18041 && area<=18067; }
inline bool allianceFight(unsigned id) { return id>=1362 && id<=1376; }
inline unsigned allianceBit(unsigned id) { return 1u<<(id-1362); }
inline bool taiga(unsigned area) { return area>=18191 && area<=18195 && (area&1); }
inline bool taigaFight(unsigned id) { return id>=1503 && id<=1508; }
inline bool verdePatrol(unsigned id) { return id>=1454 && id<=1458; }
inline bool dn10Patrol(unsigned id) { return id>=1468 && id<=1473; }
inline unsigned fortressBit(unsigned id) {
    return 1u<<(verdePatrol(id)?7+id-1454:dn10Patrol(id)?12+id-1468:18+id-1503);
}
inline bool dn11(unsigned area) { return area==18187 || area==18189; }
inline unsigned roadBit(unsigned id) { return 2u<<(id-1498); }
inline bool dn11Fight(unsigned id) { return id==1498 || id==1499; }
inline bool dn10(unsigned area) { return area>=18179 && area<=18183 && (area&1); }
inline bool dn24Fight(unsigned id) { return (id>=1764 && id<=1766) || id==1768; }
inline bool ravineFight(unsigned id) { return id>=1338 && id<=1347; }
inline bool wyvern(unsigned area) { return area>=18001 && area<=18023 && (area&1); }
inline bool dn25Fight(unsigned id) { return id>=1779 && id<=1789; }
inline unsigned dn25Bit(unsigned id) { return 1u<<(id-1779); }
inline bool cityFight(unsigned id) { return id>=1408 && id<=1413; }
inline unsigned cityBit(unsigned id) { return 1u<<(id-1408); }
inline bool lostCity(unsigned area) { return area==18131 || area==18135 || area==18159 || area==18163 || (area>=18167 && area<=18171 && (area&1)); }
inline bool dn25(unsigned area) { return area>=18657 && area<=18665 && (area&1); }
inline bool dn24(unsigned area) { return area==7 || (area>=18649 && area<=18653 && (area&1)); }
inline bool dn23(unsigned area) { return area>=18639 && area<=18645 && (area&1); }
inline bool pirateBase(unsigned area) { return area>=18025 && area<=18039 && (area&1); }
inline bool dn13(unsigned area) { return area>=18197 && area<=18257 && (area&1); }
inline bool fortVerde(unsigned area) { return area>=18173 && area<=18177 && (area&1); }
inline bool moonArk(unsigned area) { return area>=17953 && area<=17979 && (area&1); }

inline bool storyDungeon(unsigned area) { return lostCity(area) || dn25(area) || tunnel(area) || allianceBase(area) || wyvern(area) || (area!=7 && dn24(area)) || miningBase(area) || taiga(area) || dn11(area) || dn10(area) || dn23(area) || moonArk(area) || fortVerde(area) || dn13(area) || pirateBase(area); }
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
// GLB_DATA 1DA8[11] and BD8[45]. Item order is body, shoulders,
// arms, legs, then four options. An absent record uses the disc defaults.
struct SuitBuild {
    static constexpr uint16_t empty=0xffff;
    std::array<uint16_t,10> parts{empty,empty,empty,empty,empty,empty,empty,empty,empty,empty};
    static constexpr uint8_t fromStock=11; // clear handheld mounts on transfer from BD8
    // The US templates have at most four occupied slots. Preserve their
    // original indices in the high nibble so identical items stay distinct.
    uint8_t source=0xff;
    unsigned templateId() const { return source&15; }
    unsigned detached() const { return source>>4; }
    void detach(unsigned mask) { source|=uint8_t(mask<<4); }
    // Stored HP tuning is 0..8. Older records always have this high bit
    // clear, corresponding to SUB's default right-then-left rebuild.
    uint8_t hp:7 = 0;
    uint8_t leftFirst:1 = 0;
    uint8_t attack{},mobility{};
    bool present() const { return source!=0xff; }
    bool complete() const { return present() && parts[3]!=empty && parts[4]!=empty && parts[5]!=empty; }
    bool operator==(const SuitBuild&) const = default;
};
struct Garage {
    std::array<SuitBuild,11> pilot{};
    std::array<SuitBuild,45> stock{};
    uint16_t sniperSlot{},gundamSlot{}; // one-based reward locations, zero before migration
    bool valid() const {
        auto check=[](const SuitBuild& b,bool active) {
            if(!b.present()) return b==SuitBuild{};
            // Original removable mount bits per GLB template, excluding built-in fists.
            constexpr unsigned removable[]={0,6,0,15,3,1,0,3,3,3,7,0};
            if(b.templateId()>SuitBuild::fromStock || (b.detached()&~removable[b.templateId()]) ||
               (!active && (b.detached() || b.leftFirst)) || b.hp>8 || b.attack>8 || b.mobility>8 || b.parts[0]>=39) return false;
            if(active && (!b.complete() || b.hp || b.attack || b.mobility)) return false;
            constexpr unsigned low[]={0,174,221,78,127,39,351,351,351,351};
            constexpr unsigned high[]={39,221,268,127,174,78,412,412,412,412};
            for(int i=0;i<10;i++) if(b.parts[i]!=SuitBuild::empty &&
                (b.parts[i]<low[i] || b.parts[i]>=high[i])) return false;
            return true;
        };
        if(sniperSlot>stock.size() || gundamSlot>stock.size() ||
           (sniperSlot && (!stock[sniperSlot-1].present() || sniperSlot==gundamSlot)) ||
           (gundamSlot && !stock[gundamSlot-1].present())) return false;
        for(auto& b:pilot) if(!check(b,true)) return false;
        for(auto& b:stock) if(!check(b,false)) return false;
        return true;
    }
    bool operator==(const Garage&) const = default;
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
    // c/d append the high EXP words and the actual randomized gains.
    struct Growth {
        uint16_t high{}, level{};
        std::array<uint16_t,6> gains{};
        bool operator==(const Growth&) const = default;
    };
    std::array<Growth,11> growth{};
    std::array<uint16_t,3> otherExp{}; // Lapis, Bazuli, Vargas
    std::array<uint8_t,11> attackLevel{}, mobilityLevel{};
    uint32_t menuRng=1;
    Garage garage{}; // e/f saves append the build records
    using Layout=std::array<uint8_t,6>;
    std::array<Layout,11> layout{}; // g/h append per-mount board origins
    uint8_t tunnelDoor{}, system04Switch{}; // Scriptdg 99[4], Scriptdy 99[60] in the former zero high byte
    // i/j append removable inventory equipment. Position is the recovered
    // SUB mount type (3 and 4 distinguish hands), origin is 1+x+8*y.
    struct AddedMount {
        uint16_t item{};
        uint8_t position{}, origin{};
        bool operator==(const AddedMount&) const = default;
        bool valid() const {
            if(!item) return !position && !origin;
            if(!origin || origin>64 || item<412 || item>572) return false;
            if(item<435) return position==4;
            if(item<457) return position==3 || position==4;
            return position==(item<477?2:item<531?1:0);
        }
    };
    using Loadout=std::array<AddedMount,6>;
    std::array<Loadout,11> added{};
    // k/l append the TMAP single-byte MS name fields. Zero means default.
    using SuitName=std::array<char,16>;
    std::array<SuitName,56> suitNames{};
    using Paint=std::array<uint8_t,11>;
    std::array<Paint,56> paint{};
    uint16_t bazuliHp=0xffff, bazuliUpgrade{}; // m/n saves, pilot 9
    uint32_t system04Wins{}; // Contacts 1779..1789, appended in o/p records.
    uint16_t vargasHp=0xffff, vargasUpgrade{}; // q/r saves, Scripttn pilot 10
    uint32_t worldVisits{}; // s/t saves, Scriptwa variables 44 (bit 0), 56 (bit 1)
    static constexpr uint32_t cityCard=1u<<31; // Scriptdh bank 99 bit 54
    static constexpr uint32_t citySwitch=1u<<30; // 1203 sets 100[12] and 99[38] together
    uint32_t cityWins{}; // u/v saves, contacts 1408..1413 and persistent door flags
    std::array<float,3> gawBerth{}; // w/x, SL_FIELD_POS at stage 247
    static constexpr uint32_t RavenDefeated=8;
    static constexpr uint32_t AkterWarning=16, VerdeWarning=32, Ambush=64;
    uint32_t dkProgress{}; // y/z, low nibble DN11, high bits independent fortress events
    // Versions 8/9 append DN13 contacts (low 18 bits) and bank 99[10..13].
    uint32_t hangarProgress{};
    static constexpr uint32_t hangarMask=0x3ffffu|(15u<<18);
    static constexpr uint32_t VerdeScene=1u<<24;
    static constexpr uint32_t VerdeDefeated=1u<<25;
    int diVariable() const { return (dkProgress&VerdeDefeated)?-1:(dkProgress&VerdeScene)?225:(dkProgress&VerdeWarning)?224:222; }
    static constexpr uint32_t ReznerDefeated=1u<<26, AkterDefeated=1u<<27, EisengradGuard=1u<<28;
    int djVariable() const { return (dkProgress&ReznerDefeated)?-1:(dkProgress&Ambush)?236:234; }
    int dlVariable() const { return (dkProgress&AkterDefeated)?-1:(dkProgress&AkterWarning)?243:241; }
    int dkVariable() const { return (dkProgress&RavenDefeated)?-1:dkProgress?229:227; }
    int clearedForts() const {
        return int(bool(dkProgress&RavenDefeated))+int(bool(dkProgress&VerdeDefeated))+
               int(bool(dkProgress&ReznerDefeated))+int(bool(dkProgress&AkterDefeated));
    }
    bool fortressCampaign() const { return (stage>=247 && stage<=250) || stage==253 || stage==255 || stage==256 || (stage>=257 && stage<=261) || (stage>=266 && stage<=269); }
    bool vargasReturned() const { return stage>=198; }
    bool bazuliJoined() const { return stage>=181; }
    static constexpr int nameIndex(int n) { return n<0?11+(~n):n; }
    unsigned reservedGear(unsigned item) const {
        unsigned count=0;
        for(int k=0;k<2;++k) if(owner[k] && weapon[k]==item) ++count;
        if(item>=412 && item<=572) for(auto& suit:added)
            for(auto& mount:suit) if(mount.item==item) ++count;
        return count;
    }
    uint16_t& expLow(unsigned id) {
        switch(id) {
        case 0:return experience; case 1:return aeonExp; case 2:return fritzExp;
        case 3:return tremmieExp; case 4:return gavengerExp; case 6:return liFangExp;
        case 7:return reznerExp; case 8:return halExp;
        default:return otherExp.at(id==5?0:id==9?1:2);
        }
    }
    int currentTp(unsigned pilot,int maximum) const {
        return spentTp.at(pilot)<maximum ? maximum-spentTp[pilot] : 0;
    }
    static constexpr uint16_t siegeActive=0x4000, siegeWave=0x3f80;
    bool vargasAvailable() const { return vargasReturned() && (stage<248 || stage>=250); }
    bool vargasJoined() const { return (stage>=108 && stage<138) || vargasAvailable(); }
    bool halRejoined() const { return stage>=147; }
    bool gundamStored() const { return stage>=146; }
    bool sniperStored() const { return stage>=138; }
    bool reznerJoined() const { return (stage>=81 && stage<85) || (stage>=151 && stage<163) || (stage>=257 && stage<=261) || (stage>=266 && stage<=269); }
    bool gavengerJoined() const { return stage>=71 && stage<168; }
    enum : uint32_t { CardDoor=1, SwitchOn=2, ExitDoor=4 };
    static constexpr uint32_t maxCredits=999999;
    void addCredits(unsigned amount) {
        credits=amount>maxCredits-credits?maxCredits:credits+amount;
    }
    bool liFangJoined() const { return (stage>=132 && stage<=134) || (fortressCampaign() && stage>=249); }
    bool fritzAway() const { return stage==118 || stage==119 || (stage>=122 && stage<=126) || (stage>=128 && stage<193); }
    bool tremmieJoined() const { return stage>=60 && (stage<176 || stage>=179); }
    bool aeonActive() const { return stage>=30; }
    bool thirdActive() const { return (halActive() || aeonActive()) && (thirdSlot!=7 || vargasAvailable()); }
    unsigned thirdId() const { return thirdSlot==7?10:thirdSlot==6?9:thirdSlot==5?8:thirdSlot==4?6:thirdSlot==3?7:thirdSlot==2?4:thirdSlot?3:aeonActive()?1:8; }
    uint16_t& thirdHp() { return thirdSlot==7?vargasHp:thirdSlot==6?bazuliHp:thirdSlot==5?halHp:thirdSlot==4?liFangHp:thirdSlot==3?reznerHp:thirdSlot==2?gavengerHp:thirdSlot?tremmieHp:aeonActive()?aeonHp:halHp; }
    uint16_t& thirdExp() { return thirdSlot==7?otherExp[2]:thirdSlot==6?otherExp[1]:thirdSlot==5?halExp:thirdSlot==4?liFangExp:thirdSlot==3?reznerExp:thirdSlot==2?gavengerExp:thirdSlot?tremmieExp:aeonActive()?aeonExp:halExp; }
    uint16_t& thirdUpgrade() { return thirdSlot==7?vargasUpgrade:thirdSlot==6?bazuliUpgrade:thirdSlot==5?halUpgrade:thirdSlot==4?liFangUpgrade:thirdSlot==3?reznerUpgrade:thirdSlot==2?gavengerUpgrade:thirdSlot?tremmieUpgrade:aeonActive()?aeonUpgrade:halUpgrade; }
    uint16_t thirdHp() const { return thirdSlot==7?vargasHp:thirdSlot==6?bazuliHp:thirdSlot==5?halHp:thirdSlot==4?liFangHp:thirdSlot==3?reznerHp:thirdSlot==2?gavengerHp:thirdSlot?tremmieHp:aeonActive()?aeonHp:halHp; }
    uint16_t thirdUpgrade() const { return thirdSlot==7?vargasUpgrade:thirdSlot==6?bazuliUpgrade:thirdSlot==5?halUpgrade:thirdSlot==4?liFangUpgrade:thirdSlot==3?reznerUpgrade:thirdSlot==2?gavengerUpgrade:thirdSlot?tremmieUpgrade:aeonActive()?aeonUpgrade:halUpgrade; }
    bool halActive() const { return stage==25 || stage==26; }
    // Preserve the two legacy owner codes. Other assignments follow pilot IDs.
    static constexpr int ownerCode(int id) { return id==0?1:id==2?2:id+2; }
    static constexpr int ownerPilot(int code) { return code==1?0:code==2?2:code-2; }
    static constexpr unsigned weapon[2]{478,550};
    bool operator==(const Story&) const = default;
};
static_assert(sizeof(SuitBuild)==24 && sizeof(Story)==3552 && offsetof(Story,hangarProgress)==3548 && offsetof(Story,dkProgress)==3544 && offsetof(Story,gawBerth)==3532 && offsetof(Story,cityWins)==3528 && offsetof(Story,worldVisits)==3524 && offsetof(Story,vargasHp)==3520 && offsetof(Story,system04Wins)==3516 && offsetof(Story,bazuliHp)==3512 && offsetof(Story,suitNames)==2000 && offsetof(Story,added)==1736 && offsetof(Story,layout)==1668 && offsetof(Story,garage)==320 && offsetof(Story,growth)==112 && offsetof(Story,spentTp)==88 && offsetof(Story,liFangHp)==80 && offsetof(Story,reznerHp)==72 && offsetof(Story,gavengerHp)==64 && offsetof(Story,samniaSeen)==60 && offsetof(Story,tremmieHp)==52 && offsetof(Story,system02)==48 && offsetof(Story,bountyPaid)==44 && offsetof(Story,dockSeen)==40 && offsetof(Story,credits)==36 && offsetof(Story,aeonHp)==30 && offsetof(Story,halHp)==24 && offsetof(Story,verdeWins)==22 && offsetof(Story,fritzHp)==10);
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
