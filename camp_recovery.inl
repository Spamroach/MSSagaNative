    // SUB Naibu_TechUse and SubWinNaibu_SelectTechTaishoChk.
    int caster=0, technique=0, recipient=0;
    std::vector<unsigned> recoveries(int n) const {
        std::vector<unsigned> list;
        if(!story || !health(n) || (n==1 && story->fritzAway())) return list;
        unsigned p=table(0)+120*pilotId(n)+32;
        for(int j=0;j<28;++j) {
            unsigned id=half(global,p+2*j);
            if((id>=18 && id<=21) || id==23 || id==52) list.push_back(id);
        }
        return list;
    }
    int remainingTp(int n) const {
        return story->currentTp(pilotId(n),half(global,table(0)+120*pilotId(n)+20));
    }
    bool canHeal(unsigned id,int n) const {
        if(n==1 && story->fritzAway()) return false;
        return id==23?health(n)==0:health(n)>0 && health(n)<maxFor(n);
    }
    bool groupHeal(unsigned id) const { return id==21 || id==52; }
    bool canCast(unsigned id) const {
        if(remainingTp(caster)<global.at(table(6)+34*id+24)) return false;
        for(int n=0;n<partySize();++n) if(canHeal(id,n)) return true;
        return false;
    }
    void applyRecovery(unsigned id) {
        if(!canCast(id) || (!groupHeal(id) && !canHeal(id,recipient))) {
            feedback="Cannot use this technique.";
            return;
        }
        int stat=half(global,table(0)+120*pilotId(caster)+28);
        auto roll=[&](int count) {
            auto& seed=story->menuRng;
            seed=seed*0x10dcdu+1;
            return int(((seed>>8)*count)>>24);
        };
        for(int n=0;n<partySize();++n) {
            if((n!=recipient && !groupHeal(id)) || !canHeal(id,n)) continue;
            int amount=maxFor(n);
            if(id==18) amount=35+roll(11)+stat/2;
            if(id==19) amount=(180+roll(21)+stat)*3/2;
            if(id==21) amount=(220+roll(31)+stat)*3/2;
            if(id==52) amount=maxFor(caster);
            auto& hp=n==2?story->thirdHp():n?story->fritzHp:story->hp;
            hp=uint16_t(std::min(maxFor(n),health(n)+amount));
        }
        story->spentTp[pilotId(caster)]+=global.at(table(6)+34*id+24);
        mode=TechList;
    }
    void drawRecovery(std::string& help) {
        panel(30,64,452,334);
        text(48,79,pilotName(caster)+"    TP "+std::to_string(remainingTp(caster)),gold,10,21);
        auto list=recoveries(caster);
        if(list.empty()) text(48,119,"No recovery techniques learned.",dim,9,20);
        bool target=mode==TechPick;
        for(int i=0;i<(target?partySize():int(list.size()));++i) {
            if(target && i==1 && story->fritzAway()) continue;
            auto id=list.at(target?technique:i);
            auto rec=table(6)+34*id;
            float y=117.f+34*i;
            if(i==(target?recipient:technique)) fill(44,y,424,26,red);
            auto color=(target?canHeal(id,i):canCast(id))?white:dim;
            text(52,y+2,target?pilotName(i):stringAt(global,rec,24),color,9,20);
            text(311,y+2,target?"HP "+std::to_string(health(i))+"/"+std::to_string(maxFor(i)):
                 "TP "+std::to_string(global.at(rec+24)),color,9,20);
        }
        help=!feedback.empty()?feedback:target?"Choose a Mobile Suit":"Left/Right: pilot    Up/Down: technique    Confirm: use";
    }
