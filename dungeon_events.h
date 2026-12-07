#pragma once
#include "battle.h"
#include "checkpoint.h"
#include <array>
#include <deque>
#include <string>

namespace field {
struct CameraCue {
    int mode{}, marker{}, angle{}, speed{}, offset{};
};
struct Card {
    struct Line { int start, fade; std::string text; };
    std::vector<Line> lines;
    int hold{}, fadeOut{};
    bool green{};
};
struct Staging {
    int marker{},motion{},monitor=-1,position{};
    int pilotMotion=5852;
    std::array<int,2> face{},expression{};
};
struct Page {
    Staging stage;
    CameraCue camera;
    std::array<int,2> seats{};
    bool inBattle{};
    Combatant player;
    BattleMenu* menu{};
    BattleMenu* dialogueArena{};
    int messageId{}, actor{};
    std::vector<size_t> choices;
    size_t selection{};
    void moveChoice(int direction) {
        if(!choices.empty()) selection=(int(selection)+direction+int(choices.size()))%choices.size();
    }
    std::vector<std::vector<bool>> yellow;
    bool cyan=false;
    std::string speaker;
    std::vector<std::string> lines;
};
class DungeonEvents {
    Staging stage;
    CameraCue camera;
    std::array<int,2> seats{};
    Bytes post,departure,common, sento, program, messages, encounter, teams, global, battleScript, battleMessages;
    size_t continuation{};
    int transfer{};
    void resolveBattle(int team, int terrain);
    std::array<int, 128> vars{};
    void restoreDefenders();
    void message(int id, int actor, const std::string& pilot);
    void run(unsigned member, const std::string& pilot, bool scene = false, bool combat = false,const Bytes* overrideScript=nullptr);
public:
    std::deque<Page> pages;
    const Bytes& gameData() const { return global; }
    uint8_t durability{};
    struct Battle {
        int team{}, terrain{};
        BattleMenu menu;
        std::array<unsigned,5> enemies{};
    } battle;
    Story story;
    void finishMarie(const std::filesystem::path& archive,const std::filesystem::path& mods);
    void setStage(uint16_t stage) { story.stage=stage; vars[6]=stage; }
    void restoreStory(Story s) {
        // O/P records predate the fourth pilot's stats.
        if(s.tremmieJoined() && s.tremmieHp==0xffff) s.tremmieHp=uint16_t(starter(gameData(),3).maxHp(0));
        if(s.gavengerJoined() && s.gavengerHp==0xffff) s.gavengerHp=uint16_t(starter(gameData(),4).maxHp(0));
        story=s; setStage(s.stage); restoreDefenders(); vars[38]=s.dockSeen; vars[39]=s.bountyPaid; vars[53]=s.stage>=57; vars[77]=s.stage>=57 && s.stage<73; vars[54]=s.samniaSeen; vars[31]=s.stage>=80 && s.stage<=84;
        if(s.stage==83) { vars[22]=(s.siegeWins&Story::siegeActive)?4:1; vars[24]=0;
            for(unsigned id=1532;id<=1538;++id) if(s.siegeWins&siegeBit(id)) ++vars[24]; } }
    void victory(const std::string& pilot,FieldInventory& inventory);
    void returnToDungeon(const std::string& pilot);
    void leave(const std::string& pilot);
    int destination() const { return transfer; }
    bool fade = false;
    Card card(int id,const Bytes* source=nullptr,const std::string& pilot={}) const;
    static std::array<uint16_t,5> arkTeam(const Bytes&);
    void arkIntro(const Bytes&, BattleMenu&, const std::string&);
    void finishArkIntro();
    std::array<uint16_t,5> recruitHal(const Bytes& script,const Bytes& pack,unsigned& arena);
    void verdeIntro(BattleMenu& menu,const std::string& pilot);
    void finishVerdeIntro();
    void eisengradGate(const Bytes& script,int answer);
    void halTransfer(const Bytes& script);
    static void marleyCue(const Bytes& script,Page& page);
    void leaveEisengrad(const Bytes& script);
    void pirateGate(const Bytes& script);
    void pirateVictory(const Bytes& script,unsigned id);
    void zockStage(const Bytes& script,unsigned stage);
    void pirateWarning(const Bytes& script);
    static void pirateCue(const Bytes& script,Page& page);
    void portGate(const Bytes& script,int answer);
    void portArrival(const Bytes& script);
    void dockConversation(const Bytes& script);
    void collectBounty(const Bytes& script);
    void constable(const Bytes& script,int answer);
    static void tremmieCue(const Bytes& script,Page& page);
    void startSiegeWave(const Bytes& script,const Bytes& cutaway);
    void departRezner(const Bytes& script);
    void marketStage(const Bytes& script);
    void ticketStage(const Bytes& script,FieldInventory& inventory);
    static void ticketCue(const Bytes& script,Page& page);
    void palaceStage(const Bytes& script,FieldInventory& inventory,int choice);
    void finishCorridor(const Bytes& script);
    void wakeEisengrad(const Bytes& script);
    void siegeVictory(const Bytes& script,unsigned id);
    void siegeStage(const Bytes& script,unsigned stage);
    static void siegeCue(const Bytes& script,Page& page);
    static void miningCue(const Bytes& script,Page& page);
    void miningStage(const Bytes& script,unsigned stage);
    void samniaConversation(const Bytes& script);
    static void departureCue(const Bytes& script,Page& page);
    void departureStage(const Bytes& script,unsigned stage);
    void tremmieStage(const Bytes& script,unsigned stage);
    void system02Stage(const Bytes& script,unsigned stage);
    static void system02Cue(const Bytes& script,Page& page);
    void halSupplies(const Bytes& script,FieldInventory& inventory);
    void halOffice(const Bytes& script);
    void eisengradArrival(const Bytes& script);
    void guardians(const Bytes& script,bool finished);
    void finishGouf(const Bytes& script);
    void oxReward(const Bytes& script);
    static int angeliaRadius(const Bytes& script);
    static void aeonCue(const Bytes& script, Page& page);
    void recruitAeon(const Bytes& script);
    void beginRescue(const Bytes& script);
    int rescueScene(const Bytes& script);
    int rescueCard(const Bytes& script);
    int beginBedroom(const Bytes& town,const Bytes& scene);
    void finishBedroom(const Bytes& town);
    void finishRescue(const Bytes& script);
    void enterMoonArk(const Bytes& script);
    static std::array<uint16_t,5> defenderTeam(const Bytes& overlay,const Bytes& pack,unsigned id);
    int verdeScene(const Bytes& script,int scene);
    void defenderVictory(const Bytes& script,unsigned id);
    void fortEntry(const Bytes& script);
    int oxReply(const Bytes& script,int answer);
    void finishAngelia(const Bytes& script);
    void finishOrphanage(const Bytes& script);
    static std::deque<Page> townMessage(const Bytes&,int,const std::string&,const std::string& item={});
    Page itemMessage(int id,const std::string& name,unsigned quantity) const;
    Page subtitle(int id, const std::string& pilot);
    void advance(const std::string& pilot);
    DungeonEvents(const std::filesystem::path& archive, const std::filesystem::path& mods,
                  const std::string& pilot, bool resume);
    void enter(unsigned id, const std::string& pilot);
};
}
