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
    story.credits+=menu.setup.credits;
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
    require(source ? (id==123 || farewell || id==193) : (id==22 || id==23));
    unsigned count=u16(md,4), index=0;
    while(index<count && u16(md,8+2*count+2*index)!=id) ++index;
    require(index+1<count);
    id=int(index);
    auto p=u16(md,8+2*id), end=u16(md,10+2*id);
    require(p<end && end<=md.size());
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
        if (c == 0xfa && id>=4786 && id<=4790) {
            require(u32(md,p)==0);
            p+=4;
            continue;
        }
        if(c==0xf4) {
            require(id==237 && line.empty() && next()==page.choices.size());
            page.choices.push_back(page.lines.size());
            continue;
        }
        if(c==0xf3) {
            require(id==237 && !page.choices.empty() && next()==(page.choices.size()==1?0:2));
            continue;
        }
        if (c == 0xf2) continue;
        if (c == 0xea && id==95) { require(next()==0); continue; }
        if (c == 0xf1) {
            page.speaker = line;
            colors.clear();
            line.clear();
        } else if (c == 0xf6) {
            auto token=next();
            require(next()==0);
            std::string value;
            if(token==0) value=pilot;
            else if(token>=12 && token<=15 && !item.empty()) value=item;
            else if((token==17 || token==18) && quantity) value=std::to_string(quantity);
            else require(false);
            line+=value;
            colors.insert(colors.end(),value.size(),yellow);
        } else if (c == 0xfb || c == 0xfc) {
            require(next() == '<');
            std::string tag;
            for (auto ch = next(); ch != '>'; ch = next()) tag += char(ch);
            yellow = tag == "CL=$FFFF00";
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

std::deque<Page> DungeonEvents::townMessage(const Bytes& data,int id,const std::string& pilot) {
    Page page;
    page.messageId=id;
    std::deque<Page> out;
    decodePages(section(data,0),page,out,pilot);
    return out;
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
