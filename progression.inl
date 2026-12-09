// ComonNaibu_SetKakutokuExp and func_0051C040 (US SENTO).
// Keep the disc records immutable so loading a different slot never compounds gains.
unsigned DungeonEvents::nextExp() const {
    auto p=u32(global,12);
    unsigned level=global.at(p+14);
    return level>=50?0:u32(growthTables,0x438+4*(level+1))-u32(global,p+16);
}

void DungeonEvents::awardExperience(unsigned amount,uint32_t seed,unsigned knockedOut) {
    bool joined[]={true,story.aeonActive(),story.companion==2 && !story.fritzAway(),
        story.tremmieJoined(),story.gavengerJoined(),false,story.liFangJoined(),
        story.reznerJoined(),story.halActive() || story.halRejoined(),false,story.vargasJoined()};
    auto start=u32(global,12);
    std::copy(basePilots.begin(),basePilots.end(),global.begin()+start);
    auto put=[&](unsigned pos,unsigned value) {
        global.at(pos)=uint8_t(value);
        global.at(pos+1)=uint8_t(value>>8);
    };
    for(unsigned id=0;id<11;++id) {
        auto p=start+id*120;
        auto& g=story.growth[id];
        auto& low=story.expLow(id);
        unsigned initial=u32(global,p+16), base=global[p+14];
        unsigned curve=global[p+116], list=global[p+117];
        require(initial<=5000000 && base>=1 && base<=50 && curve<11 && list<11);
        unsigned earned=low+(unsigned(g.high)<<16);
        require(earned<=5000000-initial);
        if(joined[id] && !(knockedOut&(1u<<id)))
            earned+=std::min(amount,5000000-initial-earned);
        low=uint16_t(earned);
        g.high=uint16_t(earned>>16);
        unsigned total=initial+earned;
        put(p+16,total); put(p+18,total>>16);
        unsigned level=g.level?g.level:base;
        require(level>=base && level<=50 && u32(growthTables,0x438+4*level)<=total);
        while(level<50 && total>=u32(growthTables,0x438+4*(level+1))) {
            g.level=uint16_t(++level);
            for(int k=0;k<6;++k) {
                int rate=int8_t(growthTables.at(0xf18+6*curve+k));
                seed=seed*0x10dcdu+1;
                int roll=int(((seed>>8)*3)>>24)-1;
                g.gains[k]+=uint16_t(std::max(0,rate+(rate+1)*int(level)/60+roll));
            }
        }
        global[p+14]=uint8_t(level);
        for(int k=0;k<6;++k) put(p+20+2*k,u16(global,p+20+2*k)+g.gains[k]);
        for(unsigned lv=base+1;lv<=level;++lv) {
            unsigned n=u16(growthTables,2*(49*list+lv-2));
            if(n>=181) continue;
            bool tech=n>=111;
            for(unsigned j=0;j<(tech?28u:14u);++j) {
                auto pos=p+(tech?32:88)+2*j;
                if(u16(global,pos)==0xffff) { put(pos,tech?n-111:n); break; }
            }
        }
    }
    if(amount) story.menuRng=seed;
}
