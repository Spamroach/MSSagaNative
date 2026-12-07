#pragma once
#include "assets.h"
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
    Combatant player, enemy;
    std::array<Combatant,5> enemies{};
};
struct BattleSetup {
    uint16_t starterBody{};
    unsigned experience{},credits{},balance=200,terrain{};
    int playerMax{},enemyMax{};
    struct Fighter { int melee, ranged, armor, speed, pilotMelee, pilotRanged, reaction; };
    struct Attack { uint16_t item; uint8_t cost, accuracy, critical, kind; int16_t power; std::string name; };
    std::array<uint8_t,4> weights{};
    uint8_t strategy{}, enemyIntent{};
    static constexpr uint32_t firstSeed=0x3dbdc949u;
    std::array<Fighter,2> stats{};
    std::array<Attack,12> gear{};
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
    BattleCommand command;
    enum Step { Commands, Attack, Target, Playback, Pending } step{Commands};
    SntCmdWork wheel;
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
    bool won() const;
    float elapsed{};
    struct Slot { int x,y,alpha,priority; };
    Slot placement(int side) const;
    void tick(float dt);
    bool input(uint16_t pad);
};
struct Starter {
    std::array<uint16_t,6> parts{};
    std::array<uint16_t,2> mounts{};
    std::array<int,5> stats{};
    int tp{}, cost{}, bodyHp{};
    // ComonNaibu_CulcKaizoParam, durability branch. Each step truncates the cumulative gain.
    int maxHp(int level) const { return stats[0]+int(bodyHp*10.f/100.f*level+10*level); }
};
Starter starter(const Bytes& global);
BattleSetup firstBattle(const Bytes& global, const Bytes& sento, const std::array<unsigned,5>& enemies,unsigned durability=0,unsigned terrain=0);
}
