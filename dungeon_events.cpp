#include "dungeon_events.h"
#include <stdexcept>
#include <span>
#include <bit>
#include <cmath>

namespace field {
namespace {
using View = std::span<const uint8_t>;
void require(bool ok) {
    if (!ok) throw std::runtime_error("Unsupported G System 01 event data");
}
unsigned u16(View v, size_t at) {
    require(at <= v.size() && v.size() - at >= 2);
    return v[at] | (unsigned(v[at + 1]) << 8);
}
unsigned u32(View v, size_t at) {
    return u16(v, at) | (u16(v, at + 2) << 16);
}
View section(View v, unsigned index) {
    require(u32(v,0) == 0x47524d && u32(v,4) == v.size() && u32(v,8) >= 2 && index < u32(v,8)-1);
    size_t start = u32(v,12 + 4*index), end = u32(v,16 + 4*index);
    require(start <= end && end <= v.size());
    return v.subspan(start, end - start);
}
}

DungeonEvents::DungeonEvents(const std::filesystem::path& archive, const std::filesystem::path& mods,
                             const std::string& pilot, bool resume)
    : program(load_asset(archive, mods, 17152).bytes), messages(load_asset(archive, mods, 25543).bytes) {
    // BMAP map2fileId[0x2d3] is me010104m. Resolve its scene pack via the MAP grid.
    auto map = load_asset(archive, mods, 18930);
    require(u32(map.bytes,0) == 0x50414d && u16(map.bytes,164) + 0x43cb == 19047);
    teams = load_asset(archive, mods, 19047).bytes;
    post=load_asset(archive,mods,17222).bytes;
    departure=load_asset(archive,mods,17223).bytes;
    encounter = load_asset(archive, mods, 17221).bytes;
    common = load_asset(archive,mods,25470).bytes;
    sento = load_asset(archive,mods,4).bytes;
    global = load_asset(archive, mods, 14).bytes;
    battleScript = load_asset(archive, mods, 0x4382).bytes;
    battleMessages = load_asset(archive, mods, 0x637d).bytes;
    if (resume) vars[6] = 1;
    else {
        vars[0x16] = 1; // e000101scr terminal assignment
        run(1, pilot);
        require(vars[6] == 1 && vars[0x16] == 0);
    }
}

void DungeonEvents::enter(unsigned id, const std::string& pilot) {
    fade = false;
    if (id != 0x656 && id != 0xe97 && id != 0x4e8 && id != 3523) return;
    vars[0] = id;
    transfer = 0;
    run(2, pilot);
    if (transfer == 0x2d3) {
        require(vars[6] == 1 && vars[0x16] == 1);
        run(1, pilot, true);
    }
}

void DungeonEvents::advance(const std::string& pilot) {
    if (pages.empty()) return;
    pages.pop_front();
    if (!pages.empty()) return;
    if (battle.team) {
        if (continuation) {
            run(0, pilot, false, true);
            return;
        }
        // Cancellation before the first command, or defeat.
        if(battle.menu.step==BattleMenu::Pending && !battle.menu.turn.player.hp) {
            auto setup=firstBattle(global,sento,battle.enemies,durability);
            battle.menu={};
            battle.menu.setup=setup;
            Page retry;
            retry.inBattle=true; retry.menu=&battle.menu; retry.player=setup.player;
            pages.push_back(retry);
            return;
        }
        battle = {};
        vars[6] = 1;
        vars[0x16] = 0;
        transfer = 0;
        return;
    }
    if (continuation) run(1, pilot, true);
}

void DungeonEvents::victory(const std::string& pilot,FieldInventory& inventory) {
    auto& menu=battle.menu;
    require(menu.won() && vars[6]==3 && story.stage==1);
    story.hp=uint16_t(menu.turn.player.hp);
    story.addCredits(menu.setup.credits);
    story.experience+=menu.setup.experience;
    for(int i:{2,3}) {
        auto& count=inventory.items.at(menu.setup.gear[i].item);
        if(count<99) ++count;
    }
    pages.clear();
    battle={};
    continuation=0;
    run(1,pilot,false,true);
    require(transfer==724);
}
void DungeonEvents::returnToDungeon(const std::string& pilot) {
    run(1,pilot,false,false,&post);
    require(transfer==465 && vars[22]==1);
    run(1,pilot);
    require(vars[6]==4 && vars[22]==0 && story.companion==2);
    story.stage=4;
}
// US scripttm member 1. Read the stage and event-substate writes at
// the end of the yard and workshop branches, after the final message wait.
void DungeonEvents::finishMarie(const std::filesystem::path& archive,const std::filesystem::path& mods) {
    require(story.stage>=6 && story.stage<=8);
    // The world return branches directly from stage 8 to 10 in scriptwa.
    auto script=load_asset(archive,mods,story.stage==8?17133:17174);
    auto code=section(script.bytes,1);
    size_t p=story.stage==6?306:story.stage==7?1099:631;
    require(p+8<=code.size() && code[p]==0x29 && code[p+1]==6 && code[p+2]==0xc0 &&
            code[p+3]==(story.stage==8?10:story.stage+1) && code[p+4]==0x29 && code[p+5]==0x16 &&
            code[p+6]==0xc0 && code[p+7]==0);
    setStage(code[p+3]);
    vars[0x16]=code[p+7];
}

void DungeonEvents::leave(const std::string& pilot) {
    require(transfer==725 && story.stage==4);
    run(1,pilot,false,false,&departure);
    require(vars[6]==6 && transfer==0);
}
void DungeonEvents::resolveBattle(int team, int terrain) {
    require(team == 0x382 && terrain == 0x2a);
    View data = teams;
    require(u32(data,0) == 0x47524d && u32(data,8) == 6 && u32(data,32) <= data.size());
    auto enc = data.subspan(u32(data,32));
    require(u32(enc,0) == 0x434e45);
    // FMAP_EncountTeam reads five IDs after a two-byte prefix, in 12-byte records.
    size_t base = 108 + 24ull*u16(enc,56)*u16(enc,58) + 20ull*u16(enc,26);
    battle.team = team;
    battle.terrain = terrain;
    for (unsigned i = 0; i < 5; ++i) battle.enemies[i] = u16(enc,base + 2 + 12*team + 2*i);
    battle.menu.setup = firstBattle(global, sento, battle.enemies,durability);
}

// EvtMain subset. The encounter suspends at each message wait and dispatches scriptbt after scene teardown.
// The field viewport plays the opening scenes and cockpit shots at the corresponding waits.
void DungeonEvents::run(unsigned member, const std::string& pilot, bool scene, bool combat,const Bytes* overrideScript) {
    auto code = section(overrideScript ? *overrideScript : combat ? battleScript : scene ? encounter : program, member);
    size_t pc = scene || combat ? continuation : 0;
    continuation = 0;
    auto byte = [&]() -> unsigned { require(pc < code.size()); return code[pc++]; };
    auto operand = [&]() -> int {
        unsigned head = byte();
        if (head < 128) return vars.at(head);
        require(head >= 0xc0);
        if (head < 0xe0) return ((head & 31) << 8) | byte();
        uint32_t value = head;
        for (int i = 0; i < 3; ++i) value = (value << 8) | byte();
        return std::bit_cast<int>(head < 0xf0 ? value & 0x1fffffffu : value);
    };
    bool flag = false;
    for (int budget = 256; budget; --budget) {
        unsigned op = byte();
        if (op == 0x7f) {
            if (scene && battle.team) {
                require(vars[6] == 2 && vars[0x16] == 0);
                run(0, pilot, false, true);
            } else if (combat && member==0) {
                require(vars[6] == 3);
                Page end;
                end.inBattle = true;
                end.player = battle.menu.setup.player;
                end.menu = &battle.menu;
                pages.push_back(end);
            }
            return;
        }
        if (op == 0) {
            if ((scene || combat) && !pages.empty()) {
                continuation = pc;
                return;
            }
            continue;
        }
        if (op == 0x0b || op == 0x0f || op == 0x11) {
            int a = operand(), b = operand();
            flag = op == 0x0b ? a == b : op == 0x0f ? a > b : a != b;
        } else if (op == 3 || op == 4) {
            int skip = operand();
            require(skip >= 0 && size_t(skip) <= code.size() - pc);
            if (flag) pc += skip;
            flag = false;
        } else if (op == 0x29) {
            unsigned var = byte();
            vars.at(var) = operand();
        } else {
            require(op >= 0x1e && op <= 0x23);
            int cmd = operand();
            int args[5]{};
            for (unsigned i = 0; i < op - 0x1e; ++i) args[i] = operand();
            if(cmd==0x39) {
                require(args[0]==2 && !args[1] && !args[2] && !args[3] && !args[4]);
                story.companion=uint16_t(args[0]);
            }
            if(cmd==5 && args[0]==3) stage.marker=args[1];
            if(cmd==6 && args[0]==3) stage.marker=0;
            if(cmd==0xd && args[0]==3) stage.motion=args[1];
            if(cmd==0xd && args[0]==1) stage.pilotMotion=args[1];
            if((cmd==0xf || cmd==0x53) && (args[0]==1 || args[0]==3))
                (cmd==0xf?stage.face:stage.expression)[args[0]==3]=args[1];
            if(cmd==0x1f) { stage.monitor=args[0]; stage.position=args[1]; }
            if(cmd==0x20) stage.monitor=-1;
            if(cmd==0x22) seats.at(args[0])=args[1];
            if (cmd == 0x10) camera.mode = args[0];
            if (cmd == 0x11) {
                require(op == 0x21 || op == 0x22);
                camera = {camera.mode, args[0], args[1], args[2], op == 0x22 ? args[3] : 10};
            }
            if (cmd == 0x2e) transfer = args[0];
            if (cmd == 0x2f && scene) {
                resolveBattle(args[0], args[1]);
            }
            if(combat && member==1) {
                require(cmd==0x18 || cmd==0x42);
                if(cmd==0x42) transfer=args[0];
            } else if (combat) {
                require(cmd == 0x41 && op == 0x1f);
                message(args[0], 0, pilot);
            }
            if (cmd == 0x13) message(args[0], args[1], pilot);
            if (cmd == 0x35 && args[0] == 11) fade = true;
        }
    }
    require(false);
}

std::array<uint16_t,5> DungeonEvents::arkTeam(const Bytes& pack) {
    require(u32(pack,0)==0x47524d && u32(pack,8)==6);
    auto enc=View(pack).subspan(u32(pack,32));
    require(u32(enc,0)==0x434e45);
    size_t base=108+24ull*u16(enc,56)*u16(enc,58)+20ull*u16(enc,26);
    std::array<uint16_t,5> roster{};
    for(int i=0;i<5;++i) roster[i]=u16(enc,base+12*899+2+2*i);
    return roster;
}
void DungeonEvents::beginRescue(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==18 && code.size()>=1266 && u32(code,1254)==0x03c01629 &&
            u32(code,1261)==0xc22ec021 && code[1265]==0xe0);
    vars[0x16]=code[1257];
    transfer=0x200+code[1265];
}
int DungeonEvents::rescueScene(const Bytes& script) {
    auto code=section(script,1);
    bool first=transfer==736;
    size_t p=first?84:5;
    require(story.stage==18 && vars[0x16]==(first?3:4) && transfer==(first?736:737) &&
            code.size()>=p+5 && u32(code,p)==0xc026c01f && code[p+4]==(first?17:18));
    if(first) {
        require(code.size()>=122 && u16(code,115)==0x163c && u32(code,117)==0xc22ec021 && code[121]==0xe1);
        ++vars[0x16];
        transfer=0x200+code[121];
    }
    return code[p+4];
}
int DungeonEvents::rescueCard(const Bytes& script) {
    auto code=section(script,1);
    require(transfer==737 && vars[0x16]==4 && code.size()>=99 && u32(code,86)==0xc014c01f &&
            code[90]==193 && u16(code,92)==0x163c && u32(code,94)==0xc02ec021 && code[98]==228);
    ++vars[0x16];
    transfer=code[98];
    return code[90];
}
int DungeonEvents::beginBedroom(const Bytes& town,const Bytes& scene) {
    auto door=section(town,2), code=section(scene,1);
    // scripttm trigger 2939 redirects through e200101scr, then returns to map 229.
    require(story.stage==20 && door.size()>=334 && u32(door,324)==0xcb24c01f && door[328]==0x7b &&
            u32(door,329)==0xc22ec021 && door[333]==0xe2);
    require(code.size()>=55 && u32(code,5)==0xc026c01f && code[9]==19 &&
            u16(code,48)==0x163c && u32(code,50)==0xc02ec021 && code[54]==229);
    transfer=code[54];
    vars[0x16]=1;
    return code[9];
}
void DungeonEvents::finishBedroom(const Bytes& town) {
    auto code=section(town,1);
    require(story.stage==20 && transfer==229 && vars[0x16]==1 && code.size()>=2426 &&
            u32(code,2418)==0x16c00629 && u32(code,2422)==0x00c01629);
    setStage(code[2421]);
    vars[0x16]=0;
}
void DungeonEvents::finishRescue(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==18 && transfer==228 && vars[0x16]==5 && code.size()>=1467 && u32(code,1459)==0x14c00629 && u32(code,1463)==0x00c01629);
    setStage(code[1462]);
    vars[0x16]=0;
}
void DungeonEvents::enterMoonArk(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==15 && code.size()>=361 && u32(code,353)==0x10c00629 && u32(code,357)==0x00c01629);
    setStage(code[356]);
    vars[0x16]=0;
}
// EVTM command 0x49 uses the BMAP id/team table, followed by FMAP_EncountTeam.
static std::array<uint16_t,5> courtyardTeam(const Bytes& pack,unsigned team);
std::array<uint16_t,5> DungeonEvents::defenderTeam(const Bytes& overlay,const Bytes& pack,unsigned id) {
    require(siegeFight(id) || id==1335 || mineFight(id) || (id>=1439 && id<=1443) || id==1522 || (id>=1462 && id<=1467) || (id>=1352 && id<=1357));
    constexpr size_t table=0x5a0fb8-0x516a80;
    size_t i=0;
    while(i<0x144 && u16(overlay,table+4*i)!=id) ++i;
    require(i<0x144);
    if(mineFight(id)) require(u16(overlay,table+4*i+2)==id-(id<1330?804:805));
    if(siegeFight(id)) require(u16(overlay,table+4*i+2)==id-912);
    else if(id>=1462 && id<=1467) require(u16(overlay,table+4*i+2)==(id==1462?903:id-870));
    if(id==1335) require(u16(overlay,table+4*i+2)==904);
    if(id==1352) require(u16(overlay,table+4*i+2)==902);
    return courtyardTeam(pack,u16(overlay,table+4*i+2));
}
static std::array<uint16_t,5> courtyardTeam(const Bytes& pack,unsigned team) {
    unsigned count=u32(pack,8);
    require(u32(pack,0)==0x47524d && u32(pack,4)==pack.size() && (count>=17 && count<=25));
    unsigned offset=u32(pack,8+4*count);
    require(offset<pack.size());
    auto enc=View(pack).subspan(offset);
    require(u32(enc,0)==0x434e45 && team!=0xffff);
    size_t base=108+24ull*u16(enc,56)*u16(enc,58)+20ull*u16(enc,26)+12ull*team;
    require(base+12<=enc.size());
    std::array<uint16_t,5> roster{};
    for(int j=0;j<5;++j) roster[j]=u16(enc,base+2+2*j);
    return roster;
}
static constexpr unsigned defenderVars[]={0x24,0x32,0x25,0x21,0x28};
void DungeonEvents::restoreDefenders() {
    vars[0x18]=0;
    if(story.stage==24) vars[0x16]=story.verdeWins==31?5:0;
    for(unsigned i=0;i<5;++i) {
        vars[defenderVars[i]]=(story.verdeWins>>i)&1;
        vars[0x18]+=vars[defenderVars[i]];
    }
}
int DungeonEvents::verdeScene(const Bytes& script,int scene) {
    auto code=section(script,1);
    size_t cue=scene==20?68:98, next=scene==20?146:181;
    require(story.stage==24 && story.verdeWins==31 && vars[0x18]==5 && (scene==20 || scene==21) &&
            code.size()>=next+9 && u32(code,cue)==0xc026c01f && code[cue+4]==scene &&
            u16(code,next)==0x1629 && code[next+3]==(scene==20?3:5) &&
            u32(code,next+4)==0xc12ec021 && code[next+8]==0x5b);
    vars[0x16]=code[next+3];
    transfer=347;
    return code[cue+4];
}
void DungeonEvents::defenderVictory(const Bytes& script,unsigned id) {
    require(story.stage==24 && id>=1439 && id<=1443);
    unsigned index=id-1439;
    auto code=section(script,2);
    size_t p=151+30*index;
    require(code.size()>=p+14 && code[p]==0x29 && code[p+1]==defenderVars[index] &&
            u16(code,p+2)==0x01c0 && u16(code,p+4)==0x183c && u32(code,p+6)==0x0049c020 &&
            u32(code,p+10)==0xffffffff && !(story.verdeWins&(1u<<index)));
    story.verdeWins|=uint16_t(1u<<index);
    restoreDefenders();
}
void DungeonEvents::fortEntry(const Bytes& script) {
    auto code=section(script,2);
    require(story.stage==23 && code.size()>=489 && u32(code,351)==0xc534c01f && code[355]==0xac &&
            u32(code,429)==0xc013c020 && code[433]==244 && code[435]==3 &&
            u32(code,481)==0x18c00629 && u32(code,485)==0x00c01629);
    setStage(code[484]);
    vars[0x16]=0;
}
int DungeonEvents::oxReply(const Bytes& script,int answer) {
    auto code=section(script,1);
    require(story.stage==22 && (answer==0 || answer==1) && code.size()>=1631 &&
            u32(code,1547)==0x01c0070b && code[1551]==3 && code[1552]==0xc0);
    vars[7]=answer;
    // The refusal skips the two lines before Ox mentions payment.
    size_t p=1554+(answer==code[1550]?code[1553]:0);
    require(p==1554 || p==1606);
    size_t line=p+(p==1554?7:20);
    require(u32(code,line)==0xc013c020);
    return code[line+4];
}
void DungeonEvents::oxReward(const Bytes& script) {
    auto enter=section(script,0), code=section(script,1);
    // TN01A11 is map 12. The entry member arms substage 1 exactly once.
    require(story.stage==28 && enter.size()>=396 && code.size()>=2610 &&
            u32(enter,21)==0x1cc0060b && u32(enter,294)==0x0cc0130b && u32(enter,392)==0x01c01629 &&
            u32(code,21)==0x1cc0060b && u32(code,1879)==0x01c0160b &&
            u32(code,2220)==0xc113c020 && code[2224]==0x1d &&
            u32(code,2248)==0xc03bc021 && code[2252]==5 && code[2253]==0xc3 &&
            u16(code,2255)==0x01c0 && u32(code,2602)==0x1dc00629 && u32(code,2606)==0x00c01629);
    // BMAP func_0055F008, GET_ITEM type 5 uses the second argument as credits.
    story.addCredits(((code[2253]&31)<<8)|code[2254]);
    setStage(code[2605]);
    vars[22]=0;
}
int DungeonEvents::angeliaRadius(const Bytes& script) {
    auto code=section(script,1);
    require(code.size()>=647 && u32(code,7)==0x1dc0060b && u32(code,640)==0xcd3fc020 &&
            code[644]==0xce && code[645]==0xc0 && code[646]>0);
    return code[646];
}
void DungeonEvents::aeonCue(const Bytes& script,Page& page) {
    // Active camera and motion on the speaking actor at each scriptwa message.
    static constexpr int offsets[]={3204,3245,3267,3282,3354,3506,3528,3550,3579,0,3594,3623,
        3714,3757,3779,3801,3816,3831,3846,3868,3890,4026,4055,4093,4134,4156};
    auto code=section(script,2);
    int id=page.messageId;
    require(id>=295 && id<=320 && id!=304 && code.size()>=4400);
    size_t line=offsets[id-295];
    require(u32(code,line)==0xc113c020 && code[line+4]+256==id && code[line+5]==0xc0);
    page.actor=code[line+6];
    require(page.actor>=1 && page.actor<=3);
    int seat=page.actor==1?0:page.actor==3?1:2;
    for(size_t p:{3171,3212,3321,3440,3449,3652,3725,3954,3970,4077,4101}) {
        if(p>=line) break;
        require(u32(code,p)==0xc022c021 && code[p+5]==0xc0);
        if(code[p+4]==seat) page.camera.angle=code[p+6];
    }
    for(size_t p:{3130,3144,3158,3197,3238,3467,3474,3499,3521,3572,3675,3682,3707,3839,3933,3940,3947,4086,4127}) {
        if(p>=line) break;
        require(u32(code,p)==0xc00dc020 && (code[p+5]&0xe0)==0xc0);
        if(code[p+4]==page.actor) page.stage.motion=((code[p+5]&31)<<8)|code[p+6];
    }
    require(page.stage.motion!=0);
}
void DungeonEvents::recruitAeon(const Bytes& script) {
    auto code=section(script,2);
    constexpr uint8_t add[]={0x23,0xc0,0x39,0xc0,1,0xc0,0,0xc0,0,0xc0,0,0xc0,0};
    require(story.stage==29 && code.size()>=4400 && u32(code,275)==0x87d2000b &&
            u32(code,1736)==0x1dc0060b && u16(code,3024)==0xc01e && code[3026]==0x40 &&
            std::equal(std::begin(add),std::end(add),code.begin()+4303) &&
            u32(code,4392)==0x1ec00629 && u32(code,4396)==0x00c01629);
    story.aeonHp=uint16_t(starter(gameData(),1).maxHp(0));
    setStage(code[4395]);
    vars[22]=0;
}
void DungeonEvents::eisengradGate(const Bytes& script,int answer) {
    auto code=section(script,2);
    constexpr uint8_t transfer[]={0x21,0xc0,0x2e,0xc1,0x66,0xcd,0xbe,0xc0,1};
    require(code.size()>4600 && u32(code,885)==0x1ec0060b && u32(code,892)==0x1fc0060b &&
            std::equal(std::begin(transfer),std::end(transfer),code.begin()+4575) &&
            std::equal(std::begin(transfer),std::end(transfer),code.begin()+991));
    if(story.stage==79) {
        require(code.size()>=6535 && u32(code,6510)==0x50c00629 && u32(code,6514)==0x00c01629 &&
                std::equal(std::begin(transfer),std::end(transfer),code.begin()+6526));
        setStage(80);
        vars[22]=0;
        vars[31]=1;
    }
    if(story.stage==30) {
        require((answer==0 || answer==1) && u32(code,4482)==0xc0070b00 && code[4486]==1 &&
                u32(code,4520)==0x1fc00629 && u16(code,4598)==0xc01e);
        if(!answer) setStage(code[4523]);
    }
}
void DungeonEvents::halTransfer(const Bytes& script) {
    auto code=section(script,2);
    constexpr uint8_t exit[]={0x1f,0xc0,0x34,0xc5,0xf3,0x21,0xc0,0x2e,0xc0,44,0xff,0xff,0xff,0xfe,0xc0,1};
    require(story.stage==33 && code.size()>=1761 && u32(code,1741)==0x22c00629 &&
            std::equal(std::begin(exit),std::end(exit),code.begin()+1745));
    setStage(code[1744]);
}
void DungeonEvents::marleyCue(const Bytes& script,Page& page) {
    auto code=section(script,1);
    constexpr unsigned lines[]={819,860,868,883,891,920,928,969,998,1027,1056};
    require(page.messageId>=395 && page.messageId<=405 && code.size()>=1175);
    unsigned line=lines[page.messageId-395];
    require(u32(code,line)==0xc065c020 && code[line+5]==0xc1 && code[line+6]+256==page.messageId);
    page.actor=code[line+4];
    page.camera.angle=0;
    for(unsigned p:{708,738,768,812,876,913,1020,1049}) {
        if(p>=line) break;
        require(u32(code,p)==0xc00dc020 && (code[p+5]&0xe0)==0xc0);
        if(code[p+4]==page.actor) page.stage.motion=((code[p+5]&31)<<8)|code[p+6];
    }
    require(page.stage.motion!=0);
}
void DungeonEvents::leaveEisengrad(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==38 && u32(code,1171)==0x27c00629);
    setStage(code[1174]);
}
void DungeonEvents::pirateGate(const Bytes& script) {
    auto code=section(script,2);
    require(story.stage==44 && u32(code,5543)==0x2dc00629 && u32(code,5547)==0x00c01629 &&
            u16(code,5559)==0xc01e && code[5561]==0x2d);
    setStage(code[5546]);
    vars[22]=0;
}
void DungeonEvents::pirateVictory(const Bytes& script,unsigned id) {
    auto code=section(script,2);
    unsigned p=id==1356?86:50;
    require(id>=1353 && id<=1357 && u32(code,p)==0x0049c020 && u32(code,p+4)==0xffffffff &&
            u32(code,p+19)==0x0034c01f);
    if(id==1356) {
        auto after=section(script,1);
        require(story.stage==45 && u32(code,82)==0x01c01629 &&
                u32(after,599)==0x2ec00629 && u32(after,603)==0x00c01629);
        setStage(after[602]);
        vars[22]=0;
    }
}
void DungeonEvents::pirateWarning(const Bytes& script) {
    auto code=section(script,2);
    require(story.stage==46 && u32(code,118)==0x0034c01f &&
            u32(code,908)==0x2fc00629 && u32(code,912)==0x00c01629);
    setStage(code[911]);
    vars[22]=0;
}
void DungeonEvents::zockStage(const Bytes& script,unsigned stage) {
    auto code=section(script,stage==49?0:1);
    if(stage==48) {
        require(story.stage==47 && u32(code,1233)==0x30c00629 && u32(code,1237)==0x00c01629 &&
                u32(code,1241)==0xc32fc020 && u16(code,1245)==0xc086 && code[1247]==14);
    } else if(stage==49) {
        require(story.stage==48 && u32(code,281)==0x31c00629 && u32(code,285)==0x00c01629);
        for(unsigned i=0;i<5;++i)
            require(u32(code,251+i*6)==0xc141c01f && code[255+i*6]==240+i);
    } else {
        require(stage==52 && story.stage==49 && u32(code,1523)==0x34c00629 &&
                u32(code,1527)==0x00c01629 && u32(code,1531)==0xc12ec021 && code[1535]==22);
    }
    setStage(stage);
    vars[22]=0;
}
void DungeonEvents::pirateCue(const Bytes& script,Page& page) {
    // Scriptwa uses command 65 (speaker, message). Scriptdd uses 13 (message, speaker).
    constexpr unsigned lines[]={5276,5310,5351,5366,5388,5410,5418,5433,
        299,324,349,364,386,408,430,445,467,337,369,433,448,470,533,562,584,599,628,657,679,701,723,752,781,
        1120,1168,1209,1238,0,0,953,1005,1013,1028,1050,1058,1080,1095,1129,1203,1225,
        0,0,0,0,0,216,1010,1069,1084,1106,1184,1199,1214,1243,1279,1301,1330,1345,1374,1403};
    int id=page.messageId;
    require(id>=446 && id<=515 && lines[id-446]);
    bool gate=id<=453,warning=id>=463 && id<=482;
    auto code=section(script,gate || warning?2:1);
    unsigned line=lines[id-446];
    require(line+7<=code.size() && u32(code,line)==(gate?0xc065c020:id>=512?0xc213c020:0xc113c020) &&
            (id>=512?512:256)+code[line+(gate?6:4)]==id);
    page.actor=code[line+(gate?4:6)];
    require((page.actor>=1 && page.actor<=3) || (id>=485 && page.actor==43));
    int seat=gate?(page.actor==1?1:page.actor==3?2:3):(page.actor==1?0:page.actor==3?1:2);
    auto cues=[&](std::initializer_list<unsigned> cameras,std::initializer_list<unsigned> motions) {
        for(auto p:cameras) if(p<line && code[p+4]==seat) {
            require(u32(code,p)==0xc022c021);
            page.camera.angle=code[p+6];
        }
        for(auto p:motions) if(p<line && code[p+4]==page.actor) {
            require(u32(code,p)==0xc00dc020);
            page.stage.motion=code[p+5]==0xe0?(code[p+7]<<8)|code[p+8]:((code[p+5]&31)<<8)|code[p+6];
        }
    };
    if(id>=501) {
        seat=id==501?0:page.actor==1?0:page.actor==3?1:2;
        cues({81,957,1028,1037,1135,1144,1153},{62,207,908,915,922,1018,1062,1294,1338,1367});
    } else if(id>=485) {
        seat=page.actor==43?1:0;
        cues({894,964,973,1106,1140},{863,870,998,1021,1043,1073,1122});
    } else if(id>=479) cues({1094,1135,1183},{1072,1079,1086,1231});
    else if(gate) cues({5243,5291,5318},{5190,5213,5236,5381,5426});
    else if(warning) cues({282,291,392,401,488,497,506},{260,267,274,555,592,745});
    else cues({239,248,257},{217,224,231,292,317,342,438,460});
    require(page.stage.motion && (page.camera.angle || (id>=479 && id<=482)));
}
void DungeonEvents::portGate(const Bytes& script,int answer) {
    auto code=section(script,2);
    require(story.stage==39 && (answer==0 || answer==1) && u32(code,4801)==0x01c0070b &&
            u32(code,5078)==0x28c00629 && u32(code,5082)==0x00c01629 && u16(code,5094)==0xc01e && code[5096]==0x2d);
    setStage(code[5081]);
    vars[22]=0;
}
void DungeonEvents::portArrival(const Bytes& script) {
    auto code=section(script,1);
    constexpr uint8_t reload[]={0x21,0xc0,0x2e,0xc0,25,0xff,0xff,0xff,0xfe,0xc0,0};
    require(story.stage==40 && code.size()>=432 && u16(code,414)==0x063c &&
            std::equal(std::begin(reload),std::end(reload),code.begin()+421));
    setStage(story.stage+1);
}
void DungeonEvents::dockConversation(const Bytes& script) {
    auto code=section(script,2);
    constexpr uint8_t reload[]={0x21,0xc0,0x2e,0xc0,27,0xd2,0x96,0xc0,0};
    require((story.stage==41 || story.stage==44) && !story.dockSeen && code.size()>=1365 &&
            u32(code,636)==0x01c0260b && u32(code,1334)==0x01c02629 && u32(code,1338)==0xe7cd0029 &&
            std::equal(std::begin(reload),std::end(reload),code.begin()+1349));
    story.dockSeen=vars[38]=code[1337];
    vars[0]=3559;
    vars[19]=27;
}
void DungeonEvents::collectBounty(const Bytes& script) {
    auto code=section(script,2);
    // TN02 office, GET_ITEM type 5 followed by variable 39 = 1.
    require(story.stage>=52 && story.stage<=89 && !story.bountyPaid && u32(code,585)==0xc03bc021 &&
            code[589]==5 && code[590]==0xc7 && code[591]==0xd0 && u16(code,592)==0x01c0 &&
            u32(code,594)==0x01c02729);
    story.addCredits(((code[590]&31)<<8)|code[591]);
    story.bountyPaid=vars[39]=code[597];
}
void DungeonEvents::constable(const Bytes& script,int answer) {
    auto code=section(script,2);
    require(story.stage==41 && (answer==0 || answer==1) && u32(code,289)==0x01c0070b &&
            u32(code,412)==0x2cc00629 && u32(code,434)==0xc113c020 && code[438]==0xa9);
    if(!answer) setStage(code[415]);
}
void DungeonEvents::tremmieStage(const Bytes& script,unsigned stage) {
    auto code=section(script,stage==59?2:1);
    if(stage==59) {
        require(story.stage==57 && u32(code,434)==0xc32fc020 && u16(code,438)==0xc087 &&
                code[440]==21 && u32(code,540)==0x3bc00629 && u32(code,544)==0x00c01629);
    } else {
        require(stage==60 && story.stage==59 && u32(code,1128)==0x00c0070b &&
                u32(code,1396)==0x3cc00629 && u32(code,1400)==0x00c01629);
        story.tremmieHp=uint16_t(starter(gameData(),3).maxHp(0));
    }
    setStage(stage);
    vars[22]=0;
}
void DungeonEvents::tremmieCue(const Bytes& script,Page& page) {
    constexpr unsigned lines[]={321,361,397,419,0,0,0,0,325,358,434,463,492,534,556,578,600,
        615,637,652,674,709,731,753,775,810,825,0,1041,1073,1105,1120,1173,1195,1270};
    int id=page.messageId;
    require(id>=599 && id<=633 && lines[id-599]);
    auto code=section(script,id<=602?2:1);
    unsigned p=lines[id-599];
    require(u32(code,p)==0xc213c020 && code[p+4]==id-512);
    page.actor=code[p+6];
    require(page.actor==1 || page.actor==3 || page.actor==4);
    int seat=page.actor==1?0:page.actor==3 || id<=602?1:2;
    auto cues=[&](std::initializer_list<unsigned> cameras,std::initializer_list<unsigned> motions) {
        for(unsigned k:cameras) if(k<p && code[k+4]==seat) {
            require(u32(code,k)==0xc022c021);
            page.camera.angle=code[k+6];
        }
        for(unsigned k:motions) if(k<p && code[k+4]==page.actor) {
            require(u32(code,k)==0xc00dc020);
            page.stage.motion=((code[k+5]&31)<<8)|code[k+6];
        }
    };
    if(id<=602) cues({219,237,372},{289,296,347,390,412});
    else cues({201,219,237,377,786,997,1006,1015},
              {267,274,281,420,449,520,564,630,667,695,724,739,768,818,1098,1256});
    require(page.stage.motion!=0);
}
// Scriptdj gate 3067, scriptwa arrival/3537 and scripttd arrival.
void DungeonEvents::departureStage(const Bytes& script,unsigned stage) {
    auto code=section(script,(stage==61 || stage==63)?2:1);
    if(stage==67) {
        auto elder=section(script,2);
        require(story.stage==65 && u32(elder,628)==0xc119c01f && elder[632]==11 &&
                u32(elder,763)==0x43c00629 && u32(elder,767)==0x00c01629);
        setStage(67);
        vars[22]=0;
        return;
    }
    require(stage>=61 && stage<=65 && story.stage+1==stage);
    constexpr size_t writes[]={1772,2049,5813,393,840};
    size_t p=writes[stage-61];
    require(u32(code,p)==(0xc00629u | (stage<<24)) && u32(code,p+4)==0x00c01629);
    // From this point the permanent unlock (99[6]) is implied by the story stage.
    if(stage==61) require(u32(code,1766)==0x06c06329 && u16(code,1770)==0x01c0);
    setStage(stage);
    vars[22]=0;
}
void DungeonEvents::samniaConversation(const Bytes& script) {
    auto code=section(script,2);
    require(story.stage>=65 && story.stage<=84 && !story.samniaSeen &&
            u32(code,1190)==0x01c03629 && u32(code,1185)==0xc734c01f && code[1189]==137);
    story.samniaSeen=vars[54]=1;
}
void DungeonEvents::miningStage(const Bytes& script,unsigned stage) {
    auto code=section(script,stage==75?0:stage==71?2:1);
    unsigned p=stage==74?2391:stage==75?339:stage==79?2927:stage==69?2748:stage==70?481:stage==71?1972:1731;
    require((stage==69 && story.stage==67) || (stage==70 && story.stage==69) || (stage==71 && story.stage==70) ||
            (stage==73 && story.stage==71) || (stage==74 && story.stage==73) ||
            (stage==75 && story.stage==74) || (stage==79 && story.stage==75));
    require(u32(code,p)==(0xc00629u | (stage<<24)) && u32(code,p+4)==0x00c01629);
    if(stage==71) {
        require(u32(code,1896)==0xc039c023 && code[1900]==4 && u32(code,1901)==0x00c000c0 && u32(code,1905)==0x00c000c0);
        story.gavengerHp=uint16_t(starter(gameData(),4).maxHp(0));
    }
    setStage(stage);
    if(stage==71 || stage==73) vars[77]=stage==71;
    vars[22]=0;
}
void DungeonEvents::startSiegeWave(const Bytes& script,const Bytes& cutaway) {
    auto init=section(script,0), entry=section(script,1), hit=section(script,2), b20=section(cutaway,1);
    require(story.stage==83 && !(story.siegeWins&Story::siegeActive) &&
            u32(hit,4239)==0x02c01629 && u32(entry,1281)==0xc22ec021 && entry[1285]==0xab &&
            u32(b20,2709)==0x03c01629 && u32(b20,2713)==0xc12ec021 && b20[2717]==0x69 &&
            u32(entry,1404)==0x04c01629);
    for(unsigned i=0;i<7;++i) {
        unsigned p=355+5*i;
        require((u32(init,p)&0xffffff)==0x33c01f && 256*(init[p+3]&31)+init[p+4]==1532+i);
    }
    story.siegeWins|=Story::siegeActive;
    vars[22]=4;
    vars[24]=0;
}
void DungeonEvents::siegeVictory(const Bytes& script,unsigned id) {
    auto hit=section(script,2);
    require(siegeFight(id) && !(story.siegeWins&siegeBit(id)) &&
            u32(hit,4272)==0x0049c020 && u32(hit,4291)==0x0034c01f);
    if(id>=1532) {
        require(story.stage==83 && (story.siegeWins&Story::siegeActive) &&
                u16(hit,4255)==0x183c && u32(hit,4264)==0x54c00629 && u32(hit,4268)==0x00c01629);
        if(++vars[24]==7) { setStage(84); vars[22]=0; }
    }
    story.siegeWins|=uint16_t(siegeBit(id));
}
void DungeonEvents::siegeStage(const Bytes& script,unsigned stage) {
    auto code=section(script,2);
    require(stage>=81 && stage<=83 && story.stage+1==stage);
    unsigned p=stage==81?3177:stage==82?3625:4207;
    require(u32(code,p)==(0xc00629u | (stage<<24)) && u32(code,p+4)==0x00c01629);
    if(stage==81) {
        constexpr uint8_t add[]={0x23,0xc0,0x39,0xc0,7,0xc0,0,0xc0,1,0xc0,1,0xc0,1,0};
        require(std::equal(std::begin(add),std::end(add),code.begin()+1785));
        story.reznerHp=uint16_t(starter(gameData(),7).maxHp(0));
    }
    setStage(stage);
    vars[22]=0;
    vars[31]=1;
}
void DungeonEvents::departRezner(const Bytes& script) {
    auto code=section(script,1);
    constexpr uint8_t remove[]={0x22,0xc0,0x3a,0xc0,7,0xc0,0,0xc0,0,0xc0,0,0};
    require(story.stage==84 && code.size()>=3726 &&
            std::equal(std::begin(remove),std::end(remove),code.begin()+3666) &&
            u32(code,3707)==0x55c00629 && u32(code,3711)==0x00c01629 &&
            u32(code,3715)==0xc02ec021 && code[3719]==66);
    if(story.thirdSlot==3) story.thirdSlot=story.aeonHp?0:story.tremmieHp?1:2;
    setStage(85);
    vars[22]=vars[31]=0;
}
void DungeonEvents::marketStage(const Bytes& script) {
    require(story.stage>=97 && story.stage<=99);
    auto code=section(script,story.stage==99?1:2);
    unsigned p=story.stage==97?7012:story.stage==98?249:496;
    unsigned next=story.stage+1;
    require(u32(code,p)==(0xc00629u | next<<24) && u32(code,p+4)==0x00c01629);
    if(next==99) require(u32(code,268)==0xc02ec021 && u32(code,272)==0xc049cb93);
    if(next==100) require(u32(code,504)==0xc02ec021 && u32(code,508)==0xc0a5d293);
    setStage(uint16_t(next));
    vars[22]=0;
}
void DungeonEvents::ticketStage(const Bytes& script,FieldInventory& inventory) {
    require(story.stage>=94 && story.stage<=96);
    auto code=section(script,story.stage==96?2:1);
    unsigned p=story.stage==94?3504:story.stage==95?4510:1235;
    unsigned next=story.stage+1;
    require(u32(code,p)==(0xc00629u | next<<24) && u32(code,p+4)==0x00c01629);
    if(next==96) {
        require(u32(code,3957)==0xc03bc021 && u32(code,3961)==0xc0a7c300 && code[3965]==1);
        auto& tickets=inventory.items[935];
        tickets=uint8_t(std::min(99,int(tickets)+1));
    }
    if(next==97) require(u32(code,1226)==0xc02ec021 && u32(code,1230)==0xc0dacd00 && code[1234]==1);
    setStage(uint16_t(next));
    vars[22]=0;
}
void DungeonEvents::ticketCue(const Bytes& script,Page& page) {
    struct Cue { unsigned line,camera,pose; };
    constexpr Cue seats[]={
        {2962,2805,2821},{2979,2766,2782},{2996,2883,2899},{3011,2766,2782},{3033,2805,2821},
        {3055,2766,2782},{3077,2805,3070},{3092,2766,2782},{3114,2805,3070},{3145,2844,3138},
        {3174,2766,2782},{3203,2805,3070},{3344,3289,3337},{3359,2844,3138},{3381,2844,3138}};
    auto code=section(script,1);
    int id=page.messageId;
    if(id>=1074 && id<=1081) {
        constexpr Cue market[]={{6642,6574,6590},{6732,6678,6725},{6754,6574,6747},{6776,6678,6725},
                                {6852,6812,6828},{6874,6574,6867},{6889,6678,6725},{6911,6678,6725}};
        code=section(script,2);
        auto [p,c,k]=market[id-1074];
        require(u32(code,p)==0xc413c020 && code[p+4]==id-1024 && u32(code,c)==0xc022c021 &&
                u32(code,k)==0xc00dc020 && code[p+6]==code[k+4]);
        page.actor=code[p+6];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    require(id>=1002 && id<=1016);
    auto [p,c,k]=seats[id-1002];
    require(u32(code,p)==0xc313c020 && code[p+4]==id-768 && u32(code,c)==0xc022c021 &&
            u32(code,k)==0xc00dc020 && code[p+6]==code[k+4] && code[c+4]+1==code[k+4]);
    page.actor=code[p+6];
    page.camera.angle=code[c+6];
    page.stage.motion=(code[k+5]&31)*256+code[k+6];
}
void DungeonEvents::palaceStage(const Bytes& script,FieldInventory& inventory,int choice) {
    // Scripttc writes the next stage followed by a reset of local phase 22.
    struct Transition { unsigned member,offset,next; };
    static constexpr Transition route[]={{2,1026,88},{1,3122,89},{1,4015,90},
                                         {2,1432,91},{1,4198,92},{1,4887,94}};
    require(story.stage>=87 && story.stage<=92);
    auto [member,p,next]=route[story.stage-87];
    auto code=section(script,member);
    require(u32(code,p)==(0xc00629u | next<<24) && u32(code,p+4)==0x00c01629);
    auto grant=[&](unsigned offset,unsigned item,unsigned amount) {
        require(u32(code,offset)==0xc03bc021 && u16(code,offset+4)==0xc300 &&
                code[offset+6]==item-768 && u16(code,offset+7)==(0xc0 | amount<<8));
        auto& stock=inventory.items.at(item);
        stock=uint8_t(std::min(99u,stock+amount));
    };
    if(next==90) {
        require(u32(code,3924)==0xc03bc021 && u32(code,3928)==0x2700e005 && u16(code,3932)==0xc010 && code[3934]==1);
        grant(3915,891,5);
        story.addCredits(10000);
    } else if(next==94) {
        require(choice==0 || choice==1);
        grant(choice?4784:4734,choice?906:904,50);
    }
    setStage(uint16_t(next));
    vars[22]=0;
}
void DungeonEvents::finishCorridor(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==86 && u32(code,2746)==0x57c00629 && u32(code,2750)==0x00c01629);
    setStage(87);
}
void DungeonEvents::wakeEisengrad(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==85 && u32(code,2281)==0x56c00629 && u32(code,2285)==0x00c01629);
    setStage(86);
}
void DungeonEvents::siegeCue(const Bytes& script,Page& page) {
    // Scriptdm member 2. Offsets of the line and the last camera and motion for its speaker.
    struct Cue { unsigned line, camera, pose; };
    if(page.messageId>=896 && page.messageId<=905) {
        // Scriptdm cinematic maps 744 and 745, member 1.
        constexpr Cue rescue[]={
            {516,475,450},{538,457,531},{560,466,553},{859,814,789},{881,805,782},{903,796,896},
            {382,336,320},{397,327,313},{426,336,419},{448,327,313}};
        auto code=section(script,1);
        auto [p,c,k]=rescue[page.messageId-896];
        require(u32(code,p)==0xc313c020 && code[p+4]==page.messageId-768 &&
                u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[p+6]==code[k+4]);
        page.actor=code[p+6];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    constexpr Cue seats[]={
        {2119,2086,2112},{2160,2127,2153},{2201,2175,2025},{2223,2127,2216},{2238,2175,2025},
        {2286,2253,2279},{2315,2127,2308},{2337,2086,2112},{2352,2253,2279},{2546,2519,2112},
        {2587,2557,2580},{2619,2519,2112},{2664,2630,2580},{2693,2639,2686},{2715,2639,2686},
        {2730,2630,2723},{2745,2639,2686},{2753,2630,2723},{2768,2639,2686},{2802,2779,2795},
        {2824,2779,2817},{2876,2630,2723},{2898,2844,2817},{3044,0,0},{3116,3083,3109},
        {3425,3381,3354},{3454,3372,3447},{3476,3381,3354},{3511,3372,3447},{3533,3363,3340},
        {3832,3799,3792},{3854,3799,3792},{3895,3862,3888},{3924,3799,3792},{3946,3862,3888},
        {3961,3799,3792},{3976,3862,3888},{3998,3799,3792},{4025,4006,3785},{4033,3862,3888},
        {4048,4006,3785},{4056,3799,3792},{4078,3862,4071},{4100,3799,3792}
    };
    int id=page.messageId;
    if(id>=876 && id<=895) {
        // 876 begins outside the cockpit. 890 keeps Rezner in view while naming actor 25.
        constexpr Cue wave[]={
            {1096,0,0},{1137,1104,1013},{1185,1152,1020},
            {2171,2133,2118},{2193,2142,2186},{2208,2133,2118},{2223,2142,2186},
            {2319,2286,2312},{2451,2418,2410},{2473,2133,2118},{2488,2142,2186},
            {2503,2133,2118},{2558,2526,2125},{2595,2133,2118},{1361,1335,1316},
            {1547,1521,1488},{1602,1569,1495},{1617,1521,1610},{1658,1569,1495},{1673,1521,1610}};
        auto code=section(script,1);
        auto [p,c,k]=wave[id-876];
        require(u32(code,p)==0xc313c020 && code[p+4]==id-768);
        if(!c) return;
        require(u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && (id==890 || code[p+6]==code[k+4]));
        page.actor=code[k+4];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    require(id>=832 && id<=875);
    auto code=section(script,2);
    auto [p,c,k]=seats[id-832];
    require(u32(code,p)==0xc313c020 && code[p+4]==id-768);
    if(id==855) return;
    require(u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[p+6]==code[k+4]);
    page.actor=code[p+6];
    page.camera.angle=code[c+6];
    page.stage.motion=code[k+5]==0xe0?code[k+7]*256+code[k+8]:(code[k+5]&31)*256+code[k+6];
}
void DungeonEvents::miningCue(const Bytes& script,Page& page) {
    const int id=page.messageId;
    auto code=section(script,1);
    auto motion=[&](std::initializer_list<unsigned> offsets,unsigned p) {
        for(auto k:offsets) if(k<p && code[k+4]==page.actor) {
            require(u32(code,k)==0xc00dc020);
            page.stage.motion=((code[k+5]&31)<<8)|code[k+6];
        }
    };
    if(id>=827 && id<=831) {
        code=section(script,2);
        constexpr unsigned lines[]={6178,6200,6222,6244,6409};
        constexpr unsigned cameras[]={6018,5979,6096,6057,6354};
        unsigned p=lines[id-827], c=cameras[id-827];
        require(u32(code,p)==0xc313c020 && code[p+4]==id-768 && u32(code,c)==0xc022c021);
        page.actor=code[p+6];
        require(page.actor>=1 && page.actor<=5 && code[c+4]==page.actor-1);
        page.camera.angle=code[c+6];
        motion({5995,6034,6073,6112,6171,6193,6237,6370,6402},p);
    } else if((id>=780 && id<=793) || (id>=798 && id<=810)) {
        // Scriptdb and the Zain cutaway. Each tuple selects the speaker's last seat camera and pose.
        struct Seat { unsigned line, camera, pose; };
        constexpr Seat seats[]={
            {2251,2116,2132},{2283,2084,2100},{2298,2116,2291},{2313,2084,2100},
            {1948,1905,1932},{2008,1966,1994},{2032,1975,2016},{2076,2050,1868},
            {2091,1975,2016},{2120,2050,2106},{2144,1975,2128},{2186,1966,2172},
            {2201,1975,2128},{2238,2212,2229},
            {281,76,236},{334,292,320},{356,301,236},{378,292,364},{402,301,393},
            {454,438,393},{478,438,469},
            {2559,2526,2545},{2607,2574,2593},{2648,2615,2439},{2689,2656,2675},
            {2730,2697,2508},{2791,2526,2777}};
        code=section(script,id<784?2:1);
        auto [p,c,k]=seats[id-780-(id>=798?4:0)];
        require(u32(code,p)==0xc065c020 && code[p+5]==0xc3 && code[p+6]==id-768 &&
                u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[k+4]==code[p+4]);
        page.actor=code[p+4];
        page.camera.angle=code[c+6];
        page.stage.motion=code[k+5]==0xe0?code[k+7]*256+code[k+8]:(code[k+5]&31)*256+code[k+6];
    } else if(id>=734 && id<=778 && id!=755) {
        // Scriptdb: page, latest camera for this seat, latest motion for the speaker.
        struct Cue { unsigned line, camera, pose; };
        constexpr Cue cues[]={
            {215,182,201},{574,548,357},{642,610,628},{838,804,822},{944,854,822},{988,955,974},
            {996,854,822},{1018,955,1004},{1042,854,1026},{1086,1053,1070},{1410,1314,1307},
            {1449,1346,1339},{1488,1378,1474},{1517,1346,1503},{1556,1282,1542},{1745,1712,1705},
            {1793,1760,1542},{1808,1712,1705},{1816,1760,1542},{1831,1712,1705},{1880,1854,1873},
            {742,709,659},{783,750,769},{897,864,659},{919,855,912},{941,864,659},{963,855,949},
            {985,864,659},{1007,855,993},{1029,864,659},{1077,1044,1063},{1172,1153,993},
            {1194,1123,1180},{1223,1123,1209},{1252,1114,659},{1274,1123,1209},{1289,1114,659},
            {1338,1305,1324},{1473,1440,1209},{1514,1481,1324},{1543,1440,1209},{1591,1558,1577},
            {1606,1481,1324},{1621,1558,1614}
        };
        code=section(script,id<755?2:1);
        auto [p,c,k]=cues[id-734-(id>755)];
        require(u32(code,p)==0xc065c020 && ((code[p+5]&31)*256+code[p+6])==id &&
                u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[k+4]==code[p+4]);
        page.actor=code[p+4];
        page.camera.angle=code[c+6];
        page.stage.motion=code[k+5]==0xe0?code[k+7]*256+code[k+8]:(code[k+5]&31)*256+code[k+6];
    } else if(id>=710 && id<=724) {
        constexpr unsigned lines[]={2283,2312,2341,2363,2378,2400,2415,2437,2459,2481,2503,2525,2547,2569,2591};
        unsigned p=lines[id-710];
        require(u32(code,p)==0xc213c020 && code[p+4]==id-512);
        page.actor=code[p+6];
        require(page.actor>=1 && page.actor<=4);
        page.camera.angle=code[2076+39*(page.actor-1)];
        motion({2086,2125,2164,2203,2334,2393,2408,2430,2518,2540,2562},p);
    } else {
        require(id>=726 && id<=733);
        constexpr unsigned lines[]={160,194,223,265,287,324,346,375};
        unsigned p=lines[id-726];
        require(u32(code,p)==0xc065c020 && code[p+5]==0xc2 && code[p+6]==id-512);
        // 729 shows the player's name, but command 0x65 keeps Fritz in view.
        page.actor=code[p+4];
        require(page.actor==1 || page.actor==3 || page.actor==4);
        page.camera.angle=code[(page.actor==4?127:page.actor==3?168:246)+6];
        motion({63,86,109,209,273,332},p);
    }
    require(page.stage.motion!=0);
}
void DungeonEvents::departureCue(const Bytes& script,Page& page) {
    int id=page.messageId;
    constexpr unsigned lines[]={1565,1597,1615,1637,1659,1477,1499,1528,1550,1579,1601,1623,
        1638,1660,1682,1704,1726,1756,1778,1807,1829,1865,1887,5702,5717,5725,5740};
    require(id>=634 && id<=660);
    auto code=section(script,id<=638 || id>=657?2:1);
    unsigned p=lines[id-634];
    require(u32(code,p)==0xc213c020 && code[p+4]==id-512 && code[p+5]==0xc0);
    page.actor=code[p+6];
    require(page.actor>=1 && page.actor<=4);
    auto cues=[&](unsigned camera,std::initializer_list<unsigned> motions) {
        require(u32(code,camera)==0xc022c021);
        page.camera.angle=code[camera+6];
        for(auto k:motions) if(k<p && code[k+4]==page.actor) {
            require(u32(code,k)==0xc00dc020);
            page.stage.motion=((code[k+5]&31)<<8)|code[k+6];
        }
    };
    if(id<=638) cues(1460+18*(page.actor-2),{1526,1533,1540,1623,1645});
    else if(id<=656) cues(1253+39*(page.actor-1),{1269,1308,1347,1386,1470,1572,1616,1675,1719,1749,1771,1800,1822,1858,1880});
    else cues(page.actor==1?5606:5645,{5622,5661});
    require(page.stage.motion!=0);
}
void DungeonEvents::system02Stage(const Bytes& script,unsigned stage) {
    if(stage==57) {
        auto code=section(script,2);
        require(story.stage==55 && u32(code,2433)==0x39c00629 && u32(code,2437)==0x00c01629 &&
                u32(code,2441)==0x01c04d29 && u32(code,2445)==0x01c03529);
        setStage(code[2436]);
        vars[22]=0;
        vars[77]=vars[53]=1;
        return;
    }
    auto code=section(script,stage==54?2:1);
    size_t p=stage==54?611:514;
    require((stage==54 || stage==55) && story.stage+1==stage &&
            (u32(code,p)&0xffffff)==0xc00629 && code[p+3]==stage && u32(code,p+4)==0x00c01629);
    setStage(code[p+3]);
    vars[22]=0;
}
void DungeonEvents::system02Cue(const Bytes& script,Page& page) {
    constexpr unsigned lines[]={437,461,476,491,506,521,543,153,389,411,426,441,
        861,883,930,968,1109,1141,1179,1187,1195,1217,1232,1254,1283,1305,1335,1343,1378,
        1586,1604,1626,1896,1918,1940,1962,1977,1999,2021,2043,2065,2087,2109,2138,2153,2168,
        2190,2212,2227,2256,2278,2307};
    int id=page.messageId;
    require(id>=545 && id<=596);
    auto code=section(script,id<=551 || id>=557?2:1);
    auto p=lines[id-545];
    require(u32(code,p)==0xc213c020 && code[p+4]==id-512);
    page.actor=code[p+6];
    unsigned cam=id<=551?(page.actor==2?382:343):id==552?87:page.actor==3?284:238;
    unsigned motion=id<=551?(page.actor==2?398:359):id==552?146:page.actor==3?300:404;
    if(id>=557) {
        // Scriptdw uses seat 1 for Fritz, then Gavenger, then Aeon.
        if(id<=560) {
            cam=page.actor==1?727:766;
            motion=page.actor==1?743:id==559?923:854;
        } else if(id<=576) {
            bool hero=page.actor==1;
            cam=id>=574?(hero?1425:1434):id>=573?1354:id>=563?(hero?1152:1161):hero?1043:1061;
            motion=hero?(id<568?1134:1247):1077;
        } else {
            cam=page.actor==1?1757:page.actor==2?1782:1821;
            motion=page.actor==3?1911:page.actor==2?2102:id==577?1247:id==579?1933:id<591?1970:2183;
        }
    }
    require(u32(code,cam)==0xc022c021 && u32(code,motion)==0xc00dc020 && code[motion+4]==page.actor);
    page.camera.angle=code[cam+6];
    page.stage.motion=((code[motion+5]&31)<<8)|code[motion+6];
}
void DungeonEvents::halSupplies(const Bytes& script,FieldInventory& inventory) {
    auto enter=section(script,0),code=section(script,1);
    require(story.stage==52 && u32(enter,229)==0x3fc0130b && u32(enter,297)==0x01c01629 &&
            u32(code,1961)==0x35c00629 && u32(code,1965)==0x00c01629);
    for(unsigned p:{1721u,1730u,1762u}) {
        require(u32(code,p)==0xc03bc021 && code[p+4]==0 && code[p+5]==0xc3 && code[p+7]==0xc0);
        auto item=768u+code[p+6];
        require(item==(p==1721?902u:p==1730?892u:936u) && code[p+8]==(p==1721?50:1));
    }
    for(unsigned p:{1721u,1730u,1762u}) {
        auto& count=inventory.items[768u+code[p+6]];
        count=uint8_t(std::min(99,int(count)+code[p+8]));
    }
    setStage(code[1964]);
    vars[22]=0;
}
void DungeonEvents::halOffice(const Bytes& script) {
    auto enter=section(script,0),code=section(script,1);
    require(story.stage==35 && u32(enter,176)==0x3fc0130b && u32(enter,224)==0x01c01629 &&
            u32(code,435)==0x01c0160b && u32(code,677)==0xc114c01f && code[681]==0x66 &&
            u32(code,1239)==0x26c00629 && u32(code,1243)==0x00c01629);
    setStage(code[1242]);
    vars[22]=0;
}
void DungeonEvents::eisengradArrival(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==34 && u32(code,415)==0x23c00629 && u32(code,419)==0x00c01629);
    setStage(code[418]);
    vars[22]=0;
}
void DungeonEvents::guardians(const Bytes& script,bool finished) {
    auto code=section(script,2);
    require(u32(code,961)==0xc549c020 && code[965]==0xf2 && u16(code,1048)==0x063c &&
            u32(code,1055)==0xc534c01f && code[1059]==0xf2);
    if(!finished) {
        require(story.stage==31);
        setStage(story.stage+1);
    } else {
        auto post=section(script,1);
        require(story.stage==32 && u32(post,445)==0x21c00629);
        setStage(post[448]);
    }
}
void DungeonEvents::finishAngelia(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==12 || story.stage==13 || story.stage==22);
    size_t p=story.stage==12?673:story.stage==22?1855:1155;
    require(p+8<=code.size() && u32(code,p)==(story.stage==12?0x0dc00629u:story.stage==22?0x17c00629u:0x0fc00629u)
            && u32(code,p+4)==0x00c01629);
    setStage(code[p+3]);
    vars[0x16]=0;
}
void DungeonEvents::finishOrphanage(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==10 && code.size()>=573 && u32(code,564)==0x0cc00629 &&
            u32(code,568)==0x00c01629 && code[572]==0x7f);
    setStage(code[567]);
    vars[0x16]=0;
}
Card DungeonEvents::card(int id,const Bytes* source,const std::string& pilot) const {
    auto md=section(source?*source:messages,0);
    bool farewell=id==124;
    require(source ? (id==123 || farewell || id==193 || id==358 || id==906 || id==926) : (id==22 || id==23));
    unsigned count=u16(md,4), index=0;
    while(index<count && u16(md,8+2*count+2*index)!=id) ++index;
    require(index+1<count);
    id=int(index);
    // Message IDs are sorted independently of their text offsets (e.g. 926).
    size_t p=u16(md,8+2*id),end=md.size();
    for(unsigned j=0;j<count;++j) {
        auto next=u16(md,8+2*j);
        if(next>p && next<end) end=next;
    }
    require(p<end);
    Card out;
    int fadeIn=0;
    while (p<end) {
        auto c=md[p++];
        if (c==0xfa) { require(u32(md,p)==0); p+=4; }
        else if (c==0xf8) { out.hold+=u16(md,p); p+=2; }
        else if (c==0xf0 || c==0xee) {
            float speed=std::bit_cast<float>(u32(md,p));
            require(speed>=.001f && speed<=1.f);
            (c==0xf0?fadeIn:out.fadeOut)=int(std::round(1.f/speed));
            p+=4;
        } else if (c==0xfc || c==0xfb) {
            std::string tag;
            while (p<end && md[p]!='>') tag+=char(md[p++]);
            require(p<end && (tag=="<CL=$00FF00" || tag=="</CL"));
            if (c==0xfc) out.green=true;
            ++p;
        } else if (c==0xff) {
            require((farewell || out.fadeOut) && !out.lines.empty());
            return out;
        } else if (c==0xf6) {
            require(!pilot.empty() && u16(md,p)==0);
            p+=2;
            std::string text=pilot;
            while(p<end && md[p]>=32 && md[p]<127) text+=char(md[p++]);
            out.lines.push_back({out.hold,fadeIn,std::move(text)});
        } else if (c!=0xfe) {
            require(c>=32 && c<127);
            std::string text(1,char(c));
            while (p<end && md[p]>=32 && md[p]<127) text+=char(md[p++]);
            out.lines.push_back({out.hold,fadeIn,std::move(text)});
        }
    }
    throw std::runtime_error("Missing end of intro card");
}

