    // SUBGAMEN_SelectBusoWinOpen enumerates free copies in category order.
    std::vector<unsigned> availableGear;
    int inventoryRow=0,pendingKey=-1,handChoice=0;
    bool browsing=false,choosingHand=false;
    void listGear() {
        constexpr int ranges[][2]={{531,549},{550,561},{562,572},{477,502},{503,530},
                                   {457,476},{446,456},{435,445},{412,434}};
        availableGear.clear();
        for(auto [first,last]:ranges) for(int id=first;id<=last;++id) {
            if(bag.items[id]<=story->reservedGear(id) || global.at(item(id)+31)!=1) continue;
            if(global.at(table(4)+32*half(global,item(id)+32)+28)!=255) availableGear.push_back(id);
        }
        inventoryRow=0;
    }
    void gearError(std::string reason) {
        feedback=reason;
        sound::play(0xff);
    }
    // SUB setup state 8. Identify the displaced copy before removing
    // its shape. Keep inventory and the original build intact until placement.
    struct GridTarget { int key,position; uint16_t item; };
    std::vector<GridTarget> targets;
    int targetRow=0;
    GridTarget displacedGear{-1,-1,0};
    void offerGridTargets(const EquipmentQuery::Answer& answer) {
        targets.clear();
        targetRow=0;
        bool original=pilotBuild(boardPilot).templateId()!=SuitBuild::fromStock;
        for(int slot:answer.slots) {
            if(slot<0 || slot>=6) continue;
            auto target=equipment.unk1DA8[0].unk22[slot];
            if(!removableGear(target.part)) continue;
            int k=selectedKeys[slot];
            if(k>=12 || boardItems[k]!=target.part) continue;
            if(k<4 && !original) continue;
            if(std::any_of(targets.begin(),targets.end(),[&](auto t){return t.key==k;})) continue;
            targets.push_back({k,target.type,target.part});
        }
        if(targets.empty()) gearError("No removable mount available.");
        else sound::play(0xfd);
    }
    void chooseGridTarget(int step,bool ok) {
        int count=int(targets.size())+1;
        if(step) { targetRow=(targetRow+step+count)%count; sound::play(0xfc); }
        if(!ok) return;
        if(!targetRow) { targets.clear(); sound::play(0xfe); return; }
        auto target=targets[targetRow-1];
        if(target.key<4 && bag.items[target.item]>=99) return gearError("Inventory full.");
        int p=draft[target.key]-1;
        if(p>=0) board.take(p%8,p/8);
        boardItems[target.key]=vacant;
        draft[target.key]=0;
        displacedGear=target;
        targets.clear();
        if(choosingHand) {
            // SUB state 9 already has a placed piece. Keep its new origin,
            // reusing the displaced inventory record when applicable.
            if(target.key>=6) {
                std::swap(boardItems[target.key],boardItems[pendingKey]);
                std::swap(draft[target.key],draft[pendingKey]);
                piece=pendingKey=target.key;
            }
            finishGear(handChoice);
        } else pickGear(availableGear[inventoryRow]);
    }
    void drawGridTargets() {
        text(271,111,"Replace equipment",sky,8,18);
        for(int i=0;i<=int(targets.size());++i) {
            int y=145+32*i;
            std::string label="Cancel";
            if(i) {
                auto t=targets[i-1];
                label=name(t.item);
                if(t.position==3 || t.position==4) label+=t.position==3?" (Right)":" (Left)";
                else if(draft[t.key]) {
                    int p=draft[t.key]-1;
                    label+=" ("+std::to_string(p%8+1)+","+std::to_string(p/8+1)+")";
                }
            }
            if(i==targetRow) fill(266,y-3,227,23,{57,86,119,255});
            text(271,y,label,i==targetRow?gold:white,7,17);
        }
    }
    void browseGear(int step,bool ok) {
        int size=int(availableGear.size());
        if(step && size) {
            inventoryRow=(inventoryRow+step+size)%size;
            sound::play(0xfc);
        }
        if(!ok || !size) return;
        auto id=availableGear[inventoryRow];
        if(!selectEquipment(boardPilot)) return gearError("No compatible mount available.");
        auto answer=equipment.query(id);
        if(answer.code!=-1) {
            if(answer.code>=2 && answer.code<=6) return offerGridTargets(answer);
            return gearError(answer.items[1]<983?"Incompatible with "+name(answer.items[1]):"Incompatible equipment.");
        }
        pickGear(id);
    }
    void pickGear(unsigned id) {
        int index=displacedGear.key>=6?displacedGear.key:6;
        while(index<12 && boardItems[index]!=vacant) ++index;
        if(index==12) { setupBoard(boardPilot); return gearError("No free mount."); }
        browsing=false;
        held=piece=pendingKey=index;
        boardItems[index]=uint16_t(id);
        bx=by=0;
        sound::play(0xfd);
    }
    bool applyGear(const Story::Loadout& candidate) {
        auto build=suit(boardPilot);
        bool returning=displacedGear.key>=0 && displacedGear.key<4;
        if(returning) {
            if(bag.items[displacedGear.item]>=99) return false;
            build=pilotBuild(boardPilot);
            build.detach(1u<<displacedGear.key);
        }
        try {
            auto updated=starter(global,boardPilot,&build,&candidate,&exclusions);
            equipment.select(updated,&build);
            if(!projectQuick(boardPilot,displacedGear.key)) return false;
            if(returning) commitTemplate(boardPilot,build,updated);
            else profile(boardPilot)=updated;
        } catch(const std::runtime_error&) { return false; }
        if(returning) {
            ++bag.items[displacedGear.item];
            refresh();
        }
        if(displacedGear.key==4 || displacedGear.key==5) setOwner(displacedGear.key-4,0);
        story->added[boardPilot]=candidate;
        std::copy_n(draft.begin(),6,story->layout[boardPilot].begin());
        setupBoard(boardPilot);
        sound::play(0x100);
        return true;
    }
    bool selectWithoutTarget() {
        if(displacedGear.key<0) return selectEquipment(boardPilot);
        auto b=suit(boardPilot);
        auto mounts=story->added[boardPilot];
        if(displacedGear.key<4) {
            b=pilotBuild(boardPilot);
            b.detach(1u<<displacedGear.key);
        }
        else if(displacedGear.key>=6) mounts[displacedGear.key-6]={};
        try {
            equipment.select(starter(global,boardPilot,&b,&mounts,&exclusions),&b);
        } catch(const std::runtime_error&) { return false; }
        if(!b.present()) for(int i=6;i<10;++i)
            equipment.unk1DA8[0].unk52[i]=half(global,table(1)+124*boardPilot+82+2*i);
        return projectQuick(boardPilot,displacedGear.key);
    }
    void finishGear(int hand) {
        auto id=boardItems[pendingKey];
        EquipmentQuery::Answer conflict;
        if(bag.items[id]>story->reservedGear(id) && selectWithoutTarget() &&
           equipment.query(id).code==-1 && equipment.project(id,hand,&conflict)) {
            auto candidate=story->added[boardPilot];
            for(int i=0;i<6;++i) candidate[i].origin=draft[6+i];
            candidate[pendingKey-6]={id,uint8_t(equipment.proposed.type),draft[pendingKey]};
            int selected=pendingKey;
            if(applyGear(candidate)) { piece=selected; return; }
        }
        // State 4 reports occupied slots only after the hand is known.
        // Canceling the replacement prompt returns to the hand selector.
        if(choosingHand && displacedGear.key<0 && conflict.code>=2 && conflict.code<=6)
            return offerGridTargets(conflict);
        if(!choosingHand || displacedGear.key>=0) setupBoard(boardPilot);
        gearError("No compatible mount available.");
    }
    void removeGear() {
        if(piece<4) {
            if(bag.items[boardItems[piece]]>=99) return gearError("Inventory full.");
            displacedGear={piece,-1,boardItems[piece]};
            draft[piece]=0;
            if(!applyGear(story->added[boardPilot])) {
                setupBoard(boardPilot);
                gearError("Cannot remove this item.");
            }
            return;
        }
        if(piece<6) {
            setOwner(piece-4,0);
            setupBoard(boardPilot);
            sound::play(0x100);
            return;
        }
        auto candidate=story->added[boardPilot];
        std::rotate(candidate.begin()+piece-6,candidate.begin()+piece-5,candidate.end());
        candidate.back()={};
        if(!applyGear(candidate)) gearError("Cannot remove this item.");
    }
    void drawGearList() {
        if(availableGear.empty()) text(271,119,"No unused equipment",dim,7,17);
        int first=std::max(0,inventoryRow-9);
        for(int i=first;i<int(availableGear.size()) && i<first+10;++i) {
            int y=109+(i-first)*24;
            auto id=availableGear[i];
            if(i==inventoryRow) fill(266,y-3,227,23,{57,86,119,255});
            text(271,y,name(id),i==inventoryRow?gold:white,7,17);
            text(464,y,std::to_string(bag.items[id]-story->reservedGear(id)),sky,7,17);
        }
    }
