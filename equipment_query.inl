    EquipmentQuery equipment;
    Starter::MountKeys selectedKeys{};
    void loadEquipmentQuery() {
        equipment.glb_sobiJoken=exclusions;
        for(unsigned i=0;i<983;++i)
            equipment.unk22FC[i]={global.at(item(i)+31),half(global,item(i)+32)};
        for(unsigned i=0;i<440;++i) {
            auto p=table(4)+32*i;
            equipment.unkBFA8[i]={global.at(p+14),global.at(p+15),wordAt(global,p+16)};
        }
        for(unsigned i=0;i<412;++i) equipment.unkF6A8[i]={global.at(table(5)+20*i)};
    }
    // GLB templates include the four option slots even before the
    // first garage visit. Read them from the disc when no build exists yet.
    bool selectEquipment(int id) {
        const auto& b=suit(id);
        equipment.select(profile(id),&b);
        selectedKeys=profile(id).mountKeys;
        auto& unit=equipment.unk1DA8[0];
        if(!b.present()) for(int i=6;i<10;++i)
            unit.unk52[i]=half(global,table(1)+124*id+82+2*i);
        return projectQuick(id);
    }
    // Quick assignments represent owned copies already counted in the bag.
    // Exclude a staged removal from both the SUB query and final projection.
    bool projectQuick(int id,int skipKey=-1) {
        for(int k=0;k<2;++k) if(k+4!=skipKey && story->owner[k]==Story::ownerCode(id)) {
            if(!equipment.project(Story::weapon[k])) return false;
            selectedKeys[equipment.proposed.slot]=uint16_t(4+k);
        }
        return true;
    }
    // SUB setup state 8 identifies the displaced copy by its physical mount,
    // not just its item number. Retain the TITLE slot across compaction.
    struct Replacement { int original; unsigned item,position; };
    std::vector<Replacement> replacements;
    int replaceRow{};
    bool offerReplacement(int id,const EquipmentQuery::Answer& answer) {
        auto b=pilotBuild(id);
        if(b.templateId()==SuitBuild::fromStock) return false;
        replacements.clear();
        for(int pos:answer.slots) {
            if(pos<0 || pos>=6) continue;
            auto target=equipment.unk1DA8[0].unk22[pos];
            if(!removableGear(target.part)) continue;
            int i=selectedKeys[pos];
            if(i>=4 || (b.detached()&(1u<<i)) || templateItem(b,i)!=target.part) continue;
            if(std::none_of(replacements.begin(),replacements.end(),
                    [&](const auto& r){return r.original==i;}))
                replacements.push_back({i,target.part,target.type});
        }
        if(replacements.empty()) return false;
        replaceRow=0;
        mode=ReplaceEquipment;
        return true;
    }
    void setOwner(int slot,int code) {
        auto& owner=story->owner[slot];
        if(owner && owner!=code) story->layout[Story::ownerPilot(owner)][4+slot]=0;
        owner=uint16_t(code);
    }
    bool replaceEquipment(Replacement choice) {
        int id=Story::ownerPilot(destination);
        auto gear=Story::weapon[slotIndex];
        auto candidate=pilotBuild(id);
        if(!bag.items[gear] || !candidate.present() || candidate.templateId()==SuitBuild::fromStock ||
           (candidate.detached()&(1u<<choice.original)) || templateItem(candidate,choice.original)!=choice.item ||
           bag.items.at(choice.item)>=99) return false;
        candidate.detach(1u<<choice.original);
        auto updated=starter(global,id,&candidate,&story->added[id], &exclusions);
        equipment.select(updated,&candidate);
        for(int i=0;i<2;++i) if(i!=slotIndex && story->owner[i]==destination &&
                !equipment.project(Story::weapon[i])) return false;
        int hand=choice.position==3?0:choice.position==4?1:-1;
        if(equipment.query(gear).code!=-1 || !equipment.project(gear,hand)) return false;
        // Only commit after the chosen replacement passes the second query.
        commitTemplate(id,candidate,updated);
        story->layout[id][choice.original]=0;
        ++bag.items[choice.item];
        setOwner(slotIndex,destination);
        refresh();
        return true;
    }
    void replaceInput(int step,bool ok,bool back) {
        if(back) { mode=Equip; sound::play(0xfe); return; }
        int count=int(replacements.size())+1;
        if(step) { replaceRow=(replaceRow+step+count)%count; sound::play(0xfc); }
        if(!ok) return;
        mode=Equip;
        if(!replaceRow) { sound::play(0xfe); return; }
        auto target=replacements.at(replaceRow-1);
        if(!replaceEquipment(target)) {
            feedback=bag.items.at(target.item)>=99?"Inventory full.":"Unable to replace equipment.";
            sound::play(0xff); return;
        }
        feedback=name(target.item)+" returned to inventory.";
        sound::play(0x100);
    }
    void drawReplacement(std::string& help) {
        panel(40,105,432,227);
        text(57,121,"Replace equipment",gold,10,21);
        text(57,154,ownerName(destination)+"  /  "+name(Story::weapon[slotIndex]),sky,8,18);
        for(int i=0;i<=int(replacements.size());++i) {
            int y=191+i*33;
            if(i==replaceRow) fill(51,y-3,409,25,red);
            std::string label="Cancel";
            if(i) {
                auto target=replacements[i-1];
                label="Remove "+name(target.item);
                if(target.position==3 || target.position==4)
                    label+=target.position==3?"   (Right)":"   (Left)";
            }
            text(61,y,label,i==replaceRow?gold:white,8,18);
        }
        help="Up/Down: select    Confirm: apply    Back: cancel";
    }
    std::string equipmentWarning(int code,int slot) {
        if(!code || code==story->owner[slot]) return {};
        if(!selectEquipment(Story::ownerPilot(code))) return "No compatible mount available.";
        auto result=equipment.query(Story::weapon[slot]);
        if(result.code==-1) return equipment.project(Story::weapon[slot])?"":"No compatible mount available.";
        if(result.code>=2 && result.code<=6) {
            if(offerReplacement(Story::ownerPilot(code),result)) return {};
            return "No compatible mount available.";
        }
        if(result.items[1]<983) return "Incompatible with "+name(result.items[1])+".";
        return "Incompatible equipment.";
    }
