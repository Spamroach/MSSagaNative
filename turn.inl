// Native context for the unmodified tutorial party, with a single live enemy.
// Normal logic pattern 1 at full health reaches func_0052AC08. The second
// logic pass only revises kind 3, never a standard attack.
struct FirstTurn {
    struct BlgWeapon { u16 part; u8 charge,flag; };
    struct BlgEnemy {
        struct { int count; BlgWeapon entry[1]; } weapons[2];
        u8 usableCharge,unk46,unk47;
    };
    struct BlgLogicPtn {};
    struct BlgDecision { u8 kind{},target{14}; u16 waza{0xffff},unk4{0xffff}; u8 kodo{},unk7{}; };
    u8 D_0058FD40[8][4]{};
    void func_0052C048(BlgEnemy*,int mode,BlgDecision* d) { require(mode==0); d->target=0; }
    void func_0052C1A8(BlgEnemy*,int target,BlgDecision* d) { require(target==1 && d->target==0); }
    // The pilot has no technique or charge entries in any of these lists.
    void* func_0052B830(BlgEnemy*,int,BlgDecision*) { return nullptr; }
    void* func_0052B8E0(BlgEnemy*,int,BlgDecision*) { return nullptr; }
    void* func_0052BA08(BlgEnemy*,int,BlgDecision*) { return nullptr; }
    void* func_0052BD48(BlgEnemy*,int,BlgDecision*) { return nullptr; }
    int func_0052A6A0(BlgEnemy*,BlgDecision*,int) { return 0; }
    void BLGF_LogicCharge(BlgEnemy* e,BlgDecision* d) {
        // No special techniques for the opening soldier. Fall back to a legal basic action.
        for(const auto& list:e->weapons) if(list.count && list.entry[0].charge<=e->usableCharge) {
            d->kind=1; d->target=0; d->waza=list.entry[0].part; return;
        }
    }
    int dispatch(int i,BlgEnemy* e,BlgDecision* d) {
        switch(i) {
        case 0:return func_0052AE18(e,d);
        case 1:return func_0052AFB0(e,d);
        case 2:return func_0052B148(e,d);
        case 3:return func_0052B480(e,d);
        default:throw std::runtime_error("Bad enemy strategy");
        }
    }
    BlgDecision choose(u32 seed,int charge) {
        D_00437DD0.lcg[0]=seed;
        BlgEnemy e{};
        e.usableCharge=u8(charge);
        e.unk47=setup.strategy;
        std::copy(setup.weights.begin(),setup.weights.end(),D_0058FD40[e.unk47]);
        for(int i=2;i<4;++i) {
            auto& g=setup.gear[i];
            auto& list=e.weapons[func_00562130(g.item)];
            require(!list.count);
            list.entry[list.count++]={g.item,g.cost,0};
        }
        BlgDecision decision;
        func_0052AC08(&e,nullptr,&decision);
        require(decision.kind==1 && decision.target==0);
        return decision;
    }
    struct SentoComd { u8 unk0=255,unk1[12]{},unkD{}; u16 unkE{},unk10{}; };
    static_assert(sizeof(SentoComd)==sizeof(BattleCommand));
    struct SentoActResult {
        u8 chara[13],hit[11][12];
        int hp[11][12],tp[11][12],unk174[11][12],unk48C[11][12];
    };
    struct GlbRecBFA8 { s16 unk2; u8 unk5,unkF; };
    struct { u32 lcg[1]; } D_00437DD0;
    struct { u16 unk20; } unk22FC[983]{};
    GlbRecBFA8 unkBFA8[12]{};
    GlbRecBFA8* GLB_EQUIP=unkBFA8;
    struct { u32 unk74{}; } unk1DA8[1];
    struct { u8 unk0{}; } unkB90[1];
    u8 unkB89[1]{};
    struct { u16 unk0=0xffff; } unk12F60[5];
    struct { u16 unk2{}; } unk12FB0[270];
    struct { u32 unk5C{}; } unk1BAE8[1];
    struct { u8 unk1C[3]; } unk12024[1]{};
    u8 unk12F53=1;
    u16 D_0059DE20[256]{},D_0059DE60[5]{},D_0059DE70[8]{};
    u8 D_005EC4C0[12]{},D_005EC4D0[12]{},D_005EC5C0[2]{},D_005EC5C8[2]{},counterUser[8]{};
    SentoComd D_005EC4E0[12];
    SentoActResult actionResult[8]{},counterResult[8][8]{};
    const BattleSetup& setup;
    Turn out;
    explicit FirstTurn(const BattleSetup& s):setup(s) {
        out.player=s.player;
        out.enemy=s.opponents[2];
        out.enemies=s.opponents;
        for(int i=0;i<5;++i) unk12F60[i].unk0=s.opponents[i].id;
        for (int i=0;i<(s.terrain?12:4);i++) {
            if(s.terrain && i>=2 && (i-2)%2>=s.units[(i-2)/2].count) continue;
            auto& g=s.gear[i];
            require(g.item<983);
            unk22FC[g.item].unk20=u16(i);
            unkBFA8[i]={g.power,g.critical,g.kind};
        }
    }
    const auto& stats(int id) const { if(id && setup.terrain) return setup.units.at(id-6).stats; require(id==0 || id==8); return setup.stats[id==8]; }
    Combatant& unit(int id) { if(id && setup.terrain) return out.enemies.at(id-6); require(id==0 || id==8); return id==0?out.player:out.enemy; }
    int Naibu_GetMsSpeed(int i) { return stats(i).speed; }
    int Naibu_GetCharHanno(int i) { return stats(i).reaction; }
    int Naibu_GetMsKakuto(int i) { return stats(i).melee; }
    int Naibu_GetMsShageki(int i) { return stats(i).ranged; }
    int Naibu_GetCharKakuto(int i) { return stats(i).pilotMelee; }
    int Naibu_GetCharShageki(int i) { return stats(i).pilotRanged; }
    int Naibu_GetMsSoko(int i) { return stats(i).armor; }
    int Naibu_GetNowHp(int i) { return i==0 || (i>=6 && i<=10 && unk12F60[i-6].unk0!=0xffff)?unit(i).hp:0; }
    int Naibu_GetMaxHp(int i) { return i==0?setup.playerMax:setup.units.at(i-6).maxHp; }
    int Naibu_GetNowTp(int i) { return unit(i).tp; }
    int Naibu_HpZogen(int i,int delta) { return unit(i).hp=std::clamp(unit(i).hp+delta,0,Naibu_GetMaxHp(i)); }
    int SentoNaibu_GetNowCharge(int i) { return unit(i).charge; }
    int SentoNaibu_KodoKanoChk(int i) { return Naibu_GetNowHp(i)>0?0:-1; }
    int TekiMikataHantei(int i) { return i==0?1:i>=6 && i<=10 && unk12F60[i-6].unk0!=0xffff?2:-1; }
    int Naibu_MsJyotaiChk(int i,int flag) { return flag==6 && !Naibu_GetNowHp(i); }
    // Both prologue units begin without status effects, skills or special parts.
    int Naibu_GetMsJyotaiIjyo(int,s8*) { return 0; }
    int Naibu_CharJyotaiChk(int,int) { return 0; }
    int SentoNaibu_SentoTokushuChk(int,int) { return 0; }
    void func_005645E0(SentoComd* c) { require(!unit(c->unk0).status && !unit(c->unk0).flags); }
    int Naibu_GetCharSeishin(int) { throw std::runtime_error("Unexpected spirit modifier"); }
    int Sento_GetSentoTurn() { return 0; }
    int SentoNaibu_ChargeHangekiChk(int) { throw std::runtime_error("Unexpected skill"); }
    void SK_WeaponTypeSet(u8,u16*) {} // Only read for kind 3.
    void func_00556B60() {
        for (auto& a:actionResult) std::memset(a.hit,255,sizeof a.hit);
        for (auto& row:counterResult) for (auto& a:row) std::memset(a.hit,255,sizeof a.hit);
    }
    void PS2_SysError2(const char*,int) { throw std::runtime_error("Invalid tutorial equipment"); }
    int SentoNaibu_GetSobiBuki(int id,u16* items,u16* mounts) {
        if(id && setup.terrain) {
            int count=setup.units.at(id-6).count;
            for(int i=0;i<count;i++) {
                items[i]=setup.gear[2+2*(id-6)+i].item;
                mounts[i]=u16(func_00562130(items[i]));
            }
            return count;
        }
        for(int i=0;i<2;++i) {
            items[i]=setup.gear[(id==8?2:0)+i].item;
            mounts[i]=id==8?u16(func_00562130(items[i])):setup.attacks[i].mount;
        }
        return 2;
    }
#define GLB_DATA this
#include "turn_recovered.inl"
#undef GLB_DATA
    u32 roll(u32 n) { return ((RND_Godo0()>>8)*n)>>24; }
    // Single valid target, no cover, status, evade parts or multi-hit effects.
    // Retain the random target shuffle even with one eligible target.
    void func_00557128(SentoComd* c,SentoActResult* act,u8 counter,u8 confused) {
        require(!confused && c->unkD==1 && c->unkE<983);
        u8 user=c->unk0,target=c->unk1[0];
        if(!Naibu_GetNowHp(target)) return;
        const auto& item=setup.gear[unk22FC[c->unkE].unk20];
        require(item.item==c->unkE && target!=user && (counter || unit(user).charge>=item.cost));
        std::memset(act->chara,255,sizeof act->chara);
        act->chara[0]=user; act->chara[1]=target;
        for(int n=0;n<20;) {
            auto a=roll(11),b=roll(11);
            if(a!=b) ++n;
        }
        if (!counter) unit(user).charge-=item.cost;
        int miss=std::clamp((SentoNaibu_GetHayasa(target)/SentoNaibu_GetHayasa(user))*10-10,0,50);
        s32 dmg[3]{};
        u8 code=12;
        if (roll(100)<item.accuracy && int(roll(100))>=miss) {
            auto result=func_005621A0(user,target,c->unkE,dmg,0);
            func_00562538(user,target,dmg);
            code=dmg[0]<0?u8(13+(result&1)):255;
            if (!Naibu_HpZogen(target,dmg[0])) code=u8(18+(result&1));
        }
        act->hit[target][0]=code;
        out.hits.push_back({user,target,code,unit(user).charge,item.item,dmg[0],
                            unit(target).hp,counter!=0,func_00562130(item.item)==0,item.name});
    }
    Turn calculate(const BattleCommand& player,u32 seed) {
        require(player.actor==0 && player.targets[0]>=6 && player.targets[0]<=10 && Naibu_GetNowHp(player.targets[0])>0 && player.targets[1]==255 && player.kind==1 &&
            (player.item==setup.gear[0].item || player.item==setup.gear[1].item));
        D_00437DD0.lcg[0]=seed;
        out.initialSeed=seed;
        SentoComd cmd[12]{};
        cmd[0]=std::bit_cast<SentoComd>(player);
        if(setup.terrain) {
            for(int i=0;i<5;++i) {
                auto& e=out.enemies[i];
                if(e.id==0xffff || e.hp<=0) continue;
                int count=setup.units[i].count;
                int first=count>1?roll(count):0;
                for(int j=0;j<count;++j) {
                    auto& g=setup.gear[2+2*i+(first+j)%count];
                    if(g.cost>e.charge) continue;
                    cmd[6+i]={u8(6+i),{0,255},1,g.item,0xff};
                    break;
                }
            }
        } else {
        auto decision=choose(seed,out.enemy.charge);
        out.afterDecision=D_00437DD0.lcg[0];
        cmd[8]={8,{decision.target,255},decision.kind,decision.waza,decision.unk4};
        }
        out.speed[0]=SentoNaibu_GetHayasa(0); out.speed[1]=SentoNaibu_GetHayasa(player.targets[0]);
        SK_ConfusionCheck(cmd);
        SK_SentoKeisanMain(cmd);
        out.rng=D_00437DD0.lcg[0];
        for (auto* u:{&out.player,&out.enemy}) if (u->hp>0)
            u->charge=u8(std::min(int(u->maxCharge),u->charge+2));
        if(setup.terrain) {
            for(auto& e:out.enemies) if(e.id!=0xffff && e.hp>0)
                e.charge=u8(std::min(int(e.maxCharge),e.charge+2));
            out.enemy=out.enemies[player.targets[0]-6];
        }
        require(!out.hits.empty());
        return std::move(out);
    }
};
