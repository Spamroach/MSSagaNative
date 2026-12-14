#include "dungeon_events.h"
#include <stdexcept>
#include <span>
#include <bit>
#include <cmath>
#include <fstream>
#include <algorithm>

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
    require(u32(v,0) == 0x47524d && u32(v,4) == v.size() && u32(v,8) <= (v.size()-12)/4 && index < u32(v,8));
    size_t start = u32(v,12 + 4*index), end = index+1==u32(v,8) ? v.size() : u32(v,16 + 4*index);
    require(start >= 12+4*u32(v,8) && start <= end && end <= v.size());
    return v.subspan(start, end - start);
}
}

#include "progression.inl"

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
    auto pilots=section(global,0);
    require(pilots.size()>=11*120);
    basePilots.assign(pilots.begin(),pilots.begin()+11*120);
    // US ELF PT_LOAD maps file 0x1000 to virtual address 0x100000.
    std::ifstream elf(archive.parent_path()/"SLUS_212.70",std::ios::binary);
    elf.seekg(0x3b6ff8-0x100000+0x1000);
    growthTables.resize(0x3b7f10-0x3b6ff8+66);
    if(!elf.read(reinterpret_cast<char*>(growthTables.data()),growthTables.size()))
        throw std::runtime_error("Cannot read pilot progression tables from SLUS_212.70");
    require(u32(growthTables,0x438+50*4)==5000000);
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
    awardExperience(menu.setup.experience,menu.turn.rng);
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
    require(hangarPatrol(id) || id==1545 || verdePatrol(id) || dn10Patrol(id) || id==1885 || cityFight(id) || dn25Fight(id) || allianceFight(id) || dn11Fight(id) || taigaFight(id) || ravineFight(id) || dn24Fight(id) || siegeFight(id) || id==1335 || mineFight(id) || (id>=1439 && id<=1443) || id==1522 || (id>=1462 && id<=1467) || (id>=1352 && id<=1357));
    constexpr size_t table=0x5a0fb8-0x516a80;
    size_t i=0;
    while(i<0x144 && u16(overlay,table+4*i)!=id) ++i;
    require(i<0x144);
    if(verdePatrol(id)) require(u16(overlay,table+4*i+2)==id-866);
    if(dn10Patrol(id)) require(u16(overlay,table+4*i+2)==id-870);
    if(allianceFight(id)) require(u16(overlay,table+4*i+2)==id-818);
    if(dn11Fight(id)) require(u16(overlay,table+4*i+2)==id-893);
    if(taigaFight(id)) require(u16(overlay,table+4*i+2)==id-896);
    if(ravineFight(id)) require(u16(overlay,table+4*i+2)==(id==1347?905:id-808));
    if(id==1885) require(u16(overlay,table+4*i+2)==787);
    if(cityFight(id)) require(u16(overlay,table+4*i+2)==id-849);
    if(dn25Fight(id)) require(u16(overlay,table+4*i+2)==id-1017);
    if(dn24Fight(id)) require(u16(overlay,table+4*i+2)==(id==1768?761:id-1006));
    if(mineFight(id)) require(u16(overlay,table+4*i+2)==id-(id<1330?804:805));
    if(id==1545 || hangarPatrol(id)) require(u16(overlay,table+4*i+2)==id-917-(id>1561));
    if(siegeFight(id)) require(u16(overlay,table+4*i+2)==id-912);
    else if(id>=1462 && id<=1467) require(u16(overlay,table+4*i+2)==(id==1462?903:id-870));
    if(id==1335) require(u16(overlay,table+4*i+2)==904);
    if(id==1352) require(u16(overlay,table+4*i+2)==902);
    return courtyardTeam(pack,u16(overlay,table+4*i+2));
}
static std::array<uint16_t,5> courtyardTeam(const Bytes& pack,unsigned team) {
    unsigned count=u32(pack,8);
    require(u32(pack,0)==0x47524d && u32(pack,4)==pack.size() && ((count>=16 && count<=25) || (count==30 && ((team>=561 && team<=563) || team==630 || team==632)) || (count==37 && (team==634 || team==638)) || (count==39 && (team==629 || team==631 || team==643)) || (count==36 && team==564)));
    // World common data stores ENC before the remaining model members.
    unsigned member=team==787?12:count-1;
    unsigned offset=u32(pack,12+4*member);
    size_t end=member+1<count?u32(pack,16+4*member):pack.size();
    require(offset<end && end<=pack.size());
    auto enc=View(pack).subspan(offset,end-offset);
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
    if(story.stage>=191 && story.stage<=192) {
        for(unsigned id=1786;id<=1789;++id) if(story.system04Wins&dn25Bit(id)) ++vars[24];
        return;
    }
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
void WorldTimeLimit::start(int16_t seconds,int vsync) {
    require(vsync>0);
    remaining=seconds*60/vsync;
}

WorldTimeLimit DungeonEvents::prisonTimer(const Bytes& script,int vsync) {
    auto code=section(script,2);
    require(u32(code,607)==0xc05ec01f && u32(code,612)==0x66c00629 &&
            u32(code,1857)==0x8dd2000b && u32(code,3526)==0x68c00629 &&
            u32(code,3539)==0x215fc01e && u32(code,3542)==0xc02ec021 &&
            u32(code,3546)==0xc097d299);
    WorldTimeLimit timer;
    timer.start(code[611],vsync);
    return timer;
}

std::array<int,5> DungeonEvents::liftFloors(const Bytes& directory,const Bytes& script,unsigned event) {
    auto code=section(script,2);
    bool tunnelLift=event>=3407 && event<=3410;
    if(tunnelLift) require(u32(code,1469)==0x0015c01f && u32(code,1474)==0x0716c01f);
    else require(event>=3400 && event<=3403 && u32(code,3659)==0x0015c01f &&
                 code[3663]==0 && u32(code,3664)==0x0716c01f);
    constexpr size_t base=0x516a80;
    auto idx=event-3400;
    auto list=directory.at(0x596d78-base+idx);
    auto disabled=directory.at(0x596d48-base+idx);
    auto start=0x596cd8-base+9*list;
    unsigned count=tunnelLift?3:5;
    require(list==(tunnelLift?2:0) && directory.at(start+count)==255);
    std::array<int,5> result{};
    result.fill(-9999);
    bool found=false;
    for(unsigned i=0;i<count;++i) {
        auto row=directory.at(start+i);
        require(row<=17);
        result[i]=int16_t(u16(directory,0x596cb0-base+2*row));
        if(row==disabled) { result[i]=-9999; found=true; }
    }
    require(found);
    return result;
}

std::pair<unsigned,unsigned> DungeonEvents::liftDestination(const Bytes& map,int floor) {
    require(u32(map,0)==0x50414d && u32(map,12)==map.size() && map.size()>=172);
    unsigned gate=floor==127?3811:floor==2?3803:floor==1?3802:floor==-1?3801:floor==0?3800:0;
    require(gate!=0);
    for(unsigned i=0;i<map[153];++i) {
        size_t p=172+32*map[152]+36*i;
        if(u16(map,p)==gate) return {0x43cb+u16(map,p+4),u16(map,p+6)};
    }
    throw std::runtime_error("Missing TN06 lift route");
}

void DungeonEvents::joinVargas(const Bytes& script,const Bytes& first,const Bytes& second) {
    auto code=section(script,2);
    constexpr uint8_t add[]={0x23,0xc0,0x39,0xc0,10,0xc0,1,0xc0,0,0xc0,0,0xc0,1};
    require(story.stage==105 && code.size()>1248 &&
            std::equal(std::begin(add),std::end(add),code.begin()+1020) &&
            u32(code,1230)==0x01c01629 && u32(code,1238)==0xc22ec021 && code[1242]==0xeb);
    auto a=section(first,1),b=section(second,1);
    require(u32(a,124)==0xc026c01f && a[128]==28 && u32(a,241)==0xc22ec021 &&
            a[245]==0xec && u32(a,252)==0x02c01629 &&
            u32(b,69)==0xc026c01f && b[73]==29 && u32(b,188)==0x03c01629);
    vars[22]=1;
    vars[88]=0;
}

std::pair<int,int> DungeonEvents::gawLanding(const Bytes& script) {
    auto code=section(script,1);
    require(u32(code,3648)==0xff5bc021 && u32(code,3651)==0xffffffff &&
            u32(code,3655)==0x16c34ac1);
    return {((code[3655]&31)<<8)+code[3656],((code[3657]&31)<<8)+code[3658]};
}

void DungeonEvents::dn24Cue(const Bytes& script,Page& page) {
    // Scriptdx uses 0x65(actor,message). Resolve the seat and most recent body motion.
    struct Cue { unsigned message,camera,motion; };
    constexpr Cue cues[]={{267,81,97},{282,81,97},{307,113,129},{346,145,332},
        {385,177,193},{407,145,332},{447,209,225},{469,145,332},{491,209,225},
        {506,145,332},{521,145,514},{781,698,714},{813,730,746},
        {405,265,281},{437,297,313},{478,329,345},{507,361,377},{522,361,377},{537,329,345},
        {282,152,168},{297,184,200},{312,216,232},{265,225,241},
        {1183,966,982},{1208,998,1014},{1230,966,982},{1248,1030,1046},
        {1263,966,982},{1285,1030,1046},{1307,966,982},{1339,1062,1325},
        {1361,966,982},{1391,966,982},{1754,1721,1605},{1838,1786,1824},
        {1860,1777,1846},{1899,1660,1885},{1929,1777,1846},
        {500,421,486},{532,453,518},{554,421,486},
        {2401,2219,2394},{2416,2251,2267},{2438,2219,2424},{2453,2251,2267},
        {2729,2565,2715},{2758,2219,2424},{2773,2565,2715},{2805,2597,2613},
        {2835,2565,2715},{2864,2597,2613},{2895,2629,2645},{2924,2597,2613},
        {3114,3042,3058},{3136,3042,3058},{3151,2219,2424},{3184,3074,3090},
        {3242,2219,3228},{3250,3210,3090},{3265,3210,3090},{3294,2219,3228},
        {3302,3210,3090},{3324,2219,3310},{3339,3210,3090},{3354,2219,3310},
        {3379,2597,2613},{3401,2219,3310}};
    int id=page.messageId;
    require((id>=1217 && id<=1257) || (id>=1267 && id<=1292));
    bool direct=id==1239 || (id>=1255 && id<=1257);
    auto code=section(script,direct?2:1);
    auto [p,c,k]=cues[id-1217-(id>=1267?9:0)];
    require(u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020);
    if(direct) { // 0x13(message,actor) at the core and exit.
        require(u32(code,p)==0xc413c020 && code[p+4]==id-1024 && code[p+5]==0xc0);
        page.actor=code[p+6];
    } else {
        require(u32(code,p)==0xc065c020 && code[p+5]==0xc0+id/256 && code[p+6]==id%256);
        page.actor=code[p+4];
    }
    require(page.actor==code[k+4]);
    page.camera.angle=code[c+6];
    page.stage.motion=(code[k+5]&31)*256+code[k+6];
}

void DungeonEvents::dn24Cutaway(const Bytes& script,const Bytes& scene) {
    auto before=section(script,1),after=section(scene,1);
    require(story.stage==109 && u32(before,877)==0x00c06629 && u16(before,881)==0x01c0 &&
            u32(before,883)==0xc22ec021 && before[887]==0xee &&
            u32(after,24)==0xc026c01f && after[28]==31 &&
            u32(after,641)==0x6ec00629 && u32(after,645)==0x00c01629 &&
            u32(after,649)==0x00c06629 && u16(after,653)==0x00c0 &&
            u32(after,655)==0xc22ec021 && after[659]==0x46);
    setStage(110);
    vars[22]=0;
}

void DungeonEvents::dn24Exit(const Bytes& script,const Bytes& a,const Bytes& b,const Bytes& c) {
    auto door=section(script,2),arrival=section(script,1);
    auto first=section(a,1),second=section(b,1),last=section(c,1);
    require(story.stage==112 && u32(door,667)==0xc22ec021 && door[671]==0xf1 &&
            u32(first,5)==0xc026c01f && first[9]==34 && u32(first,76)==0xc22ec021 && first[80]==0xf2 &&
            u32(second,5)==0xc026c01f && second[9]==35 && u32(second,69)==0xc22ec021 && second[73]==0xf3 &&
            u32(last,5)==0xc026c01f && last[9]==36 && u32(last,43)==0x01c01629 &&
            u32(last,47)==0xc22ec021 && u32(last,51)==0xc0c8cc46 && last[55]==1 &&
            u32(arrival,3544)==0x00c04d29 && u32(arrival,3548)==0x71c00629 && u32(arrival,3552)==0x00c01629);
    vars[77]=vars[22]=0;
    setStage(113);
}

void DungeonEvents::dn24Target(const Bytes& script,const Bytes& scene,unsigned target) {
    auto contact=section(script,2),film=section(scene,1),arrival=section(script,1);
    if(target==1767) {
        require(story.stage==110 && u32(contact,138)==0xc22ec021 && contact[142]==0xef &&
                u32(film,29)==0xc026c01f && film[33]==32 && u32(film,399)==0x6fc00629 &&
                u32(film,407)==0xc22ec021 && u32(film,411)==0xc0e7c646 && film[415]==1);
        setStage(111);
    } else {
        require(target==1769 && story.stage==111 && u32(contact,319)==0xc22ec021 && contact[323]==0xf0 &&
                u32(film,24)==0xc026c01f && film[28]==33 && u32(film,59)==0x01c01629 &&
                u32(film,63)==0xc22ec021 && u32(film,67)==0xc091d246 && film[71]==1 &&
                u32(arrival,2046)==0x70c00629 && u32(arrival,2050)==0x00c01629);
        setStage(112);
    }
    vars[22]=0;
}

void DungeonEvents::dn24Arrival(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==108 && u32(code,60)==0x45c2130b &&
            u32(code,668)==0x6dc00629 && u32(code,672)==0x00c01629);
    vars[22]=0;
    setStage(109);
}

