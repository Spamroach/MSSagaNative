#include "sound.h"
#include "game_config.h"
#include "battle.h"
#include <cstring>
#include <algorithm>
#include <bit>
#include <memory>
#include <stdexcept>
#include <span>
#include <source_location>

namespace field {
struct EnemyLogicData {
    Bytes image,global;
    std::array<uint32_t,77> boss{};
    std::array<uint32_t,5> strategies{};
};
namespace {
using u8 = uint8_t;
using s8 = int8_t;
using u16 = uint16_t;
using s16 = int16_t;
using s32 = int32_t;
using u32 = uint32_t;
using View = std::span<const u8>;
void require(bool ok,std::source_location where=std::source_location::current()) {
    if (!ok) throw std::runtime_error("Battle check failed in "+std::string(where.function_name())+
                                      " at line "+std::to_string(where.line()));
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
// Thin views of the GLB fields consumed by the matched common equipment routines.
#include "equipment_records.inl"
struct GarageRecords {
    struct Pair { u16 type=0xffff,part=0xffff; };
    struct GlbRec1DA8 { Pair unk22[6],unk3A[6]; u16 unk52[10]; } unk1DA8[1];
    struct GlbRecBFA8 { u8 unkE,unkF; u32 unk10; u8 unk4; } unkBFA8[440];
    struct { u16 unk20; } unk22FC[983];
    struct { u16 unkE; u32 unk10; } unkF6A8[412];
#define GLB_DATA this
#include "garage_recovered.inl"
    int commands(const GlbCharaUnit& ms,u16* bukiList,u16* posList) {
        auto& unit=unk1DA8[0];
        for(int j=0;j<6;++j) {
            unit.unk22[j]={ms.sobi[j].ichi,ms.sobi[j].itemNo};
            unit.unk52[j]=ms.parts[j];
        }
        auto* parts=unit.unk22;
        u16 msNo=0,sobi0=ms.parts[0],sobi3=ms.parts[3],sobi4=ms.parts[4],buki;
        s32 i,count,side=1;
#include "party_commands.inl"
    }
#undef GLB_DATA
    void load(View items,View parts,View equip) {
        for(int i=0;i<983;++i) unk22FC[i].unk20=get<u16>(items,40*i+32);
        for(int i=0;i<412;++i) unkF6A8[i]={get<u16>(parts,20*i+14),get<u32>(parts,20*i+16)};
        for(int i=0;i<440;++i) unkBFA8[i]={equip[32*i+14],equip[32*i+15],get<u32>(equip,32*i+16),equip[32*i+4]};
    }
    void rebuild(GlbCharaUnit& ms,View items,View parts,View equip,Starter::MountKeys* keys,int pos=-1,unsigned defer=0) {
        load(items,parts,equip);
        auto& unit=unk1DA8[0];
        for(int i=0;i<6;++i) {
            unit.unk22[i]={ms.sobi[i].ichi,ms.sobi[i].itemNo};
            // The recovered compactor shifts the matching coordinate pair
            // (unk3A) with each mount. Carry its board key through that move.
            if(keys) unit.unk3A[i]={(*keys)[i],ms.sobi[i].itemNo};
            unit.unk52[i]=ms.parts[i];
        }
        std::copy_n(ms.weapons,4,unit.unk52+6);
        // BMAP applies the new arm after deleting conflicting equipment.
        // Hold its built-in item until the surviving mounts are in place.
        for(int side:{3,4}) if(defer&(1u<<side))
            unkF6A8[unk22FC[ms.parts[side]].unk20].unkE=0xffff;
        ComonNaibu_PutOnNaizoParts(0,pos);
        for(int i=0;i<6;++i) {
            ms.sobi[i]={unit.unk22[i].type,unit.unk22[i].part};
            if(keys) (*keys)[i]=unit.unk3A[i].part==unit.unk22[i].part?unit.unk3A[i].type:0xffff;
        }
    }
};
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

static void verifyStatusCommands(const Bytes& global) {
    Bytes data=global;
    auto pilot=get<u32>(data,12),mount=get<u32>(data,16)+36;
    auto write=[&](unsigned off,u16 value){ std::memcpy(data.data()+off,&value,2); };
    Story story{};
    auto fixture=[&](int first,int last) {
        for(int k=0;k<14;++k) write(pilot+88+2*k,u16(first+k<=last?first+k:65535));
        auto s=firstBattle(data,{},{0xffff,0xffff,166,0xffff,0xffff},0,42,&story,nullptr);
        s.enemyResist[2]=s.enemyFlags[2]=s.suitFlags[0]=0;
        s.units[2].maxHp=s.opponents[2].hp=9999;
        s.units[2].count=0; s.player.charge=10; s.player.tp=100;
        return s;
    };
    auto cast=[](const BattleSetup& s,u16 id,u8 target,u16 item=0x7fff,u8 kind=3) {
        BattleCommand cmd{}; cmd.actor=0; cmd.kind=kind; cmd.item=id; cmd.extra=item;
        cmd.targets[0]=target; cmd.targets[1]=255;
        return std::make_unique<FirstTurn>(s)->calculate(cmd,0x12345678);
    };
    write(mount+4,478); write(mount+8,479);
    for(int first:{11,21,35}) {
        auto s=fixture(first,first==11?20:first==21?34:42);
        for(auto& m:s.boosts[0]) {
            if(m.id==42 || m.id==11 || m.id==12 || m.id==13) {
                require(!s.canBoost(0,m)); continue;
            }
            require(s.canBoost(0,m));
            auto turn=cast(s,m.id,m.friendly()?0:8,m.chooseGun()?478:0x7fff);
            require(turn.hits.front().charge==10-m.cost && turn.hits.front().name==m.name);
            if(m.id==37) require(turn.enemy.flags==0x44400 && turn.player.charge==6 &&
                                  turn.hits.front().charge==4 && turn.enemy.hp==9999);
            if(m.id==40) require(turn.enemy.flags==0x11100);
            if(m.id==38) require(turn.player.flags==0x8080);
            if(m.id==41) require(turn.player.flags==0x8880);
        }
    }
    // Windowed PCSX2 shield fixture. A Metal Shield and a Metal Guard
    // occupy opposite sides. The incoming strike must leave HP intact.
    write(mount+12,412); write(mount+16,435);
    auto shield=fixture(42,42);
    require(shield.canBoost(0,shield.boosts[0].at(0)));
    shield.player.hp=shield.playerMax=99;
    shield.units[2].count=1;
    shield.gear[6]=shield.choice(0,0);
    auto guarded=cast(shield,42,0);
    require(guarded.hits.front().charge==6 && guarded.player.charge==8 &&
            guarded.player.hp==99 && guarded.hits.size()==2 && guarded.hits.back().delta==0);
    write(mount+12,65535); write(mount+16,65535);
    write(mount,540);
    auto sword=fixture(11,13);
    for(auto id:{11,13}) require(cast(sword,u16(id),8).hits.front().charge==13-id);
    write(mount,609);
    for(int first:{6,32,53}) {
        for(int k=0;k<28;++k) write(pilot+32+k*2,u16(first+k<=56?first+k:65535));
        auto s=fixture(37,41);
        for(auto& tech:s.techniques[0]) {
            if(!tech.statusOnly() && !(tech.id>=6 && tech.id<=11)) continue;
            auto turn=cast(s,tech.id,tech.offensive()?8:0,0xffff,2);
            require(turn.player.tp==100-tech.tp && turn.hits.front().charge==9);
            if(tech.id==32) require(turn.player.flags==0x200);
            if(tech.id==27) require(turn.player.flags==2);
        }
    }
    auto s=fixture(37,41);
    auto c=std::make_unique<FirstTurn>(s);
    c->applyEffects(8,{16,255,255});
    require(c->unit(8).flags==4);
    c->SentoNaibu_JyotaiJikko();
    c->syncTimers(true);
    s.opponents[2]=c->unit(8);
    c=std::make_unique<FirstTurn>(s);
    c->SentoNaibu_JyotaiJikko(); require(c->unit(8).flags==4);
    c->SentoNaibu_JyotaiJikko(); require(!c->unit(8).flags);
    c->applyEffects(8,{20,255,255});
    require(c->SentoNaibu_KodoKanoChk(8)<0);
    c->resolveStatusTech(8,{38,34,255});
    require(c->unit(8).flags==32);
    c->applyEffects(8,{20,255,255});
    require(c->unit(8).flags==32);
    c->applyEffects(8,{22,23,255});
    require(c->unit(8).status==3);
    c->resolveStatusTech(8,{45,35,255});
    require(c->unit(8).status==256);
    c->applyEffects(8,{26,255,255});
    require(c->unit(8).status==256);
    for(int id:{29,31,33}) {
        auto r=fixture(id,id);
        r.gear[6]=r.choice(0,id==33?1:0);
        r.units[2].count=1;
        r.opponents[2].charge=10;
        auto response=cast(r,u16(id),0,478);
        if(id==29) {
            require(response.hits.size()>=2 && response.hits[1].actor==8);
            auto support=std::make_unique<FirstTurn>(r);
            support->reactionWeapon[0]=478;
            support->SentoNaibu_SetSentoTokushu(0,5);
            FirstTurn::SentoActResult act{};
            FirstTurn::SentoComd counter{8,{0,255},1,r.gear[6].item,0xffff};
            support->func_00557128(&counter,&act,1,0);
            require(support->out.hits.at(0).name=="Snipe Assist" && support->out.hits.at(0).target==8);
        } else {
            require(response.hits.size()==2 && response.hits.back().actor==0 &&
                    response.hits.back().item==478 && response.hits.back().target==8 &&
                    response.hits.back().charge==10-r.boosts[0].front().cost);
        }
    }
}

#include "verify_enemy.inl"
void verifyBattleTechniques(const Bytes& global) {
    // Disposable copy, matching the pilot slot edits used in windowed PCSX2.
    Bytes data=global;
    auto base=get<u32>(data,12)+32;
    constexpr u16 learned[]={0,3,18,19,20,21,22,23,38,40,1,2,4,5,39,41,42,43,52};
    std::memcpy(data.data()+base,learned,sizeof learned);
    constexpr u16 skills[]={0,1,2,3,4,5,6,7,8,9,10,12};
    std::memcpy(data.data()+base+56,skills,sizeof skills);
    Story story{}; story.companion=2; story.fritzHp=50;
    auto setup=firstBattle(data,{},{166,0xffff,166,0xffff,166},0,42,&story,nullptr);
    require(setup.techniques[0].size()==std::size(learned));
    for(int i=0;i<3;++i) {
        int k=2*i;
        setup.units[k].count=0;
        setup.units[k].maxHp=setup.opponents[k].hp=9999;
        setup.enemyFlags[k]=0;
    }
    setup.playerMax=setup.partnerMax=1000; setup.player.hp=setup.partner.hp=100;
    setup.player.charge=4; setup.player.tp=55; setup.partner.charge=1;
    auto cast=[&](int index,int target) {
        BattleCommand cmd{}; cmd.actor=0; cmd.kind=2; cmd.item=learned[index];
        cmd.targets[0]=u8(target); cmd.targets[1]=255;
        return std::make_unique<FirstTurn>(setup)->calculate(cmd,0x12345678);
    };
    for(int i=0;i<int(std::size(learned));++i) {
        auto& tech=setup.techniques[0][i];
        require(tech.id==learned[i]);
        setup.partner.hp=tech.revive()?0:100;
        setup.player.tp=100;
        auto turn=cast(i,tech.offensive()?8:1);
        require(turn.player.tp==100-tech.tp && turn.player.charge==5 &&
                turn.hits.size()==(tech.group()?(tech.offensive()?3:2):1));
        for(auto& hit:turn.hits) {
            require(hit.item==tech.id && hit.actor==0 && hit.charge==3 && !hit.counter);
            if(tech.offensive()) require(hit.delta<0 && hit.hp==9999+hit.delta && hit.target>=6);
            else if(hit.energy()) require(hit.targetCharge==(tech.id==38?4:10));
            else require(hit.delta>0 && hit.hp<=1000 && !(turn.partner.flags&0x40));
        }
    }
    setup.player.tp=55;
    require(cast(8,0).hits.at(0).charge==7);
    BattleMenu test{};
    test.setup=setup; test.setup.partner={}; test.target=2;
    test.resetWheel(); test.tick(.2f);
    test.input(0x4000); test.input(0x4000); test.input(0x40);
    require(test.step==BattleMenu::Techniques);
    test.input(0x2000); test.input(0x40);
    require(test.step==BattleMenu::TechTarget && test.selected==1);
    test.input(0x20); test.setup.player.tp=5; test.input(0x40);
    require(test.step==BattleMenu::Techniques);
    test.setup.player.tp=55; test.input(0x40); test.input(0x40);
    require(test.step==BattleMenu::Playback && test.turn.hits.size()==3 &&
            test.turn.hits.front().charge==3 && test.turn.player.tp==49);
    require(setup.boosts[0].size()==12 && setup.boosts[0][1].id==7 &&
            !setup.canBoost(0,setup.boosts[0][0]));
    auto mount=get<u32>(data,16)+36;
    u16 axe=550;
    std::memcpy(data.data()+mount,&axe,2);
    auto armed=firstBattle(data,{},{166,0xffff,166,0xffff,166},0,42,&story,nullptr);
    armed.player.charge=4;
    require(armed.canBoost(0,armed.boosts[0][0]) && !armed.canBoost(0,armed.boosts[0][1]));
    for(int i:{0,2,4}) armed.units[i].count=0;
    BattleMenu boost{};
    boost.setup=armed; boost.setup.partner={}; boost.resetWheel(); boost.tick(.2f);
    boost.input(0x4000); boost.input(0x40);
    require(boost.step==BattleMenu::Boosts);
    boost.setup.player.charge=3; boost.input(0x40);
    require(boost.step==BattleMenu::Boosts);
    boost.setup.player.charge=4; boost.input(0x40);
    require(boost.step==BattleMenu::BoostTarget);
    boost.input(0x20); boost.input(0x40); boost.input(0x40);
    require(boost.step==BattleMenu::Playback && boost.turn.hits.front().charge==0 &&
            boost.turn.hits.front().item==550 && boost.turn.player.tp==armed.player.tp);
    u16 sword=540;
    std::memcpy(data.data()+mount,&sword,2);
    armed=firstBattle(data,{},{166,0xffff,166,0xffff,166},0,42,&story,nullptr);
    for(int i:{0,2,4}) armed.units[i].count=0;
    for(auto& m:armed.boosts[0]) {
        armed.player.charge=m.cost;
        BattleCommand cmd{}; cmd.actor=0; cmd.kind=3; cmd.item=m.id; cmd.extra=0x7fff;
        cmd.targets[0]=8; cmd.targets[1]=255;
        auto turn=std::make_unique<FirstTurn>(armed)->calculate(cmd,0x12345678);
        require(turn.hits.size()==(m.group()?3:1));
        for(auto& hit:turn.hits) require(hit.item==540 && hit.charge==0 && hit.delta<0 && hit.name==m.name);
    }
    constexpr u16 more[]={21,22,24,26,43,44,45,46,47,48,65535,65535,65535,65535};
    std::memcpy(data.data()+base+56,more,sizeof more);
    constexpr u16 weapons[]={609,479,478,457,447,448};
    for(int j=0;j<6;++j) std::memcpy(data.data()+mount+4*j,weapons+j,2);
    armed=firstBattle(data,{},{166,0xffff,166,0xffff,166},0,42,&story,nullptr);
    armed.partner={};
    for(int i:{0,2,4}) {
        armed.units[i].count=0; armed.enemyFlags[i]=0;
        armed.units[i].maxHp=armed.opponents[i].hp=9999;
    }
    auto& slots=armed.comboSlots[0];
    require(armed.boosts[0].size()==10 && slots[2]==478 && slots[3]==479 &&
            slots[4]==448 && slots[5]==447 && slots[6]==457 && slots[7]==573);
    armed.player.charge=4;
    boost={}; boost.setup=armed; boost.resetWheel(); boost.tick(.2f);
    for(int pad:{0x4000,0x40,0x40,0x40}) boost.input(pad);
    require(boost.step==BattleMenu::BoostWeapon);
    boost.input(0x4000); boost.input(0x40);
    require(boost.step==BattleMenu::BoostTarget);
    boost.input(0x20); require(boost.step==BattleMenu::BoostWeapon);
    boost.input(0x40); boost.input(0x40);
    require(boost.step==BattleMenu::Playback && boost.turn.hits.front().item==479 &&
            boost.turn.hits.front().charge==0 && !boost.turn.hits.front().melee());
    for(auto& m:armed.boosts[0]) {
        armed.player.charge=m.id==45?10:m.cost;
        require(armed.canBoost(0,m));
        BattleCommand cmd{}; cmd.actor=0; cmd.kind=3; cmd.item=m.id; cmd.extra=m.chooseGun()?478:0x7fff;
        cmd.targets[0]=8; cmd.targets[1]=255;
        auto result=std::make_unique<FirstTurn>(armed)->calculate(cmd,0x12345678);
        require(result.hits.size()==(m.group()?3:1));
        for(auto& hit:result.hits) require(hit.charge==(m.id==45?3:0) && hit.name==m.name && hit.delta<0 &&
                                          hit.melee()==(m.id==43));
    }
    // Leave arm slots empty. Gatling Fire still uses the shoulder cannon
    // at swing 5. Double Arms and Gatling Body should be unavailable.
    std::memset(data.data()+mount+16,255,2);
    std::memset(data.data()+mount+20,255,2);
    armed=firstBattle(data,{},{166,0xffff,166,0xffff,166},0,42,&story,nullptr);
    armed.player.charge=10;
    for(auto& m:armed.boosts[0]) {
        require(armed.canBoost(0,m)==(m.id!=44 && m.id!=46));
        if(m.id!=47) continue;
        for(int i:{0,2,4}) armed.units[i].count=0;
        BattleCommand cmd{}; cmd.actor=0; cmd.kind=3; cmd.item=47; cmd.extra=0x7fff;
        cmd.targets[0]=8; cmd.targets[1]=255;
        auto turn=std::make_unique<FirstTurn>(armed)->calculate(cmd,0x12345678);
        require(turn.hits.front().charge==1 && turn.hits.front().delta<0);
    }
    verifyStatusCommands(global);
}

void verifyBattleSlots(const BattleSetup& setup) {
    auto calc=std::make_unique<FirstTurn>(setup);
    auto& c=*calc;
    // A non-identity party permutation and a reserve unit exercise the actual
    // recovered accessors without adding synthetic characters to a live save.
    c.mikata[1]=4; c.mikata[5]=2;
    c.chara[4].msNo=3; c.msHp[3].maxHp=130;
    c.chara[4].hp=78; c.chara[4].charge=7; c.chara[4].tp=16;
    c.chara[2].hp=35;
    require(c.TekiMikataHantei(1)==1 && c.TekiMikataHantei(7)==2);
    require(c.Naibu_GetNowHp(1)==78 && c.Naibu_GetMaxHp(1)==130 && c.Naibu_GetNowTp(1)==16);
    require(c.SentoNaibu_GetNowCharge(1)==7 && c.SentoNaibu_GetMaxCharge(1)==10);
    require(c.SentoNaibu_KodoKanoChk(1)==0 && c.SentoNaibu_KodoKanoChk(5)==-1);
    for(u8 id:{2,6,11,255}) {
        require(c.TekiMikataHantei(id)==-1 && c.Naibu_GetNowHp(id)==-1 && c.Naibu_GetMaxHp(id)==-1);
        require(c.Naibu_HpZogen(id,1)==-1 && c.SentoNaibu_GetNowCharge(id)==-1);
    }
    c.chara[4].status=0x34;
    require(c.Naibu_CharJyotaiChk(1,2)==1 && c.SentoNaibu_KodoKanoChk(1)==-1);
    require(c.Naibu_HpZogen(1,100)==130 && c.Naibu_HpZogen(1,-131)==0);
    require(c.chara[4].status==0x30 && c.Naibu_MsJyotaiChk(1,6)==1 && c.SentoNaibu_KodoKanoChk(1)==-1);
    require(c.Naibu_HpZogen(7,-999)==0 && c.Naibu_MsJyotaiChk(7,6)==1 && c.SentoNaibu_KodoKanoChk(7)==-1);
    require(c.Naibu_GetNowHp(0)==setup.player.hp && c.Naibu_GetNowHp(8)==setup.opponents[2].hp);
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
        if(!hit.selfAction() && crosses(melee?.33f:20.f/30)) sound::play(hit.healing()?0xfd:melee?0x125:0x10e);
        if(hit.delta<0 && crosses(hit.contact())) sound::play(melee?0x11e:0x11a);
        if(!hit.hp && crosses(hit.contact()+.3f)) sound::play(0x11f);
        actionTime+=dt;
        if (actionTime>=hit.duration()) {
            actionTime-=hit.duration();
            if (++action==turn.hits.size()) step=Pending;
        }
        return;
    }
    if(step==Commands && setup.terrain) wheel.cmdOk[3]=(available(0)>0 || available(1)>0)?0:-1;
    elapsed += dt*60;
    while (elapsed >= 1) { func_00582D40(&wheel); elapsed -= 1; }
}
bool BattleMenu::won() const {
    if(step!=Pending || defeated()) return false;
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
    if(hit.actor>=6 && hit.target>=6) return hit.target-6;
    if(hit.healing() || hit.selfAction() || (hit.actor<6 && hit.target<6)) return target;
    return (hit.actor>=6?hit.actor:hit.target)-6;
}
Combatant BattleMenu::allyShown(int who) const {
    if(step==Pending) return who==2?turn.third:who?turn.partner:turn.player;
    auto shown=setup.ally(who);
    if(step==Playback) for(size_t j=0;j<=action;++j) {
        auto& h=turn.hits[j];
        if(h.actor==who) {
            shown.charge=h.charge;
            if(h.technique()) shown.tp=(who==2?turn.third:who?turn.partner:turn.player).tp;
        }
        if(h.target==who && (j<action || actionTime>=h.damageTime())) {
            shown.hp=h.hp;
            if(h.targetCharge>=0) shown.charge=u8(h.targetCharge);
        }
    }
    return shown;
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
void BattleMenu::resetWheel() {
    wheel={}; elapsed=0; selected=0;
    if(setup.terrain) {
        wheel.cmdOk[1]=setup.boosts[actor].empty()?-1:0;
        wheel.cmdOk[2]=setup.techniques[actor].empty()?-1:0;
        wheel.cmdOk[4]=wheel.cmdOk[5]=0;
        wheel.cmdOk[6]=canSwitch && !rounds && queued.actor==255?0:-1;
        if(gamecfg::values[4] && actor>=0 && actor<3) {
            int saved=lastCommand[actor];
            wheel.unk2=u8(saved/4); wheel.unk5=wheel.unk2*7; wheel.unk3=u8(saved%4); wheel.unk4=u8(saved);
        }
    }
}
void BattleMenu::submit() {
    if(setup.terrain) {
        lastCommand[actor]=command.kind==3?1:command.kind==2?2:command.kind-1;
        if(command.kind==1) lastWeapon[actor]=selected;
    }
    if(int next=setup.nextActor(actor+1);next>=0) {
        (queued.actor==255?queued:second)=command;
        command={}; actor=next; step=Commands; resetWheel();
        return;
    }
    auto calc=std::make_unique<FirstTurn>(setup);
    turn=calc->calculate(command,seed,queued,second);
    for(int i=0;i<2;++i) setup.stock[i]-=turn.used[i];
    action=0; actionTime=0;
    step=Playback;
}
void BattleMenu::previewEnemies() {
    if(!setup.logic) return;
    auto preview=std::make_unique<FirstTurn>(setup);
    FirstTurn::SentoComd cmds[12]{};
    preview->D_00437DD0.lcg[0]=seed;
    preview->decide(cmds);
    std::copy_n(preview->intent,5,setup.intents.begin());
}
void BattleMenu::advanceRound() {
    setup.partner=turn.partner;
    setup.third=turn.third;
    actor=turn.player.hp?0:turn.partner.hp?1:2;
    queued={}; second={};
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
    setup.history=turn.history;
    setup.round=++rounds;
    previewEnemies();
    command={}; resetWheel();
    step=Commands;
}
bool BattleMenu::input(uint16_t pad) {
    if(step==Boosts || step==BoostWeapon || step==BoostTarget) {
        auto& list=setup.boosts.at(actor);
        auto& move=list.at(selected);
        if(pad==0x20) {
            if(step==BoostTarget && move.chooseGun()) step=BoostWeapon;
            else if(step!=Boosts) step=Boosts;
            else { step=Commands; resetWheel(); }
            sound::play(0xfe);
        } else if(pad&0xf000) {
            int dir=(pad&0x9000)?-1:1;
            if(step==Boosts) selected=(selected+dir+int(list.size()))%int(list.size());
            else if(step==BoostWeapon) boostWeapon=(boostWeapon+dir+setup.count[actor])%setup.count[actor];
            else if(!move.group() && !move.friendly()) cycle(dir);
            sound::play(0xfc);
        } else if(pad==0x40) {
            if(!setup.canBoost(actor,move)) { sound::play(0xff); return false; }
            if(step==Boosts && move.chooseGun()) {
                boostWeapon=0; step=BoostWeapon;
            } else if(step!=BoostTarget) {
                if(step==BoostWeapon && !move.accepts(setup.choice(actor,boostWeapon))) {
                    sound::play(0xff); return false;
                }
                if(!setup.opponents[target].hp) cycle(1);
                step=BoostTarget;
            } else {
                command={}; command.actor=u8(actor); command.kind=3; command.item=move.id;
                command.extra=move.chooseGun()?setup.choice(actor,boostWeapon).item:0x7fff;
                command.targets[0]=u8(move.friendly()?actor:6+target); command.targets[1]=255;
                submit();
            }
            sound::play(0xfd);
        }
        return false;
    }
    if(step==Techniques || step==TechTarget) {
        auto& list=setup.techniques[actor];
        if(pad==0x20) {
            if(step==TechTarget) step=Techniques;
            else { step=Commands; resetWheel(); }
            sound::play(0xfe);
        } else if(pad&0xf000) {
            int dir=(pad&0x9000)?-1:1;
            if(step==Techniques) {
                if(pad&0xa000) {
                    if((selected^1)<int(list.size())) selected^=1;
                } else {
                    int count=(int(list.size())+1-(selected&1))/2;
                    selected=(selected&1)+2*((selected/2+dir+count)%count);
                }
            } else if(!list[selected].group()) {
                if(list[selected].offensive()) cycle(dir);
                else do { recipient=(recipient+3+dir)%3; } while(setup.ally(recipient).id==0xffff);
            }
            sound::play(0xfc);
        } else if(pad==0x40) {
            if(!canTechnique(selected)) { sound::play(0xff); return false; }
            auto& tech=list.at(selected);
            if(step==Techniques) {
                recipient=actor;
                if(tech.offensive() && !setup.opponents[target].hp) cycle(1);
                if(tech.revive()) for(int i=0;i<3;++i)
                    if(setup.ally(i).id!=0xffff && !setup.ally(i).hp) { recipient=i; break; }
                step=TechTarget;
            } else {
                command={}; command.actor=u8(actor); command.kind=2;
                command.targets[0]=u8(tech.offensive()?6+target:recipient); command.targets[1]=255;
                command.item=tech.id;
                submit();
            }
            sound::play(0xfd);
        }
        return false;
    }
    if(step==Items || step==Recipient) {
        if(pad==0x20) {
            if(step==Recipient) step=Items;
            else { step=Commands; resetWheel(); }
            sound::play(0xfe);
        } else if(pad&0xf000) {
            if(step==Items) selected^=1;
            else {
                int stepBy=(pad==0x1000 || pad==0x8000)?2:1;
                do { recipient=(recipient+stepBy)%3; } while(setup.ally(recipient).id==0xffff);
            }
            sound::play(0xfc);
        } else if(pad==0x40) {
            if(step==Items) {
                recipient=eligible(selected,0)?0:eligible(selected,1)?1:2;
                if(available(selected)<=0 || !eligible(selected,recipient)) { sound::play(0xff); return false; }
                step=Recipient;
            } else {
                if(!eligible(selected,recipient)) { sound::play(0xff); return false; }
                command={}; command.actor=u8(actor); command.kind=4;
                command.targets[0]=u8(recipient); command.targets[1]=255;
                command.item=selected?858:852;
                submit();
            }
            sound::play(0xfd);
        }
        return false;
    }
    if (step==Attack || step==Target || step==Pending) {
        if(pad==0x20 || pad==0x40) sound::play(pad==0x20?0xfe:0xfd);
        else if(step==Attack && (pad==0x1000 || pad==0x4000)) sound::play(0xfc);
    }
    if (step == Pending) {
        if(pad!=0x40 && pad!=0x20) return false;
        if(won() || defeated()) return true;
        advanceRound();
        return false;
    }
    if (step == Commands) {
        if (pad == 0x20) {
            if(queued.actor!=255) {
                actor=second.actor!=255?second.actor:queued.actor; command={};
                if(second.actor!=255) second={}; else queued={};
                resetWheel();
                return false;
            }
            return !rounds;
        }
        if(setup.terrain && (available(0)>0 || available(1)>0)) wheel.cmdOk[3]=0;
        if(setup.terrain) {
            wheel.cmdOk[4]=wheel.cmdOk[5]=0;
            wheel.cmdOk[6]=canSwitch && !rounds && queued.actor==255?0:-1;
            if(int action=gamecfg::shortcut(pad)) {
                if(wheel.cmdOk[3+action]) { sound::play(0xff); return false; }
                wheel.unk4=u8(3+action);
                wheel.result=1;
                sound::play(0xfd);
            } else commandPad(&wheel,pad);
        } else commandPad(&wheel,pad);
        if(wheel.result!=1) wheel.unk4=u8(wheel.unk2*4+wheel.unk3);
        if(wheel.result==1 && (wheel.unk4==4 || wheel.unk4==5)) {
            command={}; command.actor=u8(actor); command.kind=u8(wheel.unk4+1);
            command.targets[0]=u8(actor); command.targets[1]=255;
            submit();
            return false;
        }
        if(wheel.result==1 && wheel.unk4==1 && !setup.boosts[actor].empty()) {
            selected=0; step=Boosts; wheel.suspend=1;
        }
        if(wheel.result==1 && wheel.unk4==2 && !setup.techniques[actor].empty()) {
            selected=0; step=Techniques; wheel.suspend=1;
        }
        if(wheel.result==1 && wheel.unk4==3) {
            selected=0; step=Items; wheel.suspend=1;
        }
        if (wheel.result == 1 && wheel.unk4 == 0) {
            if(setup.terrain && gamecfg::values[4]) selected=std::min(lastWeapon[actor],setup.count[actor]-1);
            step = Attack;
            wheel.suspend = 1;
        }
    } else if (step == Attack) {
        if (pad == 0x20) {
            step = Commands;
            wheel.result = -1;
            wheel.suspend = 0;
            wheel.state = 1;
        } else if (pad == 0x1000 || pad == 0x4000) selected=(selected+setup.count[actor]+(pad==0x1000?-1:1))%setup.count[actor];
        else if (pad == 0x40) {
            // func_0051D7E0 cases 1 and 2, SELLIST_BukiGetInfo.
            const auto& choice=setup.choice(actor,selected);
            if(!choice.usable(setup.ally(actor).charge)) { sound::play(0xff); return false; }
            command.actor = u8(actor);
            command.kind = 1;
            command.item = choice.item | (!setup.terrain && setup.attacks[selected].mount==4 ? 0x8000 : 0);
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
                submit();
                break;
            }
        }
    }
    return false;
}

static GlbCharaUnit loadStarter(const Bytes& global,Records& db,unsigned pilot=0,const SuitBuild* build=nullptr,const Story::Loadout* added=nullptr,const EquipmentRules* rules=nullptr,Starter::MountKeys* keys=nullptr,const Story* quick=nullptr) {
    require(get<uint32_t>(global,0)==0x47524d && get<uint32_t>(global,4)==global.size()
            && get<uint32_t>(global,8)==12);
    auto items = table(global,2,983*40);
    auto equip = table(global,4,440*32);
    auto parts = table(global,5,412*20);
    for (size_t i=0; i<db.items.size(); ++i) db.items[i] = get<Item>(items,i*40+32);
    for (size_t i=0; i<db.parts.size(); ++i) db.parts[i] = get<Part>(parts,i*20+2);
    for (size_t i=0; i<db.equipment.size(); ++i) db.equipment[i] = get<GlbEquipInfo>(equip,i*32+8);
    unsigned source=build && build->present()?build->templateId():pilot;
    bool stored=source==SuitBuild::fromStock;
    if(stored) source=0;
    auto gm = get<GlbCharaUnit>(table(global,1,124*(source+1)),124*source);
    unsigned defer=0;
    if(build && build->present() && !stored)
        for(int side:{3,4}) if(build->parts[side]!=gm.parts[side]) defer|=1u<<side;
    if(build && build->present() && build->leftFirst) defer|=(1u<<3)|(1u<<4);
    if(stored) for(auto& mount:gm.sobi) mount={0xffff,0xffff};
    if(build && build->present()) {
        require(build->complete());
        // For migrated builds the three tracks include the original unit's levels.
        gm.unk12=gm.unk13=gm.unk14=0;
        std::copy_n(build->parts.begin(),6,gm.parts);
        std::copy_n(build->parts.begin()+6,4,gm.weapons);
    }
    // Title setup runs func_0051B9D0 before func_0051BD78.
    for (int i=0; i<6; ++i) {
        if (gm.sobi[i].itemNo != 0xffff)
            require(db.equipment.at(db.GLB_ITEM(gm.sobi[i].itemNo)->infoNo).unkE <= 5);
        db.GLB_SetCharaUnitSobiIchi(&gm,i);
        if(keys) (*keys)[i]=i<4 && gm.sobi[i].itemNo!=0xffff?u16(i):0xffff;
    }
    if(build && build->present()) {
        // Remove in descending TITLE slot order so later indices cannot
        // move underneath us. SUB replaces a deleted melee item in place.
        GarageRecords garage{};
        for(int i=3;i>=0;--i) if(build->detached()&(1u<<i))
            garage.rebuild(gm,items,parts,equip,keys,i,defer);
        garage.rebuild(gm,items,parts,equip,keys,-1,defer);
    } else db.GLB_SetCharaUnitExSobi(&gm);
    bool assigned=quick && (quick->owner[0]==Story::ownerCode(pilot) || quick->owner[1]==Story::ownerCode(pilot));
    if(assigned || (added && *added!=Story::Loadout{})) {
        // Replay accepted placements in insertion order. SUB chooses the
        // empty or integrated slot, then refreshes built-ins after each add.
        if(!rules) throw std::runtime_error("Missing SUB equipment restrictions");
        EquipmentQuery query{};
        query.glb_sobiJoken=*rules;
        for(unsigned i=0;i<983;++i)
            query.unk22FC[i]={items[40*i+31],get<u16>(items,40*i+32)};
        for(unsigned i=0;i<440;++i)
            query.unkBFA8[i]={equip[32*i+14],equip[32*i+15],get<u32>(equip,32*i+16)};
        for(unsigned i=0;i<412;++i) query.unkF6A8[i]={parts[20*i]};
        auto& unit=query.unk1DA8[0];
        std::copy_n(gm.parts,6,unit.unk52);
        std::copy_n(gm.weapons,4,unit.unk52+6);
        GarageRecords garage{};
        auto install=[&](u16 item,int position,u16 key) {
            for(int i=0;i<6;++i) unit.unk22[i]={gm.sobi[i].ichi,gm.sobi[i].itemNo};
            int hand=position==3?0:position==4?1:-1;
            // SUB queries every item before placement. The setter alone accepts
            // excluded arms and can duplicate an occupied template mount.
            if(query.query(item).code!=-1 || !query.project(item,hand) ||
               (position>=0 && query.proposed.type!=position))
                throw std::runtime_error("Cannot restore equipment "+std::to_string(item)+
                    " on body "+std::to_string(gm.parts[0])+" at position "+std::to_string(position));
            gm.sobi[query.proposed.slot]={query.proposed.type,item};
            if(keys) (*keys)[query.proposed.slot]=key;
            garage.rebuild(gm,items,parts,equip,keys,-1,defer);
        };
        if(added) for(int i=0;i<6;++i) {
            auto& mount=(*added)[i];
            if(!mount.item) continue;
            if(!mount.valid()) throw std::runtime_error("Invalid saved equipment record");
            install(mount.item,mount.position,u16(6+i));
        }
        // SUB replaces the built-in fist for 550 and moves the body mount
        // behind 478. Do this before stat calculation and SENTO enumeration.
        if(assigned) for(int i=0;i<2;++i) if(quick->owner[i]==Story::ownerCode(pilot))
            install(u16(Story::weapon[i]),-1,u16(4+i));
    }
    if(defer) {
        GarageRecords garage{};
        // Let the surviving left mount occupy its slot before the right
        // replacement. Each SUB rebuild removes and reappends the body.
        if(build->leftFirst) garage.rebuild(gm,items,parts,equip,keys,-1,1u<<3);
        garage.rebuild(gm,items,parts,equip,keys);
    }
    db.GLB_SetCharaUnitStatus(&gm);
    return gm;
}
static Starter describe(const Bytes& global,const GlbCharaUnit& gm,const Records& db,unsigned pilot,const SuitBuild* build) {
    Starter result;
    if(build && build->present() && build->templateId()!=SuitBuild::fromStock) {
        unsigned offset=124*build->templateId()+18;
        result.factoryLevels=get<std::array<uint8_t,3>>(table(global,1,offset+3),offset);
    }
    std::copy_n(gm.parts,6,result.parts.begin());
    for(int i=0;i<6;++i) {
        result.mounts[i]=gm.sobi[i].itemNo;
        result.positions[i]=gm.sobi[i].ichi;
    }
    result.stats={gm.unk16,gm.unk18,gm.unk1A,gm.unk1C,gm.unk1E};
    result.tp=get<u16>(table(global,0,120*(pilot+1)),120*pilot+20);
    result.cost=gm.unk15;
    auto body=db.GLB_PARTS(db.GLB_ITEM(gm.parts[0])->infoNo);
    result.bodyHp=body.unk2;
    result.bodyMelee=body.unk6;
    result.bodyRanged=body.unk8;
    result.bodySpeed=body.unkC;
    return result;
}
// Replay quick gear exactly as battle setup will, including reserve pilots.
// Keep the camp profiles unmodified so the editor can project each copy once.
void validateAssignedGear(const Bytes& global,const Story& story,const EquipmentRules& rules) {
    Records db{};
    for(int slot=0;slot<2;++slot) {
        auto owner=story.owner[slot];
        if(!owner || (slot && owner==story.owner[0])) continue;
        auto id=Story::ownerPilot(owner);
        loadStarter(global,db,id,&story.garage.pilot.at(id),&story.added.at(id),&rules,nullptr,&story);
    }
}

// Mirror verify_sento_mounts.py's US overlay probes, including non-legal
// combinations to distinguish command enumeration from equip eligibility.
void verifyPartyCommands(const Bytes& global) {
    GarageRecords listing{};
    listing.load(table(global,2,983*40),table(global,5,412*20),table(global,4,440*32));
    Records db{};
    unsigned digest=2166136261u,cases=0;
    auto mix=[&](unsigned value){digest=(digest^value)*16777619u;};
    auto check=[&](const GlbCharaUnit& unit){
        u16 ids[8]{},positions[8]{};
        int n=listing.commands(unit,ids,positions);
        require(n>=0 && n<=7 && (n==7 || ids[n]==0xffff));
        mix(n);
        for(int i=0;i<n;++i){mix(ids[i]);mix(positions[i]);}
        ++cases;
        return n;
    };
    for(unsigned pilot=0;pilot<11;++pilot) check(loadStarter(global,db,pilot));
    auto gm=loadStarter(global,db,0);
    for(int side:{3,4}) for(int arm=side==3?78:127;arm<(side==3?127:174);++arm)
        for(int item=412;item<446;++item){
            auto unit=gm;
            unit.parts[side]=u16(arm);
            unit.sobi[1]={u16(side),u16(item)};
            check(unit);
        }
    gm.sobi[0]={0,531}; gm.sobi[1]={1,478}; gm.sobi[2]={1,480};
    gm.sobi[3]={2,457}; gm.sobi[4]={3,447}; gm.sobi[5]={4,448};
    if(check(gm)!=7 || cases!=3276 || digest!=0x90e05983u)
        throw std::runtime_error("Unexpected SENTO command digest "+std::to_string(digest));
}
Starter starter(const Bytes& global,unsigned pilot,const SuitBuild* build,const Story::Loadout* added,const EquipmentRules* rules,const Story* quick) {
    Records db{};
    Starter::MountKeys keys;
    auto gm=loadStarter(global,db,pilot,build,added,rules,&keys,quick);
    auto result=describe(global,gm,db,pilot,build);
    result.mountKeys=keys;
    return result;
}
SuitExtras suitExtras(const Bytes& global,const uint16_t* options,const Starter* mounted) {
    SuitExtras out{};
    auto items=table(global,2,983*40);
    auto index=[&](unsigned id){return get<u16>(items,40*id+32);};
    for(int i=0;i<4;++i) {
        unsigned id=options[i];
        if(id<351 || id>=412) continue;
        unsigned k=table(global,5,412*20)[20*index(id)];
        out.model[i]=u16(id-351+1);
        out.channel[i]=(k==8 || k==10)?7:6;
    }
    if(mounted) for(int i=0;i<6;++i) {
        unsigned id=mounted->mounts[i],p=mounted->positions[i];
        if(id<412 || id>476 || p<2 || p>4) continue;
        unsigned flag=table(global,4,440*32)[32*index(id)+15];
        if(p>=3 && flag>=31 && flag<=34) continue;
        if(p==4 && id>=435) id+=417;
        out.model[4+i]=u16(id-412+1);
        out.channel[4+i]=uint8_t(p+6);
    }
    return out;
}
BattleSetup firstBattle(const Bytes& global,const Bytes& sento,const std::array<unsigned,5>& enemies,unsigned durability,unsigned terrain,const Story* story,const EquipmentRules* rules) {
    Records db{};
    auto buildFor=[&](unsigned id)->const SuitBuild* {
        return terrain && story ? &story->garage.pilot.at(id) : nullptr;
    };
    auto gm=loadStarter(global,db,0,buildFor(0),terrain && story?&story->added[0]:nullptr,rules,nullptr,terrain?story:nullptr);
    auto party=describe(global,gm,db,0,buildFor(0));
    auto tune=[&](GlbCharaUnit& ms,const Starter& unit,int id) {
        if(!story) return;
        ms.unk18=s16(unit.tuned(1,story->attackLevel[id]));
        ms.unk1A=s16(unit.tuned(2,story->attackLevel[id]));
        ms.unk1E=s16(unit.tuned(4,story->mobilityLevel[id]));
    };
    tune(gm,party,0);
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
    if(terrain && !sento.empty()) {
        auto data=std::make_shared<EnemyLogicData>();
        data->image=sento;
        data->global=global;
        // SNR1 local R_MIPS_32 relocation addends are offsets, never host pointers.
        require(get<u32>(sento,0)==0x31524e53);
        unsigned offset=get<u32>(sento,4),count=get<u32>(sento,8);
        require(offset<=sento.size() && count<=(sento.size()-offset)/12);
        for(unsigned j=0;j<count;++j) {
            auto pos=offset+j*12;
            if(get<u32>(sento,pos+4)!=2) continue;
            auto dst=get<u32>(sento,pos)+0x516a80,addr=get<u32>(sento,pos+8);
            if(dst>=0x592df0 && dst<0x592f24) {
                require(addr>=0x58fe70-0x516a80 && addr<0x592df0-0x516a80);
                data->boss.at((dst-0x592df0)/4)=addr;
            }
            if(dst>=0x593520 && dst<0x593534) {
                require(addr>=0x593418-0x516a80 && addr<0x593520-0x516a80);
                data->strategies.at((dst-0x593520)/4)=addr;
            }
        }
        for(auto pos:data->boss) require(pos!=0);
        for(auto pos:data->strategies) require(pos!=0);
        result.logic=std::move(data);
    }
    // BMAP CMMF_GetSwEffectInfo: formation priority, including the pilot override.
    unsigned kinds=0;
    for(unsigned id:enemies) if(id!=0xffff) {
        auto kind=get<u16>(roster,id*20);
        if(kind<16) kinds|=1u<<(kind&7);
        if(get<u16>(roster,id*20+4)==0xc0) result.switchIndex=8;
    }
    if(!result.switchIndex) for(unsigned k:{6,5,7,4,3,2,1})
        if(kinds&(1u<<k)) { result.switchIndex=k; break; }
    result.starterBody=gm.parts[0];
    auto paintFor=[&](unsigned id) {
        if(auto build=buildFor(id);build && build->present()) return story->paint.at(id);
        return get<Story::Paint>(table(global,1,124*(id+1)),124*id+102);
    };
    result.leadParts=party.parts;
    result.extras[0]=suitExtras(global,gm.weapons,&party);
    result.leadPaint=paintFor(0);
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
        if(terrain && gm.sobi[i].itemNo==0xffff) { result.count[0]=i; break; }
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
                        label(items.subspan(item*40,30)),record[20]};
    };
    for(int i=0;i<result.count[0];i++) result.gear[i]=weapon(result.attacks[i].item);
    GarageRecords listing{};
    if(terrain && story) listing.load(items,table(global,5,412*20),equip);
    int shields[3]{};
    auto mounts=[&](int who,const GlbCharaUnit& ms,int first) {
        std::copy_n(ms.parts,6,result.aiParts[who].begin());
        std::copy_n(ms.weapons,4,result.aiParts[who].begin()+6);
        for(int k=0;k<6;++k) {
            result.aiMounts[who][2*k]=ms.sobi[k].ichi;
            result.aiMounts[who][2*k+1]=ms.sobi[k].itemNo;
        }
        for(auto& mount:ms.sobi) if(mount.itemNo!=0xffff) {
            auto id=mount.itemNo;
            if((mount.ichi==3 && (id==445 || weapon(id).kind==30)) ||
               (mount.ichi==4 && id>=412 && id<=445)) ++shields[who];
        }
        u16 ids[7]{};
        result.count[who]=listing.commands(ms,ids,result.positions[who].data());
        require(result.count[who]>0 && result.count[who]<=7);
        for(int i=0;i<result.count[who];++i) {
            result.gear[first+i]=weapon(ids[i]);
            result.equipped[who][i]=first+i;
        }
    };
    if(terrain && story) mounts(0,gm,21);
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
        slot.intelligence=get<s16>(pilot,24);
        slot.spirit=get<s16>(pilot,26);
        result.enemyResist[i]=get<uint32_t>(unit,92);
        result.enemyFlags[i]=get<uint32_t>(unit,96);
        slot.name=label(unit.first(18));
        slot.maxHp=get<s32>(unit,20);
        slot.parts=get<std::array<u16,6>>(unit,58);
        if(result.logic) {
            GlbCharaUnit enemy{};
            std::copy_n(slot.parts.begin(),6,enemy.parts);
            std::memcpy(enemy.sobi,unit.data()+34,24);
            for(int j=0;j<6;++j) {
                db.func_0051BAA8(&enemy,j);
                result.enemyMounts[i][j]=enemy.sobi[j].ichi;
            }
        }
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
    if(terrain && story) {
        if(story->companion==2 && !story->reserve) {
            auto ms=loadStarter(global,db,2,buildFor(2),&story->added[2],rules,nullptr,story);
            auto companion=describe(global,ms,db,2,buildFor(2));
            tune(ms,companion,2);
            auto pilot=table(global,0,360).subspan(240,120);
            result.partnerMax=companion.maxHp(story->fritzUpgrade);
            result.partner={2,u16(companion.tp),std::min(int(story->fritzHp),result.partnerMax),ms.unk15};
            if(!result.partner.hp) result.partner.flags=0x40;
            result.partnerStats={ms.unk18,ms.unk1A,ms.unk1C,ms.unk1E,get<s16>(pilot,22),
                get<s16>(pilot,24),get<s16>(pilot,26)};
            result.partnerParts=companion.parts;
            result.extras[1]=suitExtras(global,ms.weapons,&companion);
            result.partnerPaint=paintFor(2);
            mounts(1,ms,28);
        }
        if(story->thirdActive()) {
            auto id=story->thirdId();
            auto ms=loadStarter(global,db,id,buildFor(id),&story->added[id],rules,nullptr,story);
            auto third=describe(global,ms,db,id,buildFor(id));
            tune(ms,third,id);
            auto pilot=table(global,0,(id+1)*120).subspan(id*120,120);
            result.thirdPilotName=label(pilot.first(18));
            result.thirdParts=third.parts;
            result.extras[2]=suitExtras(global,ms.weapons,&third);
            result.thirdPaint=paintFor(id);
            result.thirdMax=third.maxHp(story->thirdUpgrade());
            result.third={u16(id),u16(third.tp),std::min(int(story->thirdHp()),result.thirdMax),ms.unk15};
            if(!result.third.hp) result.third.flags=0x40;
            result.thirdStats={ms.unk18,ms.unk1A,ms.unk1C,ms.unk1E,get<s16>(pilot,22),
                get<s16>(pilot,24),get<s16>(pilot,26)};
            mounts(2,ms,14);
        }
    }
    if(terrain) {
        // SentoNaibu_GetShutokuTech. Read each pilot's learned slots, never grant a move.
        auto tech=table(global,6,70*34);
        for(int i=0;i<3;++i) {
            auto& ally=i==2?result.third:i?result.partner:result.player;
            auto id=ally.id;
            if(id==0xffff) continue;
            if(story) ally.tp=u16(story->currentTp(id,ally.tp));
            auto p=table(global,0,11*120).subspan(id*120,120);
            result.intelligence[i]=get<s16>(p,28);
            result.spirit[i]=get<s16>(p,30);
            auto build=buildFor(id);
            if(build && build->present()) {
                // ComonNaibu_GetMsTokushu folds all ten part flags, including options.
                auto parts=table(global,5,412*20);
                for(auto item:build->parts) if(item!=0xffff)
                    result.suitFlags[i]|=get<u32>(parts,20*db.GLB_ITEM(item)->infoNo+16);
            } else result.suitFlags[i]=get<uint32_t>(table(global,1,11*124),id*124+116);
            // SK_WeaponTypeSet and func_005203F8 use different tests. Count all
            // qualifying mounts, but keep holes in the swing order for damage.
            auto& slots=result.comboSlots[i];
            slots.fill(0xffff);
            auto& parts=i==2?result.thirdParts:i?result.partnerParts:result.leadParts;
            auto armFree=[&](int side) {
                auto part=parts[side];
                return part!=0xffff && !(get<u32>(table(global,5,412*20),20*db.items.at(part).infoNo+16)&0x40000000);
            };
            bool right=armFree(3),left=armFree(4);
            int guns=0,arms=0,body=0,ranged=0,active=0;
            auto pairSlot=[&](int slot,const BattleSetup::Attack& a) {
                auto& first=slots[slot];
                if(first==0xffff) first=a.item;
                else if(a.power<weapon(first).power) { slots[slot+1]=first; first=a.item; }
                else slots[slot+1]=a.item;
            };
            for(int k=0;k<result.count[i];++k) {
                auto& a=result.choice(i,k);
                auto meta=equip.subspan(db.items.at(a.item).infoNo*32,32);
                auto pos=result.positions[i][k];
                bool fixed=(a.kind>=17 && a.kind<=24) || (a.kind>=31 && a.kind<=34);
                guns+=a.kind>=5 && a.kind<=16;
                body+=fixed;
                arms+=fixed && (pos==3 || pos==4);
                ranged+=BattleSetup::Boost::ranged(a.kind);
                active+=a.accuracy!=0;
                switch(pos) {
                case 0: slots[0]=a.item; break;
                case 1: pairSlot(2,a); break;
                case 2: slots[6]=a.item; break;
                case 3:
                    if(meta[26] && a.kind!=30) slots[4]=a.item;
                    if(meta[16]&1) right=false;
                    break;
                case 4:
                    if(meta[26]) {
                        if(a.kind<27 || a.kind>30) slots[5]=a.item;
                        else if(a.kind<29) slots[1]=a.item==445?618:a.item;
                    }
                    if(meta[16]&1) left=false;
                    break;
                case 5: pairSlot(7,a); break;
                }
            }
            if(slots[1]==0xffff && left) slots[1]=u16(listing.ComonNaibu_GetNackle(parts[4]));
            if(slots[1]!=0xffff) result.gear[35+i]=weapon(slots[1]);
            const bool comboOk[]={left && right && slots[0]!=0xffff,arms>=2,guns>=2,
                                  body>=3,ranged>=4,active>=4};
            auto boosts=table(global,7,111*35);
            for(int j=0;j<14;++j) {
                auto id=get<u16>(p,88+2*j);
                if(id>=49) continue;
                auto rec=boosts.subspan(id*35,35);
                BattleSetup::Boost move{id,label(rec.first(24)),rec[24],rec[26],rec[34],
                                        rec[28],rec[31],rec[27]==1 || rec[27]==4,rec[27],rec[29],rec[30]};
                if(move.kind==6) {
                    if(comboOk[id-43]) move.weapon=0;
                } else if(rec[25]==255) move.weapon=0;
                else if(id==42) {
                    if(shields[i]>=2) move.weapon=0;
                } else for(int k=0;k<result.count[i];++k) {
                    auto& a=result.choice(i,k);
                    auto meta=equip.subspan(db.items.at(a.item).infoNo*32,32);
                    if(move.chooseGun()?move.accepts(a):
                       id==15?result.positions[i][k]==0:
                       rec[25]==19?listing.ComonNaibu_NaizoKakutoChk(a.item)!=0 && (a.kind==0 || a.kind==4):
                       meta[14]==0 && (a.kind==1 || a.kind==(rec[25]==0?2:3))) {
                        move.weapon=k;
                        break;
                    }
                }
                result.boosts[i].push_back(move);
            }
            std::stable_sort(result.boosts[i].begin(),result.boosts[i].end(),
                [](auto& a,auto& b){return a.cost!=b.cost?a.cost<b.cost:a.id<b.id;});
            for(int j=0;j<28;++j) {
                auto n=get<u16>(p,32+j*2);
                if(n>=57) continue;
                auto rec=tech.subspan(n*34,34);
                result.techniques[i].push_back({n,rec[24],label(rec.first(24)),rec[27],rec[33],rec[31],
                                                {rec[28],rec[29],rec[30]}});
            }
        }
        return result;
    }
    // Preview the same decision on a separate calculator, without consuming turn RNG.
    auto preview=std::make_unique<FirstTurn>(result);
    auto decision=preview->choose(BattleSetup::firstSeed,result.opponents[2].charge);
    result.enemyIntent=4;
    for (int i:{2,3}) if (result.gear[i].item==decision.waza)
        result.enemyIntent=result.gear[i].kind<5 ? 1 : 0;
    return result;
}
}
