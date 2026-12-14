// Included in Camp. Positive indices are pilot IDs, negative ones are ~stock.
    enum class Bay { Fabricate, Engineer, Units, Actions, Slots, Parts, Exchange, Upgrade, Paint, Colors, Rename, AutoSet, Conflict, Confirm };
    Bay bay=Bay::Units, returnBay=Bay::Units;
    int bayCursor{}, bayUnit{}, baySlot{}, bayPending{};
    std::vector<int> bayUnits;
    static constexpr uint16_t vacant=SuitBuild::empty;
    static constexpr int slotMap[]={6,7,8,9,1,2,3,4,5};
    static constexpr int slotKind[]={6,6,6,6,4,5,2,3,1};
    static constexpr const char* slotName[]={"Option 1","Option 2","Option 3","Option 4","Armor R","Armor L","Arm R","Arm L","Legs"};
    static constexpr const char* trackName[]={"HP","Attack","Mobility"};
    SuitBuild& suit(int n) const {
        return n<0?story->garage.stock.at(~n):story->garage.pilot.at(n);
    }
    std::filesystem::path nameArchive,nameMods;
    std::optional<NameEntry> suitEditor;
    HudTexture suitPortrait{nullptr,SDL_DestroyTexture};
    int engineerRow{},unitRow{};
    static constexpr int commandsMS[]={1,0,4,3,2,5};
    static constexpr const char* engineerLabels[]={"Upgrade MS","Set Parts","Change Color","Change Name","Switch MS","Cancel"};
    void returnToList() {
        bay=limitedBay?Bay::Actions:Bay::Units;
        bayCursor=limitedBay?prevRow:unitRow;
    }
    std::string suitLabel(int n,unsigned body) const {
        if(story) {
            const auto& label=story->suitNames.at(Story::nameIndex(n));
            if(label[0]) return std::string(label.begin(),std::find(label.begin(),label.end(),char{}));
        }
        return name(body);
    }
    void renameInput(SDL_Keycode key,int dx,int dy,bool ok,bool back) {
        uint16_t mask=back?0x20:ok?0x40:dx<0?0x8000:dx>0?0x2000:dy<0?0x1000:dy>0?0x4000:
            key==SDLK_BACKSPACE?0x80:key==SDLK_TAB?2:key==SDLK_LEFTBRACKET?4:
            key==SDLK_RIGHTBRACKET?8:key==SDLK_F2?0x800:0;
        int result=suitEditor->tick(mask,mask);
        if(!result) return;
        if(result==1) {
            auto& label=story->suitNames.at(Story::nameIndex(bayUnit));
            label={};
            suitEditor->accepted.copy(label.data(),label.size());
        }
        returnToList();
    }
    Starter& profile(int id) {
        switch(id) {
        case 0:return unit; case 1:return aeon; case 2:return fritz; case 3:return tremmie;
        case 4:return gavenger; case 6:return liFang; case 7:return rezner; case 10:return vargas; case 9:return bazuli; case 8:return hal;
        default:throw std::out_of_range("Unknown garage pilot");
        }
    }
    void restoreBuilds() {
        for(int id:{0,1,2,3,4,6,7,8,9,10}) profile(id)=starter(global,id,&suit(id),&story->added[id], &exclusions);
    }
    std::string pilotLabel(int id) const {
        if(id<0) return "Stock "+std::to_string(-id);
        if(!id) return pilot;

        return stringAt(global,table(0)+120*id,14);
    }
    uint16_t& hitPoints(int id) const {
        switch(id) {
        case 0:return story->hp; case 1:return story->aeonHp; case 2:return story->fritzHp;
        case 3:return story->tremmieHp; case 4:return story->gavengerHp; case 6:return story->liFangHp;
        case 7:return story->reznerHp; case 10:return story->vargasHp; case 9:return story->bazuliHp; case 8:return story->halHp;
        default:throw std::out_of_range("Unknown garage HP");
        }
    }
    uint16_t& hpTrack(int id) const {
        switch(id) {
        case 1:return story->aeonUpgrade; case 2:return story->fritzUpgrade;
        case 3:return story->tremmieUpgrade; case 4:return story->gavengerUpgrade;
        case 6:return story->liFangUpgrade; case 7:return story->reznerUpgrade; case 10:return story->vargasUpgrade; case 9:return story->bazuliUpgrade; case 8:return story->halUpgrade;
        default:throw std::out_of_range("Unknown garage upgrade");
        }
    }
    SuitBuild snapshot(int n) const {
        auto b=suit(n);
        if(n>=0) {
            b.hp=n?uint8_t(hpTrack(n)):durability;
            b.attack=story->attackLevel[n];
            b.mobility=story->mobilityLevel[n];
        }
        return b;
    }
    void commitPilot(int n,SuitBuild b,const Starter& ms) {
        if(n) hpTrack(n)=b.hp; else durability=b.hp;
        story->attackLevel[n]=b.attack;
        story->mobilityLevel[n]=b.mobility;
        b.hp=b.attack=b.mobility=0;
        profile(n)=ms;
        suit(n)=b;
    }
    void assign(int n,SuitBuild b) {
        if(n<0) suit(n)=b;
        else commitPilot(n,b,starter(global,n,&b,&story->added[n], &exclusions));
    }
    // Prepare the TITLE template without opening the garage or granting
    // companion parts until the equipment transaction actually succeeds.
    SuitBuild pilotBuild(int n) const {
        auto b=snapshot(n);
        if(b.present()) return b;
        auto record=table(1)+124*n;
        b.source=uint8_t(n);
        for(int i=0;i<10;++i) b.parts[i]=half(global,record+82+2*i);
        b.hp=uint8_t(std::min(8,b.hp+global.at(record+18)));
        b.attack=uint8_t(std::min(8,b.attack+global.at(record+19)));
        b.mobility=uint8_t(std::min(8,b.mobility+global.at(record+20)));
        return b;
    }
    void commitTemplate(int n,const SuitBuild& b,const Starter& ms) {
        // Older saves already counted the lead suit in inventory.
        if(n && !suit(n).present())
            for(auto id:b.parts) if(id!=vacant && bag.items.at(id)<99) ++bag.items[id];
        if(!suit(n).present() && b.templateId()!=SuitBuild::fromStock) {
            auto& colors=story->paint[n];
            for(int i=0;i<11;++i) colors[i]=global.at(table(1)+124*b.templateId()+102+i);
        }
        commitPilot(n,b,ms);
    }
    // BMAP 0x66 overwrites the absent pilot's unit. ADD_MEMBER then
    // grants the fitted parts and removable weapons once. Board origins
    // below are from the two US func_0055F938 placements in PCSX2.
    void returnPilot(const Bytes& overlay,int pilotId) {
        const bool gaw=pilotId==10;
        const bool shining=pilotId==6;
        const bool marasai=pilotId==7;
        if(!gaw && !shining && !marasai && pilotId!=2) throw std::runtime_error("Unknown returning pilot");
        const size_t p=0x596da8-0x516a80+(marasai?6:shining?4:gaw?3:2)*76;
        SuitBuild b;
        b.source=SuitBuild::fromStock;
        b.hp=overlay.at(p+18);
        b.attack=overlay.at(p+19);
        b.mobility=overlay.at(p+20);
        for(int i=0;i<10;++i) b.parts[i]=half(overlay,p+34+2*i);
        if(half(overlay,p+22)!=(marasai?540:shining?615:gaw?536:609) || half(overlay,p+24)!=(marasai?486:shining?441:gaw?508:453) ||
           half(overlay,p+26)!=(marasai?426:shining?441:gaw?418:465) || half(overlay,p+28)!=vacant ||
           half(overlay,p+30)!=vacant || half(overlay,p+32)!=vacant)
            throw std::runtime_error("Returning pilot unit template");
        Story::Loadout mounts{};
        if(shining) {
            // func_0055F938 template 4, two separate copies at (0,0) and (2,0).
            mounts[0]={441,4,1};
            mounts[1]={441,3,3};
        } else if(marasai) {
            // Scriptdm 4296, GlbRec1DA8[7] at the reunion. Item 580 is integral.
            mounts[0]={540,0,1};
            mounts[1]={486,1,3};
            mounts[2]={426,4,5};
        } else if(gaw) {
            mounts[0]={536,0,1};
            mounts[1]={508,1,2};
            mounts[2]={418,4,10};
        } else {
            mounts[0]={453,4,1};
            mounts[1]={465,2,9};
        }
        auto ms=starter(global,pilotId,&b,&mounts,&exclusions);
        for(auto& code:story->owner) if(code==Story::ownerCode(pilotId)) code=0;
        story->layout[pilotId]={};
        story->added[pilotId]=mounts;
        story->suitNames[pilotId]={};
        for(int i=0;i<11;++i) story->paint[pilotId][i]=overlay.at(p+54+i);
        for(auto id:b.parts) if(id!=vacant && bag.items.at(id)<99) ++bag.items[id];
        for(auto m:mounts) if(m.item && bag.items.at(m.item)<99) ++bag.items[m.item];
        commitPilot(pilotId,b,ms);
        hitPoints(pilotId)=uint16_t(ms.maxHp(b.hp));
    }
    int fitted(unsigned itemId) const {
        int count=0;
        auto tally=[&](const SuitBuild& b) {
            if(b.present()) count+=int(std::count(b.parts.begin(),b.parts.end(),itemId));
        };
        for(auto& b:story->garage.pilot) tally(b);
        for(auto& b:story->garage.stock) tally(b);
        if(!suit(0).present()) count+=int(std::count(unit.parts.begin(),unit.parts.end(),itemId));
        return count;
    }
    int freeStock() const {
        for(int i=0;i<45;++i) if(!suit(~i).present()) return ~i;
        return 0;
    }
    // MNMA_gsys_info and D_00598F48 in the US BMAP overlay.
    std::array<SuitBuild,39> recipes{};
    std::array<std::array<uint8_t,4>,5> steps{};
    void readRecipes(const Bytes& overlay) {
        for(int i=0;i<39;++i) {
            size_t p=0x598be8-0x516a80+22*i;
            int dataId=half(overlay,p);
            if(dataId<893 || dataId>931) throw std::runtime_error("Invalid G System data");
            auto& b=recipes.at(dataId-893);
            b.source=SuitBuild::fromStock;
            for(int j=0;j<10;++j) b.parts[j]=half(overlay,p+2+2*j);
            if(b.parts[0]!=dataId-893) throw std::runtime_error("Invalid G System body");
        }
        for(int j=0;j<5;++j) for(int k=0;k<4;++k) steps[j][k]=overlay.at(0x598f48-0x516a80+4*j+k);
    }
    bool storeBuild(SuitBuild b,bool bodyOwned=false) {
        int n=freeStock();
        if(!n || !b.present()) return false;
        auto counts=bag.items;
        for(int j=bodyOwned?1:0;j<10;++j) if(b.parts[j]!=vacant) {
            auto& qty=counts.at(b.parts[j]);
            if(qty>=99) return false;
            ++qty;
        }
        bag.items=counts;
        b.source=SuitBuild::fromStock;
        suit(n)=b;
        return true;
    }
    // EVENT_funcM 0x7b, template 11. Unlike fabrication, the fitted
    // parts are added with the normal inventory cap, without an ECAP cost.
    int storeHyaku(const Bytes& overlay) {
        int n=freeStock();
        if(!n) return -1;
        constexpr size_t p=0x596da8-0x516a80+11*76;
        SuitBuild b;
        b.source=SuitBuild::fromStock;
        b.hp=overlay.at(p+18);
        b.attack=overlay.at(p+19);
        b.mobility=overlay.at(p+20);
        for(int i=0;i<10;++i) b.parts[i]=half(overlay,p+34+2*i);
        // GLB_CheckItemAdd excludes 609..618. There are no other sobi in this unit.
        if(half(overlay,p+22)!=609 || !b.complete() || b.parts[0]!=18 ||
           half(overlay,p+68) || half(overlay,p+72))
            throw std::runtime_error("Invalid Hyaku Shiki template");
        for(int i=1;i<6;++i) if(half(overlay,p+22+2*i)!=vacant)
            throw std::runtime_error("Unexpected Hyaku Shiki equipment");
        auto ix=Story::nameIndex(n);
        std::copy_n(overlay.begin()+p,story->suitNames[ix].size(),story->suitNames[ix].begin());
        std::copy_n(overlay.begin()+p+54,story->paint[ix].size(),story->paint[ix].begin());
        suit(n)=b;
        for(auto id:b.parts) if(id!=vacant && bag.items.at(id)<99) ++bag.items[id];
        refresh();
        return ~n;
    }
    bool assemble(unsigned id) {
        if(id<893 || id>931 || bag.items[id]<50 || !bag.items[892] ||
           (story->stage>=186 && story->stage<=188 && id!=910)) return false;
        auto b=recipes[id-893];
        unsigned cost=50;
        for(auto step:steps) if(bag.items[id]>=step[0]) {
            cost=step[0]; b.hp=step[1]; b.attack=step[2]; b.mobility=step[3];
        }
        if(!storeBuild(b)) return false;
        bag.items[id]-=uint8_t(cost); --bag.items[892];
        refresh();
        return true;
    }
    bool collectBox(const FieldObject& obj) {
        if(obj.item>=39) return bag.collect(obj.id,obj.item,obj.quantity);
        auto old=bag;
        if(!bag.collect(obj.id,obj.item,obj.quantity)) return false;
        SuitBuild b{};
        if(obj.fullSuit) b=recipes.at(obj.item);
        else { b.source=SuitBuild::fromStock; b.parts[0]=uint16_t(obj.item); }
        if(!storeBuild(b,true)) { bag=old; return false; }
        return true;
    }
    unsigned fabricatedItem=0;
    void openSystem() {
        fabricatedItem=0;
        refresh(); mode=GarageMenu; bay=Bay::Fabricate; bayCursor=bayUnit=0; feedback.clear();
    }
    bool limitedBay=false;
    bool companionAvailable(int id) const {
        switch(id) {
        case 1:return story->aeonActive();
        case 3:return story->tremmieJoined();
        case 4:return story->gavengerJoined();
        case 6:return story->liFangJoined();
        case 7:return story->reznerJoined();
        case 10:return story->vargasAvailable();
        case 9:return story->bazuliJoined();
        case 8:return story->halActive() || story->halRejoined();
        default:return false;
        }
    }
    void openGarage(bool limited=false) {
        limitedBay=limited;
        bayUnits.clear();
        auto add=[&](int n) {
            if(!suit(n).present()) {
                auto b=pilotBuild(n);
                commitTemplate(n,b,starter(global,n,&b,&story->added[n],&exclusions));
            }
            bayUnits.push_back(n);
        };
        add(0);
        if(joined() && !story->fritzAway()) add(2);
        for(int id:{1,8,3,4,6,7,9,10}) if(companionAvailable(id)) add(id);
        auto& g=story->garage;
        if(story->sniperStored() && !g.sniperSlot) {
            SuitBuild b{}; b.source=10;
            for(int i=0;i<10;++i) b.parts[i]=half(global,table(1)+124*10+82+2*i);
            int n=freeStock();
            if(storeBuild(b)) g.sniperSlot=uint16_t(-n);
        }
        if(story->gundamStored() && !g.gundamSlot) {
            int n=freeStock();
            if(storeBuild(recipes[4])) g.gundamSlot=uint16_t(-n);
        }
        for(int i=0;i<45;++i) if(suit(~i).present()) bayUnits.push_back(~i);
        refresh();
        mode=GarageMenu; bay=limited?Bay::Units:Bay::Engineer;
        engineerRow=unitRow=bayCursor=bayUnit=0; feedback.clear();
    }
    bool selectableSlot(int n,int slot) const {
        if(slot==0 || slot>=4) return true;
        int used=0;
        for(int i=0;i<slot;++i) {
            unsigned id=suit(n).parts[6+i];
            if(id==vacant) return false;
            used+=global.at(table(5)+20*half(global,item(id)+32)+1);
        }
        return used<4;
    }
    bool locked(int n,int flag) const {
        return n>=0 && (global.at(table(0)+120*n+118)&flag);
    }
    // BMAP 0056F1F0. Integrated equipment and fists stay with the parts.
    bool removableGear(unsigned id) const {
        if(id==vacant || id==0x264) return false;
        auto info=table(4)+32*half(global,item(id)+32);
        return global.at(info+14)!=5 && global.at(info+15)!=0;
    }
    bool storageWarning(int from) {
        for(auto id:profile(from).mounts) if(removableGear(id)) return true;
        for(int i=0;i<2;++i)
            if(story->owner[i]==Story::ownerCode(from) && removableGear(Story::weapon[i])) return true;
        return false;
    }
    bool exchange(int from,int to) {
        if(from<0 || from==to || locked(from,8) || locked(to,8) ||
           !suit(from).complete() || !suit(to).complete()) return false;
        auto a=snapshot(from),b=snapshot(to);
        if(to<0) {
            // SUB subtracts mounted copies from total stock. Native templates
            // are implicit until release. Assigned salvage is already counted.
            auto counts=bag.items;
            if(a.templateId()!=SuitBuild::fromStock) for(int i=0;i<4;++i) {
                if(a.detached()&(1u<<i)) continue;
                auto id=templateItem(a,i);
                if(!removableGear(id)) continue;
                if(counts.at(id)>=99) return false;
                ++counts[id];
            }
            bag.items=counts;
            a.source=SuitBuild::fromStock;
            a.leftFirst=0;
            refresh();
        }
        if(to>=0) {
            std::swap(story->layout[from],story->layout[to]);
            std::swap(story->added[from],story->added[to]);
        } else {
            story->layout[from]={};
            story->added[from]={};
        }
        assign(from,b); assign(to,a);
        auto& otherPaint=story->paint.at(Story::nameIndex(to));
        std::swap(story->paint[from],otherPaint);
        if(to<0) std::fill(otherPaint.begin()+8,otherPaint.end(),0);
        std::swap(story->suitNames.at(Story::nameIndex(from)),story->suitNames.at(Story::nameIndex(to)));
        if(to>=0) std::swap(hitPoints(from),hitPoints(to));
        else hitPoints(from)=uint16_t(profile(from).maxHp(b.hp));
        for(auto& owner:story->owner) {
            int x=Story::ownerCode(from),y=to<0?0:Story::ownerCode(to);
            if(owner && owner==x) owner=uint16_t(y);
            else if(owner && owner==y) owner=uint16_t(x);
        }
        return true;
    }
    int kindOf(unsigned id) const {
        if(id==vacant || id>=412 || !part(id)) return -1;
        return global.at(table(5)+20*half(global,item(id)+32));
    }
    bool fits(int n,int slot,unsigned id) const {
        auto& b=suit(n);
        if(locked(n,4)) return false;
        if(id==vacant) return b.parts[slotMap[slot]]!=vacant && (n<0 || slotKind[slot]>=4);
        int k=kindOf(id);
        if(k<1 || k>12 || bag.items.at(id)<=fitted(id)) return false;
        if(slot>=4) return k==slotKind[slot];
        if(k<6) return false;
        return optionFits(b,slot,id,k);
    }
    bool optionFits(const SuitBuild& b,int slot,unsigned id,int k) const {
        int space=4;
        for(int i=0;i<4;++i) {
            unsigned other=b.parts[6+i];
            if(i==slot || other==vacant) continue;
            int old=kindOf(other);
            if(k>=7 && k<=10 && (old==k || old==(k<=8?k+2:k-2))) return false;
            space-=global.at(table(5)+20*half(global,item(other)+32)+1);
        }
        return global.at(table(5)+20*half(global,item(id)+32)+1)<=space;
    }
    void adjustHp(int n,int previous,int maximum) {
        auto& hpNow=hitPoints(n);
        int h=std::min<int>(previous,hpNow);
        hpNow=uint16_t(std::clamp(h+(maximum-previous)*(h*10000/previous)/10000,0,maximum));
    }
    static void writePart(SuitBuild& b,int slot,unsigned id) {
        if(slot<4 && id==vacant) {
            for(int i=slot;i<3;++i) b.parts[6+i]=b.parts[7+i];
            b.parts[9]=vacant;
        } else b.parts[slotMap[slot]]=uint16_t(id);
    }
    // US glb_sobiJoken. The current two assignable items have no explicit
    // left/right mount override. Use the kind fallback from BMAP 0056E1C8.
    std::array<std::array<uint16_t,52>,13> exclusions{};
    struct ViewerPanel { int16_t x,y,w,h,priority; SDL_Color c[4]; };
    static_assert(sizeof(ViewerPanel)==26);
    std::array<ViewerPanel,75> viewerPanels{};
    std::array<std::string,38> colorNames;
    std::array<SDL_Color,38> swatches{};
    int paintSlot{},colorCursor{};
    static constexpr const char* paintLabels[]={"Torso","Rt Shldr","Lt Shldr","Rt Arm","Lt Arm","Legs",
        "Option 1","Option 2","Shldr Eq","Rt Equip","Lt Equip","All"};
    // TMAP 00558EB0, 005591D0, 00559270
    std::array<bool,11> paintable(int n) const {
        std::array<bool,11> enabled{};
        const auto& b=suit(n);
        for(int i=0;i<6;++i) enabled[i]=b.parts[i]!=vacant;
        for(int i=6;i<10;++i) {
            int k=kindOf(b.parts[i]);
            if(k==7 || k==9 || k==11 || k==12) enabled[6]=true;
            if(k==8 || k==10) enabled[7]=true;
        }
        if(n>=0) {
            auto ms=starter(global,n,&b,&story->added[n],&exclusions,story);
            for(int i=0;i<6;++i) {
                int p=ms.positions[i];
                if(p>=2 && p<=4 && removableGear(ms.mounts[i])) enabled[p+6]=true;
            }
        }
        return enabled;
    }
    void readExclusions(const std::filesystem::path& archive) {
        std::ifstream exe(archive.parent_path()/"SLUS_212.70",std::ios::binary);
        std::array<uint32_t,38> names{};
        exe.seekg(0x285fd0-0xff000);
        if(!exe.read(reinterpret_cast<char*>(names.data()),sizeof names)) throw std::runtime_error("Missing color names");
        auto tmap=load_asset(archive,nameMods,6).bytes;
        constexpr size_t panels=0x59ece8-0x516a80;
        if(tmap.size()<panels+sizeof viewerPanels) throw std::runtime_error("Missing garage panels");
        std::memcpy(viewerPanels.data(),tmap.data()+panels,sizeof viewerPanels);
        for(int i=0;i<38;++i) {
            char label[32]{};
            exe.seekg(std::streamoff(names[i])-0xff000);
            if(!exe.getline(label,sizeof label,0)) throw std::runtime_error("Invalid color name");
            colorNames[i]=label;
            if(i) {
                auto p=0x591b28-0x516a80+4*(i-1);
                swatches[i]={tmap.at(p),tmap.at(p+1),tmap.at(p+2),255};
            }
        }
        exe.seekg(0x3b85a0-0x100000+0x1000);
        if(!exe.read(reinterpret_cast<char*>(boardSizes.data()),sizeof boardSizes))
            throw std::runtime_error("Missing equipment board sizes");
        exe.seekg(0x3b8058-0x100000+0x1000);
        if(!exe.read(reinterpret_cast<char*>(exclusions.data()),sizeof exclusions))
            throw std::runtime_error("Missing equipment restrictions");
    }
    bool armConflict(unsigned gear,unsigned arm,int position=-1) const {
        if(arm==vacant) return false;
        unsigned info=table(4)+32*half(global,item(gear)+32);
        int kind=global.at(info+14);
        int hand=position==3?0:position==4?1:kind<2?0:kind==4?1:-1;
        if(hand<0 || kindOf(arm)!=2+hand) return false;
        unsigned flags=wordAt(global,info+16);
        constexpr int bits[]={1,3,5,7,9,10,11,12,13,14,15,16,17};
        for(int i=0;i<13;++i) if(flags&(1u<<bits[i])) {
            auto& row=exclusions[i];
            if(std::find(row.begin(),row.end(),arm)!=row.end()) return true;
        }
        return false;
    }
    unsigned conflicts(int n,unsigned arm) const {
        unsigned mask=0;
        if(n>=0) for(int i=0;i<2;++i)
            if(story->owner[i]==Story::ownerCode(n) && armConflict(Story::weapon[i],arm)) mask|=1u<<i;
        if(n>=0 && arm!=vacant && (kindOf(arm)==2 || kindOf(arm)==3)) {
            const auto& b=suit(n);
            if(b.present() && b.templateId()!=SuitBuild::fromStock) {
                auto original=starter(global,b.templateId());
                for(int i=0;i<4;++i) {
                    auto gear=templateItem(b,i);
                    if(gear!=vacant && !(b.detached()&(1u<<i)) &&
                       armConflict(gear,arm,original.positions[i])) mask|=4u<<i;
                }
            }
        }
        if(n>=0) for(int i=0;i<6;++i) {
            auto& mount=story->added[n][i];
            if(mount.item && armConflict(mount.item,arm,mount.position)) mask|=64u<<i;
        }
        return mask;
    }
    unsigned templateItem(const SuitBuild& b,int i) const {
        return half(global,table(1)+124*b.templateId()+36+4*i);
    }
    // BMAP 0056E1C8 supplies the removal list to TownNaibu_GetPartsHenkaryo.
    // Stage the same per-copy removals for both the preview and the purchase.
    struct PartPlan { SuitBuild build; Story::Loadout added; unsigned detach; };
    PartPlan planPart(int n,int slot,unsigned id) const {
        PartPlan plan{snapshot(n),n<0?Story::Loadout{}:story->added[n],conflicts(n,id)};
        for(int i=0;i<6;++i) if(plan.detach&(64u<<i)) plan.added[i]={};
        plan.build.detach((plan.detach>>2)&15);
        writePart(plan.build,slot,id);
        // BMAP retains the unchanged arm's integrated mount before adding
        // the new one. Stock records have no mounted equipment.
        if(n>=0 && (slot==6 || slot==7)) {
            auto integrated=[&](int side) {
                auto part=plan.build.parts[side];
                return part!=vacant && half(global,table(5)+20*half(global,item(part)+32)+14)!=vacant;
            };
            plan.build.leftFirst=slot==6 && integrated(3) && integrated(4);
        }
        return plan;
    }
    // Rebuild both the editable profile and the final mounted suit before
    // changing ownership. Quick copies stay separate in the editor.
    bool previewPart(int n,const PartPlan& plan,Starter& editable,Starter& mounted) const {
        try {
            editable=starter(global,n<0?0:n,&plan.build,&plan.added,&exclusions);
            mounted=editable;
            if(n>=0) {
                auto pending=*story;
                for(int i=0;i<2;++i) if(plan.detach&(1u<<i)) pending.owner[i]=0;
                if(pending.owner[0]==Story::ownerCode(n) || pending.owner[1]==Story::ownerCode(n))
                    mounted=starter(global,n,&plan.build,&plan.added,&exclusions,&pending);
            }
            return true;
        } catch(const std::runtime_error&) { return false; }
          catch(const std::out_of_range&) { return false; }
    }
    bool changePart(int n,int slot,unsigned id,bool force=false) {
        if(!fits(n,slot,id)) return false;
        auto plan=planPart(n,slot,id);
        auto& [b,added,detach]=plan;
        if(detach && !force) return false;
        // The native bag already counts assigned salvage, but template gear
        // first becomes a bag item on removal. Stage both copies atomically.
        auto counts=bag.items;
        for(int i=0;i<4;++i) if(detach&(4u<<i)) {
            auto& qty=counts.at(templateItem(b,i));
            if(qty>=99) return false;
            ++qty;
        }
        Starter editable{},mounted{};
        if(n>=0 && !previewPart(n,plan,editable,mounted)) return false;
        if(n>=0) for(int i=0;i<6;++i) if(detach&(1u<<i)) story->layout[n][(i+4)%6]=0;
        if(n>=0) story->added[n]=added;
        int old=n<0?0:profile(n).maxHp(b.hp);
        if(n<0) suit(n)=b;
        else {
            commitPilot(n,b,editable);
            adjustHp(n,old,profile(n).maxHp(b.hp));
        }
        for(int i=0;i<2;++i) if(detach&(1u<<i)) story->owner[i]=0;
        if(detach>>2) { bag.items=counts; refresh(); }
        return true;
    }
    // US BMAP 0056E680. Stage the strip and refit so an incomplete
    // intermediate suit never reaches the battle or save code.
    bool autoSet(int n) {
        if(locked(n,4)) return false;
        auto b=snapshot(n);
        auto counts=bag.items;
        if(n>=0 && b.templateId()!=SuitBuild::fromStock) {
            for(int i=3;i>=0;--i) {
                if(b.detached()&(1u<<i)) continue;
                auto gear=templateItem(b,i);
                if(!removableGear(gear)) continue;
                if(counts.at(gear)>=99) return false;
                ++counts[gear];
                b.detach(1u<<i);
            }
        }
        auto available=[&](unsigned id) {
            auto copies=[&](const SuitBuild& x){return int(std::count(x.parts.begin(),x.parts.end(),id));};
            return counts.at(id)>fitted(id)-copies(suit(n))+copies(b);
        };
        auto info=[&](unsigned id){return table(5)+20*half(global,item(id)+32);};
        auto stat=[&](unsigned id,int offset){return id==vacant?0:int(int16_t(half(global,info(id)+offset)));};
        auto score=[&](unsigned id){return stat(id,2)+stat(id,6)+stat(id,8)+stat(id,10)+stat(id,12);};
        int maximum=n<0?0:profile(n).maxHp(b.hp);
        int hp=n<0?0:std::min<int>(hitPoints(n),maximum);
        auto put=[&](int slot,unsigned id) {
            int delta=stat(id,2)-stat(b.parts[slotMap[slot]],2);
            if(maximum>0) hp+=delta*(hp*10000/maximum)/10000;
            maximum+=delta;
            writePart(b,slot,id);
        };
        b.leftFirst=0;
        for(int slot=8;slot>=0;--slot) put(slot,vacant);
        for(int slot:{8,6,7,4,5}) {
            unsigned best=vacant;
            for(auto id:order) if(kindOf(id)==slotKind[slot] && available(id)) {
                if(best==vacant || score(id)>score(best) ||
                   (score(id)==score(best) && int32_t(wordAt(global,item(id)+36))>int32_t(wordAt(global,item(best)+36))))
                    best=id;
            }
            if(best!=vacant) put(slot,best);
        }
        for(int slot=0;slot<4;++slot) {
            int best=-1000000;
            for(auto id:order) {
                int k=kindOf(id);
                if(k<6 || !available(id)) continue;
                int value=score(id)+50*int8_t(global.at(info(id)+4));
                if(value>best && optionFits(b,slot,id,k)) {
                    put(slot,id);
                    best=value;
                }
            }
        }
        if(n<0) { suit(n)=b; return true; }
        if(!b.complete()) return false;
        Starter ms;
        try { ms=starter(global,n,&b,nullptr,&exclusions); }
        catch(const std::exception&) { return false; }
        commitPilot(n,b,ms);
        hitPoints(n)=uint16_t(std::clamp(hp,0,ms.maxHp(b.hp)));
        story->added[n]={};
        story->layout[n]={};
        for(auto& owner:story->owner) if(owner==Story::ownerCode(n)) owner=0;
        bag.items=counts;
        refresh();
        return true;
    }
    int price(int n,int track) const {
        constexpr int rates[]={2,3,4,6,8,10,12,16};
        auto b=snapshot(n);
        int level=track==0?b.hp:track==1?b.attack:b.mobility;
        int base=int(wordAt(global,item(b.parts[0])+36));
        return base<0 || level>=8 || b.hp+b.attack+b.mobility>=24?-1:base*rates[level]/40;
    }
    bool improve(int n,int track) {
        int cost=price(n,track);
        if(cost<0 || story->credits<unsigned(cost)) return false;
        auto b=snapshot(n);
        int old=n<0?0:profile(n).maxHp(b.hp);
        if(track==0) ++b.hp; else ++(track==1?b.attack:b.mobility);
        assign(n,b);
        if(n>=0 && !track) adjustHp(n,old,profile(n).maxHp(b.hp));
        story->credits-=cost;
        return true;
    }
    using BayRows=std::vector<std::pair<int,std::string>>;
    BayRows garageRows() const {
        BayRows rows;
        auto label=[&](int n){return pilotLabel(n)+"  /  "+suitLabel(n,suit(n).parts[0]);};
        if(bay==Bay::Fabricate) {
            for(unsigned id:order) if(id>=893 && id<=931)
            {
                int cost=50;
                for(auto step:steps) if(bag.items[id]>=step[0]) cost=step[0];
                rows.emplace_back(id,name(id)+"   "+std::to_string(bag.items[id])+" / "+std::to_string(cost));
            }
        } else if(bay==Bay::Engineer) {
            for(int i=0;i<6;++i) rows.emplace_back(commandsMS[i],engineerLabels[i]);
        } else if(bay==Bay::Units || bay==Bay::Exchange) {
            for(int n:bayUnits) {
                if(bay==Bay::Units && !limitedBay && engineerRow==4 && n<0) continue;
                if(bay==Bay::Exchange && (n==bayUnit || locked(n,8) || !suit(n).complete())) continue;
                rows.emplace_back(n,label(n));
            }
        } else if(bay==Bay::Actions) {
            rows.emplace_back(0,"Change parts");
            if(!limitedBay) rows.emplace_back(1,"Upgrade");
            if(bayUnit>=0) rows.emplace_back(2,"Change Mobile Suit");
            rows.emplace_back(4,"Change Color");
            rows.emplace_back(3,"Change Name");
        } else if(bay==Bay::Paint) {
            auto enabled=paintable(bayUnit);
            auto& colors=story->paint.at(Story::nameIndex(bayUnit));
            for(int i=0;i<11;++i)
                rows.emplace_back(i,std::string(paintLabels[i])+"   "+(enabled[i]?colorNames.at(colors[i]):"------"));
            rows.emplace_back(11,"All   Change all part colors");
        } else if(bay==Bay::Colors) {
            for(int i=0;i<38;++i) rows.emplace_back(i,colorNames[i]);
        } else if(bay==Bay::Slots) {
            for(int i=0;i<9;++i) {
                auto id=suit(bayUnit).parts[slotMap[i]];
                rows.emplace_back(i,std::string(slotName[i])+"  /  "+(id==vacant?"-":name(id)));
            }
        } else if(bay==Bay::Parts) {
            if(fits(bayUnit,baySlot,vacant)) rows.emplace_back(vacant,"Remove");
            for(auto id:order) if(fits(bayUnit,baySlot,id))
                rows.emplace_back(id,name(id)+"  x"+std::to_string(bag.items[id]-fitted(id)));
        } else if(bay==Bay::AutoSet) {
            rows.emplace_back(0,"Proceed with Auto Set");
            rows.emplace_back(1,"Cancel");
        } else if(bay==Bay::Upgrade) {
            auto b=snapshot(bayUnit);
            for(int i=0;i<3;++i) {
                int cost=price(bayUnit,i);
                rows.emplace_back(i,std::string(trackName[i])+"   Lv "+std::to_string(i==0?b.hp:i==1?b.attack:b.mobility)+
                                  (cost<0?"   MAX":"   "+std::to_string(cost)+" G"));
            }
        } else {
            if(bay==Bay::Conflict) {
                // BMAP enumerates the six physical mounts in order.
                auto ms=starter(global,bayUnit,&suit(bayUnit),&story->added[bayUnit],&exclusions,story);
                for(int i=0;i<6;++i) {
                    int key=ms.mountKeys[i];
                    if(key>=12 || !armConflict(ms.mounts[i],bayPending,ms.positions[i])) continue;
                    rows.emplace_back(key<4?key+2:key<6?key-4:key,name(ms.mounts[i]));
                }
                return rows;
            }
            rows.emplace_back(0,"Cancel");
            rows.emplace_back(1,"Confirm");
        }
        return rows;
    }
    int prevRow{};
    std::string pendingLabel;
    void garageInput(int step,bool ok,bool back,bool automatic=false) {
        if(bay==Bay::Paint || bay==Bay::Colors) {
            int count=bay==Bay::Paint?12:38;
            if(step) { bayCursor=(bayCursor+count+step)%count; sound::play(0xfc); }
            if(!ok && !back) return;
            if(bay==Bay::Colors) {
                colorCursor=bayCursor;
                if(ok && !back) {
                    auto enabled=paintable(bayUnit);
                    auto& colors=story->paint.at(Story::nameIndex(bayUnit));
                    for(int i=0;i<11;++i) if((paintSlot==11 || paintSlot==i) && enabled[i])
                        colors[i]=uint8_t(colorCursor);
                }
                bay=Bay::Paint; bayCursor=paintSlot;
            } else if(back) { returnToList(); }
            else if(bayCursor==11 || paintable(bayUnit)[bayCursor]) {
                paintSlot=bayCursor; bay=Bay::Colors; bayCursor=colorCursor;
            } else { feedback="Cannot change this color."; sound::play(0xff); return; }
            sound::play(back?0xfe:0xfd);
            return;
        }
        if(bay==Bay::Slots && automatic) {
            baySlot=bayCursor; bay=Bay::AutoSet; bayCursor=0;
            sound::play(0xfd);
            return;
        }
        if(bay==Bay::AutoSet && (back || ok)) {
            bool apply=!back && bayCursor==0;
            if(apply && !autoSet(bayUnit)) feedback="Unable to apply Auto Set.";
            bay=Bay::Slots; bayCursor=baySlot;
            sound::play(!apply?0xfe:feedback.empty()?0x45:0xff);
            return;
        }
        auto rows=garageRows();
        // BMAP 00569278 state 6 accepts either dismissal code after the
        // conflict notice. Backing out of the list before selection is safe.
        if(bay==Bay::Conflict) {
            if(!ok && !back) return;
            bool changed=changePart(bayUnit,baySlot,bayPending,true);
            if(!changed) feedback="Unable to return equipment to inventory.";
            bay=Bay::Slots; bayCursor=baySlot;
            sound::play(changed?0x45:0xff);
            return;
        }
        if(back || (ok && bay==Bay::Confirm && bayCursor==(returnBay==Bay::Upgrade?1:0))) {
            sound::play(0xfe);
            if(bay==Bay::Units && !limitedBay) { bay=Bay::Engineer; bayCursor=engineerRow; return; }
            if(bay==Bay::Engineer || bay==Bay::Units || bay==Bay::Fabricate) { mode=Closed; return; }
            if(!limitedBay && (bay==Bay::Slots || bay==Bay::Upgrade || bay==Bay::Exchange)) { returnToList(); return; }
            if(bay==Bay::Confirm) { bay=returnBay; bayCursor=prevRow; return; }
            if(bay==Bay::Parts) { bay=Bay::Slots; bayCursor=baySlot; return; }
            if(bay==Bay::Actions) {
                bay=Bay::Units;
                bayCursor=int(std::find(bayUnits.begin(),bayUnits.end(),bayUnit)-bayUnits.begin());
            } else {
                bayCursor=bay==Bay::Upgrade?1:bay==Bay::Exchange?(limitedBay?1:2):0;
                bay=Bay::Actions;
            }
            return;
        }
        if(rows.empty()) return;
        int count=int(rows.size());
        if(step) {
            do {
                bayCursor=(bayCursor+count+step)%count;
            } while(bay==Bay::Slots && !selectableSlot(bayUnit,bayCursor));
            sound::play(0xfc);
        }
        if(!ok) return;
        auto [value,label]=rows.at(bayCursor);
        if(bay==Bay::Engineer) {
            if(value==5) { mode=Closed; return; }
            engineerRow=bayCursor; bay=Bay::Units; bayCursor=0; sound::play(0xfd); return;
        }
        if(bay==Bay::Units && !limitedBay) {
            bayUnit=value; unitRow=bayCursor; value=commandsMS[engineerRow];
        }
        if(bay==Bay::Units && limitedBay) { bayUnit=value; bay=Bay::Actions; }
        else if(bay==Bay::Actions || bay==Bay::Units) {
            viewerAngle=0;
            if(((value==0 || value==3 || value==4) && locked(bayUnit,4)) || (value==2 && locked(bayUnit,8))) {
                feedback="This pilot cannot change that."; sound::play(0xff); return;
            }
            if(value==4) {
                prevRow=bayCursor; bay=Bay::Paint; bayCursor=0;
                sound::play(0xfd);
                return;
            }
            if(value==3) {
                if(!suitEditor) suitEditor.emplace(r,nameArchive,nameMods);
                auto body=suit(bayUnit).parts[0];
                suitPortrait=hud_texture(r,read_picture(load_asset(nameArchive,nameMods,451+body).bytes,false));
                suitEditor->resetSuit(suitLabel(bayUnit,suit(bayUnit).parts[0]));
                prevRow=bayCursor; bay=Bay::Rename;
                sound::play(0xfd);
                return;
            }
            bay=value==0?Bay::Slots:value==1?Bay::Upgrade:Bay::Exchange;
        } else if(bay==Bay::Slots) { baySlot=value; bay=Bay::Parts; }
        else if(bay==Bay::Parts) {
            if(conflicts(bayUnit,value)) {
                bayPending=value; bay=Bay::Conflict; bayCursor=0; sound::play(0xff);
            } else {
                bool changed=changePart(bayUnit,baySlot,value);
                bay=Bay::Slots; bayCursor=baySlot; sound::play(changed?0x45:0xff);
            }
            return;
        }
        else if(bay==Bay::Exchange && (value>=0 || !storageWarning(bayUnit))) {
            bool changed=exchange(bayUnit,value);
            bay=limitedBay?Bay::Actions:Bay::Units; bayCursor=limitedBay?1:unitRow;
            if(!changed) feedback="Unable to apply change.";
            sound::play(changed?0x45:0xff);
            return;
        }
        else if(bay==Bay::Confirm) {
            if(returnBay==Bay::Fabricate) {
                bool built=assemble(bayPending);
                if(built) fabricatedItem=bayPending;
                bay=Bay::Fabricate; bayCursor=0;
                feedback=built?"Mobile Suit added to storage.":"Unable to create Mobile Suit.";
                sound::play(built?0x45:0xff);
                return;
            }
            bool changed=returnBay==Bay::Exchange?exchange(bayUnit,bayPending):improve(bayUnit,bayPending);
            bay=returnBay==Bay::Exchange?(limitedBay?Bay::Actions:Bay::Units):Bay::Upgrade;
            bayCursor=bay==Bay::Upgrade?prevRow:(limitedBay?1:unitRow);
            sound::play(changed?0x45:0xff);
            if(!changed) feedback="Unable to apply change.";
            return;
        } else {
            if(bay==Bay::Fabricate && (bag.items[value]<50 || !bag.items[892] || !freeStock())) {
                feedback=!freeStock()?"Storage full.":"Requires 50 data and one ECAP (L).";
                sound::play(0xff); return;
            }
            if(bay==Bay::Upgrade) {
                int cost=price(bayUnit,value);
                if(cost<0 || unsigned(cost)>story->credits) {
                    feedback=cost<0?"Already at maximum.":"Not enough G."; sound::play(0xff); return;
                }
            }
            pendingLabel=label; bayPending=value; prevRow=bayCursor; returnBay=bay; bay=Bay::Confirm;
        }
        bayCursor=0;
        sound::play(0xfd);
    }
    // TMAP MSDispWindow and MakeMS. Cache geometry until the visible loadout changes.
    float viewerAngle{};
    std::unique_ptr<SDL_Gamepad,decltype(&SDL_CloseGamepad)> viewerPad{nullptr,SDL_CloseGamepad};
    bool triedPad{};
    void rotateViewer(float dt) {
        if(!triedPad) {
            triedPad=true;
            if(SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
                int count=0;
                auto ids=SDL_GetGamepads(&count);
                if(count) viewerPad.reset(SDL_OpenGamepad(ids[0]));
                SDL_free(ids);
            }
        }
        auto keys=prefs::held(SDL_GetKeyboardState(nullptr));
        float axis=float(int(keys[SDL_SCANCODE_L])-int(keys[SDL_SCANCODE_J]));
        if(!axis && viewerPad && SDL_GetKeyboardFocus() != nullptr) {
            int raw=SDL_GetGamepadAxis(viewerPad.get(),SDL_GAMEPAD_AXIS_RIGHTX);
            if(std::abs(raw)>4096) axis=raw/32768.f;
        }
        // 005740D8, four degrees per 30 Hz update at full deflection.
        viewerAngle=std::fmod(viewerAngle+120.f*dt*axis,360.f);
    }
    unsigned viewerVersion{};
    HudTexture viewerTarget{nullptr,SDL_DestroyTexture};
    std::unique_ptr<GpuField> viewerGpu;
    std::unique_ptr<Room> viewerRoom;
    SuitBuild viewedBuild{};
    SuitExtras viewedExtras{};
    Story::Paint viewedPaint{};
    bool engineerOverlay() const {
        return mode==GarageMenu && !limitedBay && (bay==Bay::Engineer || bay==Bay::Units ||
            bay==Bay::Exchange || (bay==Bay::Confirm && returnBay==Bay::Exchange));
    }
    void garageBox(float x,float y,float w,float h) {
        // Keep the field visible through the fill. Only the rim is opaque.
        fill(x,y,w,2,{15,34,79,240}); fill(x,y+h-2,w,2,{15,34,79,240});
        fill(x,y+2,2,h-4,{15,34,79,240}); fill(x+w-2,y+2,2,h-4,{15,34,79,240});
        garageGradient(x+2,y+2,w-4,h-4,{0,17,40,201},{1,25,62,201});
    }
    void garageGradient(float x,float y,float w,float h,SDL_Color left,SDL_Color right) {
        auto d=rect(x,y,w,h);
        SDL_Vertex v[4]{};
        for(int j=0;j<4;++j) {
            auto c=j<2?left:right;
            v[j].position={d.x+(j>=2?d.w:0),d.y+(j%2?d.h:0)};
            v[j].color={c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
        }
        constexpr int idx[]{0,1,2,2,1,3};
        check(SDL_RenderGeometry(r,nullptr,v,4,idx,6));
    }
    void garageTitle(float x,float y,float width) {
        garageGradient(x,y,width,22,{5,62,135,255},{5,117,194,255});
    }
    void garageSelection(float x,float y,float w,float h) {
        // TMAP 0056FC60 ramps 0..100 and back in VSync intervals.
        int phase=int(SDL_GetTicks()*60/1000%200);
        int blink=100-std::abs(phase-100);
        if(SDL_getenv("MSSAGA_SMOKE_SHOTS")) blink=0;
        if((bay==Bay::Confirm || bay==Bay::Parts || bay==Bay::Colors) && x<65) blink=50;
        auto a=Uint8(24+blink*13/10);
        garageGradient(x,y,w,h,{14,62,243,a},{73,96,230,a});
    }
    void drawEngineer() {
        check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
        int action=bay==Bay::Engineer?bayCursor:engineerRow;
        constexpr const char* headings[]={"Upgrade a Mobile Suit","Change parts for a Mobile Suit",
            "Change color of a Mobile Suit","Change Mobile Suit name","Assign pilot to a different Mobile Suit","Cancel"};
        fill(-inset/hudX,10,fieldWidth/hudX,33,{3,9,20,195});
        text(16,14,headings[action],white,9,22);
        garageBox(16,56,168,180);
        for(int i=0;i<6;++i) {
            float y=65+28.f*i;
            if(action==i) fill(20,y-2,160,24,{38,64,144,190});
            text(26,y,engineerLabels[i],bay==Bay::Engineer?white:dim,8,22);
        }
        bool switching=bay==Bay::Exchange || bay==Bay::Confirm;
        if(bay==Bay::Engineer) {
            garageBox(312,56,190,32);
            text(318,62,"Credit",gold);
            text(392,60,std::to_string(story->credits)+" Ct",white,10,22);
        } else {
            auto rows=garageRows();
            if(bay==Bay::Confirm) {
                garageBox(202,80,302,116);
                text(211,87,"Return equipment to inventory?",white,8,20);
                for(int i=0;i<2;++i) text(220,118+i*27,rows[i].second,i==bayCursor?gold:white);
            } else {
                int first=std::max(0,bayCursor-7);
                garageBox(216,54,288,48+26*std::min<int>(8,rows.size()));
                garageTitle(222,61,276);
                text(238,62,action==4 && !switching?"Pilot":"MS List");
                for(int i=first;i<int(rows.size()) && i<first+8;++i) {
                    int n=rows[i].first;
                    auto b=snapshot(n);
                    float y=97+24.f*(i-first);
                    if(i==bayCursor) fill(220,y-2,278,23,{33,62,145,195});
                    text(223,y,std::to_string(i+1));
                    auto label=suitLabel(n,b.parts[0]);
                    if(action==4 && !switching) {
                        text(244,y,pilotLabel(n)); text(360,y,label);
                    } else {
                        text(246,y,label,white,9,19);
                        text(412,y,"L "+std::to_string(b.hp+b.attack+b.mobility));
                    }
                }
            }
        }
        garageBox(40,305,432,124);
        text(50,316,"Engineer:",sky,9,20);
        std::string msg=bay==Bay::Engineer?"Welcome.":switching?"Choose the Mobile Suit to switch to.":
            action==4?"Which pilot do you want to switch?":"Which Mobile Suit do you want to";
        if(!feedback.empty()) msg=feedback;
        constexpr const char* verbs[]={"upgrade","change parts on","paint","rename"};
        if(action<4 && bay==Bay::Units && feedback.empty()) msg+=" "+std::string(verbs[action]);
        text(59,344,msg,white,8,22);
        check(SDL_SetTextureColorMod(font,255,255,255));
    }
    void drawSuit(const SuitBuild& b,const Story::Paint& colors,const Starter* ms) {
        using namespace DirectX;
        auto extras=suitExtras(global,b.parts.data()+6,bayUnit<0?nullptr:ms);
        if(!viewerRoom || b!=viewedBuild || extras!=viewedExtras || colors!=viewedPaint) {
            auto room=std::make_unique<Room>(load_garage(nameArchive,nameMods,b,colors,extras));
            room->worldCell=int(++viewerVersion);
            viewerRoom=std::move(room);
            viewedBuild=b; viewedPaint=colors; viewedExtras=extras;
        }
        auto& room=*viewerRoom;
        auto& clip=room.clips[0];
        std::vector<XMMATRIX> matrices(room.rig.size());
        auto root=XMMatrixRotationY(XMConvertToRadians(viewerAngle-8.f))*XMMatrixRotationX(-.050234f)*
                  XMMatrixTranslation(5.42945f,-5.87855f,-28.4568f);
        for(size_t i=0;i<room.rig.size();++i) {
            auto bone=room.rig[i];
            auto local=XMMatrixIdentity();
            if(bone.track>=0) {
                auto& k=clip.tracks.at(bone.track).front();
                local=XMMatrixRotationQuaternion(XMVectorSet(k.q[0],k.q[1],k.q[2],k.q[3]))*
                      XMMatrixTranslation(k.p.x,k.p.y,k.p.z);
            }
            matrices[i]=local*(bone.parent<0?root:matrices.at(bone.parent));
        }
        if(!viewerGpu) {
            if(std::strcmp(SDL_GetRendererName(r),"direct3d11")!=0) {
                drawSoftwareSuit(room,matrices);
                return;
            }
            int h=prefs::current.height;
            viewerTarget.reset(SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,h*4/3,h));
            check(bool(viewerTarget));
            check(SDL_SetTextureBlendMode(viewerTarget.get(),SDL_BLENDMODE_BLEND));
            viewerGpu=std::make_unique<GpuField>(r,viewerTarget.get());
        }
        float focal=256.f/std::tan(XMConvertToRadians(39.598f)*.5f);
        viewerGpu->draw(r,room,{},0,0,focal,1,100,matrices,0,false);
        auto dst=rect(0,0,512,448);
        check(SDL_RenderTexture(r,viewerTarget.get(),nullptr,&dst));
    }
    void drawSoftwareSuit(const Room& room,const std::vector<DirectX::XMMATRIX>& pose) {
        using namespace DirectX;
        struct FaceView { SDL_Vertex v[3]; float depth; unsigned texture; };
        std::vector<FaceView> faces;
        std::vector<HudTexture> textures;
        for(auto& atlas:room.textures) textures.push_back(hud_texture(r,atlas));
        for(auto& part:room.suit) for(auto& t:part.triangles) {
            FaceView f{}; f.texture=t.texture;
            int i=0;
            for(auto p:{t.a,t.b,t.c}) {
                XMFLOAT3 v;
                XMStoreFloat3(&v,XMVector3TransformCoord(XMVectorSet(p.p.x,p.p.y,p.p.z,1),pose.at(part.bone)));
                float scale=256.f/std::tan(XMConvertToRadians(39.598f)*.5f)/-v.z;
                f.v[i++]={{inset+320+hudX*scale*v.x,240-hudX*scale*v.y},{.88f,.88f,.88f,1},
                    {std::clamp(p.u,0.f,1.f),std::clamp(p.v,0.f,1.f)}};
                f.depth+=v.z;
            }
            faces.push_back(f);
        }
        std::stable_sort(faces.begin(),faces.end(),[](auto& a,auto& b){return a.depth<b.depth;});
        for(auto& f:faces) check(SDL_RenderGeometry(r,textures.at(f.texture).get(),f.v,3,nullptr,0));
    }
    bool viewingSuit() const {
        return mode==GarageMenu && (bay==Bay::Paint || bay==Bay::Colors || bay==Bay::Slots ||
            bay==Bay::Parts || bay==Bay::Upgrade || bay==Bay::Conflict || bay==Bay::AutoSet ||
            (bay==Bay::Confirm && returnBay==Bay::Upgrade));
    }
    void drawViewer(std::string& help) {
        int n=bayUnit;
        auto b=snapshot(n);
        auto rows=garageRows();
        auto colors=story->paint.at(Story::nameIndex(n));
        std::optional<Starter> ms,projected;
        // The picker previews stat changes and keeps the current suit on screen.
        if(bay==Bay::Parts && !rows.empty()) {
            auto plan=planPart(n,baySlot,rows[bayCursor].first);
            Starter editable{},mounted{};
            if(n<0) {
                if(plan.build.complete()) projected=starter(global,0,&plan.build);
            } else if(previewPart(n,plan,editable,mounted)) projected=mounted;
        }
        if(n>=0 && !ms) ms=starter(global,n,&b,&story->added[n],&exclusions,story);
        if(n<0 && b.complete()) ms=starter(global,0,&b);
        fill(-inset/hudX,0,fieldWidth/hudX,448,{8,15,12,255});
        for(auto& p:viewerPanels) {
            auto d=rect(p.x,p.y,p.w,p.h);
            SDL_Vertex v[4]{};
            for(int j=0;j<4;++j) {
                // MSDispWindow_Open orders corners TL, TR, BR, BL as 0,3,2,1.
                auto c=p.c[j<2?j:5-j];
                v[j].position={d.x+(j>=2?d.w:0),d.y+(j%2?d.h:0)};
                v[j].color={c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
            }
            constexpr int idx[]{0,1,2,2,1,3};
            check(SDL_RenderGeometry(r,nullptr,v,4,idx,6));
        }
        drawSuit(b,colors,ms?&*ms:nullptr);
        bool painting=bay==Bay::Paint || bay==Bay::Colors;
        bool upgrading=bay==Bay::Upgrade || bay==Bay::Confirm;
        if(painting) {
            int slot=bay==Bay::Colors?paintSlot:bayCursor;
            auto enabled=paintable(n);
            garageBox(8,76,256,315);
            for(int i=0;i<12;++i) {
                float y=89+24.f*i;
                if(i==slot) garageSelection(13,y-1,242,20);
                text(18,y,paintLabels[i],white,7,18);
                if(i<11 && !enabled[i]) {
                    for(int j=0;j<5;++j) fill(91+15*j,y+8,12,1,{205,215,225,240});
                } else text(89,y,i==11?"Change all part colors":colorNames.at(colors[i]),white,7,18);
            }
            if(bay==Bay::Colors) {
                garageBox(64,86,244,298);
                int first=std::max(0,bayCursor-11);
                for(int i=first;i<int(rows.size()) && i<first+12;++i) {
                    float y=92+24.f*(i-first);
                    if(i==bayCursor) garageSelection(68,y,180,20);
                    text(74,y,rows[i].second,white,7,18);
                    if(i) fill(254,y+2,32,16,swatches[i]);
                }
                fill(292,92,12,284,{136,136,140,255});
                fill(294,94,8,280,{8,10,13,255});
                fill(296,96+194.f*first/(rows.size()-12),4,82,{140,140,144,255});
            }
            constexpr const char* targets[]={"head and torso","right shoulder","left shoulder","right arm","left arm",
                "legs","Option 1","Option 2","shoulder equipment","right arm equipment","left arm equipment"};
            help=slot==11?"Change all part colors":std::string("Change color of ")+targets[slot];
        } else if(upgrading) {
            int track=bay==Bay::Confirm?bayPending:bayCursor;
            constexpr const char* title[]={"Upgrade Durability","Upgrade Attack","Upgrade Mobility"};
            constexpr const char* label[]={"Durability UP","Attack UP","Mobility UP"};
            constexpr const char* abbrev[]={"DUR+","ATK+","MOB+"};
            int levels[]={b.hp,b.attack,b.mobility};
            help=title[track];
            garageBox(8,56,246,75); garageBox(8,140,246,116);
            garageBox(312,56,190,32);
            text(317,64,"Credit",gold);
            auto credit=std::to_string(story->credits);
            text(477.f-17*credit.size(),59,credit,white,17,22); text(484,64,"Ct",gold);
            fill(73,58,2,71,{11,34,75,255});
            text(16,66,"Mod Lvl",{255,106,0,255},7,17);
            text(34,98,std::to_string(b.hp+b.attack+b.mobility),white,17,23);
            for(int i=0;i<3;++i) {
                text(82,59+i*24,abbrev[i],gold,7,16);
                for(int j=0;j<8;++j) {
                    fill(154+12*j,60+24*i,8,18,{0,0,0,255});
                    fill(155+12*j,61+24*i,6,17,j<levels[i]?SDL_Color{0,175,85,255}:SDL_Color{19,20,22,255});
                }
                int cost=price(n,i);
                float y=155+32*i;
                if(track==i) garageSelection(12,y-2,238,26);
                SDL_Color ink=cost<0 || unsigned(cost)>story->credits?SDL_Color{142,142,142,255}:white;
                text(14,y,label[i],ink,8,22);
                auto priceLabel=cost<0?std::string("MAX"):std::to_string(cost)+" Ct";
                text(232.f-8*priceLabel.size(),y,priceLabel,ink,8,22);
            }
        } else {
            constexpr const char* shortNames[]={"OPT","OPT","OPT","OPT","R-SLD","L-SLD","R-ARM","L-ARM","LEGS"};
            int slot=bay==Bay::Slots?bayCursor:baySlot;
            constexpr const char* partTargets[]={"Right Shoulder","Left Shoulder","Right Arm","Left Arm","Leg"};
            help=slot<4?"Change Option parts":std::string("Change ")+partTargets[slot-4]+" parts";
            garageBox(8,56,247,244);
            garageTitle(10,58,243);
            text(16,60,"BODY",white,7,18); text(74,60,name(b.parts[0]),white,7,18);
            fill(58,58,2,240,{2,21,57,245});
            int used=0;
            for(int i=0;i<9;++i) {
                int id=b.parts[slotMap[i]];
                float y=i<4?82+24*used:178+24*(i-4);
                int units=i>=4?1:id==vacant?4-used:global.at(table(5)+20*half(global,item(id)+32)+1);
                if(i==slot && units>0) garageSelection(60,y,193,24*units-2);
                if(i<4 && id==vacant) continue;
                if(i>=4) {
                    fill(10,y,48,22,{5,63,136,255});
                    fill(10,y-2,243,2,{12,34,80,255});
                    text(16,y+2,shortNames[i],white,7,18);
                } else used+=units;
                if(id!=vacant) text(64,y+2,name(id),white,7,18);
            }
            fill(10,82,48,94,{5,63,136,255});
            text(18,109,"OPT",white,7,18);
            text(11,134,"["+std::to_string(used)+"/4]",white,8,18);
            if(bay==Bay::Parts) {
                int first=std::max(0,bayCursor-9);
                garageBox(256,56,248,30+24*std::clamp(int(rows.size()),1,10));
                for(int i=first;i<int(rows.size()) && i<first+10;++i) {
                    float y=72+24*(i-first);
                    if(i==bayCursor) garageSelection(263,y,230,22);
                    int id=rows[i].first;
                    text(286,y,id==vacant?"Remove Part":name(id),white,7,18);
                    if(id!=vacant) text(476,y,std::to_string(bag.items[id]-fitted(id)),white,7,18);
                }
                if(rows.empty()) text(275,72,"No available matches.");
                help=rows.empty() || rows[bayCursor].first==vacant?"":desc(rows[bayCursor].first);
            }
        }
        if(!painting) {
            float y=upgrading?266:300;
            garageBox(8,y,247,116); garageTitle(14,y+5,235);
            fill(14,y+5,235,2,{93,158,203,255});
            fill(14,y+25,235,2,{93,158,203,255});
            fill(14,y+106,235,4,{4,115,193,255});
            text(26,y+7,"MS:",white,15,18);
            text(87,y+7,suitLabel(n,b.parts[0]),white,7,18);
            if(ms) {
                constexpr const char* labels[]={"HP","EN","MEL","AMR","RNG","SPD"};
                auto stats=[&](const Starter& s) {
                    return std::array<int,6>{s.maxHp(b.hp),s.cost,s.tuned(1,b.attack),s.stats[3],s.tuned(2,b.attack),s.tuned(4,b.mobility)};
                };
                auto values=stats(*ms),after=projected?stats(*projected):values;
                if(upgrading) {
                    int track=bay==Bay::Confirm?bayPending:bayCursor;
                    if(price(n,track)>=0) {
                        if(track==0) after[0]=ms->maxHp(b.hp+1);
                        if(track==1) for(int i:{2,4}) after[i]=ms->tuned(i/2,b.attack+1);
                        if(track==2) after[5]=ms->tuned(4,b.mobility+1);
                    }
                }
                for(int i=0;i<6;++i) {
                    float x=i<2?(i?178:16):(i%2?143:19),v=y+35+(i/2)*25+(i>=4?1:0)-(i==2 || i==3?2:0);
                    text(x,v,labels[i],i==0?SDL_Color{96,190,83,255}:i==1?SDL_Color{244,73,62,255}:gold,i<2?7:15,18);
                    float pos=i<2?(i?206:57):(i%2?199:76),step=i?7:15;
                    auto value=std::to_string(values[i]);
                    text(pos,v,value,white,step,18);
                    if(after[i]!=values[i]) {
                        pos+=step*value.size();
                        text(pos,v,">",white,15,18);
                        text(pos+15,v,std::to_string(after[i]),after[i]>values[i]?sky:SDL_Color{255,55,39,255},step,18);
                    }
                }
            }
        }
        if(bay==Bay::Confirm) {
            garageBox(312,89,192,30);
            text(317,95,"Mod Cost",gold,8,18);
            text(443,93,std::to_string(price(n,bayPending)),white,15,22);
            text(484,95,"Ct",gold,8,18);
            garageBox(344,130,120,73);
            garageSelection(348,138+32*bayCursor,112,24);
            text(368,139,"Upgrade",white,8,22); text(368,171,"Exit",white,8,22);
        } else if(bay!=Bay::Parts && bay!=Bay::Colors) {
            garageBox(297,389,200,43);
            text(302,392,"Right stick / J,L: Rotate",white,7,18);
            text(302,411,"Q / E: Change MS",white,7,18);
        }
        if(bay==Bay::AutoSet || bay==Bay::Conflict) {
            const bool autoSet=bay==Bay::AutoSet;
            garageBox(35,135,442,70+25*rows.size());
            text(46,146,autoSet?"All current equipment will be removed before Auto Setting.":"Equipment to remove",white,7.3f,19);
            if(autoSet) text(46,166,"Proceed?");
            for(int i=0;i<int(rows.size());++i) text(64,190+25*i,rows[i].second,i==bayCursor?gold:white);
        }
        if(!feedback.empty()) help=feedback;
    }
    void drawGarage(std::string& help) {
        if(viewingSuit()) { drawViewer(help); return; }
        auto rows=garageRows();
        int n=bay==Bay::Units?rows.at(bayCursor).first:bayUnit;
        bool assembling=bay==Bay::Fabricate || (bay==Bay::Confirm && returnBay==Bay::Fabricate);
        auto b=assembling?(rows.empty()?SuitBuild{}:recipes.at((bay==Bay::Confirm?bayPending:rows[bayCursor].first)-893)):snapshot(n);
        if(assembling && b.present()) for(auto step:steps) if(bag.items[893+b.parts[0]]>=step[0]) {
            b.hp=step[1]; b.attack=step[2]; b.mobility=step[3];
        }
        panel(8,52,496,57);
        text(20,60,assembling?"G System    ECAP (L) x"+std::to_string(bag.items[892]):"Garage     "+pilotLabel(n)+"  /  "+suitLabel(n,b.parts[0]),gold,8,20);
        text(401,60,std::to_string(story->credits)+" G",sky,8,19);
        text(20,84,bay==Bay::Paint?"Change Color":bay==Bay::Colors?paintLabels[paintSlot]:bay==Bay::AutoSet?"All current equipment will be removed before Auto Setting.":bay==Bay::Conflict?"Equipment to remove with "+name(bayPending):bay==Bay::Confirm?
             (returnBay==Bay::Exchange?"Return equipment to inventory and swap?":"Apply change?   "+pendingLabel):
             assembling?"Select MS data":bay==Bay::Parts?slotName[baySlot]:bay==Bay::Exchange?"Exchange with":bay==Bay::Units?"Select Mobile Suit":"Customization",white,8,18);
        panel(8,112,314,307); panel(325,112,179,307);
        int first=std::max(0,bayCursor-10);
        for(int i=first;i<int(rows.size()) && i<first+11;++i) {
            float y=124.f+25*(i-first);
            if(i==bayCursor) fill(15,y-2,300,22,{59,98,152,255});
            text(22,y,rows[i].second,i==bayCursor?gold:white,7,18);
            if(bay==Bay::Colors && i) fill(267,y,32,16,swatches[i]);
        }
        if(rows.empty()) text(22,124,"No available matches.",dim,8,18);
        else text(252,397,std::to_string(bayCursor+1)+" / "+std::to_string(rows.size()),sky,7,15);
        text(337,124,"Upgrade levels",gold,8,18);
        for(int i=0;i<3;++i) text(337,151.f+23*i,std::string(trackName[i])+"   "+std::to_string(i==0?b.hp:i==1?b.attack:b.mobility)+" / 8",white,8,18);
        // Preview the actual post-transaction build, without spending credits or changing slots.
        auto preview=bay==Bay::Confirm?returnBay:bay;
        std::optional<Starter> partPreview;
        const Story::Loadout* gear=assembling || n<0?nullptr:&story->added[n];
        if(!rows.empty() && (preview==Bay::Exchange || preview==Bay::Parts || preview==Bay::Upgrade)) {
            int pick=bay==Bay::Confirm?bayPending:rows[bayCursor].first;
            if(preview==Bay::Exchange) {
                b=snapshot(pick);
                gear=pick<0?nullptr:&story->added[pick];
            }
            if(preview==Bay::Parts) {
                auto plan=planPart(n,baySlot,pick);
                b=plan.build;
                if(b.complete()) {
                    Starter editable{};
                    if(!previewPart(n,plan,editable,partPreview.emplace())) {
                        text(337,240,"Incompatible equipment",gold,8,18);
                        return;
                    }
                }
            }
            if(preview==Bay::Upgrade && price(n,pick)>=0) {
                if(pick==0) ++b.hp; else ++(pick==1?b.attack:b.mobility);
            }
            text(337,390,"Preview",gold,8,18);
        }
        if(b.complete()) {
            auto ms=partPreview?*partPreview:starter(global,n<0?0:n,&b,gear,&exclusions);
            constexpr const char* fields[]={"Max HP","Melee","Ranged","Armor","Mobility"};
            int values[]={ms.maxHp(b.hp),ms.tuned(1,b.attack),ms.tuned(2,b.attack),ms.stats[3],ms.tuned(4,b.mobility)};
            for(int i=0;i<5;++i) {
                text(337,239.f+i*28,fields[i],sky,8,18);
                text(446,239.f+i*28,std::to_string(values[i]),white,8,18);
            }
        } else if(!assembling) text(337,240,"Incomplete suit",gold,8,18);
        if(bay==Bay::Conflict) { help="Confirm or Back: apply change and return equipment to inventory"; return; }
        if(bay==Bay::AutoSet) { help="Proceed?"; return; }
        if(bay==Bay::Slots && feedback.empty()) { help="Confirm: choose    Tab: Auto Set    Cancel: back"; return; }
        help=feedback.empty()?"Up/Down: select    Confirm: choose    Cancel: back":feedback;
    }