Page DungeonEvents::subtitle(int id, const std::string& pilot) {
    require(!battle.team && id>=0 && (id<20 || id==55 || id==56));
    auto count=pages.size();
    message(id,0,pilot);
    require(pages.size()==count+1);
    auto result=std::move(pages.back());
    pages.pop_back();
    return result;
}

static void decodePages(View md,Page page,std::deque<Page>& pages,const std::string& pilot,
                        const std::string& item={},unsigned quantity=0) {
    int id=page.messageId;
    require(u32(md,0) == 0x32444d);
    unsigned count = u16(md,4), i = 0;
    while (i < count && int(u16(md,8 + 2*count + 2*i)) != id) ++i;
    require(i < count);
    size_t p = u16(md,8 + 2*i);
    // MD2 is sorted by message ID. Shared strings can point backwards
    // (3978 immediately precedes aliases into the beginning of the file).
    size_t end=md.size();
    for(unsigned j=0;j<count;++j) {
        size_t nextOffset=u16(md,8+2*j);
        if(nextOffset>p && nextOffset<end) end=nextOffset;
    }
    require(p < end && end <= md.size());
    bool yellow = false;
    std::vector<bool> colors;
    std::string line;
    auto next = [&]() { require(p < end); return md[p++]; };
    while (p < end) {
        auto c = next();
        if(c==0x81) {
            auto trail=next();
            if(trail==0x46) { line+=':'; colors.push_back(yellow); continue; }
            require(trail==0xa2);
            line+="Menu"; colors.insert(colors.end(),4,true); continue;
        }
        if (c == 0xfa && ((id>=4786 && id<=4790) || (id>=4937 && id<=4939) || (id>=5159 && id<=5177))) {
            require(u32(md,p)==0);
            p+=4;
            continue;
        }
        if(c==0xf4) {
            require((id==237 || id==268 || id==323 || id==406 || id==420 || id==630 || id==851 || id==852 || id==997 || id==1082) && line.empty() && next()==page.choices.size());
            page.choices.push_back(page.lines.size());
            continue;
        }
        if(c==0xf3) {
            require((id==237 || id==268 || id==323 || id==406 || id==420 || id==630 || id==851 || id==852 || id==997 || id==1082) && !page.choices.empty() && next()==(page.choices.size()==1?0:2));
            continue;
        }
        if (c == 0xf2) continue;
        if (c == 0xea && (id==95 || id==1069 || id==1070)) { require(next()==0); continue; }
        if (c == 0xf1) {
            page.speaker = line;
            colors.clear();
            line.clear();
        } else if (c == 0xf6) {
            auto token=next();
            require(next()==0);
            std::string value;
            if(token==0) value=pilot;
            else if(((token>=12 && token<=15) || token==38) && !item.empty()) value=item;
            else if((token==17 || token==18) && quantity) value=std::to_string(quantity);
            else require(false);
            line+=value;
            colors.insert(colors.end(),value.size(),yellow);
        } else if (c == 0xfb || c == 0xfc) {
            require(next() == '<');
            std::string tag;
            for (auto ch = next(); ch != '>'; ch = next()) tag += char(ch);
            yellow = tag == "CL=$FFFF00" || tag == "CL=$00FFFF";
            if(tag=="CL=$00FFFF") page.cyan=true;
        } else if (c >= 0xfd) {
            if (!line.empty()) {
                page.lines.push_back(line);
                page.yellow.push_back(colors);
            }
            colors.clear();
            line.clear();
            if (c == 0xfe) continue;
            require(page.lines.size() <= 4);
            pages.push_back(page);
            page.choices.clear();
            page.lines.clear();
            page.yellow.clear();
            if (c == 0xff) return;
        } else {
            require(c >= 32 && c < 128);
            line += char(c);
            colors.push_back(yellow);
        }
    }
    require(false);
}

