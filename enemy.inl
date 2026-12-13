// Native storage for the two SENTO logic passes. Script addresses are
// pointers into the overlay shared by a battle and all its preview copies.
    s32 rangedLists[2]{3,1};
    BlgManager manager{};
    BlgManager* BLGV_man=&manager;
    EnemyHistory memory{};
    EnemyHistory* BLG_SAVE=&memory;
    u16 (&D_0060A380)[5][14]=memory.skills;
    u8* (&D_0060A36C)[5]=memory.start;
    BlgLogicPtn patterns[34]{}, *BLGA_logptn_idx[5]{};
    BlgChargeRule D_0058FD08[10]{};
    s8 D_0058FD30[8][2]{};
    u16 D_0058FD60[12][6]{};
    BlgReviseFlag D_0058FDF0[7]{};
    BlgScriptAct D_0058FE48[10]{};
    u8* D_00592DF0[77]{};
    s16 BLGA_BossCharaNo[78]{};
    BlgOrgBoneChgWpn BLGA_orgbone_chgwpn[41]{};
    BlgEffectMask D_00593350[7]{},D_00593388[9]{},D_005933D0[4]{};
    u8 D_0059DE80[72]{},D_0059DEE0[8]{},D_0059DF40[8]{},D_0059DF48[24]{};
    u16 D_0059DEC8[12]{},D_0059DEE8[4]{},D_0059DF88[12]{},D_0059DFA0[6][8]{};
    s8 D_0059DEF0[40]{},D_0059DF18[40]{};
    u32 D_0059DF60[10]{};
    s32 D_0059E000[20]{},D_0059E050[10]{};
    u8 D_0059E078[4]{},D_0059E080[2][3]{};
    u8 D_005EC5B8{},D_005EC5B9{},unk22463[270]{};
    u16 skCounterShotWeapon[12]{};
    int tpLimit[11]{};
    struct GlbRecBC94 {};
    int SK_GetCancelEnemy() { return memory.cancel; }
    int SK_GetChargeEnemy() { return memory.charge; }
    int Naibu_GetMaxTp(int id) { return tpLimit[id]; }
    int Naibu_TpZogen(int id,int delta) {
        auto& u=unit(id);
        return u.tp=u16(std::clamp(int(u.tp)+delta,0,tpLimit[id]));
    }
    int SentoNaibu_ChargeZogen(int id,int delta) {
        auto& u=unit(id);
        return u.charge=u8(std::clamp(int(u.charge)+delta,0,SentoNaibu_GetMaxCharge(id)));
    }
    void SentoNaibu_SetMaxCharge(int id,int value) {
        if(id>=6) D_005DD8F0[id-6]=u8(value);
        unit(id).maxCharge=u8(value);
    }
    int LDMS_CheckEnemyMS(int ms) {
        auto& parts=unk1BAE8[ms].unk3A;
        if(parts[3]!=65535 && parts[4]!=65535 && parts[5]!=65535) return 0;
        return setup.modelFlags.at(parts[0]-0x10c)==255?2:1;
    }
    int memberData(int id,MikataData& data) {
        if(mikata[id]==255) return -1;
        data={&refs[id],&unk1DA8[mikata[id]],&unk1880[mikata[id]]};
        return id;
    }
    int enemyData(int id,TekiData& data) {
        if(unit(id).id==65535) return -1;
        auto& r=unk12FB0[unit(id).id];
        data={&unk1BAE8[r.unk2],&unk144C8[r.unk4]};
        return id;
    }
    int pattern(BlgEnemy* e,BlgLogicPtn* p,BlgDecision* d) {
        switch(p->logic) {
        case 0: return func_00528FD8(e,p,d);
        case 1: return func_0052AC08(e,p,d);
        case 2: return func_00529E70(e,p,d);
        case 3: return func_00529FC0(e,p,d);
        case 4: return func_0052A198(e,p,d);
        case 5: return func_0052A3A8(e,p,d);
        case 6: return func_0052A620(e,p,d);
        case 7: return func_0052A888(e,p,d);
        case 8: return func_0052AAB8(e,p,d);
        case 9: return func_0052AAE8(e,p,d);
        default: throw std::runtime_error("Invalid SENTO strategy");
        }
    }
    void loadLogic() {
        auto& data=*setup.logic;
        auto& overlay=data.image;
        auto& global=data.global;
        memory=setup.history;
        auto read=[&](auto& dst,unsigned addr) {
            size_t pos=addr-0x516a80;
            require(pos<=overlay.size() && sizeof(dst)<=overlay.size()-pos);
            std::memcpy(&dst,overlay.data()+pos,sizeof(dst));
        };
        read(rangedLists,0x5cb140);
        require(rangedLists[0]==3 && rangedLists[1]==1);
        read(D_0058FD08,0x58FD08);
        read(D_0058FD30,0x58FD30);
        read(D_0058FD40,0x58FD40);
        read(D_0058FD60,0x58FD60);
        read(D_0058FDF0,0x58FDF0);
        read(D_0058FE48,0x58FE48);
        read(D_00593350,0x593350);
        read(D_00593388,0x593388);
        read(D_005933D0,0x5933D0);
        read(D_0059DE80,0x59DE80);
        read(D_0059DEC8,0x59DEC8);
        read(D_0059DEE0,0x59DEE0);
        read(D_0059DEE8,0x59DEE8);
        read(D_0059DEF0,0x59DEF0);
        read(D_0059DF18,0x59DF18);
        read(D_0059DF40,0x59DF40);
        read(D_0059DF48,0x59DF48);
        read(D_0059DF60,0x59DF60);
        read(D_0059DF88,0x59DF88);
        read(D_0059DFA0,0x59DFA0);
        read(D_0059E000,0x59E000);
        read(D_0059E050,0x59E050);
        read(D_0059E078,0x59E078);
        read(D_0059E080,0x59E080);
        read(BLGA_BossCharaNo,0x592f28);
        read(BLGA_orgbone_chgwpn,0x592fc8);
        read(patterns,0x593418);
        std::copy_n(overlay.begin()+(0x59de20-0x516a80),62,D_0059DE20);
        for(int i=0;i<5;++i) BLGA_logptn_idx[i]=patterns+(data.strategies[i]-(0x593418-0x516a80))/8;
        for(int i=0;i<77;++i) D_00592DF0[i]=overlay.data()+data.boss[i];
        std::fill_n(skCounterShotWeapon,12,u16(65535));
        auto items=table(global,2,983*40),gear=table(global,4,440*32),parts=table(global,5,412*20);
        for(int i=0;i<983;++i) unk22FC[i]={get<u16>(items,i*40+32),items[i*40+31]};
        for(int i=0;i<440;++i) {
            auto p=gear.subspan(i*32);
            unkBFA8[i]={get<s16>(p,2),p[5],p[15],p[20],p[0],p[4],p[6],p[7],p[14],p[26],get<u32>(p,16)};
        }
        for(int i=0;i<412;++i) unkF6A8[i].unk10=get<u32>(parts,i*20+16);
        for(int i=0;i<111;++i) {
            auto r=table(global,7,111*35).subspan(i*35);
            unk12024[i]={r[26],{r[28],r[29],r[30]},r[24],r[25],r[27],r[31],r[32],r[34]};
        }
        for(int i=0;i<70;++i) {
            auto r=table(global,6,70*34).subspan(i*34);
            unk116D8[i]={r[24],r[33],r[31],r[26],r[27],{r[28],r[29],r[30]}};
        }
        for(int i=0;i<3;++i) if(mikata[i]!=255) {
            int slot=mikata[i];
            auto& ms=unk1DA8[slot];
            refs[i].unk0=u8(unit(i).id);
            auto pilot=table(global,0,11*120).subspan(unit(i).id*120);
            tpLimit[i]=std::max(int(unit(i).tp),int(get<u16>(pilot,20)));
            std::memcpy(&unk1880[slot],pilot.data()+32,84);
            std::memcpy(ms.unk22,setup.aiMounts[i].data(),24);
            std::copy_n(setup.aiParts[i].begin(),10,ms.unk52);
        }
        for(int i=0;i<5;++i) if(teki[i].id!=65535) {
            auto r=table(global,8,270*20).subspan(teki[i].id*20);
            auto ms=get<u16>(r,2), pilot=get<u16>(r,4);
            auto m=table(global,10,270*100).subspan(ms*100);
            auto p=table(global,9,270*112).subspan(pilot*112);
            unk12FB0[teki[i].id]={ms,pilot,r[16],r[17],r[18],r[19]};
            tpLimit[i+6]=get<u16>(p,16);
            std::memcpy(&unk144C8[pilot],p.data()+28,84);
            auto& suit=unk1BAE8[ms];
            std::memcpy(suit.unk22,m.data()+34,24);
            for(int j=0;j<6;++j) suit.unk22[j].type=setup.enemyMounts[i][j];
            std::memcpy(suit.unk3A,m.data()+58,12);
            suit.unk5C=setup.enemyResist[i]; suit.unk60=setup.enemyFlags[i];
        }
    }
    s8 intent[5]{};
    void decide(SentoComd* cmd) {
        func_00525598(); func_00525BD0(); func_00527268();
        func_00528A40(); func_00527EA8(cmd+6,intent);
    }
    void revise(SentoComd* cmd) {
        // SENTO func_0051D7E0, state 0xC. Daze modifies commands before revision.
        SK_ConfusionCheck(cmd);
        manager={}; manager.unk8C=1;
        func_00525598(); func_00525BD0(); func_00527268();
        func_005282A0(cmd); func_00528E98(); func_00527EA8(cmd+6,nullptr);
        for(int j=0;j<5;++j) {
            out.enemyCommands[j]=cmd[j+6].unkD;
            out.enemyMoves[j]=cmd[j+6].unkE;
        }
    }
#include "enemy_recovered.inl"
#undef SENTO_RND
#undef SENTO_MS
#undef SENTO_TEKI
#undef ACT_HIT
#undef SENTO_PART_FLAGS
#undef SENTO_RESIST_CHANCE
