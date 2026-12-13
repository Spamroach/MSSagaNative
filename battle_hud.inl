    // SNTCMD, SNTEKIW and SEF. Offsets refer to the decoded US sento image.
    static constexpr size_t imageBase=0x516a80;
    static SDL_FRect screen(float x,float y,float w,float h) {
        return {inset+x*hudX,y*hudY,w*hudX,h*hudY};
    }
    std::string label(size_t va) const {
        std::string s;
        for(size_t p=va-imageBase;overlay.at(p) && s.size()<128;++p) s+=char(overlay.at(p));
        return s;
    }
    void shade(SDL_FRect d,SDL_Color tl,SDL_Color bl,SDL_Color tr,SDL_Color br) {
        SDL_Vertex v[4]{};
        int j=0;
        for(auto c:{tl,bl,tr,br}) {
            v[j].position={d.x+(j>=2?d.w:0),d.y+(j%2?d.h:0)};
            v[j++].color={c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
        }
        constexpr int idx[]{0,1,2,2,1,3};
        check(SDL_RenderGeometry(r,nullptr,v,4,idx,6));
    }
    void fill(SDL_FRect d,SDL_Color c) {
        check(SDL_SetRenderDrawColor(r,c.r,c.g,c.b,c.a));
        check(SDL_RenderFillRect(r,&d));
    }
    void icon(int slot,SDL_FRect src,float x,float y,Uint8 alpha=255,bool flip=false) {
        auto t=slots.at(slot);
        if(!t) throw std::runtime_error("Missing battle HUD texture");
        auto d=screen(x,y,src.w,src.h);
        check(SDL_SetTextureColorMod(t,255,255,255));
        check(SDL_SetTextureAlphaMod(t,alpha));
        check(SDL_RenderTextureRotated(r,t,&src,&d,0,nullptr,flip?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE));
        check(SDL_SetTextureAlphaMod(t,255));
    }
    SDL_FRect uv(size_t p) const {
        return {float(half(p+2)),float(half(p+4)),float(half(p+6)),float(half(p+8))};
    }
    // SNTZENEIW_ChangeHP and func_00589538. The PS2 distributes the
    // remainder over the counter's lifetime. Evaluate it at the current tick.
    static int displayedHp(int from,int to,float seconds) {
        if(seconds<=0 || from==to) return from;
        int dist=std::abs(to-from),frames=0;
        for(int n=dist;n>=10;n/=10) frames+=9;
        while(dist>=10) dist/=10;
        frames+=dist;
        return from+(to-from)*std::min(frames,int(seconds*60))/frames;
    }
    void rear() {
        SDL_Color top{13,31,70,190},bottom{0,0,0,225},fade{0,0,0,0},shadow{0,0,0,115};
        shade({0,319*hudY,fieldWidth,100*hudY},fade,shadow,fade,shadow);
        shade({0,419*hudY,fieldWidth,29*hudY},top,bottom,top,bottom);
        icon(78,{0,21,36,13},14,420);
    }
    void commands(SDL_Texture* font,const std::string& pilot,const BattleMenu& menu,const CameraPose& camera,Point gm,Point foe) {
        constexpr SDL_Color white{255,255,255,255},gold{255,235,124,255};
        auto text=[&](float x,float y,std::string_view s,SDL_Color c,float w=8,float h=16) {
            check(SDL_SetTextureColorMod(font,c.r,c.g,c.b));
            check(SDL_SetTextureAlphaMod(font,c.a));
            draw_font_g22(r,font,screen(x,y,w,h),s);
        };
        auto banner=[&](std::string s,bool center=true) {
            fill({0,11*hudY,fieldWidth,34*hudY},{0,0,0,154});
            for(int y:{13,42}) fill({0,y*hudY,fieldWidth,hudY},{106,142,165,108});
            if(auto tag=s.find("<CL=");tag!=std::string::npos) {
                auto pos=s.find('>',tag)+1;
                auto cost=s.substr(pos,s.find('<',pos)-pos);
                text(496-9.f*cost.size(),17,cost,gold,9,22);
                s.resize(tag);
            }
            text(center?256-4.5f*s.size():16,17,s,white,9,22);
        };
        auto projectHud=[&](Point unit,float elevation) {
            float dx=unit.x-camera.eye.x,dz=unit.z-camera.eye.z,y=unit.y+elevation-camera.eye.y;
            float f=dx*std::sin(camera.angle)-dz*std::cos(camera.angle);
            float z=std::max(camera.nearClip,y*std::sin(camera.pitch)+f*std::cos(camera.pitch));
            float x=dx*std::cos(camera.angle)+dz*std::sin(camera.angle);
            float up=y*std::cos(camera.pitch)-f*std::sin(camera.pitch);
            return SDL_FPoint{std::clamp(256+x*camera.focal/z,-40.f,552.f),
                              std::clamp(224-up*camera.focal/z*448/384,94.f,379.f)};
        };
        bool done=menu.step==BattleMenu::Pending;
        bool wild=menu.setup.terrain!=0;
        int index=menu.focus();
        auto& enemy=done?(wild?menu.turn.enemies[index]:menu.turn.enemy):menu.setup.opponents[index];
        auto& name=wild?menu.setup.units[index].name:menu.setup.enemyName;
        if(menu.won()) {
            banner("Victory!                               Confirm to exit",false);
            SDL_Color blue{13,32,68,236},ink{2,8,19,235};
            auto panel=[&](float x,float y,float w,float h){shade(screen(x,y,w,h),blue,blue,ink,ink);};
            panel(16,60,168,120); panel(189,60,307,120); panel(16,188,480,225);
            text(23,65,"Experience",gold); text(83,89,std::to_string(menu.setup.experience)+" EXP",white);
            text(23,118,"Credit",gold); text(83,143,std::to_string(menu.setup.credits)+" Ct",white);
            if(wild) text(196,65,"Enemies defeated",gold);
            if(wild) { int row=0; for(auto& e:menu.setup.units) if(e.maxHp) text(196,88+17.f*row++,e.name,white); }
            else { text(196,65,"Salvage",gold);
            for(int i=0;i<2;++i) text(196,90+23.f*i,menu.setup.gear[2+i].name,gold);
            }
            text(28,200,"Lv 1   "+pilot,white);
            text(285,200,"HP  "+std::to_string(menu.turn.player.hp),white);
            if(menu.setup.paired()) {
                text(28,227,"Fritz",white);
                text(285,227,"HP  "+std::to_string(menu.turn.partner.hp),white);
            }
            if(menu.setup.recruited()) {
                text(28,254,menu.setup.thirdName(),white);
                text(285,254,"HP  "+std::to_string(menu.turn.third.hp),white);
            }
            text(320,380,"Credit     "+std::to_string(std::min(Story::maxCredits,menu.setup.balance+menu.setup.credits))+" Ct",gold);
            check(SDL_SetTextureColorMod(font,255,255,255));
            return;
        }
        if(menu.setup.paired() || menu.setup.recruited()) {
            if(menu.step==BattleMenu::Commands || menu.step==BattleMenu::Attack || menu.step==BattleMenu::Target)
                text(14,58,menu.actor==2?menu.setup.thirdName():menu.actor?"Fritz":pilot,gold);
        }
        if(menu.step!=BattleMenu::Playback && enemy.hp>0) {
            constexpr SDL_Color colors[]={{50,50,50,140},{146,180,28,140},{192,163,2,140},
                                          {225,75,5,140},{191,7,2,140}};
            auto l=colors[std::min(4,(enemy.charge+2)/3)];
            SDL_Color dark{0,0,0,140};
            shade(screen(wild?264:321,57,wild?248:191,18),l,l,dark,dark);
            text(wild?267:324,58,name,white);
            auto intent=menu.setup.intents[index];
            if(!done && wild && intent>=0 && intent<=4) text(458,58,label(0x5c8cb0+4*intent),gold);
            else if(done || wild) text(wild?418:423,58,"HP "+std::to_string(enemy.hp),white);
            else text(458,58,label(0x5c8cb0+4*menu.setup.enemyIntent),gold);
            text(488,58,std::to_string(enemy.charge),gold);
        }
        if(menu.step==BattleMenu::Commands) {
            constexpr int labels[]{0x5ce068,0x5ce060,0x5ce050,0x5ce048,0x5ce040,0x5ce038,0x5ce030,0x5ce028};
            constexpr int help[]{0x5dd180,0x5dd168,0x5dd120,0x5dd0d8,0x5dd090,0x5dd048,0x5dd000,0x5dcfb8};
            banner(label(help[menu.wheel.unk4]),false);
            auto conditions=[&](const Combatant& unit,float x) {
                std::string info;
                auto add=[&](const char* label) {
                    if(!info.empty()) info+=" ";
                    info+=label;
                };
                if(unit.flags&1) add("Acid");
                if(unit.flags&4) add("Heat");
                if(unit.flags&16) add("Short");
                if(unit.status&1) add("Fear");
                if(unit.status&2) add("Daze");
                if(unit.status&4) add("Shock");
                if(unit.status&48) add("Weak");
                if(unit.flags&0x280) add("ATK+");
                if(unit.flags&0x500) add("ATK-");
                if(unit.flags&0x2800) add("DEF+");
                if(unit.flags&0x5000) add("DEF-");
                if(unit.flags&0x28000) add("SPD+");
                if(unit.flags&0x50000) add("SPD-");
                if(!info.empty()) {
                    float width=std::min(8.f,216.f/float(info.size()));
                    fill(screen(x,78,info.size()*width+8,20),{2,12,24,216});
                    text(x+4,80,info,gold,width,16);
                }
            };
            conditions(menu.setup.ally(menu.actor),10);
            conditions(enemy,264);
            auto side=[&](int n) {
                auto slot=menu.placement(n);
                float x=float(slot.x),y=float(slot.y);
                auto color=[&](size_t p) {
                    auto c=hud_value<SDL_Color>(overlay,p);
                    c.a=Uint8(c.a*slot.alpha/255);
                    return c;
                };
                auto box=[&](size_t p) { return screen(x+half(p),y+half(p+2),half(p+4),half(p+6)); };
                for(int i=0;i<5;++i) {
                    size_t p=0x5c81b0-imageBase+(n*5+i)*30;
                    shade(box(p+16),color(p),color(p+4),color(p+8),color(p+12));
                }
                for(int i=0;i<4;++i) {
                    size_t p=0x5c8108-imageBase+(n*4+i)*18;
                    fill(box(p+4),color(p));
                    int index=n*4+i;
                    if(index==menu.wheel.unk4) {
                        size_t sel=0x5c8108-imageBase+8*18;
                        auto d=box(sel+4);
                        d.y+=23*i*hudY;
                        fill(d,color(sel));
                    }
                    Uint8 v=menu.wheel.cmdOk[index]?112:255;
                    text(x+9,y+29+23*i,label(labels[index]),{v,v,v,Uint8(slot.alpha)});
                }
                for(int i=0;i<3;++i) {
                    size_t p=0x5c82e0-imageBase+(n*3+i)*16;
                    size_t q=0x5c80e0-imageBase+10*half(p+4);
                    bool flip=n && i==1;
                    icon(half(q),uv(q),x+(flip?8:half(p+6)),y+half(p+8),Uint8(slot.alpha),flip);
                }
            };
            int front=menu.placement(0).priority>menu.placement(1).priority?0:1;
            side(1-front); side(front);
        } else if(menu.step==BattleMenu::Boosts || menu.step==BattleMenu::BoostWeapon || menu.step==BattleMenu::BoostTarget) {
            auto& list=menu.setup.boosts.at(menu.actor);
            auto& move=list.at(menu.selected);
            banner(move.name+(move.id>=35?"":move.id>=28?"   Handheld":move.chooseGun()?
                (move.id<=22?"   Rng (EN 1-3)":move.id<=24?"   Rng (EN 1-4)":move.id==25?"   Rng (EN 1-5)":"   Rng"):
                move.id<7?"   Sword / Axe":move.id<14?"   Sword / Lance":move.id==15?"   Melee":"   Fist"),false);
            if(menu.step==BattleMenu::BoostWeapon) {
                int count=menu.setup.count[menu.actor];
                auto& f=menu.actor==2?menu.setup.thirdStats:menu.actor?menu.setup.partnerStats:menu.setup.stats[0];
                fill(screen(8,56,310,58+24*count),{2,12,24,232});
                fill(screen(14,62,298,22),{49,78,98,255});
                text(38,65,"Equip",white); text(205,65,"Attack   EN",white);
                for(int i=0;i<count;++i) {
                    auto& a=menu.setup.choice(menu.actor,i);
                    float y=95.f+i*24;
                    if(i==menu.boostWeapon) fill(screen(14,y,298,22),{21,53,137,207});
                    auto ink=move.accepts(a)?white:SDL_Color{142,142,142,255};
                    int power=a.power+(a.kind<5?f.melee+f.pilotMelee:f.ranged+f.pilotRanged);
                    text(25,y+2,a.name,ink);
                    text(226,y+2,std::to_string(power),ink);
                    text(285,y+2,std::to_string(a.cost),ink);
                }
            } else if(menu.step==BattleMenu::BoostTarget && move.friendly()) {
                fill(screen(8,56,266,55),{2,12,24,232});
                text(22,65,move.name,white);
                text(22,87,move.group()?"All active Mobile Suits":"Current Mobile Suit",gold);
            } else if(menu.step==BattleMenu::BoostTarget) {
                auto p=projectHud(foe,6);
                icon(54,{0,0,46,46},p.x-23,p.y-23);
                text(p.x-44,p.y+28,move.group()?"All enemies":name,gold);
            } else {
                int first=std::max(0,menu.selected-8);
                int lines=std::min(9,int(list.size()));
                fill(screen(8,56,266,58+24*lines),{2,12,24,232});
                shade(screen(14,62,255,22),{32,41,57,255},{32,41,57,255},{70,106,128,255},{70,106,128,255});
                text(38,65,"Boost Attack",white); text(230,65,"EN",white);
                for(int i=first;i<int(list.size()) && i<first+9;++i) {
                    float y=95.f+24*(i-first);
                    if(i==menu.selected) fill(screen(14,y,232,22),{21,53,137,207});
                    auto ink=menu.setup.canBoost(menu.actor,list[i])?white:SDL_Color{142,142,142,255};
                    text(30,y+2,list[i].name,ink);
                    auto cost=std::to_string(list[i].cost);
                    text(244-8*cost.size(),y+2,cost,ink);
                }
                if(list.size()>9) {
                    fill(screen(259,95,9,210),{18,24,37,255});
                    fill(screen(261,95+first*210.f/list.size(),5,1890.f/list.size()),{174,180,193,255});
                }
            }
        } else if(menu.step==BattleMenu::Techniques || menu.step==BattleMenu::TechTarget) {
            auto& list=menu.setup.techniques[menu.actor];
            auto& tech=list.at(menu.selected);
            bool pick=menu.step==BattleMenu::TechTarget;
            banner(tech.name+"   "+std::to_string(tech.tp)+" TP   1 EN",false);
            if(!pick) {
                int first=std::max(0,menu.selected/2-4)*2;
                int lines=std::min(5,(int(list.size())+1)/2);
                fill(screen(8,56,496,58+24*lines),{2,12,24,232});
                shade(screen(14,62,482,22),{32,41,57,255},{32,41,57,255},{70,106,128,255},{70,106,128,255});
                text(39,65,"Technique",white);
                for(int i=first;i<int(list.size()) && i<first+10;++i) {
                    float x=14.f+240*(i%2),y=95.f+24*((i-first)/2);
                    if(i==menu.selected) fill(screen(x,y,232,22),{21,53,137,207});
                    auto color=menu.canTechnique(i)?white:SDL_Color{142,142,142,255};
                    text(x+24,y+2,list[i].name,color);
                    auto cost=std::to_string(list[i].tp);
                    text(x+230-8*cost.size(),y+2,cost,color);
                }
            } else if(tech.offensive()) {
                auto p=projectHud(foe,6);
                icon(54,{0,0,46,46},p.x-23,p.y-23);
                text(p.x-44,p.y+28,tech.group()?"All enemies":name,gold);
            } else {
                fill(screen(7,178,274,98),{12,30,58,237});
                text(16,183,tech.target==5?"All combatants":tech.group()?"All active Mobile Suits":"Choose a Mobile Suit",gold);
                for(int i=0;i<3;++i) {
                    auto& ally=menu.setup.ally(i);
                    if(ally.id==0xffff) continue;
                    float y=206.f+i*23;
                    if(tech.group()?ally.hp>0:i==menu.recipient) fill(screen(11,y,265,19),{135,39,6,255});
                    text(16,y+1,i==2?menu.setup.thirdName():i?"Fritz":pilot,white);
                    text(165,y+1,(tech.id==38 || tech.id==39)?"EN "+std::to_string(ally.charge):
                         "HP "+std::to_string(ally.hp),white);
                }
            }
        } else if(menu.step==BattleMenu::Items || menu.step==BattleMenu::Recipient) {
            bool pick=menu.step==BattleMenu::Recipient;
            banner(pick?"Choose a Mobile Suit":"Select an item");
            fill(screen(7,178,274,pick && menu.setup.recruited()?98:75),{12,30,58,237});
            text(16,183,pick?(menu.selected?"Regeneration Kit":"Repair Kit"):"Item",gold);
            for(int i=0;i<(pick?3:2);++i) {
                if(pick && menu.setup.ally(i).id==0xffff) continue;
                float y=206.f+i*23;
                if(i==(pick?menu.recipient:menu.selected)) fill(screen(11,y,265,19),{135,39,6,255});
                bool enabled=pick?menu.eligible(menu.selected,i):menu.available(i)>0 && (menu.eligible(i,0)||menu.eligible(i,1)||menu.eligible(i,2));
                auto color=enabled?white:SDL_Color{153,160,172,255};
                text(16,y+1,pick?(i==2?menu.setup.thirdName():i?"Fritz":pilot):(i?"Regeneration Kit":"Repair Kit"),color);
                auto& ally=menu.setup.ally(i);
                text(185,y+1,pick?"HP "+std::to_string(ally.hp):std::to_string(menu.available(i)),color);
            }
        } else if(menu.step==BattleMenu::Attack) {
            banner(label(0x5dd180),false);
            int count=menu.setup.count[menu.actor];
            fill(screen(7,178,259,75+23.f*(count-2)),{34,63,139,255});
            SDL_Color l{23,40,70,235},right{22,70,124,235};
            shade(screen(9,180,255,71+23.f*(count-2)),l,l,right,right);
            text(16,183,label(0x5ce068),gold);
            text(181,183,"ATK   EN",gold);
            for(int i=0;i<count;++i) {
                auto& a=menu.setup.choice(menu.actor,i);
                auto& f=menu.actor==2?menu.setup.thirdStats:menu.actor?menu.setup.partnerStats:menu.setup.stats[0];
                int power=a.power+(a.kind<5?f.melee+f.pilotMelee:f.ranged+f.pilotRanged);
                float y=206.f+i*23;
                fill(screen(11,y,251,19),i==menu.selected?SDL_Color{135,39,6,255}:SDL_Color{12,30,58,255});
                text(16,y+1,a.name,a.usable(menu.setup.ally(menu.actor).charge)?white:SDL_Color{153,160,172,255});
                text(181,y+1,std::to_string(power),white);
                text(236,y+1,std::to_string(a.cost),gold);
            }
        } else if(menu.step==BattleMenu::Target) {
            banner(menu.setup.choice(menu.actor,menu.selected).name+(wild?"    Left / Right to select target":""));
            auto p=projectHud(foe,6);
            icon(54,{0,0,46,46},p.x-23,p.y-23);
            icon(55,{0,0,64,20},p.x-32,p.y-44);
            text(p.x-4.f*name.size(),p.y-42,name,white);
        } else if(menu.step==BattleMenu::Playback) {
            const auto& hit=menu.turn.hits.at(menu.action);
            float t=menu.actionTime-hit.damageTime();
            bool miss=hit.code==12;
            auto digits=std::to_string(std::abs(hit.delta));
            banner(hit.selfAction() || t<0?hit.name:hit.energy()?"EN  "+std::to_string(hit.targetCharge):hit.healing()?"HP restored  "+digits:miss?"Miss":label(0x5cdef0)+digits+label(0x5cdf08));
            if(!hit.selfAction() && !hit.energy() && t>=0 && t<1) {
                auto p=projectHud(hit.target>=6?foe:gm,11);
                float x=p.x-(miss?28.5f:7.f*digits.size()+2);
                for(char digit:digits) {
                    size_t q=0x5c67b8-imageBase+10*(miss?14:digit-'0');
                    icon(52+half(q),uv(q),x,p.y-9-22*std::sin(2.6f*t),Uint8(255*std::min(1.f,(1-t)*4)));
                    if(miss) break;
                    x+=14;
                }
            }
        } else banner(!menu.defeated()?"Confirm for next command":"Defeat    Confirm to retry");
        check(SDL_SetTextureAlphaMod(font,255));
        check(SDL_SetTextureColorMod(font,255,255,255));
    }