std::deque<Page> DungeonEvents::townMessage(const Bytes& data,int id,const std::string& pilot,const std::string& item) {
    Page page;
    page.messageId=id;
    std::deque<Page> out;
    decodePages(section(data,0),page,out,pilot,item);
    return out;
}

std::array<uint16_t,5> DungeonEvents::recruitHal(const Bytes& script,const Bytes& pack,unsigned& arena) {
    auto code=section(script,1);
    constexpr uint8_t add[]={0x23,0xc0,0x39,0xc0,8,0xc0,0,0xc0,1,0xc0,1,0xc0,1,0};
    require(story.stage==24 && story.verdeWins==31 && vars[22]==5 && code.size()>=1150 &&
            std::equal(std::begin(add),std::end(add),code.begin()+1108) &&
            u32(code,1122)==0x19c00629 && u32(code,1126)==0x00c01629 &&
            u32(code,1143)==0xc32fc020 && code[1148]==0xc0);
    auto team=courtyardTeam(pack,((code[1146]&31)<<8)|code[1147]);
    arena=code[1149];
    setStage(code[1125]);
    vars[22]=0;
    return team;
}
void DungeonEvents::verdeIntro(BattleMenu& menu,const std::string& pilot) {
    auto bt=section(battleScript,0);
    require(story.stage==25 && bt.size()>=251 && u32(bt,14)==0x19c0060b && bt[20]+21==236 &&
            u32(bt,236)==0xc141c01f && bt[241]==0 && pages.size()==1 && pages.front().menu==&menu);
    auto commands=std::move(pages.front());
    pages.clear();
    Page line{};
    line.inBattle=true;
    line.dialogueArena=&menu;
    line.player=menu.setup.player;
    line.messageId=((bt[239]&31)<<8)|bt[240];
    decodePages(section(battleMessages,0),line,pages,pilot);
    pages.push_back(std::move(commands));
}
void DungeonEvents::finishVerdeIntro() {
    auto bt=section(battleScript,0);
    require(story.stage==25 && u32(bt,242)==0x1ac00629 && u32(bt,246)==0x00c01629);
    setStage(bt[245]);
    vars[22]=0;
}
void DungeonEvents::finishGouf(const Bytes& script) {
    auto bt=section(battleScript,1);
    auto code=section(script,1);
    // scriptbt returns to map 683. Scriptb20 removes the temporary guest before map 347.
    constexpr uint8_t leave[]{0x22,0xc0,0x3a,0xc0,8,0xc0,0,0xc0,0,0xc0,0};
    require(story.stage==26 && bt.size()>=254 && u32(bt,21)==0x1ac0060b && bt[27]+28==242 &&
            u32(bt,242)==0xc242c021 && bt[246]==0xab && u32(bt,247)==0xfeffffff &&
            u16(bt,251)==0x04c0 && code.size()>=1993 &&
            std::equal(std::begin(leave),std::end(leave),code.begin()+1941) &&
            u32(code,1957)==0x1cc00629 && u32(code,1961)==0x00c01629 &&
            u32(code,1981)==0xc12ec021 && code[1985]==0x5b && u32(code,1986)==0xffffffff &&
            u16(code,1990)==0x00c0);
    setStage(code[1960]);
    vars[22]=0;
    transfer=347;
}
void DungeonEvents::arkIntro(const Bytes& script, BattleMenu& menu, const std::string& pilot) {
    auto code=section(script,1);
    require(story.stage==16 && code.size()>=512 && u32(code,504)==0x11c00629 &&
            u32(code,508)==0x00c01629);
    auto bt=section(battleScript,0);
    require(bt.size()>=236 && u32(bt,7)==0x11c0060b && bt[13]+14==197 &&
            pages.size()==1 && pages.front().menu==&menu);
    setStage(code[507]);
    auto commands=std::move(pages.front());
    pages.clear();
    for(size_t p=197;p<227;p+=6) {
        require(u32(bt,p)==0xc041c01f && bt[p+5]==0);
        Page line{};
        line.inBattle=true;
        line.dialogueArena=&menu;
        line.player=menu.setup.player;
        line.messageId=bt[p+4];
        decodePages(section(battleMessages,0),line,pages,pilot);
    }
    pages.push_back(std::move(commands));
}
void DungeonEvents::finishArkIntro() {
    auto bt=section(battleScript,0);
    require(story.stage==17 && u32(bt,227)==0x12c00629 && u32(bt,231)==0x00c01629);
    setStage(bt[230]);
    vars[0x16]=0;
}
void DungeonEvents::message(int id,int actor,const std::string& pilot) {
    Page page;
    page.inBattle=battle.team!=0;
    if(page.inBattle) page.player=battle.menu.setup.player;
    else page.camera=camera;
    page.messageId=id;
    page.actor=actor;
    page.seats=seats;
    page.stage=stage;
    decodePages(section(battle.team?battleMessages:messages,0),page,pages,pilot);
}
Page DungeonEvents::itemMessage(int id,const std::string& name,unsigned quantity) const {
    Page page;
    page.messageId=id;
    std::deque<Page> result;
    decodePages(section(common,0),page,result,{},name,quantity);
    if((id==4721 || id==4722) && result.size()==2) {
        auto& next=result.back();
        result.front().lines.insert(result.front().lines.end(),next.lines.begin(),next.lines.end());
        result.front().yellow.insert(result.front().yellow.end(),next.yellow.begin(),next.yellow.end());
        result.pop_back();
    }
    require(result.size()==1 && !result.front().lines.empty());
    return result.front();
}
}