std::pair<int,int> DungeonEvents::flyToTohai(const Bytes& town,const Bytes& film,const Bytes& world) {
    auto tf=section(town,2), scene=section(film,1), wa=section(world,1);
    require(story.stage==118 && u32(tf,1828)==0x01c05829 && u32(tf,1832)==0x01c04e29 &&
            u32(tf,1836)==0xc22ec021 && tf[1840]==244 && u32(tf,1841)==0xfeffffff &&
            u32(scene,330)==0xc026c01f && scene[334]==37 && u32(scene,440)==0xc02ec021 &&
            u32(scene,444)==0xc0d3cd00 && scene[448]==1 &&
            u32(wa,5122)==0x00c05829 && u32(wa,5855)==0xff5bc021 && u32(wa,5858)==0xffffffff &&
            u32(wa,5862)==0x86c58bc8 && u32(wa,5964)==0x77c00629 && u32(wa,5968)==0x00c01629);
    vars[78]=1;
    vars[88]=0;
    vars[22]=0;
    setStage(119);
    return {((wa[5862]&31)<<8)+wa[5863],((wa[5864]&31)<<8)+wa[5865]};
}

void DungeonEvents::ravineVictory(const Bytes& script,unsigned id) {
    auto code=section(script,2);
    require(ravineFight(id) && u32(code,65)==0x0049c020 && u32(code,69)==0xffffffff &&
            u32(code,84)==0x0034c01f);
    if(id==1347) {
        require(story.stage==129 && u32(code,612)==0x0049c020 && u32(code,711)==0x82c00629 &&
                u32(code,715)==0x00c01629 && u32(code,719)==0x0034c01f);
        setStage(130);
        vars[22]=0;
    } else if(id==1341) {
        require(u32(code,724)==0x01c01629);
        vars[22]=1;
    }
}

std::array<uint16_t,5> DungeonEvents::kowloonTeam(const Bytes& dc,const Bytes& film,const Bytes& pack) {
    auto approach=section(dc,2),code=section(film,1);
    // Scriptdc transfers to map 758. E1330201 command 2f selects team and terrain directly.
    require(story.stage==133 && u32(approach,1588)==0xc22ec021 && approach[1592]==246 &&
            u32(code,143)==0xc026c01f && code[147]==39 && u32(code,1054)==0xc32fc020 &&
            code[1058]==138 && code[1059]==192 && code[1060]==16 &&
            u32(code,1192)==0x86c00629 && u32(code,1196)==0x00c01629 &&
            u32(code,1200)==0xc534c01f && code[1204]==57);
    auto team=courtyardTeam(pack,906);
    require(std::count(team.begin(),team.end(),176)==1 && std::count(team.begin(),team.end(),65535)==4);
    return team;
}

void DungeonEvents::boardGaw(const Bytes& world) {
    auto code=section(world,1);
    require(story.stage==135 && u32(code,6785)==0xc613c020 && code[6789]==99 &&
            u32(code,6795)==0x88c00629 && u32(code,6799)==0x00c01629 &&
            u32(code,6808)==0xc02ec021 && code[6812]==156 && u32(code,6813)==0xfeffffff);
    setStage(136);
    vars[22]=0;
}

void DungeonEvents::gawFarewell(const Bytes& tf,int reply) {
    auto code=section(tf,1);
    require(story.stage==136 && (reply==0 || reply==1) &&
            u32(code,4509)==0xc005c020 && u32(code,4665)==0xc065c020 &&
            u32(code,4673)==0x01c0070b && u32(code,4713)==0x2249c001 &&
            u32(code,5244)==0xc03ac022 && code[5248]==10 && u32(code,5622)==0xc613c020 &&
            code[5626]==122 && u32(code,5981)==0x8ac00629 && u32(code,5985)==0x00c01629 &&
            u32(code,5989)==0xc059c020 && u16(code,5993)==0xc000 && code[5995]==0);
    vars[7]=reply;
    vars[22]=0;
    setStage(138);
}

void DungeonEvents::kowloonVictory(const Bytes& aftermath,const Bytes& dc) {
    auto bt=section(battleScript,0),b16=section(aftermath,1),code=section(dc,1);
    require(story.stage==134 && u32(bt,411)==0x87c00629 && u32(bt,415)==0x00c01629 &&
            u32(b16,1065)==0xc12ec021 && b16[1069]==14 && b16[1070]==197 && b16[1071]==57 &&
            u32(code,3190)==0xc03ac022 && code[3194]==6 && u32(code,3441)==0xc02ec021 &&
            u32(code,3445)==0xc0aecd00 && u32(code,3450)==0x00c04e29);
    if(story.thirdSlot==4) {
        story.thirdSlot=story.gavengerHp?2:story.tremmieHp?1:0;
        if(!story.thirdHp() && !story.hp) story.hp=1;
    }
    vars[78]=vars[22]=0;
    setStage(135);
}

void DungeonEvents::ravineDebrief(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==132 && vars[22]==1 && u32(code,1727)==0x01c0160b &&
            u32(code,2259)==0x85c00629 && u32(code,2263)==0x00c01629);
    setStage(133);
    vars[22]=0;
}

void DungeonEvents::recruitLiFang(const Bytes& script) {
    auto bt=section(battleScript,0), code=section(script,1);
    require(story.stage==130 && u32(bt,378)==0x83c00629 && u32(bt,382)==0x00c01629 &&
            u32(code,621)==0xc039c023 && u32(code,625)==0xc001c006 && u32(code,629)==0xc001c001 &&
            code[633]==1 && u32(code,639)==0xc613c020 && code[643]==8 &&
            u32(code,1718)==0x84c00629 && u32(code,1722)==0x00c01629);
    vars[22]=0;
    story.liFangHp=uint16_t(starter(gameData(),6).maxHp(0));
    setStage(132);
}

