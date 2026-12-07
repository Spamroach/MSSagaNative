#include "sound.h"
#include "battle.h"
#include <cstring>
#include <algorithm>
#include <bit>
#include <memory>
#include <stdexcept>
#include <span>

namespace field {
namespace {
using u8 = uint8_t;
using s8 = int8_t;
using u16 = uint16_t;
using s16 = int16_t;
using s32 = int32_t;
using u32 = uint32_t;
using View = std::span<const u8>;
void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid battle table in glbdata");
}
template<class T> T get(View bytes, size_t pos) {
    require(pos <= bytes.size() && sizeof(T) <= bytes.size() - pos);
    T result;
    std::memcpy(&result, bytes.data()+pos, sizeof(T));
    return result;
}
View table(View data, int index, size_t length) {
    auto a = get<uint32_t>(data, 12+4*index), b = get<uint32_t>(data, 16+4*index);
    require(a <= b && b <= data.size() && b-a >= length);
    return data.subspan(a,length);
}
struct Item { u16 infoNo; };
struct GlbEquipInfo { u16 unk8,unkA,unkC; u8 unkE,unkF; };
struct Part { s16 unk2; s8 unk4; u8 pad; s16 unk6,unk8,unkA,unkC; u16 unkE; };
struct Mount { u16 ichi, itemNo; };
struct GlbCharaUnit {
    u8 pad[18],unk12,unk13,unk14,unk15;
    s16 unk16,unk18,unk1A,unk1C,unk1E;
    u8 pad20[2];
    Mount sobi[6];
    u8 pad3A[24];
    u16 parts[6], weapons[4];
    u8 pad66[22];
};
static_assert(sizeof(GlbCharaUnit)==124 && sizeof(Part)==14);
using LdmsUnitModel = GlbCharaUnit;
using f32 = float;
#include "command_recovered.inl"
#include "turn.inl"
struct Records {
    std::array<Item,983> items;
    std::array<Part,412> parts;
    std::array<GlbEquipInfo,440> equipment;
    u8 unkB89[6]{0,255,255,255,255,255};
    struct { u8 unk0,unk1; u16 unk2,unk4; } unkB90[6]{};
    struct { u16 unk14[1]; } unk1880[1]{};
    struct { u8 unk15; u16 unk16[1]; } unk1DA8[1]{};
    u16 unk12F54[5]{};
    struct { u16 unk0,unk2; s32 unk4; u8 unk8; u16 unkA; s32 unkC; } unk12F60[5]{};
    struct { u16 unk2,unk4; } unk12FB0[270]{};
    struct { u16 unk10[1]; } unk144C8[270]{};
    struct { u8 unk13; s32 unk14; } unk1BAE8[270]{};
    u8 limits[5]{10,10,10,10,10};
    void SentoNaibu_SetMaxCharge(int id, int value) {
        require(id >= 6 && id <= 10 && value > 10 && value < 100);
        limits[id-6] = u8(value);
    }
    const Item* GLB_ITEM(u16 id) const { return &items.at(id); }
    const Part& GLB_PARTS(u16 id) const { return parts.at(id); }
    u16 GLB_ITEM_INFONO_OF(u16 id) const { return GLB_ITEM(id)->infoNo; }
    u16 GLB_PARTS_EXSOBI(u16 id) const { return GLB_PARTS(id).unkE; }
#define GLB_DATA this
#include "battle_recovered.inl"
#undef GLB_DATA
};
}

