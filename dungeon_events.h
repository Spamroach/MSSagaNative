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
    void restoreStory(Story s) { story=s; setStage(s.stage); }
    void victory(const std::string& pilot,FieldInventory& inventory);
    void returnToDungeon(const std::string& pilot);
    void leave(const std::string& pilot);
    int destination() const { return transfer; }
    bool fade = false;
    Card card(int id,const Bytes* source=nullptr,const std::string& pilot={}) const;
    static std::array<uint16_t,5> arkTeam(const Bytes&);
    void arkIntro(const Bytes&, BattleMenu&, const std::string&);
    void finishArkIntro();
    void beginRescue(const Bytes& script);
    int rescueScene(const Bytes& script);
    int rescueCard(const Bytes& script);
    int beginBedroom(const Bytes& town,const Bytes& scene);
    void finishBedroom(const Bytes& town);
    void finishRescue(const Bytes& script);
    void enterMoonArk(const Bytes& script);
    int oxReply(const Bytes& script,int answer);
    void finishAngelia(const Bytes& script);
    void finishOrphanage(const Bytes& script);
    static std::deque<Page> townMessage(const Bytes&,int,const std::string&);
    Page itemMessage(int id,const std::string& name,unsigned quantity) const;
    Page subtitle(int id, const std::string& pilot);
    void advance(const std::string& pilot);
    DungeonEvents(const std::filesystem::path& archive, const std::filesystem::path& mods,
                  const std::string& pilot, bool resume);
    void enter(unsigned id, const std::string& pilot);
};
}
