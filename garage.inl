// Included in Camp. Positive indices are pilot IDs, negative ones are ~stock.
    enum class Bay { Fabricate, Units, Actions, Slots, Parts, Exchange, Upgrade, Conflict, Confirm };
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
    Starter& profile(int id) {
        switch(id) {
        case 0:return unit; case 1:return aeon; case 2:return fritz; case 3:return tremmie;
        case 4:return gavenger; case 6:return liFang; case 7:return rezner; case 8:return hal;
        default:throw std::out_of_range("Unknown garage pilot");
        }
    }
    void restoreBuilds() {
        for(int id:{0,1,2,3,4,6,7,8}) profile(id)=starter(global,id,&suit(id),&story->added[id], &exclusions);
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
        case 7:return story->reznerHp; case 8:return story->halHp;
        default:throw std::out_of_range("Unknown garage HP");
        }
    }
    uint16_t& hpTrack(int id) const {
        switch(id) {
        case 1:return story->aeonUpgrade; case 2:return story->fritzUpgrade;
        case 3:return story->tremmieUpgrade; case 4:return story->gavengerUpgrade;
        case 6:return story->liFangUpgrade; case 7:return story->reznerUpgrade; case 8:return story->halUpgrade;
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
        commitPilot(n,b,ms);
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
    void openSystem() {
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
        for(int id:{1,8,3,4,6,7}) if(companionAvailable(id)) add(id);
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
        mode=GarageMenu; bay=Bay::Units; bayCursor=bayUnit=0; feedback.clear();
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
    void readExclusions(const std::filesystem::path& archive) {
        std::ifstream exe(archive.parent_path()/"SLUS_212.70",std::ios::binary);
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
        auto label=[&](int n){return pilotLabel(n)+"  /  "+name(suit(n).parts[0]);};
        if(bay==Bay::Fabricate) {
            for(unsigned id:order) if(id>=893 && id<=931)
            {
                int cost=50;
                for(auto step:steps) if(bag.items[id]>=step[0]) cost=step[0];
                rows.emplace_back(id,name(id)+"   "+std::to_string(bag.items[id])+" / "+std::to_string(cost));
            }
        } else if(bay==Bay::Units || bay==Bay::Exchange) {
            for(int n:bayUnits) {
                if(bay==Bay::Exchange && (n==bayUnit || locked(n,8) || !suit(n).complete())) continue;
                rows.emplace_back(n,label(n));
            }
        } else if(bay==Bay::Actions) {
            rows.emplace_back(0,"Change parts");
            if(!limitedBay) rows.emplace_back(1,"Upgrade");
            if(bayUnit>=0) rows.emplace_back(2,"Change Mobile Suit");
        } else if(bay==Bay::Slots) {
            for(int i=0;i<9;++i) {
                auto id=suit(bayUnit).parts[slotMap[i]];
                rows.emplace_back(i,std::string(slotName[i])+"  /  "+(id==vacant?"-":name(id)));
            }
        } else if(bay==Bay::Parts) {
            if(fits(bayUnit,baySlot,vacant)) rows.emplace_back(vacant,"Remove");
            for(auto id:order) if(fits(bayUnit,baySlot,id))
                rows.emplace_back(id,name(id)+"  x"+std::to_string(bag.items[id]-fitted(id)));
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
    void garageInput(int step,bool ok,bool back) {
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
        if(back || (ok && bay==Bay::Confirm && bayCursor==0)) {
            sound::play(0xfe);
            if(bay==Bay::Units || bay==Bay::Fabricate) { mode=Closed; return; }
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
        if(step) { bayCursor=(bayCursor+count+step)%count; sound::play(0xfc); }
        if(!ok) return;
        auto [value,label]=rows.at(bayCursor);
        if(bay==Bay::Units) { bayUnit=value; bay=Bay::Actions; }
        else if(bay==Bay::Actions) {
            if((value==0 && locked(bayUnit,4)) || (value==2 && locked(bayUnit,8))) {
                feedback="This pilot cannot change that."; sound::play(0xff); return;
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
            bay=Bay::Actions; bayCursor=limitedBay?1:2;
            if(!changed) feedback="Unable to apply change.";
            sound::play(changed?0x45:0xff);
            return;
        }
        else if(bay==Bay::Confirm) {
            if(returnBay==Bay::Fabricate) {
                bool built=assemble(bayPending);
                bay=Bay::Fabricate; bayCursor=0;
                feedback=built?"Mobile Suit added to storage.":"Unable to create Mobile Suit.";
                sound::play(built?0x45:0xff);
                return;
            }
            bool changed=returnBay==Bay::Exchange?exchange(bayUnit,bayPending):improve(bayUnit,bayPending);
            bay=returnBay==Bay::Exchange?Bay::Actions:Bay::Upgrade;
            bayCursor=bay==Bay::Upgrade?prevRow:(limitedBay?1:2);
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
    void drawGarage(std::string& help) {
        auto rows=garageRows();
        int n=bay==Bay::Units?rows.at(bayCursor).first:bayUnit;
        bool assembling=bay==Bay::Fabricate || (bay==Bay::Confirm && returnBay==Bay::Fabricate);
        auto b=assembling?(rows.empty()?SuitBuild{}:recipes.at((bay==Bay::Confirm?bayPending:rows[bayCursor].first)-893)):snapshot(n);
        if(assembling && b.present()) for(auto step:steps) if(bag.items[893+b.parts[0]]>=step[0]) {
            b.hp=step[1]; b.attack=step[2]; b.mobility=step[3];
        }
        panel(8,52,496,57);
        text(20,60,assembling?"G System    ECAP (L) x"+std::to_string(bag.items[892]):"Garage     "+pilotLabel(n)+"  /  "+name(b.parts[0]),gold,8,20);
        text(401,60,std::to_string(story->credits)+" G",sky,8,19);
        text(20,84,bay==Bay::Conflict?"Equipment to remove with "+name(bayPending):bay==Bay::Confirm?
             (returnBay==Bay::Exchange?"Return equipment to inventory and swap?":"Apply change?   "+pendingLabel):
             assembling?"Select MS data":bay==Bay::Parts?slotName[baySlot]:bay==Bay::Exchange?"Exchange with":bay==Bay::Units?"Select Mobile Suit":"Customization",white,8,18);
        panel(8,112,314,307); panel(325,112,179,307);
        int first=std::max(0,bayCursor-10);
        for(int i=first;i<int(rows.size()) && i<first+11;++i) {
            float y=124.f+25*(i-first);
            if(i==bayCursor) fill(15,y-2,300,22,{59,98,152,255});
            text(22,y,rows[i].second,i==bayCursor?gold:white,7,18);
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
        help=feedback.empty()?"Up/Down: select    Confirm: choose    Cancel: back":feedback;
    }