BattleMenu::Slot BattleMenu::placement(int side) const {
    s16 x,y,dx,dy,priority;
    float scale;
    int alpha;
    func_00583670(wheel.unk6,&x,&y);
    func_005836D0(side,wheel.unk5,&dx,&dy,&priority,&scale,&alpha);
    return {x+dx,y+dy,alpha,priority};
}
void BattleMenu::tick(float dt) {
    if (step==Playback) {
        const auto& hit=turn.hits.at(action);
        bool melee=hit.melee();
        auto crosses=[&](float t){ return actionTime<t && actionTime+dt>=t; };
        if(crosses(melee?.33f:20.f/30)) sound::play(melee?0x125:0x10e);
        if(hit.delta<0 && crosses(hit.contact())) sound::play(melee?0x11e:0x11a);
        if(!hit.hp && crosses(hit.contact()+.3f)) sound::play(0x11f);
        actionTime+=dt;
        if (actionTime>=hit.duration()) {
            actionTime-=hit.duration();
            if (++action==turn.hits.size()) step=Pending;
        }
        return;
    }
    elapsed += dt*60;
    while (elapsed >= 1) { func_00582D40(&wheel); elapsed -= 1; }
}
bool BattleMenu::won() const {
    if(step!=Pending || turn.player.hp<=0) return false;
    if(!setup.terrain) return !turn.enemy.hp;
    for(auto& e:turn.enemies) if(e.id!=0xffff && e.hp>0) return false;
    return true;
}
void BattleMenu::cycle(int direction) {
    for(int n=0;n<5;n++) {
        target=(target+direction+5)%5;
        auto& e=setup.opponents[target];
        if(e.id!=0xffff && e.hp>0) break;
    }
}
int BattleMenu::focus() const {
    if(step!=Playback) return target;
    auto& hit=turn.hits.at(action);
    return (hit.actor?hit.actor:hit.target)-6;
}
int BattleMenu::shownHp(int i) const {
    if(step==Pending) return turn.enemies[i].hp;
    int hp=setup.opponents[i].hp;
    if(step==Playback) for(size_t j=0;j<=action;++j) {
        auto& h=turn.hits[j];
        if(h.target==6+i && (j<action || actionTime>=h.damageTime()+.5f)) hp=h.hp;
    }
    return hp;
}
bool BattleMenu::input(uint16_t pad) {
    if (step==Attack || step==Target || step==Pending) {
        if(pad==0x20 || pad==0x40) sound::play(pad==0x20?0xfe:0xfd);
        else if(step==Attack && (pad==0x1000 || pad==0x4000)) sound::play(0xfc);
    }
    if (step == Pending) {
        if(pad!=0x40 && pad!=0x20) return false;
        if(won() || !turn.player.hp) return true;
        setup.player=turn.player;
        if(setup.terrain) {
            setup.opponents=turn.enemies;
            if(!setup.opponents[target].hp) cycle(1);
            seed=turn.rng;
        } else {
        setup.opponents[2]=turn.enemy;
        // Calibrated presentation draws to the next enemy intent. The two
        // captured exchanges have 26 and 24 draws to the next menu, with
        // the decision starting eight draws before the sampled menu state.
        seed=turn.rng;
        for(int n=turn.hits.size()==4?16:18;n;--n) seed=seed*0x10dcdu+1;
        auto preview=std::make_unique<FirstTurn>(setup);
        auto choice=preview->choose(seed,turn.enemy.charge);
        setup.enemyIntent=choice.waza==550?1:0;
        }
        ++rounds;
        wheel={}; command={}; selected=0; elapsed=0;
        step=Commands;
        return false;
    }
    if (step == Commands) {
        if (pad == 0x20) return !rounds;
        commandPad(&wheel,pad);
        if (wheel.result == 1 && wheel.unk4 == 0) {
            step = Attack;
            wheel.suspend = 1;
        }
    } else if (step == Attack) {
        if (pad == 0x20) {
            step = Commands;
            wheel.result = -1;
            wheel.suspend = 0;
            wheel.state = 1;
        } else if (pad == 0x1000 || pad == 0x4000) selected ^= 1;
        else if (pad == 0x40) {
            // func_0051D7E0 cases 1 and 2, SELLIST_BukiGetInfo.
            const auto& choice = setup.attacks[selected];
            if(setup.gear[selected].cost>setup.player.charge) { sound::play(0xff); return false; }
            command.actor = 0;
            command.kind = 1;
            command.item = choice.item | (choice.mount == 4 ? 0x8000 : 0);
            command.extra = 0xff;
            step = Target;
        }
    } else if (step == Target) {
        if(setup.terrain && (pad&0xf000)) {
            cycle((pad&0x9000)?-1:1);
            sound::play(0xfc);
            return false;
        }
        if (pad == 0x20) {
            command = {};
            step = Attack;
        } else if (pad == 0x40) {
            // SNTTGTSEL_GetData, single enemy. Slots 6..10 follow the party.
            for (int i=0; i<5; ++i) if (i==target && setup.opponents[i].id!=0xffff) {
                command.targets[0] = uint8_t(i+6);
                command.targets[1] = 0xff;
                // Start the tutorial from the isolated slot 5 random stream.
                auto calc=std::make_unique<FirstTurn>(setup);
                turn=calc->calculate(command,seed);
                action=0; actionTime=0;
                step = Playback;
                break;
            }
        }
    }
    return false;
}

