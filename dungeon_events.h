#pragma once
#include "battle.h"
#include "checkpoint.h"
#include <array>
#include <deque>
#include <string>

namespace field {
// TMAP 0x536470, 0x5364C8 and the timeout branch of 0x5226E8.
// The caller owns event-pending flags. Expiration itself does not cancel the timer.
class WorldTimeLimit {
    int remaining=-1;
public:
    void start(int16_t seconds,int vsync);
    void cancel() { remaining=-1; }
    unsigned poll(int mode,bool mapBlocked,unsigned flags,unsigned pending) {
        if(mapBlocked || (flags&0x10) || pending || remaining<0 || mode==1) return 0;
        if(!remaining) return 0x128d;
        --remaining;
        return 0;
    }
};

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
    Bytes basePilots, growthTables;
    size_t continuation{};
    int transfer{};
    void resolveBattle(int team, int terrain);
    std::array<int, 128> vars{};
    void restoreFortressPatrols();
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
    void awardExperience(unsigned amount, uint32_t seed, unsigned knockedOut=0);
    unsigned nextExp() const;
    void finishMarie(const std::filesystem::path& archive,const std::filesystem::path& mods);
    void setStage(uint16_t stage) { story.stage=stage; vars[6]=stage; }
    void restoreStory(Story s) {
        // O/P records predate the fourth pilot's stats.
        if(s.tremmieJoined() && s.tremmieHp==0xffff) s.tremmieHp=uint16_t(starter(gameData(),3).maxHp(0));
        if(s.liFangJoined() && s.liFangHp==0xffff) s.liFangHp=uint16_t(starter(gameData(),6).maxHp(0));
        if(s.gavengerJoined() && s.gavengerHp==0xffff) s.gavengerHp=uint16_t(starter(gameData(),4).maxHp(0));
        // Scriptwa 13407..13423, before the first independent fortress visit.
        if(s.fortressCampaign() || story.fortressCampaign()) {
            vars[8]=s.fortressCampaign()?s.diVariable():0;
            vars[9]=s.fortressCampaign()?s.djVariable():0;
            vars[10]=s.fortressCampaign()?s.dkVariable():0;
            vars[11]=s.fortressCampaign()?s.dlVariable():0;
            vars[30]=s.fortressCampaign()?s.clearedForts():0;
        }
        vars[44]=s.worldVisits&1;
        vars[56]=(s.worldVisits>>1)&1;
        story=s; awardExperience(0,1); setStage(s.stage); restoreDefenders(); vars[91]=(s.stage>=108 && s.stage<114) || s.stage==211; vars[32]=s.stage==142?1:s.stage>=118?2:s.stage>=115; vars[66]=s.fritzAway(); vars[78]=s.stage>=119 && s.stage<135; if(s.stage>=124) { vars[12]=1; vars[22]=s.stage==124; } vars[38]=s.dockSeen; vars[39]=s.bountyPaid; vars[53]=s.stage>=57; vars[77]=(s.stage>=57 && s.stage<73) || (s.stage>=163 && s.stage<169) || (s.stage>=189 && s.stage<=193); vars[83]=s.stage>=194 && s.stage<211; vars[84]=s.stage>=211 && s.stage<255; vars[54]=s.samniaSeen; vars[31]=s.stage>=80 && s.stage<=84;
        if(s.fortressCampaign() && s.stage>=249) restoreFortressPatrols();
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
    static WorldTimeLimit prisonTimer(const Bytes& script,int vsync);
    static std::array<int,5> liftFloors(const Bytes& directory,const Bytes& script,unsigned event);
    static std::pair<unsigned,unsigned> liftDestination(const Bytes& map,int floor);
    void joinVargas(const Bytes& script,const Bytes& first,const Bytes& second);
    static std::pair<int,int> gawLanding(const Bytes& script);
    static void dn24Cue(const Bytes& script,Page& page);
    void dn24Cutaway(const Bytes& script,const Bytes& scene);
    void dn24Exit(const Bytes& script,const Bytes& a,const Bytes& b,const Bytes& c);
    void dn24Target(const Bytes& script,const Bytes& scene,unsigned target);
    void dn24Arrival(const Bytes& script);
    std::pair<int,int> flyToTohai(const Bytes& town,const Bytes& film,const Bytes& world);
    std::array<uint16_t,5> kowloonTeam(const Bytes& dc,const Bytes& film,const Bytes& pack);
    void boardGaw(const Bytes& world);
    void gawFarewell(const Bytes& tf,int reply);
    void kowloonVictory(const Bytes& aftermath,const Bytes& dc);
    void ravineDebrief(const Bytes& script);
    void recruitLiFang(const Bytes& script);
    void ravineVictory(const Bytes& script,unsigned id);
    static void ravineCue(const Bytes& script,Page& page);
    void ravineStage(const Bytes& world,unsigned next);
    void tohaiManor(const Bytes& town);
    void tohaiCourtyard(const Bytes& town);
    void tohaiClue(const Bytes& town,bool exit);
    bool foundRavine() const {return story.stage==125 && vars[22]==1;}
    void tohaiMeeting(const Bytes& town,const Bytes& film);
    void enterTohai(const Bytes& world);
    void gawReturn(const Bytes& script);
    void controlRoomStage(const Bytes& script);
    void prisonStage(const Bytes& script);
    static void soseiCue(const Bytes& script,Page& page);
    static void allianceCue(const Bytes& script,Page& page);
    void system04Victory(const Bytes& script,unsigned id);
    void digginsGate(const Bytes& world,unsigned gate);
    void lostCityGate(const Bytes& world);
    void lostCityBridge(const Bytes& script);
    void lostCityData(const Bytes& script);
    void hyakuAward(const Bytes& script,int slot);
    void hyakuEnd(const Bytes& script);
    void digginsHandoff(const Bytes& script,FieldInventory& inventory);
    int digginsFeed(const Bytes& script,const Bytes& feed);
    int gawArrival(const Bytes& script,const Bytes& scene);
    void gawLanded(const Bytes& script);
    void departDiggins(const Bytes& world);
    void returnToMarie(const Bytes& world);
    void verifyFreeFlight(const Bytes& world) const;
    void fortressDeparture(const Bytes& world);
    std::array<uint16_t,5> ravenTeam(const Bytes& scene,const Bytes& pack);
    void ravenCommands();
    void ravenVictory();
    void ravenReturn(const Bytes& battleMap);
    void ravenComplete(const Bytes& courtyard);
    void astonaCallComplete(const Bytes& world);
    void shiningIntercept(const Bytes& world,const Bytes& bt,unsigned gate);
    void shiningReturn(const Bytes& bt);
    void roadWarning(const Bytes& pack);
    bool fortsReady() const {
        return story.fortressCampaign() && vars[8]==story.diVariable() && vars[9]==story.djVariable() && vars[10]==story.dkVariable() &&
               vars[11]==story.dlVariable() && vars[30]==story.clearedForts() && !vars[22];
    }
    void marieBriefing(const Bytes& town);
    void marieYard(const Bytes& town);
    bool gawReady() const { return story.stage==211 && !vars[22] && !vars[83] && vars[84]==1 && vars[91]==1; }
    void digginsReturn(const Bytes& script,const Bytes& group);
    void digginsArrival(const Bytes& script);
    bool lyraDoor(const Bytes& script,int choice);
    void astonaKey(const Bytes& script,FieldInventory& inventory);
    void astonaEnd(const Bytes& script);
    void gawReunion(const Bytes& script);
    void akterPhase(const Bytes& world,unsigned next);
    void verifySortie(const Bytes& battleMap);
    void system04Phase(const Bytes& script,unsigned next);
    void unicornPhase(const Bytes& script,unsigned next);
    void tunnelPhase(const Bytes& script,unsigned next);
    void villagePhase(const Bytes& script,unsigned next);
    void allianceSignal(const Bytes& world);
    void allianceLanding(const Bytes& world,const Bytes& scene);
    void allianceEntry(const Bytes& base);
    void alliancePhase(const Bytes& source,unsigned stage);
    void allianceExit(bool leaving);
    bool firstSealedDoor() {
        if(story.stage!=168 || vars[22]) return false;
        vars[22]=1;
        return true;
    }
    std::array<uint16_t,5> allianceTeam(const Bytes& film,const Bytes& pack);
    void falldustDeparture(const Bytes& world);
    void falldustBriefing(const Bytes& script);
    void falldustArrival(const Bytes& script,bool town);
    void taigaEntry(const Bytes& world);
    void unlockTaiga(const Bytes& script);
    void fortressWarning(const Bytes& pack,unsigned id);
    void lockedTaiga(const Bytes& pack);
    void dn10Ambush(const Bytes& pack);
    void verdeReturn(const Bytes& pack,const Bytes& film);
    void taigaContact(const Bytes& script,unsigned id);
    void fortressContact(const Bytes& pack,unsigned id);
    void fortressVictory(unsigned id);
    bool verdeBossReady() const { return story.stage>=249 && vars[8]==225 && vars[25]==5; }
    std::array<uint16_t,5> verdeReturnTeam(const Bytes& di,const Bytes& pack);
    void finishVerdeReturn(const Bytes& di);
    std::array<uint16_t,5> fortressBoss(unsigned team,const Bytes& scene,const Bytes& pack);
    void reznerPhase(int phase);
    std::array<uint16_t,5> devilTeam(const Bytes& scene,const Bytes& pack);
    void hangarArrival(const Bytes& dungeon);
    std::array<uint16_t,5> hangarBoss(const Bytes& dungeon,const Bytes& pack);
    void hangarBattleStart();
    void hangarBossReturn(const Bytes& dungeon);
    void hangarTransfer(const Bytes& dungeon);
    bool hangarPending() const {return vars[22]==1;}
    void hangarVictory(const Bytes& dungeon,unsigned id);
    void hangarDebrief(const Bytes& dungeon);
    void devilReturn(const Bytes& arena,const Bytes& dungeon);
    void reznerReunion(const Bytes& dm);
    void finishFortress(unsigned team,const Bytes& aftermath);
    void fortressStory(const Bytes& world,const Bytes& town,unsigned next);
    int fortressCount(unsigned id) const { return vars[verdePatrol(id)?25:dn10Patrol(id)?20:23]; }
    void halReturn(const Bytes& world);
    void hangarGift(const Bytes& script);
    void innScene(const Bytes& script,int phase,int reply=0);
    void paidInn() { if(vars[32]==1) vars[32]=2; }
    bool stayedAtInn() const { return vars[32]==2; }
    void fritzLetter(const Bytes& script,FieldInventory& inventory);
    void marketReturn(const Bytes& script,unsigned stage);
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
    std::deque<Page> itemPages(int id,const std::string& name={},unsigned quantity=0) const;
    Page itemMessage(int id,const std::string& name,unsigned quantity) const;
    Page subtitle(int id, const std::string& pilot);
    void advance(const std::string& pilot);
    DungeonEvents(const std::filesystem::path& archive, const std::filesystem::path& mods,
                  const std::string& pilot, bool resume);
    void enter(unsigned id, const std::string& pilot);
};
}
