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
    GlbRecBFA8 unkBFA8[std::tuple_size_v<decltype(BattleSetup::gear)>]{};
    GlbRecBFA8* GLB_EQUIP=unkBFA8;
    struct { u32 unk74{}; } unk1DA8[1];
    // Sento uses two names for the same party and enemy records. Keep both
    // views on a single set of slots, including three reserve positions.
    struct Ally : Combatant { u8 msNo{}; };
    std::array<Ally,6> chara{};
    std::array<Combatant,5> teki{};
    u8 mikata[6]{255,255,255,255,255,255};
    struct Limit { int maxHp{}; };
    Limit msHp[6]{},tekiHp[5]{};
    struct { u8 hpNo{}; } tekiKind[270]{};
    u8 D_005DD8F0[5]{};
    // The initial party has no resistance parts.
    struct { u8 unk0{}; } unkB90[6];
    u8* unkB89=mikata;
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
        mikata[0]=0;
        static_cast<Combatant&>(chara[0])=s.player;
        msHp[0].maxHp=s.playerMax;
        if(!chara[0].hp) chara[0].flags=0x40;
        if(s.paired()) {
            mikata[1]=2;
            static_cast<Combatant&>(chara[2])=s.partner;
            chara[2].msNo=2;
            msHp[2].maxHp=s.partnerMax;
        }
        if(s.recruited()) {
            mikata[2]=1; // Compact native record index. Keep the original pilot ID in Combatant.
            static_cast<Combatant&>(chara[1])=s.third;
            chara[1].msNo=1;
            msHp[1].maxHp=s.thirdMax;
        }
        teki=s.opponents;
        for(int i=0;i<5;++i) {
            if(teki[i].id==0xffff) continue;
            require(teki[i].id<std::size(tekiKind));
            tekiKind[teki[i].id].hpNo=u8(i);
            tekiHp[i].maxHp=s.units[i].maxHp;
            D_005DD8F0[i]=teki[i].maxCharge;
        }
        for (int i=0;i<(s.terrain?int(s.gear.size()):4);i++) {
            if(i>=12 && !s.gear[i].item) continue;
            if(s.terrain && i>=2 && i<12 && (i-2)%2>=s.units[(i-2)/2].count) continue;
            auto& g=s.gear[i];
            require(g.item<983);
            unk22FC[g.item].unk20=u16(i);
            unkBFA8[i]={g.power,g.critical,g.kind};
        }
    }
    const auto& stats(int id) const { if(id==2 && setup.recruited()) return setup.thirdStats; if(id==1 && setup.paired()) return setup.partnerStats; if(id && setup.terrain) return setup.units.at(id-6).stats; require(id==0 || id==8); return setup.stats[id==8]; }
    Combatant& unit(int id) {
        if(id>=0 && id<6) return chara.at(mikata[id]);
        return teki.at(id-6);
    }
    int Naibu_GetMsSpeed(int i) { return stats(i).speed; }
    int Naibu_GetCharHanno(int i) { return stats(i).reaction; }
    int Naibu_GetMsKakuto(int i) { return stats(i).melee; }
    int Naibu_GetMsShageki(int i) { return stats(i).ranged; }
    int Naibu_GetCharKakuto(int i) { return stats(i).pilotMelee; }
    int Naibu_GetCharShageki(int i) { return stats(i).pilotRanged; }
    int Naibu_GetMsSoko(int i) { return stats(i).armor; }
    // Naibu_SetMsJyotaiIjyo case 6. Other effects require the special parts table.
    int Naibu_SetMsJyotaiIjyo(u8 id,s8 effect) {
        require(effect==6);
        if(TekiMikataHantei(id)<0) return -1;
        auto& u=unit(id);
        if(u.flags&0x40) return 2;
        u.flags=0x40;
        u.status&=0x30;
        return 1;
    }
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
        if(id<3 && setup.terrain) {
            for(int i=0;i<setup.count[id];++i) {
                items[i]=setup.choice(id,i).item;
                mounts[i]=setup.positions[id][i];
            }
            return setup.count[id];
        }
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
#define NAIBU_DATA this
#define GLB_DATA this
#include "turn_recovered.inl"
#undef GLB_DATA
#undef NAIBU_DATA
    u32 roll(u32 n) { return ((RND_Godo0()>>8)*n)>>24; }
    // Single valid target, no cover, status, evade parts or multi-hit effects.
    // Retain the random target shuffle even with one eligible target.
    void func_00557128(SentoComd* c,SentoActResult* act,u8 counter,u8 confused) {
        // SENTO func_00557128 cases 5 and 6. The recovered turn order
        // prioritizes Defend and func_00562538 applies its damage reduction.
        if(c->unkD==5 || c->unkD==6) {
            u8 who=c->unk0;
            auto& ally=unit(who);
            std::memset(act->chara,255,sizeof act->chara);
            act->chara[0]=who;
            act->hit[who][0]=c->unkD-1;
            if(c->unkD==5) D_005EC4C0[who]=1;
            else ally.charge=u8(std::min(SentoNaibu_GetMaxCharge(who),ally.charge+((setup.suitFlags[who]&0x04000000)?2:1)));
            out.hits.push_back({who,who,u8(c->unkD-1),ally.charge,0xffff,0,ally.hp,false,false,
                                c->unkD==5?"Defend":"Charge"});
            return;
        }
        if(c->unkD==2) {
            // SENTO func_00557128 case 2, ComonNaibu_GetTechKaihukuryo kinds 14, 12 and 11.
            u8 user=c->unk0,target=c->unk1[0];
            require(user<3 && target<3 && (c->unkE>=18 && c->unkE<=20));
            auto& list=setup.repairs[user];
            auto it=std::find_if(list.begin(),list.end(),[&](auto& t){return t.id==c->unkE;});
            require(it!=list.end());
            auto& caster=unit(user);
            if(!caster.charge || caster.tp<it->tp || !unit(target).hp) return;
            int stat=setup.intelligence[user];
            int amount=c->unkE==20?Naibu_GetMaxHp(target):c->unkE==18?35+int(roll(11))+stat/2:(180+int(roll(21))+stat)*3/2;
            int before=unit(target).hp;
            int after=Naibu_HpZogen(target,std::min(amount,Naibu_GetMaxHp(target)-before));
            caster.tp-=u16(it->tp);
            --caster.charge;
            std::memset(act->chara,255,sizeof act->chara);
            act->chara[0]=user; act->chara[1]=target;
            out.hits.push_back({user,target,0,caster.charge,c->unkE,after-before,after,false,false,it->name});
            return;
        }
        if(c->unkD==4) {
            u8 user=c->unk0,target=c->unk1[0];
            int n=c->unkE==858;
            require(user<3 && target<3 && (c->unkE==852 || n));
            std::memset(act->chara,255,sizeof act->chara);
            auto& ally=unit(target);
            int before=ally.hp;
            if((n && before) || (!n && (!before || before>=Naibu_GetMaxHp(target)))) return;
            require(out.used[n]<setup.stock[n]);
            ++out.used[n];
            if(n) ally.flags&=~0x40;
            int after=Naibu_HpZogen(target,n?50:150);
            act->chara[0]=user; act->chara[1]=target;
            out.hits.push_back({user,target,0,unit(user).charge,c->unkE,after-before,after,false,false,
                                n?"Regeneration Kit":"Repair Kit"});
            return;
        }
        require(!confused && c->unkD==1 && c->unkE<983);
        u8 user=c->unk0,target=c->unk1[0];
        std::memset(act->chara,255,sizeof act->chara);
        if(Naibu_GetNowHp(target)<=0) {
            if(counter) return;
            int first=user<6?6:0, last=user<6?11:3;
            int next=first;
            while(next<last && Naibu_GetNowHp(next)<=0) ++next;
            if(next==last) return;
            target=u8(next);
        }
        const auto& item=setup.gear[unk22FC[c->unkE].unk20];
        require(item.item==c->unkE && target!=user && (counter || unit(user).charge>=item.cost));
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
    Turn calculate(const BattleCommand& player,u32 seed,const BattleCommand& queued={},const BattleCommand& second={}) {
        D_00437DD0.lcg[0]=seed;
        out.initialSeed=seed;
        SentoComd cmd[12]{};
        for(auto* order:{&player,&queued,&second}) {
            if(order->actor==255) continue;
            int who=order->actor;
            if(order->kind==5 || order->kind==6) {
                require(setup.terrain && who<3 && Naibu_GetNowHp(who)>0 && order->targets[0]==who);
                cmd[who]=std::bit_cast<SentoComd>(*order);
                continue;
            }
            if(order->kind==4 || order->kind==2) {
                require(who<3 && Naibu_GetNowHp(who)>0 && order->targets[0]<3 &&
                        TekiMikataHantei(order->targets[0])==1);
                cmd[who]=std::bit_cast<SentoComd>(*order);
                continue;
            }
            require(who<3 && Naibu_GetNowHp(who)>0 && order->targets[0]>=6 && order->targets[0]<=10 &&
                    Naibu_GetNowHp(order->targets[0])>0 && order->targets[1]==255 && order->kind==1);
            bool available=false;
            for(int j=0;j<setup.count[who];++j) if(order->item==setup.choice(who,j).item) available=true;
            require(available);
            cmd[who]=std::bit_cast<SentoComd>(*order);
        }
        if(setup.terrain) {
            for(int i=0;i<5;++i) {
                auto& e=teki[i];
                if(e.id==0xffff || e.hp<=0) continue;
                int count=setup.units[i].count;
                int first=count>1?roll(count):0;
                for(int j=0;j<count;++j) {
                    auto& g=setup.gear[2+2*i+(first+j)%count];
                    if(!g.usable(e.charge)) continue;
                    u8 alive[3]{}, n=0;
                    for(u8 a=0;a<3;++a) if(Naibu_GetNowHp(a)>0) alive[n++]=a;
                    require(n>0);
                    u8 victim=alive[n==1?0:roll(n)];
                    cmd[6+i]={u8(6+i),{victim,255},1,g.item,0xff};
                    break;
                }
            }
        } else {
        auto decision=choose(seed,teki[2].charge);
        out.afterDecision=D_00437DD0.lcg[0];
        cmd[8]={8,{decision.target,255},decision.kind,decision.waza,decision.unk4};
        }
        out.speed[0]=SentoNaibu_GetHayasa(player.actor); out.speed[1]=SentoNaibu_GetHayasa(player.targets[0]);
        SK_ConfusionCheck(cmd);
        SK_SentoKeisanMain(cmd);
        out.rng=D_00437DD0.lcg[0];
        for(u8 id=0;id<=10;++id) if(Naibu_GetNowHp(id)>0) {
            auto& u=unit(id);
            // SENTO func_0051D7E0 state 0x16.
            int gain=2;
            if(id<3) gain+=(setup.suitFlags[id]&0x02000000)!=0;
            if(id>=6) {
                auto flags=setup.enemyFlags[id-6];
                gain+=(flags&0x80?1:0)+(flags&0x100?2:0)+(flags&0x200?3:0);
            }
            u.charge=u8(std::min(SentoNaibu_GetMaxCharge(id),u.charge+gain));
        }
        out.player=chara[mikata[0]];
        if(setup.recruited()) out.third=chara[1];
        if(setup.paired()) out.partner=chara[2];
        out.enemies=teki;
        out.enemy=teki[player.kind==1?player.targets[0]-6:2];
        require(!out.hits.empty());
        return std::move(out);
    }
};
