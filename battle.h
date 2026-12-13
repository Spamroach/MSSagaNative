#pragma once
#include "assets.h"
#include "checkpoint.h"
#include <array>
#include <memory>
#include <string>

namespace field {
struct Combatant {
    uint16_t id = 0xffff, tp{};
    int32_t hp{};
    uint8_t charge{}, maxCharge = 10;
    uint16_t status{};
    int32_t flags{};
    std::array<uint8_t,2> msTurns{255,255};
    std::array<uint8_t,4> pilotTurns{255,255,255,255};
    std::array<uint8_t,10> specialTurns{};
};
struct BattleChoice { uint16_t mount{}, item{}; std::string name; };
struct TurnHit {
    uint8_t actor{}, target{}, code{}, charge{};
    uint16_t item{};
    int delta{}, hp{};
    bool counter{};
    bool closeAttack{};
    bool statusMove() const {
        return (item>=12 && item<=17) || (item>=24 && item<=37) ||
               (item>=44 && item<=51) || (item>=53 && item<=56);
    }
    bool selfAction() const { return item==0xffff || statusMove(); }
    bool technique() const { return item<70; }
    bool energy() const { return item==38 || item==39; }
    bool healing() const { return item==852 || item==858 || (technique() && delta>0 && !energy() && !statusMove()); }
    bool melee() const { return closeAttack || counter; }
    float contact() const { return counter?.50777775f:melee()?.84f:1.0f; }
    float damageTime() const { return contact()+(counter?.20222225f:.21f); }
    bool enemyRush() const { return melee() && (counter?target:actor)>=6; }
    float duration() const { return !hp?2.6f:counter?1.8f:melee()?1.6f:2.3f; }
    std::string name;
    int targetCharge=-1;
};
struct EnemyLogicData;
struct EnemyHistory {
    uint8_t* cur[5]{};
    uint8_t* start[5]{};
    uint8_t bossFlag{},condFlag{},unkB6{},cancel{},charge{};
    int8_t chargeBonus[8]{};
    uint16_t skills[5][14]{};
};
struct Turn {
    EnemyHistory history{};
    std::array<uint16_t,5> enemyMoves{};
    std::array<uint8_t,5> enemyCommands{};
    std::vector<TurnHit> hits;
    uint32_t rng{}, afterDecision{}, initialSeed{};
    int speed[2]{};
    std::array<int,2> used{};
    Combatant player, enemy, partner, third;
    std::array<Combatant,5> enemies{};
    uint32_t techniqueSeed{};
};
struct SuitExtras {
    // TMAP MakeMS requests: table index + 1, zero means absent.
    std::array<uint16_t,10> model{};
    std::array<uint8_t,10> channel{};
    bool operator==(const SuitExtras&) const = default;
};
using EnemyModelFlags=std::array<uint8_t,83>;
struct BattleSetup {
    EnemyModelFlags modelFlags{};
    std::array<std::array<uint16_t,6>,5> enemyMounts{};
    std::shared_ptr<EnemyLogicData> logic;
    EnemyHistory history{};
    std::array<std::array<uint16_t,10>,3> aiParts{};
    std::array<std::array<uint16_t,12>,3> aiMounts{};
    std::array<SuitExtras,3> extras{};
    unsigned switchIndex{};
    uint16_t starterBody{};
    unsigned experience{},credits{},balance=200,terrain{};
    int playerMax{},enemyMax{};
    struct Fighter { int melee, ranged, armor, speed, pilotMelee, pilotRanged, reaction; };
    struct Attack { uint16_t item; uint8_t cost, accuracy, critical, kind; int16_t power; std::string name; uint8_t attribute{};
        bool usable(int en) const { return cost<=en && (item<0x19c || item>=0x1be || accuracy); }
    };
    struct Technique {
        uint16_t id;
        int tp;
        std::string name;
        uint8_t target,formula,accuracy;
        std::array<uint8_t,3> effects;
        bool statusOnly() const { return formula==10 || formula==26; }
        bool offensive() const { return target==0 || target==1 || target==10; }
        bool group() const { return target==1 || target==4 || target==5 || target==10; }
        bool revive() const { return id==22 || id==23; }
    };
    std::array<std::vector<Technique>,3> techniques;
    struct Boost {
        uint16_t id;
        std::string name;
        uint8_t cost,kind,rate,effect,accuracyClass;
        bool area;
        uint8_t target,effect2,effect3;
        bool friendly() const { return target!=0 && target!=1; }
        bool support() const { return kind>=9; }
        int weapon=-1;
        bool group() const { return area; }
        bool chooseGun() const { return (id>=21 && id<=34); }
        bool accepts(const Attack& a) const {
            if(id>=28) return a.kind>=5 && a.kind<=16 && a.cost<=3;
            return ranged(a.kind) && (id>=26 || a.cost<=(id<=22?3:id<=24?4:5));
        }
        static bool ranged(int k) {
            return (k>=5 && k<=26) || (k>=31 && k<=34) || k==36;
        }
    };
    std::array<std::vector<Boost>,3> boosts;
    bool canBoost(int who,const Boost& skill) const {
        auto& u=ally(who);
        return skill.weapon>=0 && u.hp && u.charge>=skill.cost && !(u.flags&0x14) && !(u.status&4);
    }
    std::array<int,3> intelligence{},spirit{};
    std::array<uint32_t,3> suitFlags{};
    std::array<uint32_t,5> enemyFlags{},enemyResist{};
    unsigned round{};
    std::array<uint8_t,4> weights{};
    uint8_t strategy{}, enemyIntent{};
    std::array<int8_t,5> intents{-1,-1,-1,-1,-1};
    static constexpr uint32_t firstSeed=0x3dbdc949u;
    std::array<Fighter,2> stats{};
    std::array<Attack,38> gear{};
    std::array<std::array<uint16_t,9>,3> comboSlots{};
    Combatant partner, third;
    std::array<uint16_t,6> leadParts{},partnerParts{},thirdParts{};
    Story::Paint leadPaint{},partnerPaint{},thirdPaint{};
    Fighter partnerStats{}, thirdStats{};
    int partnerMax{}, thirdMax{};
    const char* thirdName() const { return third.id==9?"Bazuli":third.id==6?"Li Fang":third.id==7?"Rezner":third.id==4?"Gavenger":third.id==3?"Tremmie":third.id==1?"Aeon":"Hal"; }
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
        int maxHp{}, count{}, intelligence{}, spirit{};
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
    bool canTechnique(int index) const {
        auto& user=setup.ally(actor);
        auto& tech=setup.techniques[actor].at(index);
        if(!user.hp || !user.charge || user.tp<tech.tp || (user.flags&0x10) || (user.status&5)) return false;
        if(!tech.offensive()) return true;
        for(auto& foe:setup.opponents) if(foe.id!=0xffff && foe.hp>0) return true;
        return false;
    }
    void submit();
    void previewEnemies();
    void advanceRound();
    bool defeated() const { return turn.player.hp<=0 && (!setup.paired() || turn.partner.hp<=0) && (!setup.recruited() || turn.third.hp<=0); }
    enum Step { Commands, Attack, Target, Playback, Pending, Items, Recipient, Techniques, TechTarget, Boosts, BoostWeapon, BoostTarget } step{Commands};
    SntCmdWork wheel;
    std::array<int,3> lastCommand{},lastWeapon{};
    void resetWheel();
    bool canSwitch=false;
    BattleSetup setup;
    Turn turn;
    size_t action{};
    float actionTime{};
    int selected{},boostWeapon{};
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
    // GLB_SetCharaUnitStatus truncates each factory level separately.
    // SUB ComonNaibu_CulcKaizoParam adds differences of cumulative gains
    // for subsequent engineer purchases. Stock retrieval recalculates all.
    std::array<uint8_t,3> factoryLevels{};
    static int bonus(int base,int level,int factory,int percent,int add) {
        int carried=std::min(level,factory);
        return level*add+(base*percent/100)*carried+
            (base*percent*level)/100-(base*percent*carried)/100;
    }
    int tuned(int stat,int level) const {
        int base=stat==1?bodyMelee:stat==2?bodyRanged:bodySpeed;
        return stats[stat]+bonus(base,level,factoryLevels[stat==4?2:1],stat==4?8:5,stat==4?2:3);
    }
    int maxHp(int level) const { return stats[0]+bonus(bodyHp,level,factoryLevels[0],10,10); }
};
SuitExtras suitExtras(const Bytes&,const uint16_t* options,const Starter* mounted);
void verifyPartyCommands(const Bytes& global);
void validateAssignedGear(const Bytes& global,const Story& story,const EquipmentRules& rules);
void verifyBattleTechniques(const Bytes& global);
void verifyEnemyLogic(const Bytes& global,const Bytes& overlay,const EnemyModelFlags& flags);
void verifyBattleSlots(const BattleSetup& setup);
Starter starter(const Bytes& global,unsigned pilot=0,const SuitBuild* build=nullptr,const Story::Loadout* added=nullptr,const EquipmentRules* rules=nullptr,const Story* quick=nullptr);
BattleSetup firstBattle(const Bytes& global, const Bytes& sento, const std::array<unsigned,5>& enemies,unsigned durability=0,unsigned terrain=0,const Story* story=nullptr,const EquipmentRules* rules=nullptr);
}
