// US sub_dll. SNR data addresses are relative to the loaded data section.
// The active roster in the opening dungeon is one pilot and one mobile suit.
struct Camp {
    enum Mode { Closed, Commands, Items, Sort, Target, Status, Receipt, Equip, Switch, Config, TechList, TechPick, GarageMenu, EquipmentBoard, ReplaceEquipment } mode=Closed;
    SDL_Renderer* r;
    SDL_Texture* font;
    HudTexture garageSmall{nullptr,SDL_DestroyTexture},garageWide{nullptr,SDL_DestroyTexture};
    const Bytes& global;
    FieldInventory& bag;
    uint8_t& durability;
    const std::string& pilot;
    Starter unit, fritz, hal, aeon, tremmie, gavenger, rezner, liFang, bazuli, vargas;
    const Starter& third() const { return story->thirdSlot==7?vargas:story->thirdSlot==6?bazuli:story->thirdSlot==5?hal:story->thirdSlot==4?liFang:story->thirdSlot==3?rezner:story->thirdSlot==2?gavenger:story->thirdSlot?tremmie:story->aeonActive()?aeon:hal; }
    bool recruited() const { return story && story->thirdActive(); }
    int switchRows() const {
        if(story->vargasAvailable() && story->liFangJoined()) return story->reznerJoined()?9:8;
        if(story->vargasAvailable() || story->stage==249) return 7;
        if(story->bazuliJoined()) return 6;
        if(story->halRejoined() && !story->tremmieJoined()) return 4;
        if(story->halRejoined() && !story->gavengerJoined()) return 5;
        if(story->halRejoined() && story->reznerJoined()) return 7;
        if(story->halRejoined() || story->liFangJoined() || story->reznerJoined()) return 6;
        return story->gavengerJoined()?5:story->tremmieJoined()?4:2;
    }
    int switchSlot(int row) const {
        if(row==5 && story->bazuliJoined()) return 6;
        if(row==3 && story->halRejoined() && !story->tremmieJoined()) return 5;
        if(row==4 && story->halRejoined() && !story->gavengerJoined()) return 5;
        if(row==8 && story->reznerJoined()) return 3;
        if(row==7 && story->vargasAvailable()) return 7;
        if(row==6 && story->liFangJoined() && story->stage>=249) return 4;
        if(row==6 && story->vargasAvailable()) return 7;
        if(row==6) return 3; // Rezner returns while Hal remains available.
        if(row==5 && story->halRejoined()) return 5;
        if(row==5 && story->liFangJoined()) return 4;
        return row-2;
    }
    int partySize() const { return recruited()?3:joined()?2:1; }
    int who=0, slotIndex=0, destination=0;
    unsigned useItem=0;
    bool joined() const { return story && story->companion==2; }
    std::string pilotName(int n) const { return n==2?(story->thirdSlot==7?"Vargas":story->thirdSlot==6?"Bazuli":story->thirdSlot==5?"Hal":story->thirdSlot==4?"Li Fang":story->thirdSlot==3?"Rezner":story->thirdSlot==2?"Gavenger":story->thirdSlot?"Tremmie":story->aeonActive()?"Aeon":"Hal"):n?"Fritz":pilot; }
    int levelFor(int n) const { return n==2?story->thirdUpgrade():n?story->fritzUpgrade:durability; }
    int maxFor(int n) const { return n==2?third().maxHp(levelFor(2)):n?fritz.maxHp(levelFor(1)):hp(); }
    int health(int n) const {
        if(!joined()) return hp();
        return n==2?std::min(maxFor(2),int(story->thirdHp())):n?std::min(maxFor(1),int(story->fritzHp)):story->hp;
    }
    int nextPilot(int n,int step) const {
        do n=(n+partySize()+step)%partySize(); while(n==1 && story->fritzAway());
        return n;
    }
    unsigned pilotId(int n) const { return n==2?story->thirdId():n?2:0; }
    int tuning(unsigned item,int n) const {
        if(item==889) return story->attackLevel[pilotId(n)];
        if(item==890) return story->mobilityLevel[pilotId(n)];
        return levelFor(n);
    }
    bool canUse(unsigned id,int n) const {
        if(n==1 && story->fritzAway()) return false;
        if(id>=888 && id<=890) return story && tuning(id,n)<8;
        if(id==858) return health(n)==0;
        return id==852 && health(n)>0 && health(n)<maxFor(n);
    }
    std::string ownerName(int n) const { return n?pilotLabel(Story::ownerPilot(n)):"Bag"; }
    bool enabled(int i) const { return (i==1 && joined()) || i==5 || i==0 || i==3 || (joined() && (i==2 || i==4)); }
    Bytes sub;
    std::vector<HudTexture> art;
    std::vector<unsigned> order;
    Story* story=nullptr;
    const DungeonEvents* events=nullptr;
    bool repair=false;
    int beforeRepair=0;
    static constexpr int credits=200; // Initial GLB_DATA balance, US opening field
    int cmd=0, cursor=0, sorting=0, statusPage=0;
    std::string feedback;
    static constexpr SDL_Color white{248,248,252,255},gold{255,232,127,255},sky{128,215,250,255},
        dim{145,155,171,255},dark{9,20,44,236},red{139,14,0,242};
    static constexpr unsigned data=0x35780;
    static uint16_t half(const Bytes& b,size_t p) { return hud_value<uint16_t>(b,p); }
    static unsigned wordAt(const Bytes& b,size_t p) { return hud_value<uint32_t>(b,p); }
    static std::string stringAt(const Bytes& b,size_t offset,size_t max=120) {
        std::string out;
        for(size_t i=0;i<max && b.at(offset+i);++i) out+=char(b.at(offset+i));
        return out;
    }
    unsigned table(int i) const { return wordAt(global,12+4*i); }
    unsigned item(unsigned id) const { return table(2)+40*id; }
    std::string name(unsigned id) const { return stringAt(global,item(id),30); }
    bool part(unsigned id) const { return global.at(item(id)+31)==2; }
    std::string desc(unsigned id) const {
        for(int i=0;i<2;++i) if(id==Story::weapon[i] && joined())
            return name(id)+"    "+ownerName(story->owner[i])+"    Change in Equip";
        if(part(id)) return std::find(unit.parts.begin(),unit.parts.end(),id)==unit.parts.end()?name(id):name(id)+"    Equipped on "+suitLabel(0,unit.parts[0]);
        unsigned n=half(global,item(id)+32);
        if(global.at(item(id)+31)!=0 || n>=132) return name(id);
        return stringAt(sub,data+wordAt(sub,0x3213c+4*n));
    }
    Camp(SDL_Renderer* renderer,SDL_Texture* atlas,const Bytes& glb,FieldInventory& inventory,
         uint8_t& level,const std::string& who,bool fullStock)
        :r(renderer),font(atlas),global(glb),bag(inventory),durability(level),pilot(who),unit(starter(glb)),fritz(starter(glb,2)),hal(starter(glb,8)),aeon(starter(glb,1)),tremmie(starter(glb,3)),gavenger(starter(glb,4)),rezner(starter(glb,7)),liFang(starter(glb,6)),bazuli(starter(glb,9)),vargas(starter(glb,10)) {
        // GLB item list order is starting supplies, fitted parts, then pickups.
        auto add=[&](unsigned id,unsigned n) {
            if(!fullStock) bag.items.at(id)=uint8_t(std::min(99u,bag.items.at(id)+n));
            if(bag.items.at(id) && std::find(order.begin(),order.end(),id)==order.end()) order.push_back(id);
        };
        for(size_t p=table(11);p+4<=global.size();p+=4) {
            unsigned id=half(global,p);
            if(id==0xffff) break;
            add(id,half(global,p+2));
        }
        auto parts=unit.parts;
        std::sort(parts.begin(),parts.end());
        for(auto id:parts) if(id!=0xffff) add(id,1);
        refresh();
    }
    void refresh() {
        std::erase_if(order,[&](unsigned i){return !bag.items.at(i);});
        for(unsigned i=0;i<bag.items.size();++i)
            if(bag.items[i] && std::find(order.begin(),order.end(),i)==order.end()) order.push_back(i);
        cursor=std::clamp(cursor,0,std::max(0,int(order.size())-1));
    }
    void load(const std::filesystem::path& archive,const std::filesystem::path& mods) {
        if(!art.empty()) return;
        if(sub.empty()) sub=load_asset(archive,mods,5).bytes;
        auto pages=read_font(load_asset(archive,mods,12).bytes);
        garageSmall=hud_texture(r,pages.at(0));
        garageWide=hud_texture(r,pages.at(1));
        auto pack=load_asset(archive,mods,449);
        for(unsigned i=0;i<33;++i) art.push_back(hud_texture(r,read_merged_picture(pack.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,490).bytes,true)));
        auto full=load_asset(archive,mods,502);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(full.bytes,i)));
        auto partner=load_asset(archive,mods,504);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(partner.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,492).bytes,true)));
        auto captain=load_asset(archive,mods,510);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(captain.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,498).bytes,true)));
        auto recruit=load_asset(archive,mods,503);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(recruit.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,491).bytes,true)));
        auto fourth=load_asset(archive,mods,505);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(fourth.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,493).bytes,true)));
        auto fifth=load_asset(archive,mods,506);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(fifth.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,494).bytes,true)));
        auto sixth=load_asset(archive,mods,509);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(sixth.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,497).bytes,true)));
        auto cannon=load_asset(archive,mods,508);
        for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(cannon.bytes,i)));
        art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,496).bytes,true)));
        for(unsigned id:{9u,10u}) {
            auto portrait=load_asset(archive,mods,502+id);
            for(unsigned i=0;i<3;++i) art.push_back(hud_texture(r,read_merged_picture(portrait.bytes,i)));
            art.push_back(hud_texture(r,read_picture(load_asset(archive,mods,490+id).bytes,true)));
        }
    }
    int hp() const { return unit.maxHp(durability); }
    int group(unsigned id) const {
        if(part(id)) return 6;
        if(global.at(item(id)+31)==1) return 4;
        auto type=global.at(table(3)+6*half(global,item(id)+32)+1);
        return type<3?0:type==3?1:type<6?2:3;
    }
    void sortItems() {
        unsigned selected=order.at(cursor);
        std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b) {
            if(sorting==7) return name(a)<name(b);
            if(sorting==8) return bag.items[a]>bag.items[b];
            auto rank=[&](unsigned i){return group(i)==sorting?-1:group(i);};
            return rank(a)<rank(b);
        });
        cursor=int(std::find(order.begin(),order.end(),selected)-order.begin());
    }
    int configRow=0, candidate=0;
    void configInput(int dx,int dy,bool ok,bool exit,bool closeCamp) {
        if(dy) {
            configRow=(configRow+dy+9)%9;
            candidate=configRow<7?gamecfg::values[configRow]:0;
            sound::play(0xfc);
        } else if(dx && configRow<7) {
            int n=gamecfg::counts[configRow];
            candidate=(candidate+dx+n)%n;
            sound::play(0xfc);
        } else if(exit || (ok && configRow==8)) {
            mode=closeCamp?Closed:Commands;
            sound::play(exit?0xfe:0xfd);
        } else if(ok) {
            auto next=gamecfg::values;
            if(configRow==7) next=gamecfg::defaults;
            else {
                if(next[configRow]==candidate) { sound::play(0xff); return; }
                // Nonzero actions are exclusive. SUB swaps conflicting assignments.
                if(configRow>=1 && configRow<=3 && candidate)
                    for(int i=1;i<=3;++i) if(next[i]==candidate) next[i]=next[configRow];
                next[configRow]=uint8_t(candidate);
            }
            if(!gamecfg::apply(next)) {
                feedback="Could not save game settings.";
                sound::play(0xff);
            } else sound::play(0xfd);
        }
    }
    #include "camp_recovery.inl"
    #include "equipment_board.inl"
    #include "garage.inl"
    #include "equipment_query.inl"
    void input(SDL_Keycode key) {
        bool back=key==SDLK_ESCAPE || key==SDLK_Z;
        bool ok=key==SDLK_RETURN || key==SDLK_SPACE || key==SDLK_X;
        int dy=int(key==SDLK_DOWN || key==SDLK_S)-int(key==SDLK_UP || key==SDLK_W);
        int dx=int(key==SDLK_RIGHT || key==SDLK_D)-int(key==SDLK_LEFT || key==SDLK_A);
        feedback.clear();
        if(mode==ReplaceEquipment) { replaceInput(dy?dy:dx,ok,back || key==SDLK_M); return; }
        if(mode==EquipmentBoard) { boardInput(key,dx,dy,ok,back); return; }
        if(mode==Equip && key==SDLK_TAB) {
            if(setupBoard(0)) mode=EquipmentBoard;
            else feedback="Invalid equipment layout.";
            return;
        }
        if(mode==GarageMenu && bay==Bay::Rename) { renameInput(key,dx,dy,ok,back || key==SDLK_M); return; }
        if(viewingSuit() && (bay==Bay::Slots || bay==Bay::Paint || bay==Bay::Upgrade) &&
           (key==SDLK_Q || key==SDLK_E)) {
            int k=int(std::find(bayUnits.begin(),bayUnits.end(),bayUnit)-bayUnits.begin());
            int count=int(bayUnits.size());
            for(int i=0;i<count;++i) {
                k=(k+count+(key==SDLK_E?1:-1))%count;
                if(bay!=Bay::Upgrade && locked(bayUnits[k],4)) continue;
                bayUnit=bayUnits[k]; unitRow=k; // TMAP 005575A8 preserves the current angle.
                while(bay==Bay::Slots && !selectableSlot(bayUnit,bayCursor)) --bayCursor;
                sound::play(0xfc); break;
            }
            return;
        }
        if(mode==GarageMenu) { garageInput(dy?dy:dx,ok,back || key==SDLK_M,key==SDLK_TAB); return; }
        if(mode==Config) {
            configInput(dx,dy,ok,back || key==SDLK_C || key==SDLK_M,key==SDLK_M);
            return;
        }
        if(key==SDLK_M) { sound::play(mode==Closed?0x132:0xfe); refresh(); mode=mode==Closed?Commands:Closed; return; }
        if(back) {
            sound::play(0xfe);
            mode=mode==TechPick?TechList:mode==TechList?Commands:mode==Commands?Closed:mode==Status || mode==Items || mode==Equip || mode==Switch?Commands:Items;
            return;
        }
        auto oldMode=mode;
        auto oldCursor=cursor;
        switch(mode) {
        case Commands:
            cmd=(cmd+dy+6)%6;
            if(ok && cmd==0 && !order.empty()) mode=Items;
            if(ok && cmd==1 && joined()) {
                caster=technique=0;
                for(int n=0;n<partySize();++n) if(!recoveries(n).empty()) { caster=n; break; }
                mode=TechList;
            }
            if(ok && cmd==5) { mode=Config; configRow=0; candidate=gamecfg::values[0]; }
            if(ok && cmd==3) { who=0; statusPage=0; mode=Status; }
            if(ok && joined() && cmd==2) {
                slotIndex=0; destination=story->owner[0]; mode=Equip;
            }
            if(ok && joined() && cmd==4) { who=story->fritzAway()?2:story->reserve; mode=Switch; }
            break;
        case TechList:
        case TechPick: {
            if(dx && mode==TechList) { caster=nextPilot(caster,dx); technique=0; }
            auto list=recoveries(caster);
            if(list.empty()) break;
            int count=int(list.size());
            if(mode==TechList) technique=(technique+count+dy)%count;
            else if(dx || dy) recipient=nextPilot(recipient,dy?dy:dx);
            auto id=list.at(technique);
            if(ok) {
                if(!canCast(id)) feedback="Not enough TP or no eligible target.";
                else if(mode==TechPick || groupHeal(id)) applyRecovery(id);
                else {
                    recipient=0;
                    while(!canHeal(id,recipient)) ++recipient;
                    mode=TechPick;
                }
            }
            break;
        }
        case Equip:
            if(dy) { slotIndex^=1; destination=story->owner[slotIndex]; }
            if(dx) {
                std::vector<int> owners{0,1,2};
                for(int id:{1,3,4,6,7,8,9}) if(companionAvailable(id))
                    owners.push_back(Story::ownerCode(id));
                int i=int(std::find(owners.begin(),owners.end(),destination)-owners.begin());
                destination=owners[(i+int(owners.size())+dx)%int(owners.size())];
            }
            if(ok) {
                if(story->fritzAway() && (destination==2 || story->owner[slotIndex]==2)) feedback="Fritz is away.";
                else if(!story->owner[slotIndex] && bag.items[Story::weapon[slotIndex]]<=story->reservedGear(Story::weapon[slotIndex]))
                    feedback="Not in inventory.";
                else if(auto warning=equipmentWarning(destination,slotIndex); !warning.empty()) {
                    feedback=warning;
                } else if(mode==Equip) {
                    if(destination>2) {
                        int id=Story::ownerPilot(destination);
                        if(!suit(id).present()) {
                            auto b=pilotBuild(id);
                            commitTemplate(id,b,starter(global,id,&b,&story->added[id],&exclusions));
                        }
                    }
                    setOwner(slotIndex,destination);
                }
            }
            break;
        case Switch:
            if(dx || dy) {
                int count=switchRows();
                do who=(who+count+(dy?dy:dx))%count; while(story->fritzAway() && who<2);
            }
            if(ok) {
                if(who>=2) {
                    constexpr int pilots[]={1,3,4,7,6,8,9,10};
                    if(!story->hp && (story->reserve || !story->fritzHp) &&
                       !hitPoints(pilots[switchSlot(who)])) feedback="Keep a functioning Mobile Suit active.";
                    else { story->thirdSlot=uint16_t(switchSlot(who)); mode=Commands; }
                } else if(who && !story->hp) feedback="Repair the Mobile Suit before moving Fritz to reserve.";
                else { story->reserve=uint16_t(who); mode=Commands; }
            }
            break;
        case Status:
            if(dy && joined()) who=nextPilot(who,dy);
            else if(dx || ok || dy) statusPage=1-statusPage;
            break;
        case Items: {
            int n=int(order.size());
            if(!n) { mode=Commands; break; }
            if(key==SDLK_TAB) {mode=Sort; break;}
            if(dx && (cursor^1)<n) cursor^=1;
            if(dy) {
                int rows=(n+1-(cursor&1))/2;
                cursor=((cursor/2+rows+dy)%rows)*2+(cursor&1);
            }
            if(!ok) break;
            auto id=order.at(cursor);
            useItem=id;
            repair=id==852 || id==858;
            who=0;
            while(who+1<partySize() && !canUse(id,who)) ++who;
            if(canUse(id,who)) {
                beforeRepair=health(who);
                mode=Target;
            }
            else if(id==852) feedback="HP is already full.";
            else if(id==858) feedback="No immobilized Mobile Suit.";
            else if(id==877) feedback="No pilot is Hurt.";
            else if(id>=888 && id<=890) feedback="Tuning is already at maximum.";
            else feedback=desc(id);
            break;
        }
        case Sort:
            sorting=(sorting+dy+9)%9;
            if(ok) { sortItems(); mode=Items; }
            break;
        case Target:
            if(joined() && (dx || dy)) { who=nextPilot(who,dy?dy:dx); beforeRepair=health(who); }
            if(ok && order.at(cursor)==useItem && bag.items[useItem]) {
                if(!canUse(useItem,who)) { feedback="Cannot use on this Mobile Suit."; break; }
                if(repair) {
                    auto& value=who==2?story->thirdHp():who?story->fritzHp:story->hp;
                    value=uint16_t(std::min(maxFor(who),beforeRepair+(useItem==858?50:150)));
                } else if(useItem==889) ++story->attackLevel[pilotId(who)];
                else if(useItem==890) ++story->mobilityLevel[pilotId(who)];
                else {
                    int current=health(who), maximum=maxFor(who);
                    if(who==2) ++story->thirdUpgrade();
                    else if(who) ++story->fritzUpgrade;
                    else ++durability;
                    if(joined()) {
                        auto& value=who==2?story->thirdHp():who?story->fritzHp:story->hp;
                        value=uint16_t(current+(maxFor(who)-maximum)*(current*10000/maximum)/10000);
                    }
                }
                --bag.items[useItem];
                refresh();
                mode=Receipt;
            }
            break;
        case Receipt: if(ok) mode=Items; break;
        default: break;
        }
        if(ok) sound::play(!feedback.empty() || (mode==Commands && oldMode==Commands)?0xff:0xfd);
        else if(mode!=oldMode) sound::play(0xfd);
        else if(((dy || dx) && (mode==Equip || mode==Switch || mode==Target)) || cursor!=oldCursor || (dy && (mode==Commands || mode==Sort)) ||
                (mode==Status && (dy || dx))) sound::play(0xfc);
    }
    static SDL_FRect rect(float x,float y,float w,float h) {
        return {inset+x*hudX,y*hudY,w*hudX,h*hudY};
    }
    void fill(float x,float y,float w,float h,SDL_Color c) {
        auto d=rect(x,y,w,h);
        check(SDL_SetRenderDrawColor(r,c.r,c.g,c.b,c.a));
        check(SDL_RenderFillRect(r,&d));
    }
    void panel(float x,float y,float w,float h) {
        fill(x+3,y+3,w,h,{0,0,0,115});
        fill(x,y,w,h,{44,64,111,255});
        fill(x+2,y+2,w-4,h-4,dark);
        fill(x+2,y+2,w-4,1,{108,142,172,210});
    }
    void text(float x,float y,std::string_view str,SDL_Color c=white,float w=8,float h=18) {
        if(viewingSuit() && garageSmall && (h<=19 || w>=14)) {
            draw_garage_font(r,garageSmall.get(),garageWide.get(),rect(x,y+1,w,h<=19?16:20),str,w>=14,c);
            return;
        }
        check(SDL_SetTextureColorMod(font,c.r,c.g,c.b));
        draw_font_g22(r,font,rect(x,y,w,h),str);
    }
    void icon(int i,float x,float y,float w,float h,float u=0,float v=0,SDL_Color c=white) {
        auto t=art.at(i).get();
        SDL_FRect src{u,v,w,h},dst=rect(x,y,w,h);
        check(SDL_SetTextureColorMod(t,c.r,c.g,c.b));
        check(SDL_RenderTexture(r,t,&src,&dst));
    }
    void gradient(float x,float y,float w,float h,SDL_Color a,SDL_Color b) {
        auto d=rect(x,y,w,h);
        SDL_Vertex v[4]{};
        for(int i=0;i<4;++i) {
            auto c=i<2?a:b;
            v[i].position={d.x+(i>=2?d.w:0),d.y+(i%2?d.h:0)};
            v[i].color={c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
        }
        constexpr int idx[]{0,1,2,2,1,3};
        check(SDL_RenderGeometry(r,nullptr,v,4,idx,6));
    }
    // func_0068AED0. Use the vanguard's sprite and gradient records directly.
    void member() {
        constexpr int base=0x678180;
        for(int i=0;i<6;++i) {
            int p=0x6a7108-base+18*i;
            fill(118+half(sub,p+4),47+half(sub,p+6),half(sub,p+8),half(sub,p+10),hud_value<SDL_Color>(sub,p));
        }
        for(int i:{2,0,1}) {
            int p=0x6a73a8-base+30*i;
            gradient(118+half(sub,p+16),47+half(sub,p+18),half(sub,p+20),half(sub,p+22),
                     hud_value<SDL_Color>(sub,p),hud_value<SDL_Color>(sub,p+8));
        }
        auto sprite=[&](int index,int digit=-1) {
            int p=0x6a7178-base+16*index;
            int uv=0x6a6f68-base+10*(digit<0?half(sub,p+4):14+digit);
            int tex=half(sub,uv);
            icon(tex==0?33:tex-61,118+half(sub,p+6),47+half(sub,p+8),
                 half(sub,uv+6),half(sub,uv+8),half(sub,uv+2),half(sub,uv+4),hud_value<SDL_Color>(sub,p));
        };
        auto number=[&](int first,int value) {
            do {sprite(first++,value%10); value/=10;} while(value);
        };
        // SUB zeneiPrim has ten preceding primitives. Level occupies two
        // digits at 0x27, remaining EXP six at 0x1F and the slot stays 1.
        for(int i:{0,2,7,12,16,20,27,28}) sprite(i);
        number(1,1);
        number(3,health(0));
        number(8,hp());
        int maxTp=half(global,table(0)+20);
        number(13,story->currentTp(0,maxTp));
        number(17,maxTp);
        number(21,events?int(events->nextExp()):0);
        number(29,global.at(table(0)+14));
        text(208,59,suitLabel(0,unit.parts[0]),white,8,16);
        if(mode==Commands && cmd==3) icon(7,94,73,32,24);
        text(208,87,pilot,white,9,22);
        text(415,59,"EN",sky,8,16);
        text(463,59,std::to_string(unit.cost),white,8,16);
    }

    void draw(unsigned area) {
        if(mode==GarageMenu && bay==Bay::Rename) { suitEditor->draw(suitPortrait.get()); return; }
        check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
        check(SDL_SetTextureColorMod(art[9].get(),255,255,255));
        SDL_FRect src{0,0,512,448},dst{0,0,fieldWidth,480};
        check(SDL_RenderTexture(r,art[9].get(),&src,&dst));
        check(SDL_SetTextureAlphaMod(font,255));
        std::string help;
        if(mode==ReplaceEquipment) drawReplacement(help);
        else if(mode==EquipmentBoard) drawBoard(help);
        else if(mode==GarageMenu) drawGarage(help);
        else if(mode==TechList || mode==TechPick) drawRecovery(help);
        else if(mode==Config) {
            // ConfigWindowOpen, original nine rows and five-column label table.
            panel(8,72,496,349);
            text(22,85,"Config",gold,11,24);
            text(286,88,"Left / Right    Confirm to set",sky,6.7f,17);
            auto label=[&](int row,int col) {
                if(col && row>=1 && row<=3 && col>1) {
                    // Show the mapped PC key in place of the PS2 pad glyph.
                    auto original=col==2?SDL_SCANCODE_TAB:col==3?SDL_SCANCODE_Q:SDL_SCANCODE_E;
                    for(size_t k=0;k<std::size(prefs::actions);++k)
                        if(prefs::actions[k].original==original)
                            return std::string(SDL_GetScancodeName(prefs::current.keys[k]));
                }
                return stringAt(sub,data+wordAt(sub,0x2ea50+4*(row*5+col)),28);
            };
            for(int row=0;row<9;++row) {
                float y=125+30.f*row;
                bool active=configRow==row;
                fill(15,y,row<7?154:482,27,active?red:SDL_Color{30,51,83,240});
                text(22,y+3,label(row,0),active?gold:white,9,20);
                if(row>=7) continue;
                for(int j=0;j<gamecfg::counts[row];++j) {
                    auto value=label(row,j+1);
                    float x=172+j*82.f;
                    bool highlight=active && j==candidate, saved=gamecfg::values[row]==j;
                    fill(x,y,79,27,highlight?red:SDL_Color{18,35,64,244});
                    float w=std::min(8.5f,74.f/std::max(1.f,float(value.size())));
                    text(x+(79-w*value.size())*.5f,y+3,value,highlight?gold:saved?white:dim,w,20);
                    if(saved) fill(x+9,y+24,61,2,sky);
                }
            }
            text(20,397,"Underline shows current setting",sky,7,16);
            help=feedback.empty()?"Up / Down   Select row     Confirm   Apply     Back   Return":feedback;
        } else if(mode==Commands) {
            constexpr int hints[]{0x4a4c8,0x4a4b8,0x4a488,0x4a348,0x4a1b0,0x4a110};
            help=stringAt(sub,hints[cmd]);
            for(int i=0;i<6;++i) {
                float y=62.f+i*32;
                fill(11,y+3,104,24,{5,5,5,128});
                gradient(8,y,104,24,{93,98,66,255},{178,181,131,255});
                icon(2,8,y,104,24,0,0,{145,162,160,255});
                if(i==cmd) fill(8,y,104,24,red);
                else fill(8,y,104,24,{12,26,52,Uint8(enabled(i)?128:198)});
                text(16,y+1,stringAt(sub,data+wordAt(sub,0x2f880+4*i)),enabled(i)?white:dim,9,22);
            }
            member();
            if(story && story->companion==2 && !story->fritzAway()) {
                panel(118,158,385,65);
                text(297,168,"HP "+std::to_string(health(1))+"/"+std::to_string(maxFor(1)),white,8,16);
                text(297,190,"TP "+std::to_string(story->currentTp(2,half(global,table(0)+260)))+"   "+(story->reserve?"Reserve":"Active"),gold,8,16);
                icon(40,123,158,64,64);
                text(197,167,stringAt(global,table(1)+124*story->companion,18),sky,8,16);
                text(197,189,stringAt(global,table(0)+120*story->companion,14),white,9,22);
            }
            if(recruited()) {
                panel(118,232,385,65);
                icon(story->thirdSlot==7?72:story->thirdSlot==6?68:story->thirdSlot==5?44:story->thirdSlot==4?64:story->thirdSlot==3?60:story->thirdSlot==2?56:story->thirdSlot?52:story->aeonActive()?48:44,123,232,64,64);
                text(197,241,stringAt(global,table(1)+124*story->thirdId(),18),sky,8,16);
                text(197,263,pilotName(2),white,9,22);
                text(297,242,"HP "+std::to_string(health(2))+"/"+std::to_string(maxFor(2)),white,8,16);
                text(297,264,"TP "+std::to_string(story->currentTp(story->thirdId(),half(global,table(0)+120*story->thirdId()+20)))+"   Active",gold,8,16);
            }
            panel(8,377,152,52);
            icon(10,17,385,64,16);
            text(106,384,std::to_string(story?story->credits:credits),white,9,20);
            text(17,405,allianceBase(area)?"Dark Alliance Base / "+std::to_string(1+(area-18041)/2):miningBase(area)?"Mining Base / "+std::to_string(1+(area-17981)/2):taiga(area)?"Fort Taiga / "+std::to_string(1+(area-18191)/2):dn10(area)?"DN10 / "+std::to_string(1+(area-18179)/2):dn23(area)?"G System 02 / "+std::to_string(1+(area-18639)/2):pirateBase(area)?"Pirate Base / "+std::to_string(1+(area-18025)/2):dn13(area)?"Eisengrad / "+std::to_string(1+(area-18197)/2):fortVerde(area)?"Fort Verde / "+std::to_string(1+(area-18173)/2):moonArk(area)?"Moon Ark / "+std::to_string(1+(area-17953)/2):area==4?"World Map":area>=5?(area==7?"Dungeon":"Town"):"G System 01 / "+std::to_string(area),sky,8,16);
        } else if(mode==Equip) {
            help=feedback.empty()?"Up/Down: equipment    Left/Right: owner    Confirm: apply":feedback;
            panel(8,57,496,312);
            text(24,72,"Equipment",gold,10,22);
            text(348,74,"Tab: setup grid",sky,8,18);
            text(24,112,"Salvage",sky,9,18);
            text(235,112,"Current",sky,9,18);
            text(371,112,"Assign to",sky,9,18);
            for(int i=0;i<2;++i) {
                int y=140+32*i;
                auto id=Story::weapon[i];
                if(slotIndex==i) fill(17,y-3,478,25,red);
                text(25,y,name(id),bag.items[id]?white:dim,8,18);
                text(235,y,ownerName(story->owner[i]),white,8,18);
                if(slotIndex==i) text(370,y,ownerName(destination),gold,8,18);
            }
            auto id=Story::weapon[slotIndex];
            unsigned off=table(4)+32*half(global,item(id)+32);
            text(24,218,"Power "+std::to_string(half(global,off+2))+"    Accuracy "+std::to_string(global.at(off+4))+"%    EN "+std::to_string(global.at(off)),sky,9,18);
            text(24,259,"Built-in equipment",gold,9,20);
            auto showMounts=[&](const Starter& ms,float y) {
                std::string list;
                for(auto id:ms.mounts) if(id!=vacant) list+=(list.empty()?"":" / ")+name(id);
                text(25,y,suitLabel(&ms==&unit?0:2,ms.parts[0]),sky,9,18);
                text(156,y,list,white,std::min(8.f,338.f/std::max(1.f,float(list.size()))),18);
            };
            showMounts(unit,291); showMounts(fritz,321);
        } else if(mode==Switch) {
            help=feedback.empty()?(story->fritzAway()?"Choose the third pilot.":story->tremmieJoined()?"Choose Fritz's position or the third pilot.":"Choose Fritz's position and confirm."):feedback;
            panel(85,128,342,switchRows()==9?352:switchRows()==8?328:switchRows()==7?296:(story->halRejoined() || story->reznerJoined() || story->vargasJoined())?264:story->gavengerJoined()?242:story->tremmieJoined()?217:147);
            text(106,145,story->fritzAway()?"Fritz is away":"Fritz   /   "+suitLabel(2,fritz.parts[0]),gold,10,22);
            for(int i=0;i<2 && !story->fritzAway();++i) {
                if(who==i) fill(100,184+32*i,312,26,red);
                text(110,187+32*i,i?"Reserve":"Active",white,9,20);
                if(story->reserve==i) text(328,187+32*i,"Current",gold,8,17);
            }
            if(story->tremmieJoined() || story->halRejoined()) for(int i=0;i<switchRows()-2;++i) {
                if(who==2+i) fill(100,252+32*i,312,26,red);
                constexpr int pilots[]={1,3,4,7,6,8,9,10};
                int id=pilots[switchSlot(i+2)];
                text(110,255+32*i,pilotLabel(id)+" / "+suitLabel(id,profile(id).parts[0]),white,9,20);
                if(story->thirdSlot==switchSlot(i+2)) text(328,255+32*i,"Current",gold,8,17);
            }
            if(story->fritzAway() && story->gundamStored()) text(110,211,"Garage / "+(story->garage.gundamSlot?suitLabel(-story->garage.gundamSlot,suit(-story->garage.gundamSlot).parts[0]):name(4)),sky,9,20);
            if(story->fritzAway() && story->sniperStored()) text(110,184,"Garage / "+(story->garage.sniperSlot?suitLabel(-story->garage.sniperSlot,suit(-story->garage.sniperSlot).parts[0]):name(2)),sky,9,20);
            if(story->vargasJoined() && !story->vargasAvailable()) text(110,story->liFangJoined()?184:351,"Vargas",sky,9,20);
        } else if(mode==Items || mode==Sort) {
            int start=std::max(0,cursor/2-12)*2;
            int rows=std::min(13,(int(order.size())+1)/2);
            panel(8,56,496,64+24*rows);
            text(38,65,"Item",white,9,20);
            std::string hint=std::string(SDL_GetScancodeName(prefs::current.keys[21]))+"   Sort items";
            text(264,65,hint,{94,217,146,255});
            fill(18,89,476,1,{105,141,169,245});
            for(int i=start;i<std::min(int(order.size()),start+26);++i) {
                auto id=order[i];
                float x=39.f+240*(i%2),y=98.f+24*((i-start)/2);
                if(i==cursor) fill(x-25,y-2,235,22,red);
                int symbol=part(id)?26:id==877?13:12;
                icon(symbol,x-23,y-3,24,24);
                auto label=name(id);
                text(x,y,label,part(id)?dim:white,std::min(8.f,170.f/float(std::max<size_t>(1,label.size()))),17);
                auto qty=std::to_string(bag.items[id]);
                text(x+202-8.f*qty.size(),y,qty,gold,8,17);
            }
            help=feedback.empty()?desc(order.at(cursor)):feedback;
            if(mode==Sort) {
                help=stringAt(sub,0x494a0);
                constexpr unsigned labels[]{0x368f8,0x368e8,0x368d8,0x368c8,0x368b8,0x368a8,0x36898,0x36880,0x36870};
                panel(153,99,206,239);
                for(int i=0;i<9;++i) {
                    float y=109.f+i*25;
                    if(i==sorting) fill(160,y-1,192,23,red);
                    text(169,y,stringAt(sub,labels[i]),white,9,20);
                }
            }
        } else if(mode==Status) {
            const auto& selectedUnit=who==2?third():who?fritz:unit;
            unsigned pilotBase=table(0)+(who==2?120*story->thirdId():who?240:0);
            help=statusPage?"Mobile Suit    2 / 2":"Pilot    1 / 2";
            panel(8,55,496,367);
            text(24,68,pilotName(who),gold,10,22);
            text(199,68,suitLabel(pilotId(who),selectedUnit.parts[0]),sky,10,22);
            fill(22,99,468,1,{98,133,170,255});
            int portrait=who==2?(story->thirdSlot==7?69:story->thirdSlot==6?65:story->thirdSlot==5?41:story->thirdSlot==4?61:story->thirdSlot==3?57:story->thirdSlot==2?53:story->thirdSlot?49:story->aeonActive()?45:41):34+who*3;
            icon(portrait,28,103,128,128);
            icon(portrait+1,28,231,128,128);
            icon(portrait+2,28,359,128,63);
            text(199,403,"EXP "+std::to_string(wordAt(global,pilotBase+16)),sky,8,16);
            if(joined()) text(356,69,"Up/Down: pilot",sky,8,16);
            auto stat=[&](float y,std::string_view label,int value) {
                text(199,y,label,sky,9,20);
                auto number=std::to_string(value);
                text(472-number.size()*9.f,y,number,white,9,20);
            };
            if(!statusPage) {
                stat(116,"Level",global.at(pilotBase+14));
                stat(145,"TP",story->currentTp(who==2?story->thirdId():who?2:0,half(global,pilotBase+20)));
                constexpr const char* labels[]{"Melee","Ranged","Reflexes","Skill","Mind"};
                for(int i=0;i<5;++i) stat(174.f+29*i,labels[i],half(global,pilotBase+22+2*i));
                bool extra=selectedUnit.mounts[4]!=0xffff;
                text(199,extra?317:336,"Mounted equipment",gold,9,20);
                int row=0;
                for(auto id:selectedUnit.mounts) if(id!=0xffff) text(199+143*(row%2),(extra?339.f:363.f)+(extra?20:23)*(row/2),name(id),white,8,16),++row;
                for(int i=0;i<2;++i) if(story && story->owner[i]==Story::ownerCode(pilotId(who)))
                    text(199+143*(row%2),363.f+23*(row/2),name(Story::weapon[i]),white,8,16),++row;
            } else {
                constexpr const char* labels[]{"HP","Melee","Ranged","Armor","Speed"};
                for(int i=0;i<5;++i) stat(111.f+23*i,labels[i],i==0?maxFor(who):i==3?selectedUnit.stats[i]:selectedUnit.tuned(i,tuning(i==4?890:889,who)));
                stat(226,"Durability level",levelFor(who));
                text(199,257,"MS Parts",gold,9,20);
                for(int i=0;i<6;++i) if(selectedUnit.parts[i]!=0xffff) text(199,282.f+20*i,name(selectedUnit.parts[i]));
            }
        } else {
            member();
            help=repair?(mode==Target?"Select the Mobile Suit to repair":"HP restored."):
                (mode==Target?"Select the Mobile Suit to upgrade":useItem==889?"Attack increased.":useItem==890?"Mobility increased.":"Durability increased.");
            panel(118,151,385,80);
            text(137,164,name(useItem),gold,9,20);
            if(joined()) text(330,164,pilotName(who),sky,9,20);
            if(!feedback.empty()) help=feedback;
            else if(mode==Target && joined()) help="Up/Down: choose suit    Confirm: use item";
            int before=tuning(useItem,who)-(mode==Target?0:1);
            auto& chosen=who==2?third():who?fritz:unit;
            int from=repair?beforeRepair:chosen.maxHp(before);
            int to=repair?std::min(maxFor(who),beforeRepair+(useItem==858?50:150)):chosen.maxHp(before+1);
            if(mode==Target && !canUse(useItem,who)) to=from;
            if(useItem==889 || useItem==890) {
                from=before;
                to=before+(mode==Receipt || canUse(useItem,who));
            }
            text(137,194,(useItem==889?"Attack Lv ":useItem==890?"Mobility Lv ":"HP     ")+std::to_string(from)+"  >  "+std::to_string(to),white,9,21);
            if(mode==Target) icon(7,94,who?173:73,32,24);
        }
        if(viewingSuit()) {
            fill(-inset/hudX,13,fieldWidth/hudX,2,{39,42,50,255});
            fill(-inset/hudX,41,fieldWidth/hudX,2,{39,42,50,255});
            text(16,17,help,white,std::min(9.f,480.f/float(std::max<size_t>(1,help.size()))),22);
            if(bay==Bay::Slots && feedback.empty()) text(306,17,"(Tab: Auto Set)",{255,242,0,255},9,22);
            if((bay==Bay::Upgrade || bay==Bay::Confirm) && feedback.empty() &&
               (bay==Bay::Upgrade?bayCursor:bayPending)==0)
                text(187,17,"(increases HP)",{255,242,0,255},9,22);
        } else {
            fill(-inset/hudX,9,fieldWidth/hudX,33,{3,9,20,195});
            for(int y:{11,40}) fill(-inset/hudX,y,fieldWidth/hudX,1,{103,134,155,175});
            text(16,15,help,white,std::min(9.f,480.f/float(std::max<size_t>(1,help.size()))),22);
        }
        check(SDL_SetTextureColorMod(font,255,255,255));
    }
};