void DungeonEvents::ravineCue(const Bytes& script,Page& page) {
    auto code=section(script,2);
    struct Cue { unsigned line,camera,pose; };
    constexpr Cue cues[]={{407,211,393},{446,243,432},{525,484,511},{547,493,432},{569,484,555},{591,493,432}};
    int id=page.messageId;
    if(id>=1573 && id<=1634 && id!=1630 && (id<1599 || id>1602)) {
        constexpr Cue finale[]={
            {1058,862,878},{1090,894,910},{1119,862,878},{1151,926,1137},{1180,862,878},
            {1217,862,878},{1239,894,910},{1268,862,878},{1346,862,878},{1385,958,1371},
            {478,433,416},{526,496,512},{578,537,512},{600,546,416},{622,537,608},{661,546,645},
            {695,679,645},{719,679,703},{760,730,746},{787,679,778},{832,798,746},{856,807,840},
            {880,807,864},{943,898,929},{984,951,970},{1034,1002,1018},
            {219,49,193},{241,49,193},{293,252,33},{308,261,193},{316,261,193},{357,327,343},{417,368,408},{450,425,441},
            {2480,2326,2342},{2512,2358,2374},{2544,2390,2530},{2587,2422,2573},{2609,2390,2530},
            {2631,2422,2573},{2653,2326,2342},{2776,2729,2762},{2805,2326,2342},{2914,2874,2890},
            {2943,2326,2342},{2972,2874,2890},{2994,2422,2980},{3016,2326,2342},{3045,2422,3031},
            {3067,2874,2890},{3096,2422,3082},{3118,2874,2890},{3147,2326,2342},{3225,2422,3211},
            {3254,2422,3211},{3276,2326,2342},{3291,2422,3211}};
        if(id>=1583) code=section(script,1);
        auto [p,c,k]=finale[id-1573-4*(id>=1603)-(id>1630)];
        require(u32(code,p)==0xc065c020 && ((code[p+5]&31)*256+code[p+6])==id &&
                code[p+4]==code[k+4] && u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020);
        page.actor=code[p+4];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    if(id>=1533 && id<=1572 && id!=1544) {
        constexpr Cue party[]={{288,197,281},{327,229,313},{356,197,281},{422,381,408},{444,390,281},
            {466,381,452},{488,390,281},{510,381,496},{532,390,281},{554,381,540},{576,390,281},
            {1010,899,996},{1049,867,883},{1078,899,1064},{1117,931,1103},{1146,899,1064},
            {1175,867,1161},{1204,931,1190},{1233,899,1064},{1272,835,1258},{1294,931,1190},
            {1323,899,1309},{1370,963,979},{1399,835,1258},{1421,963,979},{1450,899,1436},
            {1479,963,979},{1508,867,1161},
            {1845,1755,1771},{1884,1787,1803},{1937,1755,1771},{1959,1787,1945},
            {1988,1755,1974},{2017,1787,1945},{2046,1755,2032},{2068,1787,1945},
            {2097,1755,2032},{2119,1787,1945},{2149,1755,2032}};
        auto [p,c,k]=party[id-1533-(id>1544)];
        code=section(script,1);
        require(u32(code,p)==0xc065c020 && ((code[p+5]&31)*256+code[p+6])==id &&
                code[p+4]==code[k+4] && u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020);
        page.actor=code[p+4];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    require(id>=1522 && id<=1527);
    auto [p,c,k]=cues[id-1522];
    require(u32(code,p)==0xc065c020 && code[p+6]==id-1280 && code[p+4]==code[k+4] &&
            u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020);
    page.actor=code[p+4];
    page.camera.angle=code[c+6];
    page.stage.motion=(code[k+5]&31)*256+code[k+6];
}

void DungeonEvents::ravineStage(const Bytes& world,unsigned next) {
    auto wa=section(world,next==128?1:2);
    if(next==128) require(story.stage==126 && u32(wa,6725)==0x80c00629);
    else require(next==129 && story.stage==128 && u32(wa,8516)==0x81c00629 && u32(wa,8520)==0x00c01629);
    vars[22]=0;
    setStage(next);
}

void DungeonEvents::tohaiManor(const Bytes& town) {
    auto te=section(town,1);
    require(story.stage==123 && u32(te,2699)==0xc513c020 && u16(te,2703)==0xc0b8 &&
            u32(te,2969)==0xc02ec021 && u32(te,2973)==0xc09cd28f && u32(te,2989)==0x01c01629 &&
            u32(te,3211)==0xc513c020 && u16(te,3215)==0xc0c1 &&
            u32(te,3678)==0x7cc00629 && u32(te,3682)==0x01c00c29);
    vars[22]=1;
    vars[12]=1;
    setStage(124);
}

void DungeonEvents::tohaiCourtyard(const Bytes& town) {
    auto te=section(town,1);
    require(story.stage==124 && u32(te,2031)==0xc513c020 && te[2035]==204 &&
            u32(te,2268)==0x7dc00629 && u32(te,2272)==0x00c01629);
    vars[22]=0;
    setStage(125);
}

void DungeonEvents::tohaiClue(const Bytes& town,bool exit) {
    auto te=section(town,2);
    require(story.stage==125 && u32(te,1950)==0xc513c020 && u16(te,1954)==0xc0d6 &&
            u32(te,2111)==0xc513c020 && te[2115]==223 && u32(te,2179)==0x01c01629 &&
            u32(te,1796)==0x7ec00629 && u32(te,1800)==0x00c01629);
    if(!exit) vars[22]=1;
    else if(foundRavine()) {
        vars[22]=0;
        setStage(126);
    }
}

void DungeonEvents::tohaiMeeting(const Bytes& town,const Bytes& film) {
    auto te=section(town,1), movie=section(film,1);
    require(story.stage==122 && u32(te,987)==0xc22ec021 && te[991]==245 && u32(te,998)==0x01c01629 &&
            u32(movie,5)==0xc026c01f && movie[9]==38 && u32(movie,94)==0xc02ec021 && movie[98]==126 &&
            u32(te,1915)==0xc02ec021 && u32(te,1919)==0xc094d28e && u32(te,1932)==0x7bc00629 &&
            u32(te,1936)==0x00c01629);
    vars[22]=0;
    setStage(123);
}

void DungeonEvents::enterTohai(const Bytes& world) {
    auto code=section(world,2);
    require(story.stage==119 && u32(code,8109)==0x7ac00629 && u32(code,8121)==0x7f2dc01e);
    setStage(122);
}

void DungeonEvents::gawReturn(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==105 && u32(code,4499)==0x01c05b29 &&
            u32(code,4506)==0x6cc00629 && u32(code,4510)==0x00c01629);
    vars[91]=1;
    vars[22]=0;
    setStage(108);
}

void DungeonEvents::controlRoomStage(const Bytes& script) {
    auto code=section(script,1);
    require(story.stage==104 && u32(code,2740)==0x69c00629 && u32(code,2744)==0x00c01629 &&
            u32(code,2774)==0xc02ec021 && u32(code,2778)==0xc096d29c);
    setStage(105);
    vars[22]=0;
}

void DungeonEvents::prisonStage(const Bytes& script) {
    unsigned stage=story.stage;
    require(stage>=100 && stage<=102);
    auto code=section(script,stage==100?1:2);
    unsigned p=stage==100?1125:stage==101?612:3526;
    unsigned next=stage==102?104:stage+1;
    require(u32(code,p)==(0xc00629u | next<<24) && u32(code,p+4)==0x00c01629);
    if(stage==100) require(u32(code,827)==0xc02ec021 && u32(code,831)==0xffffff99 &&
                           u16(code,835)==0xc0fe && code[837]==0);
    if(stage==101) {
        require(u32(code,620)==0x00c02229);
        vars[34]=0;
    }
    if(stage==102) require(u32(code,3539)==0x215fc01e && u32(code,3546)==0xc097d299);
    setStage(uint16_t(next));
    vars[22]=0;
}

void DungeonEvents::fritzLetter(const Bytes& script,FieldInventory& inventory) {
    auto code=section(script,1);
    require(story.stage==117 && vars[32]==2 && u32(code,3979)==0xc03bc021 &&
            u32(code,3983)==0xc0a5c300 && code[3987]==1 &&
            u32(code,4450)==0xc03ac022 && u32(code,4454)==0xc000c002 &&
            u16(code,4458)==0xc001 && code[4460]==1 &&
            u32(code,4461)==0x76c00629 && u32(code,4465)==0x00c01629 && u32(code,4469)==0x01c04229 &&
            u32(code,4499)==0xc02ec021 && u32(code,4503)==0xc04bcb93 && code[4507]==0);
    inventory.items[933]=1;
    story.reserve=1;
    vars[66]=1;
    vars[22]=0;
    setStage(118);
}

void DungeonEvents::marketReturn(const Bytes& script,unsigned stage) {
    auto code=section(script,1);
    if(stage==114) {
        require(story.stage==113 && u32(code,5070)==0x72c00629 && u32(code,5074)==0x01c01629 &&
                u32(code,5078)==0x00c05629 && u32(code,5082)==0x00c05b29 &&
                u32(code,5086)==0xc059c020 && u32(code,5101)==0xc02ec021 &&
                code[5105]==156 && u32(code,5106)==0xfeffffff && u16(code,5110)==0x01c0);
        vars[22]=1;
        vars[86]=vars[91]=0;
    } else if(stage==115) {
        require(story.stage==114 && vars[22]==1 && u32(code,2917)==0xd211c022 && code[2921]==155 &&
                u32(code,3217)==0x73c00629 && u32(code,3221)==0x00c01629 && u32(code,3225)==0x01c02029);
        vars[22]=0;
        vars[32]=1;
    } else {
        require(stage==117 && story.stage==115 && vars[32]==1 && u32(code,3296)==0xd211c022 &&
                code[3300]==149 && u32(code,3522)==0x75c00629 && u32(code,3526)==0x00c01629);
        vars[22]=0;
    }
    setStage(stage);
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
    if(id>=1506 && id<=1519) {
        constexpr Cue path[]={{6169,6046,6162},{6201,6110,6194},{6223,6046,6162},{6255,6078,6248},
            {6277,6046,6270},{6404,6356,6397},{6426,6110,6419},{6486,6356,6479},{6575,6527,6568},
            {6659,6046,6270},{8205,8158,8191},{8381,8302,8318},{8413,8334,8399},{8435,8302,8318}};
        if(id>=1516) code=section(script,2);
        auto [p,c,k]=path[id-1506];
        require(u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020);
        if(id<1517) require(u32(code,p)==0xc513c020 && code[p+4]==id-1280 && code[p+6]==code[k+4]);
        else require(u32(code,p)==0xc065c020 && code[p+6]==id-1280 && code[p+4]==code[k+4]);
        page.actor=code[k+4];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    if(id>=1363 && id<=1371) {
        code=section(script,2);
        constexpr Cue gate[]={{7659,7618,7634},{7674,7618,7667},{7896,7783,7889},{7911,7822,7838},
            {7933,7822,7926},{7955,7783,7948},{7977,7783,7948},{7999,7822,7926},{8021,7783,8014}};
        auto [p,c,k]=gate[id-1363];
        require(u32(code,p)==0xc513c020 && code[p+4]==id-1280 &&
                u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[p+6]==code[k+4]);
        page.actor=code[p+6];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    if(id>=1349 && id<=1362) {
        constexpr Cue arrival[]={{5496,5456,5472},{5527,5417,5433},{5542,5456,5472},{5564,5417,5433},
            {5593,5456,5586},{5623,5417,5616},{5638,5456,5586},{5669,5378,5394},{5691,5456,5684},
            {5713,5378,5394},{5735,5456,5728},{5757,5378,5743},{5779,5456,5772},{5801,5378,5743}};
        auto [p,c,k]=arrival[id-1349];
        require(u32(code,p)==0xc513c020 && code[p+4]==id-1280 &&
                u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[p+6]==code[k+4]);
        page.actor=code[p+6];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    if(id>=1293 && id<=1306) {
        constexpr Cue calls[]={{4730,4679,4695},{4738,4679,4695},{4762,4601,4617},
            {4777,4679,4695},{4792,4601,4617},{4807,4679,4695},{4822,4601,4617},
            {4839,4640,4656},{4854,4601,4617},{4876,4679,4869},{4898,4601,4891},
            {4920,4679,4869},{4942,4601,4891},{4957,4679,4869}};
        auto [p,c,k]=calls[id-1293];
        require(u32(code,p)==0xc513c020 && code[p+4]==id-1280 &&
                u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[p+6]==code[k+4]);
        page.actor=code[p+6];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
    if(id>=1191 && id<=1209) {
        // Scriptwa 0x0d also selects expressions (48xx). Keep the last body clip.
        constexpr Cue gaw[]={{3938,3898,3914},{3962,3802,3818},{4000,3834,3993},
            {4022,3898,4008},{4060,3866,3882},{4082,3898,4068},{4112,3866,4098},
            {4134,3898,4068},{4156,3898,4142},{4178,3866,4098},{4193,3898,4142},
            {4222,3866,4201},{4244,3898,4230},{4267,3866,4201},{4289,3898,4275},
            {4304,3898,4275},{4335,3802,3818},{4350,3898,4275},{4365,3802,3818}};
        auto [p,c,k]=gaw[id-1191];
        require(u32(code,p)==0xc413c020 && code[p+4]==id-1024 &&
                u32(code,c)==0xc022c021 && u32(code,k)==0xc00dc020 && code[p+6]==code[k+4]);
        page.actor=code[p+6];
        page.camera.angle=code[c+6];
        page.stage.motion=(code[k+5]&31)*256+code[k+6];
        return;
    }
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
std::array<uint16_t,5> DungeonEvents::ravenTeam(const Bytes& scene,const Bytes& pack) {
    // e2290201scr START_BATTLE 909/20 and HIDE 1500 execute before Scriptbt.
    auto run=section(scene,1);
    require(fortsReady() && vars[10]==229 && run.size()>=750 &&
            u32(run,665)==0xc32fc020 && run[669]==141 && u16(run,670)==0x14c0 &&
            u32(run,741)==0xc534c01f && run[745]==220 && u32(run,746)==0xe6c00a29);
    auto team=courtyardTeam(pack,909);
    require(team==std::array<uint16_t,5>{65535,65535,182,65535,65535});
    auto bt=section(battleScript,0);
    require(u32(bt,140)==0xe6c00a0b && u32(bt,501)==0xe7c00a29);
    vars[10]=run[749];
    for(int j=0;j<8;++j) {
        size_t p=453+6*j;
        require(u32(bt,p)==0xca41c01f && bt[p+4]==169+j && !bt[p+5]);
    }
    return team;
}
void DungeonEvents::ravenCommands() {
    require(story.stage==247 && vars[10]==230);
    vars[10]=section(battleScript,0)[504];
}
void DungeonEvents::ravenVictory() {
    // Scriptbt member 1 requests map 683 (-2, 4), then writes variable 10.
    auto bt=section(battleScript,1);
    require(story.stage==247 && vars[10]==231 && u32(bt,175)==0xe7c00a0b &&
            u32(bt,312)==0xc242c021 && bt[316]==171 && u32(bt,317)==0xfeffffff &&
            u16(bt,321)==0x04c0 && u32(bt,323)==0xe9c00a29);
    vars[10]=bt[326];
    vars[19]=((bt[315]&31)<<8)|bt[316];
}
void DungeonEvents::ravenReturn(const Bytes& battleMap) {
    // Scriptb20 member 1, CHANGE_MAP 353/1498/0.
    auto b=section(battleMap,1);
    require(vars[19]==683 && vars[10]==233 && b.size()>=4577 &&
            u32(b,4568)==0xc12ec021 && b[4572]==97 && u32(b,4573)==0x00c0dac5);
    vars[19]=((b[4571]&31)<<8)|b[4572];
}
void DungeonEvents::ravenComplete(const Bytes& courtyard) {
    // Scriptdk member 1 releases the cockpit before committing fortress progress.
    auto d=section(courtyard,1);
    require(story.stage==247 && vars[19]==353 && vars[10]==233 && !vars[30] &&
            d.size()>=709 && u32(d,0)==0xe9c00a0b && u32(d,700)==0xffff0a29 &&
            u16(d,704)==0xffff && u16(d,706)==0x1e3c && d[708]==0x7f);
    vars[10]=-1;
    ++vars[30];
    story.dkProgress|=Story::RavenDefeated;
}

void DungeonEvents::soseiCue(const Bytes& script,Page& page) {
    // e2290201scr member 1. Read the retail commands at their PCs so a
    // camera or expression change carries through to the next speaker.
    auto code=section(script,1);
    auto arg=[&](size_t pc,int opcode,int index) {
        require(pc+5+2*index<=code.size() && code[pc+1]==0xc0 && code[pc+2]==opcode);
        auto p=pc+3+2*index;
        if(code[p]==0xe0) {
            require(p+4<=code.size() && !code[p+1]);
            return (code[p+2]<<8)|code[p+3];
        }
        require((code[p]&0xe0)==0xc0);
        return ((code[p]&31)<<8)|code[p+1];
    };
    static constexpr unsigned lines[]={382,397,456,479,494,523,552,567,627,657};
    int id=page.messageId;
    require(id>=2719 && id<=2728);
    auto pc=lines[id-2719];
    require(arg(pc,0x13,0)==id);
    page.actor=arg(pc,0x13,1);
    bool split=pc>=456 && pc<=567, transformed=pc>=627;
    int layout=split?433:transformed?606:334;
    require(arg(layout,0x1d,0)==int(split) && arg(layout,0x1d,1)==1 &&
            (!split || arg(layout,0x1d,2)==0));
    int camera=split?424:transformed?597:325;
    page.seats={arg(415,0x22,1),arg(camera,0x22,1)};
    page.stage.marker=arg(transformed?588:270,0x1c,1);
    page.camera.speed=arg(camera,0x22,2);
    page.stage.pilotMotion=arg(pc>=567?560:pc>=456?449:286,13,1);
    page.stage.motion=arg(transformed?316:pc>=552?545:300,13,1);
    for(unsigned offset:{341,442,472,509,538,613,635,650}) {
        if(offset>=pc) break;
        int actor=arg(offset,15,0);
        if(actor==1) page.stage.face[0]=arg(offset,15,1);
        if(actor==(transformed?56:25)) page.stage.face[1]=arg(offset,15,1);
    }
    require(page.actor==(transformed?56:pc==456 || pc==494 || pc==567?1:25));
}

void DungeonEvents::allianceCue(const Bytes& script,Page& page) {
    int id=page.messageId;
    auto code=section(script,(id==1966 || id==1967 || (id>=2001 && id<=2003) || id>=2013)?2:1);
    std::array<int,35> motion{};
    for(size_t i=0;i+7<=code.size();++i) {
        if(code[i]!=0x20 || code[i+1]!=0xc0) continue;
        int op=code[i+2];
        if(op!=13 && op!=14 && op!=19 && op!=101) continue;
        int a=((code[i+3]&31)<<8)|code[i+4];
        int b=((code[i+5]&31)<<8)|code[i+6];
        if(op==13 || op==14) {
            if(a<motion.size()) {
                if(code[i+5]==0xe0 && i+9<=code.size()) b=256*code[i+7]+code[i+8];
                motion[a]=b;
            }
            continue;
        }
        if(op==19) std::swap(a,b);
        if(b!=id) continue;
        require(a>0 && a<motion.size() && motion[a]>0);
        page.actor=a;
        page.stage.motion=motion[a];
        page.camera.angle=a==9?11:a==8?13:a==2?17:9;
        return;
    }
    require(false);
}
// Scriptb06 overwrites the absent pilot's unit before ADD_MEMBER(2).
void DungeonEvents::verifySortie(const Bytes& battleMap) {
    auto init=section(battleMap,0);
    require(u32(init,67)==0xc066c020 && u16(init,71)==0xc002 && init[73]==2);
    auto run=section(battleMap,1);
    require(story.stage==192 && story.companion==2 && story.reserve &&
            u32(run,1113)==0xc039c023 && u32(run,1117)==0xc000c002 &&
            u32(run,1121)==0xc000c000 && run[1125]==0);
}

void DungeonEvents::digginsGate(const Bytes& world,unsigned gate) {
    auto code=section(world,2);
    if(gate==3541) {
        require(story.stage>=198 && u32(code,11450)==0x00c02229 && u32(code,11454)==0x01c03829 &&
                u32(code,11467)==0xc7c00629 && u32(code,11485)==0x00c02229);
        vars[34]=0;
        if(vars[56]) return;
        vars[56]=1;
        story.worldVisits|=2;
        if(vars[44]) setStage(code[11470]);
    } else {
        require(gate==3542 && !vars[44] && u32(code,11976)==0x01c02c29 &&
                u32(code,11989)==0xc7c00629 && u32(code,11993)==0x00c01629);
        vars[44]=1;
        story.worldVisits|=1;
        if(vars[56]) setStage(code[11992]);
        vars[22]=0;
    }
}

void DungeonEvents::lostCityGate(const Bytes& world) {
    auto gate=section(world,2);
    require(story.stage==203 && u32(gate,12609)==0xccc00629);
    setStage(gate[12612]);
}

void DungeonEvents::lostCityData(const Bytes& script) {
    auto run=section(script,2);
    require(story.stage==205 && u32(run,1403)==0x0023c01f &&
            u32(run,1558)==0xc913c020 && run[1562]==0xb8 &&
            u32(run,1580)==0xc913c020 && run[1584]==0xb9 &&
            u32(run,1611)==0xc913c020 && run[1615]==0xba &&
            u32(run,1682)==0xcec00629);
    setStage(run[1685]);
}

void DungeonEvents::lostCityBridge(const Bytes& script) {
    auto arrival=section(script,1), run=section(script,2);
    require(story.stage==204 && u32(arrival,35)==0xc533c01f && arrival[39]==127 &&
            u32(run,1335)==0xc534c01f && run[1339]==127 && u32(run,1340)==0xcdc00629);
    setStage(run[1343]);
}

void DungeonEvents::hyakuAward(const Bytes& script,int slot) {
    auto run=section(script,2);
    require(story.stage==208 && slot>=0 && slot<45 && u32(run,820)==0xc07bc020 &&
            u16(run,824)==0xc00b && run[826]==12 && u32(run,827)==0xc04ec01f);
    vars[run[826]]=slot;
}
void DungeonEvents::hyakuEnd(const Bytes& script) {
    auto run=section(script,2);
    require(story.stage==208 && u32(run,1068)==0xd1c00629);
    setStage(run[1071]);
}

void DungeonEvents::digginsHandoff(const Bytes& script,FieldInventory& inventory) {
    auto run=section(script,1);
    // GET_ITEMNUM writes variable 1, then DEL_ITEM consumes that count.
    require(story.stage==206 && u32(run,792)==0xc362c020 && u16(run,796)==0xc08f &&
            run[798]==1 && u32(run,799)==0xc03cc021 && u32(run,803)==0x018fc300 &&
            u32(run,807)==0xcfc00629 && u32(run,811)==0xc02ec021 &&
            u32(run,815)==0xc096d2d0 && !run[819]);
    vars[1]=inventory.items.at(911);
    inventory.items.at(911)-=vars[1];
    setStage(run[810]);
}

int DungeonEvents::digginsFeed(const Bytes& script,const Bytes& feed) {
    auto run=section(script,1), show=section(feed,1);
    require(story.stage==207 && u32(run,1199)==0xc22ec021 && run[1203]==0xfd &&
            u32(show,5)==0xc026c01f && show[9]==46 &&
            u32(show,174)==0xc32ec021 && show[178]==0x10);
    return show[9];
}

int DungeonEvents::gawArrival(const Bytes& script,const Bytes& scene) {
    auto run=section(script,1), movie=section(scene,1);
    auto init=section(script,0);
    require(u32(init,1712)==0xd85cc020 && u32(init,1715)==0x2ac4b8d8);
    require(story.stage==209 && u32(run,12627)==0x01c01629 && u32(run,12639)==0xc22ec021 &&
            u32(movie,5)==0xc026c01f && movie[9]==47);
    vars[22]=run[12630];
    return movie[9];
}

void DungeonEvents::gawLanded(const Bytes& script) {
    auto run=section(script,1);
    require(story.stage==209 && vars[22]==1 && u32(run,12923)==0xd3c00629 &&
            u32(run,12927)==0x00c01629 && u32(run,12931)==0x00c05329 &&
            u32(run,12935)==0x01c05b29 && u32(run,12955)==0x01c05429);
    setStage(run[12926]);
    vars[22]=run[12930];
    vars[83]=run[12934];
    vars[91]=run[12938];
    vars[84]=run[12958];
}

void DungeonEvents::departDiggins(const Bytes& world) {
    auto wa=section(world,2);
    require(gawReady() && u32(wa,12618)==0xc018c020 && u32(wa,12639)==0xff54c01f &&
            u32(wa,12658)==0xff55c01f && u32(wa,12880)==0xc273c021 &&
            u32(wa,12884)==0xc470d7e5 && wa[12888]==42 &&
            u32(wa,12914)==0xc27ec022 && u32(wa,12918)==0xc06ac6e5 &&
            u32(wa,13131)==0xc25bc021 && u32(wa,13135)==0xc35bc5e5 && wa[13139]==190 &&
            u32(wa,14870)==0xc25bc021 && u32(wa,14874)==0xc422c1e5 && wa[14878]==48);
    vars[0]=741;
    vars[1]=0;
    vars[35]=1;
}

void DungeonEvents::returnToMarie(const Bytes& world) {
    auto wa=section(world,2);
    require(gawReady() && vars[0]==741 && u32(wa,14927)==0x00c05b29 &&
            u32(wa,14931)==0xc02ec021 && wa[14935]==227);
    vars[91]=wa[14930];
    vars[19]=wa[14935];
    vars[35]=0;
}

void DungeonEvents::verifyFreeFlight(const Bytes& world) const {
    auto wa=section(world,2);
    require(fortsReady() && u32(wa,360)==0xff59c020 && wa[368]==1 &&
            u32(wa,369)==0xff54c01f && u32(wa,377)==0xff55c01f &&
            u32(wa,386)==0xff56c01f && u32(wa,394)==0xff57c01f &&
            u32(wa,401)==0xff59c020 && wa[409]==0);
}

void DungeonEvents::astonaCallComplete(const Bytes& world) {
    auto wa=section(world,1);
    require(story.stage==247 && fortsReady() && vars[30]==1 && wa.size()>=14090 &&
            u32(wa,13432)==0x01c01e11 && u32(wa,13542)==0xcb13c020 && wa[13546]==55 &&
            u32(wa,13960)==0xcb13c020 && wa[13964]==72 &&
            u32(wa,14081)==0xf8c00629 && u32(wa,14085)==0x00c01629 && wa[14089]==0x7f);
    vars[19]=0;
    vars[22]=wa[14088];
    setStage(wa[14084]);
}

void DungeonEvents::shiningIntercept(const Bytes& world,const Bytes& bt,unsigned gate) {
    auto wa=section(world,2), init=section(bt,0), scene=section(bt,1);
    require(story.stage==248 && fortsReady() && gate>=3510 && gate<=3517 &&
            gate!=3514 && gate!=3515 && u32(wa,17072)==0xcb13c020 && wa[17076]==75 &&
            u32(wa,17170)==0x21000528 && u32(wa,17174)==0x99c22ec0 &&
            u32(init,13)==0xc066c020 && init[17]==6 && init[19]==4 &&
            u32(scene,296)==0xc039c023 && scene[300]==6 && scene[302]==1);
    vars[0]=vars[5]=int(gate);
    vars[19]=665;
}

void DungeonEvents::shiningReturn(const Bytes& bt) {
    auto scene=section(bt,1);
    require(story.stage==248 && vars[19]==665 && u32(scene,519)==0xf9c00629 &&
            u32(scene,523)==0xc02ec021 && scene[528]==5);
    if(story.thirdSlot==7) story.thirdSlot=4;
    vars[19]=0;
    setStage(scene[522]);
    restoreFortressPatrols();
}

void DungeonEvents::restoreFortressPatrols() {
    vars[25]=vars[20]=vars[23]=0;
    for(unsigned i=1454;i<=1458;++i) if(story.dkProgress&fortressBit(i)) ++vars[25];
    for(unsigned i=1468;i<=1473;++i) if(story.dkProgress&fortressBit(i)) ++vars[20];
    for(unsigned i=1503;i<=1508;++i) if(story.dkProgress&fortressBit(i)) ++vars[23];
    vars[77]=vars[23]==6 && story.dlVariable()==243;
}

void DungeonEvents::fortressContact(const Bytes& pack,unsigned id) {
    require(story.stage>=249 && (verdePatrol(id) || dn10Patrol(id) || taigaFight(id)) &&
            !(story.dkProgress&fortressBit(id)));
    auto code=section(pack,2);
    unsigned p=verdePatrol(id)?325:dn10Patrol(id)?73:114;
    unsigned battle=taigaFight(id)?127:p+2;
    require(code[p]==0x3c && code[p+1]==(verdePatrol(id)?25:dn10Patrol(id)?20:23) &&
            u32(code,battle)==0x0049c020 && u32(code,battle+4)==0xffffffff &&
            u32(code,battle+19)==0x0034c01f);
    // EvtMain executes INC before BMAP START_BATTLE2. Keep this live count
    // across command retries, but save a defeated contact only on victory.
    ++vars[code[p+1]];
    if(taigaFight(id) && vars[23]==6) {
        require(u32(code,123)==0x01c04d29);
        vars[77]=1;
    }
}

std::array<uint16_t,5> DungeonEvents::verdeReturnTeam(const Bytes& di,const Bytes& pack) {
    // Scriptdi queues START_BATTLE, hides 1459 and sets phase 226 before SENTO.
    auto run=section(di,1);
    require(verdeBossReady() && fortsReady() && run.size()>=4404 &&
            u32(run,3730)==0xc32fc020 && run[3734]==140 && u32(run,3735)==0xffffffff &&
            u32(run,3750)==0xc534c01f && run[3754]==179 &&
            u32(run,3823)==0xe2c00829 && u32(run,3827)==0x00c01629);
    auto team=courtyardTeam(pack,908);
    require(team==std::array<uint16_t,5>{65535,65535,179,65535,65535});
    vars[8]=run[3826];
    vars[22]=0;
    return team;
}
void DungeonEvents::finishVerdeReturn(const Bytes& di) {
    auto run=section(di,1);
    require(vars[8]==226 && vars[25]==5 && vars[30]==story.clearedForts() &&
            u32(run,4391)==0x08291e3c && u32(run,4395)==0xffffffff && u32(run,4399)==0x00c01629);
    ++vars[30];
    vars[8]=-1;
    vars[22]=0;
    story.dkProgress|=Story::VerdeDefeated;
    require(fortsReady());
}
std::array<uint16_t,5> DungeonEvents::fortressBoss(unsigned team,const Bytes& scene,const Bytes& pack) {
    bool dl=team==911;
    auto film=section(scene,1),bt=section(battleScript,0);
    int p=dl?700:541,phase=dl?11:9;
    require((dl || team==910) && fortsReady() && vars[phase]==(dl?243:236) &&
            vars[dl?23:20]==6 && u32(film,p)==0xc32fc020 && film[p+4]==team-768 &&
            u16(film,p+5)==(dl?0x16c0:0x15c0));
    auto roster=courtyardTeam(pack,team);
    require(roster==std::array<uint16_t,5>{65535,65535,uint16_t(dl?180:181),65535,65535});
    // The scene sets the entry phase. Scriptbt member 0 advances it after the opening lines.
    int entry=dl?832:626,opening=dl?565:536;
    require(film[entry]==0x29 && film[entry+1]==phase && film[entry+3]==(dl?244:237) &&
            bt[opening]==0x29 && bt[opening+1]==phase && bt[opening+3]==film[entry+3]+1);
    vars[phase]=bt[opening+3];
    if(dl) vars[77]=0;
    return roster;
}
std::array<uint16_t,5> DungeonEvents::devilTeam(const Bytes& scene,const Bytes& pack) {
    auto film=section(scene,1),bt=section(battleScript,0),turn=section(battleScript,6);
    require(story.stage==257 && fortsReady() && (story.dkProgress&Story::EisengradGuard) &&
            u32(film,372)==0xc32fc020 && film[376]==144 && u16(film,377)==0x17c0 &&
            u32(film,441)==0x02c10629 && u32(bt,588)==0x03c10629 &&
            u32(turn,255)==0xc06fc020 && turn[259]==183 && u32(turn,305)==0x04c10629);
    auto roster=courtyardTeam(pack,912);
    require(roster==std::array<uint16_t,5>{124,124,183,124,124});
    setStage(258);
    return roster;
}
// Scriptdm runs the tail of member 2 before SENTO takes over (fortend234).
// Keep the pending flag through retry. Only commit the contact to saves on victory.
void DungeonEvents::hangarTransfer(const Bytes& dungeon) {
    auto ev=section(dungeon,2);
    require(story.stage==266 && !vars[22] && !(story.hangarProgress&hangarBit(1554)) &&
            u32(ev,7635)==0xc649c020 && ev[7639]==0x12 && u32(ev,7739)==0x01c01629);
    vars[22]=1;
}
void DungeonEvents::hangarVictory(const Bytes& dungeon,unsigned id) {
    auto ev=section(dungeon,2);
    require((story.stage==266 || story.stage==269) && hangarPatrol(id) && !(story.hangarProgress&hangarBit(id)));
    unsigned clear=id==1546?7012:id==1549?7322:id==1554?7734:4291;
    if(clear==4291) require(u32(ev,clear)==0x0034c01f);
    else require(u32(ev,clear)==0xc634c01f && ev[clear+4]==(id&255));
    require(vars[22]==int(id==1554));
    story.hangarProgress|=hangarBit(id);
}
void DungeonEvents::hangarDebrief(const Bytes& dungeon) {
    auto dm=section(dungeon,1);
    require(story.stage==266 && vars[22]==1 && (story.hangarProgress&hangarBit(1554)) &&
            u32(dm,2653)==0x00c01629);
    vars[22]=0;
}
// Scriptdm dispatches 913 directly with 0x2f, bypassing the 0x49 lookup.
std::array<uint16_t,5> DungeonEvents::hangarBoss(const Bytes& dungeon,const Bytes& pack) {
    auto ev=section(dungeon,2);
    require(story.stage==266 && fortsReady() && u32(ev,8401)==0xc32fc020 &&
            ev[8405]==145 && u32(ev,8406)==0xffffffff && u32(ev,8530)==0xc634c01f &&
            ev[8534]==25 && u32(ev,8535)==0x0bc10629);
    auto roster=courtyardTeam(pack,913);
    require(roster==std::array<uint16_t,5>{65535,65535,184,65535,65535});
    setStage(267);
    return roster;
}
void DungeonEvents::hangarBattleStart() {
    auto bt=section(battleScript,0);
    require(story.stage==267 && u32(bt,593)==0xcc41c01f && bt[597]==56 &&
            u32(bt,599)==0x0cc10629);
    setStage(268);
}
void DungeonEvents::hangarBossReturn(const Bytes& dungeon) {
    auto dm=section(dungeon,1);
    require(story.stage==268 && u32(dm,2927)==0xc405c020 && dm[2931]==76 &&
            u32(dm,3276)==0x0dc10629 && u32(dm,3280)==0x00c01629);
    story.hangarProgress|=hangarBit(1561);
    vars[19]=370;
    vars[22]=0;
    setStage(269);
}
void DungeonEvents::hangarArrival(const Bytes& dungeon) {
    auto dm=section(dungeon,1);
    require(story.stage==261 && fortsReady() && (story.dkProgress&Story::EisengradGuard) &&
            u32(dm,1969)==0x6bc11311 && u32(dm,2145)==0xcc13c020 && dm[2149]==12 &&
            u32(dm,2322)==0x0ac10629 && u32(dm,2326)==0x00c01629);
    vars[19]=363;
    setStage(266);
}
void DungeonEvents::devilReturn(const Bytes& arena,const Bytes& dungeon) {
    auto win=section(battleScript,1),end=section(arena,1),dm=section(dungeon,1);
    require((story.stage==259 || story.stage==260) && u32(win,352)==0x04c10629 &&
            u32(win,356)==0xc242c021 && win[360]==174 && u32(end,2020)==0x01c01629 &&
            u32(end,2046)==0xc12ec021 && end[2050]==106 && u16(end,2051)==0x91d2 &&
            u32(dm,1960)==0x05c10629 && u32(dm,1964)==0x00c01629);
    setStage(261);
    vars[19]=362;
}
void DungeonEvents::reznerReunion(const Bytes& dm) {
    auto gates=section(dm,2);
    require(story.stage==256 && story.clearedForts()==4 && fortsReady() &&
            u32(gates,4296)==0xc066c020 && u16(gates,4300)==0xc007 && gates[4302]==6 &&
            u32(gates,5735)==0xc039c023 && gates[5739]==7 &&
            u32(gates,5748)==0x01c10629 && u32(gates,5752)==0x00c01629);
    setStage(257);
}
void DungeonEvents::reznerPhase(int phase) {
    if(phase==238) { require(vars[9]==238 || vars[9]==239); vars[9]=238; return; }
    auto commands=section(battleScript,phase==239?6:5);
    int pc=phase==239?250:119;
    require((phase==239 || phase==240) && vars[9]==phase-1 &&
            u32(commands,pc)==(0xc00929u | (unsigned(phase)<<24)));
    vars[9]=commands[pc+3];
}
void DungeonEvents::finishFortress(unsigned team,const Bytes& aftermath) {
    bool dl=team==911;
    auto end=section(aftermath,1),bt=section(battleScript,1);
    int p=dl?1133:7385,phase=dl?11:9;
    require((dl || team==910) && vars[phase]==(dl?245:240) && vars[30]==story.clearedForts() &&
            u32(bt,dl?340:328)==(dl?0xc242c021u:0xc042c021u) &&
            end[p]==0x29 && end[p+1]==phase && u32(end,p+2)==0xffffffff && u16(end,p+6)==0x1e3c);
    vars[phase]=-1;
    ++vars[30];
    story.dkProgress|=dl?Story::AkterDefeated:Story::ReznerDefeated;
    require(fortsReady());
}
void DungeonEvents::fortressStory(const Bytes& world,const Bytes& town,unsigned next) {
    auto gates=section(world,2),wa=section(world,1),tm=section(town,1);
    require(fortsReady());
    if(next==250) {
        require(story.stage==249 && vars[30]==2 && u32(gates,18384)==0x01c01629 &&
                u32(gates,18388)==0xc02ec021 && u32(wa,14315)==0xc02ec021 && wa[14319]==227 &&
                u32(tm,9031)==0xfac00629 && u32(tm,9039)==0xc076c01f && tm[9043]==10);
        vars[19]=227;
        story.gawBerth={211.f,0.f,1070.f};
        setStage(tm[9034]);
    } else if(next==253) {
        require(story.stage==250 && u32(tm,9428)==0xfdc00629 && u32(tm,9432)==0x00c01629);
        vars[19]=228;
        setStage(tm[9431]);
    } else if(next==256) {
        require(story.stage==255 && vars[30]==4 && u32(gates,18786)==0xc734c01f &&
                gates[18790]==101 && u32(gates,19965)==0x00c10629 && u32(gates,19969)==0x00c01629);
        setStage(256);
    } else {
        require(next==255 && story.stage==253 && vars[30]==4 && u32(wa,14327)==0x04c01e11 &&
                u32(wa,14625)==0x00c05429 && u32(wa,14629)==0xffc00629);
        vars[19]=vars[84]=0;
        setStage(wa[14632]);
    }
}
void DungeonEvents::fortressVictory(unsigned id) {
    require(story.stage>=249 && (verdePatrol(id) || dn10Patrol(id) || taigaFight(id)) &&
            !(story.dkProgress&fortressBit(id)));
    int live=fortressCount(id);
    story.dkProgress|=fortressBit(id);
    restoreFortressPatrols();
    require(live==fortressCount(id));
}

void DungeonEvents::fortressDeparture(const Bytes& world) {
    auto init=section(world,0), wa=section(world,1);
    require(story.stage==214 && u32(init,1808)==0xc15cc020 && u32(init,1812)==0x7f30c422 &&
            u32(wa,13075)==0xca13c020 && wa[13079]==48 && u32(wa,13309)==0x01c0070b &&
            u32(wa,13403)==0xf7c00629 && u32(wa,13407)==0xdec00829 &&
            u32(wa,13411)==0xeac00929 && u32(wa,13415)==0xe3c00a29 &&
            u32(wa,13419)==0xf1c00b29 && u32(wa,13423)==0x00c01e29 && u32(wa,13427)==0x00c01629);
    setStage(wa[13406]);
    for(int p=13407;p<=13427;p+=4) vars[wa[p+1]]=wa[p+3];
    vars[19]=0;
    vars[7]=0;
}

void DungeonEvents::marieBriefing(const Bytes& town) {
    auto tm=section(town,2);
    require(story.stage==213 && u32(tm,1294)==0x00c02329 && u32(tm,1648)==0xd211c022 &&
            u32(tm,1685)==0xca13c020 && tm[1689]==26 && u32(tm,2166)==0xca13c020 &&
            tm[2170]==47 && u32(tm,2333)==0xd6c00629 && u32(tm,2337)==0x00c01629);
    vars[35]=tm[1297];
    setStage(tm[2336]);
    vars[22]=tm[2340];
}

void DungeonEvents::marieYard(const Bytes& town) {
    auto tm=section(town,1);
    require(story.stage==211 && vars[19]==227 && !vars[91] &&
            u32(tm,5019)==0xca13c020 && tm[5023]==16 && u32(tm,5263)==0xca13c020 &&
            tm[5267]==24 && u32(tm,5337)==0xd5c00629 && u32(tm,5341)==0x00c01629);
    setStage(tm[5340]);
    vars[22]=tm[5344];
}

void DungeonEvents::digginsReturn(const Bytes& script,const Bytes& group) {
    auto run=section(script,1), cast=section(group,1);
    require(story.stage==207 && u32(cast,1065)==0x01c01629 &&
            u32(cast,1074)==0xc02ec021 && u32(cast,1078)==0xc09bd2d0 && cast[1082]==1 &&
            u32(run,1242)==0xd0c00629 && u32(run,1246)==0x00c01629);
    vars[22]=cast[1068];
    setStage(run[1245]);
    vars[22]=run[1249];
}

void DungeonEvents::digginsArrival(const Bytes& script) {
    auto run=section(script,1);
    require(story.stage==199 && story.worldVisits==3 && u32(run,418)==0xc9c00629);
    setStage(run[421]);
}

bool DungeonEvents::lyraDoor(const Bytes& script,int choice) {
    auto code=section(script,2);
    require(story.stage<=201 && u32(code,339)==0x00c02329 && u32(code,443)==0x00c02329);
    vars[35]=0;
    if(story.stage<201) return false;
    require(choice==0 || choice==1);
    vars[7]=choice;
    if(choice) {
        require(u32(code,649)==0xc005c020 && u32(code,656)==0xc005c020);
        return false;
    }
    require(u32(code,610)==0xcac00629 && u32(code,622)==0xc734c01f && code[626]==161 &&
            u32(code,627)==0xc02ec021 && code[631]==212 && u32(code,632)==0xfeffffff);
    setStage(code[613]);
    return true;
}

void DungeonEvents::astonaKey(const Bytes& script,FieldInventory& inventory) {
    auto run=section(script,1);
    require(story.stage==202 && u32(run,1802)==0xc03bc021 && u32(run,1806)==0xc0aac300 &&
            run[1810]==1);
    inventory.items.at(938)=run[1810];
}

void DungeonEvents::astonaEnd(const Bytes& script) {
    auto run=section(script,1);
    require(story.stage==202 && u32(run,2408)==0xcbc00629 && u32(run,2412)==0x00c01629);
    setStage(run[2411]);
    vars[22]=0;
}

void DungeonEvents::gawReunion(const Bytes& script) {
    auto init=section(script,0), run=section(script,1);
    require(story.stage==195 && u32(init,96)==0xc066c020 && u16(init,100)==0xc00a && init[102]==3);
    require(u32(run,1236)==0xc914c01f && run[1240]==87 &&
            u32(run,1577)==0xc039c023 && u32(run,1581)==0xc001c00a &&
            u32(run,1585)==0xc000c000 && !run[1589] &&
            u32(run,1724)==0xc6c00629 && u32(run,1728)==0x00c01629 &&
            u32(run,1747)==0xc02ec021 && u32(run,1751)==0xc091d2e7 && !run[1755]);
    setStage(run[1727]);
    vars[22]=0;
}

void DungeonEvents::akterPhase(const Bytes& world,unsigned next) {
    require(story.stage+1==next && next>=193 && next<=195);
    auto run=section(world,next==195?2:1);
    if(next==193) {
        for(unsigned pc:{10963u,11138u})
            require(u32(run,pc)==0xc22ec021 && u32(run,pc+4)==0xffffff9d &&
                    u16(run,pc+8)==0xc0fe && run[pc+10]==1);
        require(u32(run,11329)==0xc749c020 && u16(run,11333)==0xc05d && run[11335]==6 &&
                u32(run,11408)==0xc1c00629);
    } else if(next==194) {
        require(u32(run,12423)==0x00c04d29 && u32(run,12427)==0x01c05329 &&
                u32(run,12434)==0xc733c01f && run[12438]==99 && u32(run,12465)==0xc2c00629);
        vars[77]=0;
        vars[83]=1;
    } else {
        require(u32(run,11218)==0xc734c01f && run[11222]==99 && u32(run,11223)==0xc3c00629);
    }
    setStage(next);
    vars[22]=0;
}

// Scriptdy uses member 2 for contact 1778 and member 1 for the other advances.
void DungeonEvents::system04Phase(const Bytes& script,unsigned next) {
    constexpr unsigned pcs[]{259,598,1181,866,1361};
    require(next>=188 && next<=192 && story.stage+1==next);
    auto run=section(script,next==190?2:1);
    require(u32(run,pcs[next-188])==(0xc00629u|(next<<24)));
    if(next==190) require(u32(run,1176)==0xc634c01f && run[1180]==0xf2);
    if(next==191) { require(u32(run,862)==0x00c01829); vars[24]=0; }
    if(next==192) require((story.system04Wins&0x780u)==0x780u);
    if(next==189) {
        require(story.system04Switch && u32(run,589)==0xc633c01f && run[593]==0xf2 &&
                u32(run,594)==0x01c04d29);
        vars[77]=1;
    }
    setStage(next);
    vars[22]=0;
}

void DungeonEvents::system04Victory(const Bytes& script,unsigned id) {
    auto code=section(script,2);
    require(dn25Fight(id) && story.stage>=(id<1783?190:191) && !(story.system04Wins&dn25Bit(id)));
    require(u32(code,93)==0xc020183c && code[97]==0x49 && u32(code,114)==0x0034c01f);
    story.system04Wins|=dn25Bit(id);
    // Only the four surface contacts increment variable 24 in Scriptdy.
    if(id>=1786) {
        vars[24]=0;
        for(unsigned i=1786;i<=1789;++i) if(story.system04Wins&dn25Bit(i)) ++vars[24];
    }
}

void DungeonEvents::unicornPhase(const Bytes& script,unsigned next) {
    auto run=section(script,next==184?2:1);
    require((next==184 && story.stage==183) || (next==185 && story.stage==184) ||
            (next==187 && story.stage==185));
    require(u32(run,next==184?10664:next==185?1412:2523)==(0xc00629u|(next<<24)));
    if(next==185) require(u32(run,1420)==0xc02ec021 && run[1424]==200);
    if(next==187) {
        require(u32(run,2288)==0xc03bc021 && u32(run,2292)==0xc08ec300 && run[2296]==50);
        require(u32(run,2297)==0xc03bc021 && u32(run,2301)==0xc07cc300 && run[2305]==1);
    }
    setStage(next);
    vars[22]=0;
}

void DungeonEvents::tunnelPhase(const Bytes& script,unsigned next) {
    auto run=section(script,1);
    if(next==183) {
        require(story.stage==181 && u32(run,9749)==0xb7c00629u);
        setStage(next);
        vars[22]=0;
        return;
    }
    require((next==180 || next==181) && story.stage+1==next);
    require(u32(run,next==180?283:1125)==(0xc00629u|(next<<24)));
    if(next==181) require(u32(run,940)==0xc039c023 && run[944]==9);
    setStage(next);
    vars[22]=0;
}

void DungeonEvents::villagePhase(const Bytes& script,unsigned next) {
    struct Phase { unsigned from,to,pc; };
    constexpr Phase phases[]={{170,171,10329},{171,172,486},{172,174,2242},
                              {174,176,2586},{176,178,2867},{178,179,9295}};
    for(auto step:phases) if(step.to==next) {
        auto run=section(script,next==171?2:1);
        require(story.stage==step.from && u32(run,step.pc)==(0xc00629u|(next<<24)));
        if(next==176) {
            require(u32(run,2495)==0xc03ac022 && run[2499]==3);
            if(story.thirdSlot==1) story.thirdSlot=story.halHp?5:0;
        }
        if(next==178) require(u32(run,2787)==0xc03bc021 && u32(run,2791)==0xc0a9c300 && run[2795]==1);
        if(next==179) require(u32(run,9217)==0xc039c023 && run[9221]==3);
        setStage(next);
        vars[22]=0;
        return;
    }
    require(false);
}
void DungeonEvents::allianceSignal(const Bytes& world) {
    auto code=section(world,2);
    require(story.stage==153 && code.size()>=9375 && u32(code,9260)==0xc713c020 &&
            code[9264]==0x37 && code[9286]==0x38 && u32(code,9361)==0xc734c01f &&
            code[9365]==0x5b && u32(code,9371)==0x9ac00629);
    setStage(154);
}
void DungeonEvents::allianceLanding(const Bytes& world,const Bytes& scene) {
    auto gate=section(world,2),code=section(scene,1);
    require(story.stage==154 && gate.size()>=9405 && u32(gate,9390)==0xc22ec021 &&
            gate[9394]==0xf7 && u32(gate,9401)==0x01c01629 && code.size()>=1040 &&
            u32(code,125)==0xc026c01f && code[129]==40 && u32(code,1023)==0x9bc00629 &&
            u32(code,1027)==0x00c01629 && u32(code,1031)==0xc12ec021 &&
            code[1035]==24 && u16(code,1036)==0xb2cd);
    setStage(155);
    vars[22]=0;
}
void DungeonEvents::allianceEntry(const Bytes& base) {
    auto code=section(base,1);
    require(story.stage==155 && code.size()>=474 && u32(code,462)==0x9cc00629 &&
            u32(code,466)==0x00c01629 && u32(code,470)==0x00c05529);
    setStage(156);
    vars[22]=vars[85]=0;
}
// Scriptdf dispatches by stage, event (0), map (19) and continuation (22).
// The world return and Big Zam victory have their own script members.
void DungeonEvents::alliancePhase(const Bytes& source,unsigned stage) {
    struct Phase { unsigned from,to,pc; };
    constexpr Phase phases[]={{156,157,1117},{157,160,1669},{161,162,444},
                              {162,163,3177},{163,165,3554},{165,168,5741},{168,169,8774},{169,170,9995}};
    for(auto phase:phases) if(phase.to==stage) {
        auto run=section(source,stage==162?0:stage==170?2:1);
        require(story.stage==phase.from && u32(run,phase.pc)==(0xc00629u|(stage<<24)) &&
                u32(run,phase.pc+4)==0x00c01629);
        if(stage==157) {
            auto event=section(source,2);
            require(u32(event,14)==0x59c5000b && u32(event,201)==0x01c01629);
        }
        if(stage==160) require(u32(run,1133)==0x22c1130b);
        if(stage==163) { require(u32(run,3173)==0x01c04d29); vars[77]=1; }
        if(stage==168) require(u32(run,5730)==0xc03ac022 && run[5734]==4);
        if(stage==170) require(u32(run,9990)==0xc734c01f && run[9994]==0x5c);
        if(stage==169) { require(u32(run,8762)==0x00c04d29); vars[77]=0; }
        setStage(stage);
        vars[22]=0;
        if((stage==163 && story.thirdSlot==3) || (stage==168 && story.thirdSlot==2)) {
            story.thirdSlot=story.halHp?5:story.tremmieHp?1:0;
            if(!story.hp && !story.thirdHp()) story.hp=1;
        }
        return;
    }
    require(false);
}
void DungeonEvents::allianceExit(bool leaving) { vars[85]=leaving; }
std::array<uint16_t,5> DungeonEvents::allianceTeam(const Bytes& film,const Bytes& pack) {
    auto run=section(film,1);
    require(story.stage==160 && u32(run,68)==0xc026c01f && run[72]==41 &&
            u32(run,498)==0xc32fc020 && run[502]==139 && u16(run,503)==0x12c0 &&
            u32(run,564)==0xa1c00629);
    auto team=courtyardTeam(pack,907);
    require(team==std::array<uint16_t,5>{65535,65535,177,65535,65535});
    setStage(161);
    return team;
}
void DungeonEvents::falldustDeparture(const Bytes& world) {
    auto code=section(world,1);
    require(story.stage==151 && code.size()>=8154 && u32(code,7937)==0xc714c01f &&
            code[7941]==0x32 && u32(code,7987)==0xc713c020 && code[7991]==0x33 &&
            u32(code,8049)==0xc713c020 && code[8053]==0x35 && u32(code,8150)==0x99c00629);
    setStage(153);
}
void DungeonEvents::falldustBriefing(const Bytes& script) {
    auto code=section(script,1);
    constexpr uint8_t add[]={0x23,0xc0,0x39,0xc0,7,0xc0,0,0xc0,1,0xc0,1,0xc0,1,0};
    require(story.stage==150 && code.size()>=1643+sizeof(add) &&
            u32(code,1100)==0x01c0070b && code[1104]==4 && u32(code,1105)==0xbbffffff &&
            u32(code,1607)==0x97c00629 && u32(code,1616)==0xc005c020 && code[1620]==1 && u16(code,1621)==0x9ad2 &&
            std::equal(std::begin(add),std::end(add),code.begin()+1643));
    // The siege departure kept Rezner's HP, EXP and upgrades in the save.
    setStage(151);
}
void DungeonEvents::falldustArrival(const Bytes& script,bool town) {
    auto code=section(script,town?1:2);
    if(town) {
        require(story.stage==149 && u32(code,538)==0x96c00629 &&
                u32(code,550)==0xc02ec021 && code[554]==161 && u16(code,555)==0x94d2);
        setStage(150);
    } else {
        require(story.stage==148 && u32(code,9056)==0x95c00629);
        setStage(149);
    }
}
void DungeonEvents::taigaEntry(const Bytes& world) {
    auto code=section(world,2);
    require(story.stage==147 && u32(code,8605)==0xc713c020 && code[8609]==16 &&
            u32(code,8648)==0x94c00629);
    setStage(148);
}
void DungeonEvents::unlockTaiga(const Bytes& script) {
    auto code=section(script,2);
    require(story.stage>=148 && u32(code,223)==0x08c06329 && u16(code,227)==0x01c0 &&
            u32(code,229)==0xd213c020 && code[233]==0x8e);
    story.taigaDoor=1;
}
void DungeonEvents::verdeReturn(const Bytes& pack,const Bytes& film) {
    auto code=section(pack,1), scene=section(film,1);
    require(story.stage>=249 && fortsReady() && vars[8]==224 &&
            u32(code,2653)==0xc22ec021 && code[2657]==255 &&
            u32(scene,5)==0xc026c01f && scene[9]==48 &&
            u32(scene,201)==0xc12ec021 && scene[205]==91 &&
            u32(code,3361)==0x00c01929 && u32(code,3365)==0xe1c00829);
    for(int i=0;i<5;++i) require(u32(code,2746+5*i)==0xc533c01f && code[2750+5*i]==174+i);
    story.dkProgress|=Story::VerdeScene;
    vars[8]=code[3368];
    vars[25]=vars[22]=0;
}

void DungeonEvents::dn10Ambush(const Bytes& pack) {
    auto code=section(pack,1);
    require(story.stage>=249 && fortsReady() && vars[9]==234 &&
            u32(code,1591)==0xca13c020 && code[1595]==202 &&
            u32(code,1813)==0xc06ec020 && code[1817]==6 && u32(code,2524)==0xecc00929);
    for(int i=0;i<7;++i) require(u32(code,1772+5*i)==0xc533c01f && code[1776+5*i]==188+i);
    story.dkProgress|=Story::Ambush;
    vars[9]=code[2527];
    vars[20]=vars[22]=0;
}

void DungeonEvents::lockedTaiga(const Bytes& pack) {
    auto code=section(pack,2);
    require(story.fortressCampaign() && story.taigaDoor && vars[11]!=-1 &&
            u32(code,680)==0xcb13c020 && code[684]==26 && u32(code,693)==0x00c02229);
    vars[34]=0;
}

void DungeonEvents::fortressWarning(const Bytes& pack,unsigned id) {
    auto code=section(pack,2);
    require(story.stage>=249 && fortsReady());
    if(id==1502) {
        require(vars[11]==241 && u32(code,419)==0xcb13c020 && code[423]==20 &&
                u32(code,623)==0xc534c01f && code[627]==222 &&
                u32(code,658)==0x00c01729 && u32(code,662)==0xf3c00b29);
        vars[23]=0;
        vars[11]=code[665];
        story.dkProgress|=Story::AkterWarning;
    } else {
        require(id==1453 && vars[8]==222 && u32(code,654)==0xca13c020 && code[658]==82 &&
                u32(code,878)==0xc534c01f && code[882]==173 && u32(code,909)==0xe0c00829);
        vars[8]=code[912];
        story.dkProgress|=Story::VerdeWarning;
    }
    vars[22]=0;
}

void DungeonEvents::roadWarning(const Bytes& pack) {
    auto d=section(pack,2);
    require(fortsReady() && !story.dkProgress && u32(d,446)==0xca13c020 && d[450]==144 &&
            u32(d,906)==0xc534c01f && d[910]==217 && u32(d,911)==0xc533c01f && d[915]==218 &&
            u32(d,916)==0xc533c01f && d[920]==219 && u32(d,921)==0xe5c00a29);
    vars[10]=d[924];
    story.dkProgress=1;
}
void DungeonEvents::taigaContact(const Bytes& script,unsigned id) {
    auto code=section(script,2);
    require(taigaFight(id) && u16(code,114)==0x173c && u32(code,123)==0x01c04d29 &&
            u32(code,127)==0x0049c020 && u32(code,146)==0x0034c01f);
    if(++vars[23]>=6) vars[77]=1;
}
void DungeonEvents::halReturn(const Bytes& world) {
    auto run=section(world,1);
    require(story.stage==146 && u32(run,7161)==0xc039c023 && run[7165]==8 &&
            u32(run,7166)==0x01c000c0 && u32(run,7170)==0x01c001c0 &&
            u32(run,7814)==0x93c00629);
    setStage(147);
}

void DungeonEvents::hangarGift(const Bytes& script) {
    auto load=section(script,0),run=section(script,1);
    require(story.stage==144 && u32(load,1015)==0x01c01629 && u32(run,9200)==0xc04ec01f &&
            run[9204]==0 && u32(run,9205)==0xc613c020 && run[9209]==0xfe &&
            u32(run,9266)==0x92c00629 && u32(run,9270)==0x00c01629);
    vars[22]=0;
    setStage(146);
}

void DungeonEvents::innScene(const Bytes& script,int phase,int reply) {
    auto load=section(script,0),run=section(script,1),talk=section(script,2);
    require(reply==0 || reply==1);
    if(phase==0) {
        require(story.stage==142 && vars[32]==1 && u32(talk,1815)==0xcf13c020 &&
                talk[1819]==112 && talk[1827]==113 && u32(talk,1838)==0x42c01229 &&
                u16(talk,1848)==0xc01e && talk[1850]==0x43);
        vars[7]=reply;
        if(!reply) { vars[18]=66; vars[0]=-1; }
        return;
    }
    require(stayedAtInn() && vars[18]==66);
    if(phase==1) {
        require(story.stage==142 && u32(load,735)==0x01c01629 && u32(run,6859)==0x8fc00629 &&
                u32(run,6863)==0x00c01629 && u32(run,6888)==0xc02ec021 && run[6892]==65);
        setStage(143);
        vars[22]=0;
    } else if(phase==2) {
        require(story.stage==143 && vars[22]==0 && u32(load,837)==0x01c01629 &&
                u32(run,7518)==0x02c01629 && u32(run,7527)==0xc02ec021 && run[7531]==64);
        vars[22]=2;
    } else {
        require(phase==3 && story.stage==143 && vars[22]==2 && u32(load,944)==0x03c01629 &&
                u32(run,7995)==0x01c0070b && u32(run,8633)==0x90c00629 && u32(run,8637)==0x00c01629);
        vars[7]=reply;
        vars[22]=0;
        setStage(144);
    }
}

void DungeonEvents::palaceStage(const Bytes& script,FieldInventory& inventory,int choice) {
    if(story.stage==138 || story.stage==139) {
        bool street=story.stage==138;
        auto load=section(script,0),run=section(script,1);
        size_t p=street?5803:6592;
        require(u32(load,street?641:703)==0x01c01629 &&
                u32(run,p)==(street?0x8bc00629:0x8ec00629) && u32(run,p+4)==0x00c01629);
        if(street) {
            require(u32(run,5842)==0xc02ec021 && u32(run,5846)==0xc099d22d);
        } else {
            require(u32(run,6600)==0x01c02029);
            vars[32]=1;
        }
        vars[22]=0;
        setStage(street?139:142);
        return;
    }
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
    require(source ? (id==123 || farewell || id==193 || id==358 || id==906 || id==926 || id==1842 || id==2068 || id==2108 || id==2391 || id==2916 || id==2823) : (id==22 || id==23));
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
            if(!out.lines.empty() && out.lines.back().start==out.hold) {
                text=out.lines.back().text+text;
                out.lines.pop_back();
            }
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
            if(trail==0x63) { line+="..."; colors.insert(colors.end(),3,yellow); continue; }
            if(trail==0x49 && id==1784) { line+='!'; colors.push_back(yellow); continue; }
            if(trail==0x45 && id==3953) { line+='-'; colors.push_back(yellow); continue; }
            if(trail==0x46) { line+=':'; colors.push_back(yellow); continue; }
            if(trail==0x9b && id==2620) { line+='O'; colors.push_back(yellow); continue; }
            if(trail==0x7e && (id==2556 || id==2618)) { line+='X'; colors.push_back(yellow); continue; }
            require(trail==0xa2);
            line+="Menu"; colors.insert(colors.end(),4,true); continue;
        }
        if (c == 0xfa && ((id>=6056 && id<=6058) || id==5981 || id==1327 || (id>=5743 && id<=5747) || (id>=4786 && id<=4790) || (id>=4937 && id<=4939) || (id>=5159 && id<=5177))) {
            require(u32(md,p)==0);
            p+=4;
            continue;
        }
        if(c==0xf4) {
            require((id==237 || id==268 || id==323 || id==406 || id==420 || id==630 || id==851 || id==852 || id==997 || id==1082 || id==1097 || id==1179 || id==1343 || id==1494 || id==1636 || id==3953 || id==1762 || id==1830 || id==2423 || id==2609 || id==2621 || id==4728) && line.empty() && next()==page.choices.size());
            page.choices.push_back(page.lines.size());
            continue;
        }
        if(c==0xf3) {
            require((id==237 || id==268 || id==323 || id==406 || id==420 || id==630 || id==851 || id==852 || id==997 || id==1082 || id==1097 || id==1179 || id==1343 || id==1494 || id==1636 || id==3953 || id==1762 || id==1830 || id==2423 || id==2609 || id==2621 || id==4728) && !page.choices.empty() && next()==(page.choices.size()==1?0:2));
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
            // The retail letter is one long document. Paginate it for the field dialogue box.
            if (c == 0xfe && ((id!=1327 && (id<5743 || id>5747)) || page.lines.size()<4)) continue;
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
std::deque<Page> DungeonEvents::itemPages(int id,const std::string& name,unsigned quantity) const {
    Page page;
    page.messageId=id;
    std::deque<Page> result;
    decodePages(section(common,0),page,result,{},name,quantity);
    require(!result.empty());
    return result;
}
Page DungeonEvents::itemMessage(int id,const std::string& name,unsigned quantity) const {
    auto result=itemPages(id,name,quantity);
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