static GlbCharaUnit loadStarter(const Bytes& global,Records& db) {
    require(get<uint32_t>(global,0)==0x47524d && get<uint32_t>(global,4)==global.size()
            && get<uint32_t>(global,8)==12);
    auto items = table(global,2,983*40);
    auto equip = table(global,4,440*32);
    auto parts = table(global,5,412*20);
    for (size_t i=0; i<db.items.size(); ++i) db.items[i] = get<Item>(items,i*40+32);
    for (size_t i=0; i<db.parts.size(); ++i) db.parts[i] = get<Part>(parts,i*20+2);
    for (size_t i=0; i<db.equipment.size(); ++i) db.equipment[i] = get<GlbEquipInfo>(equip,i*32+8);
    auto gm = get<GlbCharaUnit>(table(global,1,124),0);
    // Title setup runs func_0051B9D0 before func_0051BD78.
    for (int i=0; i<6; ++i) {
        if (gm.sobi[i].itemNo != 0xffff)
            require(db.equipment.at(db.GLB_ITEM(gm.sobi[i].itemNo)->infoNo).unkE <= 5);
        db.GLB_SetCharaUnitSobiIchi(&gm,i);
    }
    db.GLB_SetCharaUnitExSobi(&gm);
    db.GLB_SetCharaUnitStatus(&gm);
    return gm;
}
static Starter describe(const Bytes& global,const GlbCharaUnit& gm,const Records& db) {
    Starter result;
    std::copy_n(gm.parts,6,result.parts.begin());
    result.mounts={gm.sobi[0].itemNo,gm.sobi[1].itemNo};
    result.stats={gm.unk16,gm.unk18,gm.unk1A,gm.unk1C,gm.unk1E};
    result.tp=get<u16>(table(global,0,120),20);
    result.cost=gm.unk15;
    result.bodyHp=db.GLB_PARTS(db.GLB_ITEM(gm.parts[0])->infoNo).unk2;
    return result;
}
Starter starter(const Bytes& global) {
    Records db{};
    auto gm=loadStarter(global,db);
    return describe(global,gm,db);
}
BattleSetup firstBattle(const Bytes& global,const Bytes& sento,const std::array<unsigned,5>& enemies,unsigned durability,unsigned terrain) {
    Records db{};
    auto gm=loadStarter(global,db);
    auto party=describe(global,gm,db);
    gm.unk16=s16(party.maxHp(durability));
    auto items=table(global,2,983*40);
    auto equip=table(global,4,440*32);
    db.unk1880[0].unk14[0] = u16(party.tp);
    db.unk1DA8[0] = {gm.unk15,{u16(gm.unk16)}};
    auto roster = table(global,8,270*20);
    auto pilots = table(global,9,270*112);
    auto units = table(global,10,270*100);
    for (int i=0; i<5; ++i) {
        unsigned id = enemies[i];
        require(id == 0xffff || id < 270);
        db.unk12F54[i] = u16(id);
        if (id == 0xffff) continue;
        auto ms = get<u16>(roster,id*20+2), pilot = get<u16>(roster,id*20+4);
        require(ms < 270 && pilot < 270);
        db.unk12FB0[id] = {ms,pilot};
        db.unk144C8[pilot].unk10[0] = get<u16>(pilots,pilot*112+16);
        db.unk1BAE8[ms] = {units[ms*100+19],get<s32>(units,ms*100+20)};
        require(db.unk1BAE8[ms].unk13 < 100);
    }
    db.start();
    BattleSetup result;
    result.starterBody=gm.parts[0];
    result.terrain=terrain;
    if(!terrain) {
    require(enemies[2]<270);
    result.experience=get<u16>(roster,enemies[2]*20+12);
    result.credits=get<u16>(roster,enemies[2]*20+14);
    }
    auto label = [](View bytes) {
        size_t n = 0;
        while (n < bytes.size() && bytes[n]) ++n;
        return std::string(reinterpret_cast<const char*>(bytes.data()),n);
    };
    // The preview exposes the first two mounts in retail order.
    for (int i=0; i<2; ++i) {
        auto item = gm.sobi[i].itemNo;
        require(item < 983 && gm.sobi[i].ichi != 0xffff);
        result.attacks[i] = {gm.sobi[i].ichi,item,label(items.subspan(item*40,30))};
    }
    auto pilotStats=table(global,0,32);
    result.stats[0]={gm.unk18,gm.unk1A,gm.unk1C,gm.unk1E,get<s16>(pilotStats,22),
        get<s16>(pilotStats,24),get<s16>(pilotStats,26)};
    auto weapon=[&](u16 item) {
        auto info=db.items.at(item).infoNo;
        require(info<440);
        auto record=equip.subspan(info*32,32);
        return BattleSetup::Attack{item,record[0],record[4],record[5],record[15],get<s16>(record,2),
                        label(items.subspan(item*40,30))};
    };
    for(int i=0;i<2;i++) result.gear[i]=weapon(result.attacks[i].item);
    if(!terrain) {
    require(enemies[2] < 270);
    result.enemyName = label(units.subspan(db.unk12FB0[enemies[2]].unk2*100,18));
    // Logic pattern 1, charge rule 0, single target and no techniques.
    auto logic=roster.subspan(enemies[2]*20+16,4);
    require(logic[0]==1 && !logic[1] && !logic[2] && logic[3]<8);
    result.strategy=logic[3];
    result.weights=get<std::array<u8,4>>(sento,0x58fd40-0x516a80+4*result.strategy);
    for(int i=0;i<2;i++) result.gear[2+i]=weapon(get<u16>(roster,enemies[2]*20+6+2*i));
    }
    for(int i=0;i<5;++i) {
        unsigned id=enemies[i];
        if(id==0xffff) continue;
        auto unit=units.subspan(db.unk12FB0[id].unk2*100,100);
        auto pilot=pilots.subspan(db.unk12FB0[id].unk4*112,112);
        auto& slot=result.units[i];
        slot.stats={get<s16>(unit,24),get<s16>(unit,26),get<s16>(unit,28),get<s16>(unit,30),
            get<s16>(pilot,18),get<s16>(pilot,20),get<s16>(pilot,22)};
        slot.name=label(unit.first(18));
        slot.maxHp=get<s32>(unit,20);
        slot.parts=get<std::array<u16,6>>(unit,58);
        if(!terrain) { result.stats[1]=slot.stats; continue; }
        result.experience+=get<u16>(roster,id*20+12);
        result.credits+=get<u16>(roster,id*20+14);
        for(int j=0;j<6 && slot.count<2;++j) {
            auto item=get<u16>(unit,36+j*4);
            if(item>=983 || db.items[item].infoNo>=440) continue;
            result.gear[2+i*2+slot.count++]=weapon(item);
        }
    }
    auto& p = db.unkB90[0];
    result.player = {p.unk0,p.unk2,p.unk4,p.unk1};
    result.gmStats = {gm.unk16,gm.unk18,gm.unk1A,gm.unk1C,gm.unk1E};
    for (int i=0; i<5; ++i) {
        auto& e = db.unk12F60[i];
        result.opponents[i] = {e.unk0,e.unk2,e.unk4,e.unk8,db.limits[i],e.unkA,e.unkC};
    }
    result.playerMax=result.player.hp; result.enemyMax=result.opponents[2].hp;
    if(terrain) return result;
    // Preview the same decision on a separate calculator, without consuming turn RNG.
    auto preview=std::make_unique<FirstTurn>(result);
    auto decision=preview->choose(BattleSetup::firstSeed,result.opponents[2].charge);
    result.enemyIntent=4;
    for (int i:{2,3}) if (result.gear[i].item==decision.waza)
        result.enemyIntent=result.gear[i].kind<5 ? 1 : 0;
    return result;
}
}
