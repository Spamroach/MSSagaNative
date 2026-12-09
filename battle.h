#pragma once
#include "assets.h"
#include "checkpoint.h"
#include <array>
#include <string>

namespace field {
struct Combatant {
    uint16_t id = 0xffff, tp{};
    int32_t hp{};
    uint8_t charge{}, maxCharge = 10;
    uint16_t status{};
    int32_t flags{};
};
struct BattleChoice { uint16_t mount{}, item{}; std::string name; };
struct TurnHit {
    uint8_t actor{}, target{}, code{}, charge{};
    uint16_t item{};
    int delta{}, hp{};
    bool counter{};
    bool closeAttack{};
    bool selfAction() const { return item==0xffff && (code==4 || code==5); }
    bool healing() const { return item==852 || item==858 || (item>=18 && item<=20); }
    bool melee() const { return closeAttack || counter; }
    float contact() const { return counter?.50777775f:melee()?.84f:1.0f; }
    float damageTime() const { return contact()+(counter?.20222225f:.21f); }
    bool enemyRush() const { return melee() && (counter?target:actor)>=6; }
    float duration() const { return !hp?2.6f:counter?1.8f:melee()?1.6f:2.3f; }
    std::string name;
};
struct Turn {
    std::vector<TurnHit> hits;
    uint32_t rng{}, afterDecision{}, initialSeed{};
    int speed[2]{};
    std::array<int,2> used{};
    Combatant player, enemy, partner, third;
    std::array<Combatant,5> enemies{};
};
struct BattleSetup {
    unsigned switchIndex{};
    uint16_t starterBody{};
    unsigned experience{},credits{},balance=200,terrain{};
    int playerMax{},enemyMax{};
    struct Fighter { int melee, ranged, armor, speed, pilotMelee, pilotRanged, reaction; };
    struct Attack { uint16_t item; uint8_t cost, accuracy, critical, kind; int16_t power; std::string name;
        bool usable(int en) const { return cost<=en && (item<0x19c || item>=0x1be || accuracy); }
    };
    struct Technique { uint16_t id; int tp; std::string name; };
    std::array<std::vector<Technique>,3> repairs;
    std::array<int,3> intelligence{};
    std::array<uint32_t,3> suitFlags{};
    std::array<uint32_t,5> enemyFlags{};
    std::array<uint8_t,4> weights{};
    uint8_t strategy{}, enemyIntent{};
    static constexpr uint32_t firstSeed=0x3dbdc949u;
    std::array<Fighter,2> stats{};
    std::array<Attack,35> gear{};
    Combatant partner, third;
    std::array<uint16_t,6> leadParts{},partnerParts{},thirdParts{};
    Fighter partnerStats{}, thirdStats{};
    int partnerMax{}, thirdMax{};
    const char* thirdName() const { return third.id==6?"Li Fang":third.id==7?"Rezner":third.id==4?"Gavenger":third.id==3?"Tremmie":third.id==1?"Aeon":"Hal"; }
    bool recruited() const { return third.id!=0xffff; }
    const Combatant& ally(int i) const { return i==2?third:i?partner:player; }
    int nextActor(int start) const {
        for(int i=start;i<3;++i) if(ally(i).id!=0xffff && ally(i).hp>0) return i;
        return -1;
    }
    std::array<int,2> stock{};
    std::array<std::array<int,7>,3> equipped{{{0,1},{0},{14,15,16,17,18,19}}};
    std::array<std::array<uint16_t,7>,3> positions{};
    int count[3]{2,1,2};
    bool paired() const { return partner.id!=0xffff; }
    const Attack& choice(int who,int index) const { return gear.at(equipped.at(who).at(index)); }
    struct Opponent {
        Fighter stats{};
        std::string name;
        int maxHp{}, count{};
        std::array<uint16_t,6> parts{};
    };
    std::array<Opponent,5> units{};
    std::array<BattleChoice,2> attacks{};
    std::string enemyName;
    Combatant player;
    std::array<Combatant,5> opponents;
    std::array<int,5> gmStats{};
};
struct SntCmdWork {
    uint8_t state{1}, unk2{}, unk3{}, unk4{};
    int8_t unk5{}, unk6{}, unk7{4}, unk8{}, unk9{};
    int suspend{}, disp{1}, cmdOk[8]{0,-1,-1,-1,-1,-1,-1,-1}, result{-1};
};
// US SentoComd layout. Only the active target prefix is used.
struct BattleCommand {
    uint8_t actor{0xff}, targets[12]{0xff}, kind{0xff};
    uint16_t item{0xffff}, extra{0xffff};
};
static_assert(sizeof(BattleCommand)==18);
struct BattleMenu {
    BattleCommand command, queued, second;
    int actor{},recipient{};
    int available(int n) const { return setup.stock[n]-int(queued.kind==4 && queued.item==(n?858:852))-int(second.kind==4 && second.item==(n?858:852)); }
    bool eligible(int n,int who) const {
        if(setup.ally(who).id==0xffff) return false;
        int hp=setup.ally(who).hp;
        return n?hp==0:hp>0 && hp<(who==2?setup.thirdMax:who?setup.partnerMax:setup.playerMax);
    }
    bool canRepair(int index) const {
        auto& unit=setup.ally(actor);
        return unit.charge && unit.tp>=setup.repairs[actor].at(index).tp;
    }
    void submit();
    void advanceRound();
    bool defeated() const { return turn.player.hp<=0 && (!setup.paired() || turn.partner.hp<=0) && (!setup.recruited() || turn.third.hp<=0); }
    enum Step { Commands, Attack, Target, Playback, Pending, Items, Recipient, Techniques, TechTarget } step{Commands};
    SntCmdWork wheel;
    std::array<int,3> lastCommand{},lastWeapon{};
    void resetWheel();
    bool canSwitch=false;
    BattleSetup setup;
    Turn turn;
    size_t action{};
    float actionTime{};
    int selected{};
    uint32_t seed=BattleSetup::firstSeed;
    unsigned rounds{};
    int target=2;
    void cycle(int direction);
    int focus() const;
    int shownHp(int i) const;
    Combatant allyShown(int who) const;
    bool won() const;
    float elapsed{};
    struct Slot { int x,y,alpha,priority; };
    Slot placement(int side) const;
    void tick(float dt);
    bool input(uint16_t pad);
};
using EquipmentRules=std::array<std::array<uint16_t,52>,13>;
struct Starter {
    std::array<uint16_t,6> parts{};
    std::array<uint16_t,6> mounts{},positions{};
    // Runtime board keys per physical mount. Never serialized into a save.
    using MountKeys=std::array<uint16_t,6>;
    MountKeys mountKeys{0xffff,0xffff,0xffff,0xffff,0xffff,0xffff};
    std::array<int,5> stats{};
    int tp{}, cost{}, bodyHp{};
    int bodyMelee{}, bodyRanged{}, bodySpeed{};
    // SUB ComonNaibu_CulcKaizoParam. Each step truncates the cumulative gain.
    int tuned(int stat,int level) const {
        int base=stat==1?bodyMelee:stat==2?bodyRanged:bodySpeed;
        return stats[stat]+int(base*(stat==4?8.f:5.f)/100.f*level+(stat==4?2:3)*level);
    }
    int maxHp(int level) const { return stats[0]+int(bodyHp*10.f/100.f*level+10*level); }
};
void verifyPartyCommands(const Bytes& global);
void validateAssignedGear(const Bytes& global,const Story& story,const EquipmentRules& rules);
void verifyBattleSlots(const BattleSetup& setup);
Starter starter(const Bytes& global,unsigned pilot=0,const SuitBuild* build=nullptr,const Story::Loadout* added=nullptr,const EquipmentRules* rules=nullptr,const Story* quick=nullptr);
BattleSetup firstBattle(const Bytes& global, const Bytes& sento, const std::array<unsigned,5>& enemies,unsigned durability=0,unsigned terrain=0,const Story* story=nullptr,const EquipmentRules* rules=nullptr);
}
