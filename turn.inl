// Native context for the unmodified tutorial party, with a single live enemy.
// Normal logic pattern 1 at full health reaches func_0052AC08. The second
// logic pass only revises kind 3, never a standard attack.
struct FirstTurn {
#include "enemy_types.inl"
    u8 D_0058FD40[8][4]{};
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
        manager.unk2=manager.unk3=1;
        BlgEnemy e{};
        e.usableCharge=u8(charge);
        e.unk47=setup.strategy;
        std::copy(setup.weights.begin(),setup.weights.end(),D_0058FD40[e.unk47]);
        for(int i=2;i<4;++i) {
            auto& g=setup.gear[i];
            auto& list=e.weapons[func_00562130(g.item)];
            require(!list.count);
            list.entry[list.count++]={g.item,s8(g.cost),0};
        }
        BlgDecision decision{0,14,0xffff,0xffff};
        func_0052AC08(&e,nullptr,&decision);
        require(decision.kind==1 && decision.target==0);
        return decision;
    }
    struct SentoComd { u8 unk0=255,unk1[12]{},unkD{}; u16 unkE{},unk10{}; };
    static_assert(sizeof(SentoComd)==sizeof(BattleCommand));
    struct GlbRecBFA8 { s16 unk2; u8 unk5,unkF,unk14,unk0,unk4,unk6,unk7,unkE,unk1A; u32 unk10; };
    struct { u32 lcg[1]; } D_00437DD0;
    struct { u16 unk20; u8 unk1F; } unk22FC[984]{};
    GlbRecBFA8 unkBFA8[440]{};
    GlbRecBFA8* GLB_EQUIP=unkBFA8;
    struct GlbPartEntry { u16 type,part; };
    struct GlbRec1DA8 { u32 unk74{},unk78{}; GlbPartEntry unk22[6]; u16 unk52[10]; } unk1DA8[6]{};
    struct { u32 unk10; } unkF6A8[440]{};
    struct Pilot { u16 unk20[28],unk58[14]; } unk1880[6]{};
    struct EnemyPilot { u16 unk1C[28],unk54[14]; } unk144C8[270]{};

    struct TekiData;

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
    u8 unk225AD=5;
    u8 D_005DD808[11][2]{},D_005DD820[11][4]{},D_005DD880[110]{};
    s32 D_005DD850[11]{};
    u16 reactionWeapon[11]{};
    struct { u8 unk0{}; } unkB90[6];
    u8* unkB89=mikata;
    struct { u16 unk2{},unk4{}; u8 unk10{},unk11{},unk12{},unk13{}; } unk12FB0[270];
    struct GlbRec1BAE8 { u32 unk5C{},unk60{}; GlbPartEntry unk22[6]; u16 unk3A[6]; } unk1BAE8[270]{};
    struct TekiData { GlbRec1BAE8* ms; EnemyPilot* kind; };
    struct MemberRef { u8 unk0; } refs[3]{};
    struct MikataData { MemberRef* chara; GlbRec1DA8* msRec; Pilot* charRec; };
    struct GlbRec12024 { u8 unk1A{},unk1C[3]{255,255,255},unk18{},unk19{},unk1B{},unk1F{},unk20{},unk22{}; } unk12024[111]{};
    u8 unk12F53=1;
    u8 D_0059DE20[256]{};
    u16 D_0059DE60[5]{7,9,11,13,21},D_0059DE70[8]{33,29,31,36,39,35,15,42};
    u8 D_005EC4C0[12]{},D_005EC4D0[12]{},D_005EC5C0[2]{},D_005EC5C8[2]{},counterUser[8]{};
    SentoComd D_005EC4E0[12];
    SentoActResult actionResult[8]{},counterResult[8][8]{};
    using s64=int64_t;
    struct GlbRec116D8 { u8 unk18{},unk21{},unk1F{},unk1A{},unk1B{},unk1C[3]{}; } unk116D8[70]{};
    u8 unk12F5E{};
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
        for(int i=0;i<3;++i) if(mikata[i]!=255) {
            unkB90[mikata[i]].unk0=mikata[i];
            unk1DA8[mikata[i]].unk74=s.suitFlags[i];
            if(!unit(i).hp) unit(i).flags|=0x40;
            for(auto& boost:s.boosts[i]) {
                auto& rec=unk12024[boost.id];
                rec.unk1A=boost.kind;
                rec.unk1C[0]=boost.effect;
                rec.unk1C[1]=boost.effect2;
                rec.unk1C[2]=boost.effect3;
            }
            for(auto& tech:s.techniques[i]) {
                require(tech.id<70);
                unk116D8[tech.id]={u8(tech.tp),tech.formula,tech.accuracy};
            }
        }
        teki=s.opponents;
        for(int i=0;i<5;++i) {
            if(teki[i].id==0xffff) continue;
            if(!teki[i].hp) teki[i].flags|=0x40;
            require(teki[i].id<std::size(tekiKind));
            unk12FB0[teki[i].id].unk2=u16(i);
            unk1BAE8[i]={s.enemyResist[i],s.enemyFlags[i]};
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
            unkBFA8[i]={g.power,g.critical,g.kind,g.attribute};
        }
        syncTimers(false);
        if(setup.logic) loadLogic();
    }
    void syncTimers(bool save) {
        for(int id=0;id<11;++id) {
            if(id<6 && mikata[id]==255) continue;
            int slot=id<6?mikata[id]:id;
            auto& u=unit(id);
            auto sync=[&](auto& values,u8* buf) {
                if(save) std::copy_n(buf,values.size(),values.begin());
                else std::copy(values.begin(),values.end(),buf);
            };
            sync(u.msTurns,D_005DD808[slot]);
            sync(u.pilotTurns,D_005DD820[slot]);
            sync(u.specialTurns,D_005DD880+10*slot);
        }
    }
    const auto& stats(int id) const { if(id==2 && setup.recruited()) return setup.thirdStats; if(id==1 && setup.paired()) return setup.partnerStats; if(id && setup.terrain) return setup.units.at(id-6).stats; require(id==0 || id==8); return setup.stats[id==8]; }
    Combatant& unit(int id) {
        if(id>=0 && id<6) return chara.at(mikata[id]);
        return teki.at(id-6);
    }
    int Naibu_GetMsSpeed(int i) { return stats(i).speed; }
    int Naibu_GetCharHanno(int i) { return pilotStat(i,stats(i).reaction); }
    int Naibu_GetMsKakuto(int i) { return stats(i).melee; }
    int Naibu_GetMsShageki(int i) { return stats(i).ranged; }
    int Naibu_GetCharKakuto(int i) { return pilotStat(i,stats(i).pilotMelee); }
    int Naibu_GetCharShageki(int i) { return pilotStat(i,stats(i).pilotRanged); }
    // Confusion, basic weapon and inactive branches of func_005645E0.
    void func_005645E0(SentoComd* cmd) {
        auto id=cmd->unk0;
        if(Naibu_CharJyotaiChk(id,1)!=1) return;
        if(setup.logic) { confuseRetail(cmd); return; }
        auto chance=RND_Godo0()>>25;
        if(chance<(id<6?16:32)) return;
        bool own=chance>=(id<6?64:128);
        u8 choices[]={0,1,2,3};
        for(int k=0;k<20;) {
            auto a=roll(4),b=roll(4);
            if(a!=b) { std::swap(choices[a],choices[b]); ++k; }
        }
        D_005EC4D0[id]=1;
        for(auto kind:choices) {
            if(kind==0) break;
            if(kind!=1) continue;
            u16 items[8]{},pos[8]{};
            int n=SentoNaibu_GetSobiBuki(id,items,pos),count=0;
            for(int k=0;k<n;++k)
                if(setup.gear[unk22FC[items[k]].unk20].usable(unit(id).charge)) items[count++]=items[k];
            if(!count) continue;
            cmd->unkD=1; cmd->unkE=items[roll(count)];
            int start=(id<6)!=own?6:0,size=start?5:3;
            int slot=int(roll(size));
            for(int k=0;k<size;++k) {
                int target=start+(slot+k)%size;
                if(Naibu_GetNowHp(target)>0) { cmd->unk1[0]=u8(target); cmd->unk1[1]=255; return; }
            }
        }
        cmd->unkD=0; cmd->unk1[0]=255;
    }
    int pilotStat(int i,int base) {
        return base-((unit(i).status&32)?base/2:(unit(i).status&16)?base*30/100:0);
    }
    int Naibu_GetCharChiryoku(int i) { return pilotStat(i,i>=6?setup.units.at(i-6).intelligence:setup.intelligence.at(i)); }
    int Naibu_GetCharSeishin(int i) {
        int base=i>=6?setup.units.at(i-6).spirit:setup.spirit.at(i);
        auto flags=i>=6?setup.enemyResist.at(i-6):setup.suitFlags.at(i);
        return pilotStat(i,base)+((flags&0x800)?base/5:(flags&0x400)?base/10:0);
    }
    int Sento_GetSentoTurn() { return setup.round; }
    void SK_WeaponTypeSet(u8 who,u16* weapons) {
        std::fill_n(weapons,9,u16(0xffff));
        if(setup.logic) { retailWeapons(who,weapons); return; }
        if(who>=3) return;
        if(setup.terrain) std::copy_n(setup.comboSlots[who].begin(),9,weapons);
        else for(int i=0;i<setup.count[who];++i)
            if(setup.positions[who][i]==0) weapons[0]=setup.choice(who,i).item;
    }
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
            if(setup.count[id]<7) items[setup.count[id]]=mounts[setup.count[id]]=65535;
            return setup.count[id];
        }
        if(id>=6 && setup.logic) {
            auto& ms=unk1BAE8[unk12FB0[unit(id).id].unk2];
            int n=0;
            while(n<6 && ms.unk22[n].type!=65535 && ms.unk22[n].part!=65535) {
                items[n]=ms.unk22[n].part;
                mounts[n]=ms.unk22[n].type;
                ++n;
            }
            items[n]=mounts[n]=65535;
            return n;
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
#include "enemy.inl"
#include "turn_recovered.inl"
#undef GLB_DATA
#undef NAIBU_DATA
    u32 roll(u32 n) { return ((RND_Godo0()>>8)*n)>>24; }
    // func_00557128 shuffles eleven slots, including the empty ones.
    std::array<u8,11> shuffleTargets() {
        std::array<u8,11> order{};
        order.fill(255);
        for(int j=0;j<8;++j) {
            u8 id=u8(j<3?j:j+3);
            if(Naibu_GetNowHp(id)>0) order[j]=id;
        }
        for(int n=0;n<20;) {
            auto a=roll(11),b=roll(11);
            if(a!=b) { std::swap(order[a],order[b]); ++n; }
        }
        return order;
    }
    // SENTO D_0059DE80, D_0059DEF0 and func_00557128. Resolve
    // resistance before committing effects in bit order on surviving units.
    u32 effectMask(u8 target,std::array<u8,3> effects) {
        constexpr u8 chances[]={40,60,80,100,40,60,80,100,60,100,100,40,60,100,60,80};
        u32 mask=0;
        auto resist=target<3?setup.suitFlags[target]:setup.enemyResist.at(target-6);
        auto extra=target<3?0:setup.enemyFlags.at(target-6);
        for(auto effect:effects) {
            if(effect==255) break;
            if(roll(100)>=(effect>=13 && effect<=28?chances[effect-13]:100)) continue;
            if(effect<6) mask|=1u<<(7+effect);
            else if(effect<12) {
                if(!SentoNaibu_SentoTokushuChk(target,14) && !SentoNaibu_SentoTokushuChk(target,12)
                    && !(extra&(8u|(1u<<((effect-6)/2))))) mask|=1u<<(7+effect);
            } else if(effect<=26) {
                if(SentoNaibu_SentoTokushuChk(target,14)) continue;
                int type=effect==12?0:effect<=16?1:effect<=20?2:3;
                if((resist&(1u<<(2*type))) && (RND_Godo0()>>25)>=64) continue;
                mask|=1u<<(type<3?type:effect<=22?21:effect==23?22:23);
            } else if(effect>=32 && effect<=35) mask|=1u<<(effect==35?29:effect-29);
        }
        return mask;
    }
    void commitEffects(u8 target,u32 mask) {
        constexpr s8 kinds[]={0,2,4,1,3,5,6,9,7,13,11,17,15,10,8,14,12,18,16,21,20,0,1,2,5,4,3,6,7,8};
        for(int i=0;i<30;++i) if(mask&(1u<<i)) {
            if(i<21) Naibu_SetMsJyotaiIjyo(target,kinds[i]);
            else Naibu_SetCharJyotaiIjyo(target,kinds[i]);
        }
    }
    void applyEffects(u8 target,std::array<u8,3> effects) {
        commitEffects(target,effectMask(target,effects));
    }
    void resolveStatusTech(u8 target,std::array<u8,3> effects) {
        auto set=effectMask(target,effects);
        u32 clear=0;
        for(auto e:effects) {
            if(e>=36 && e<=38) clear|=1u<<(e-36);
            if(e==40) clear|=1u<<20;
            if(e>=41 && e<=43) clear|=1u<<(e-20);
            if(e==44) clear|=(unit(target).status&32)?1u<<24:1u<<25;
            if(e==45) clear|=1u<<30;
            if(e==46) clear|=0x03e00000;
            if(e==47) clear|=0x20001fb8;
        }
        constexpr s8 cure[]={0,2,4,1,3,5,6,10,8,14,12,18,16,11,9,15,13,19,17,21,20,0,1,2,5,4,3,6,7,8,9,10};
        for(int i=0;i<32;++i) if(clear&(1u<<i)) {
            if(i<21) Naibu_SetMsJyotaiKaijyo(target,cure[i]);
            else Naibu_SetCharJyotaiKaijyo(target,cure[i]);
        }
        commitEffects(target,set);
    }
    bool blocked(u8 target,u16 id) {
        return func_00562130(id)?func_00564268(target) || func_005642C8(target,id) ||
                                 func_005643C0(target,id):func_005641F8(target);
    }
    void skipAction(u8 user,const std::string& name,int cost,SentoActResult* act) {
        std::memset(act->chara,255,sizeof act->chara);
        act->chara[0]=user; act->hit[user][0]=31;
        auto& u=unit(user);
        u.charge=u8(std::max(0,u.charge-cost));
        out.hits.push_back({user,user,31,u.charge,0xffff,0,u.hp,false,false,name});
    }
    // First-strike responses to basic attacks in func_00557128.
    bool intercept(u8 attacker,int state,SentoActResult* act) {
        for(u8 j=0;j<3;++j) {
            if(SentoNaibu_SentoTokushuChk(j,s8(state))<=0 || (unit(j).flags&0x54) || (unit(j).status&6)) continue;
            auto item=reactionWeapon[j];
            s32 dmg[3]{};
            auto hit=blocked(attacker,item)?0:func_005621A0(j,attacker,item,dmg,0);
            func_00562538(j,attacker,dmg);
            auto hp=Naibu_HpZogen(attacker,dmg[0]);
            if(hp && (hit&2)) Naibu_SetCharJyotaiIjyo(attacker,unit(attacker).status&16?5:4);
            u8 code=u8(!dmg[0]?20:(hp?13:18)+(hit&1));
            act->hit[attacker][0]=code;
            out.hits.push_back({j,attacker,code,unit(j).charge,item,dmg[0],hp,false,false,
                                state==5?"Snipe Assist":state==6?"Counter Snipe":"Intercept Snipe"});
            return true;
        }
        return false;
    }
    void useBoost(SentoComd* c,SentoActResult* act) {
        u8 user=c->unk0;
        auto& list=setup.boosts.at(user);
        auto it=std::find_if(list.begin(),list.end(),[&](auto& m){return m.id==c->unkE;});
        require(it!=list.end() && setup.canBoost(user,*it));
        if(unit(user).flags&0x14 || unit(user).status&4) {
            skipAction(user,it->name,it->cost,act);
            return;
        }
        // D_0059DF40, D_0059DF48 and D_0059DFA0. Keep the original
        // swing index even when a mount in the middle is empty.
        constexpr int offsets[]={0,2,4,6,10,16,24};
        constexpr int mounts[]={0,1,4,5,2,3,7,4,5,6,2,3,7,4,5,6,2,3,7,4,5,6,0,1};
        constexpr int scale[]={100,120,140,150,160,170,170,170};
        constexpr int rates[]={600,500,400,300,250,200,150,100};
        auto& slots=setup.comboSlots[user];
        int first=0,last=1;
        u16 item=setup.choice(user,it->weapon).item;
        if(it->kind==6) {
            first=offsets[it->id-43]; last=offsets[it->id-42];
            item=0xffff;
            for(int k=first;k<last;++k) {
                auto id=slots[mounts[k]];
                if(id!=0xffff && id!=9) { item=id; break; }
            }
            require(item!=0xffff);
        } else if(it->chooseGun()) {
            bool valid=false;
            for(int k=0;k<setup.count[user];++k) {
                auto& a=setup.choice(user,k);
                if(a.item==c->unk10 && it->accepts(a)) valid=true;
            }
            require(valid);
            item=c->unk10;
        }
        auto order=shuffleTargets();
        auto id=c->unk1[0];
        if(!it->group() && Naibu_GetNowHp(id)<=0)
            for(auto candidate:order) if(candidate>=6 && candidate<11) { id=candidate; break; }
        std::memset(act->chara,255,sizeof act->chara);
        act->chara[0]=user;
        auto& caster=unit(user);
        require(caster.charge>=it->cost);
        caster.charge-=it->cost;
        int index=1;
        if(it->support()) {
            if(it->chooseGun()) reactionWeapon[user]=item;
            for(u8 target=0;target<=10;++target) {
                if((!it->group() && target!=id) || (it->group() && target>=3) || Naibu_GetNowHp(target)<=0) continue;
                act->chara[index++]=target;
                roll(100);
                applyEffects(target,{it->effect,it->effect2,it->effect3});
                switch(it->id) {
                case 15: SentoNaibu_SetSentoTokushu(user,4); break;
                case 29: SentoNaibu_SetSentoTokushu(user,5); break;
                case 31: SentoNaibu_SetSentoTokushu(user,6); break;
                case 33: SentoNaibu_SetSentoTokushu(user,7); break;
                case 35: SentoNaibu_SetSentoTokushu(target,24); break;
                case 36: SentoNaibu_SetSentoTokushu(target,10); SentoNaibu_SetSentoTokushu(target,20); break;
                case 38: SentoNaibu_SetSentoTokushu(target,21); break;
                case 39: SentoNaibu_SetSentoTokushu(target,9); SentoNaibu_SetSentoTokushu(target,22); break;
                case 41: SentoNaibu_SetSentoTokushu(target,23); break;
                case 42: SentoNaibu_SetSentoTokushu(target,14); break;
                }
                act->hit[target][0]=0x17;
            }
            out.hits.push_back({user,id,23,caster.charge,0xffff,0,unit(id).hp,false,false,it->name});
            return;
        }
        for(u8 target=6;target<=10;++target) {
            if((!it->group() && target!=id) || Naibu_GetNowHp(target)<=0) continue;
            act->chara[index++]=target;
            s32 damage[3]{};
            u8 code=12;
            // func_00563C90 and func_00563E08 roll each weapon separately.
            int miss=std::clamp(SentoNaibu_GetHayasa(target)/SentoNaibu_GetHayasa(user)*10-10,0,50);
            u32 pending=0;
            bool critical=false;
            for(int k=first;k<last;++k) {
                u16 id=it->kind==6?slots[mounts[k]]:item;
                if(id==0xffff || id==9) continue;
                auto& a=setup.gear[unk22FC[id].unk20];
                bool melee=a.kind<5 || a.kind==27 || a.kind==28 || a.kind==35;
                u16 check=(it->accuracyClass==1 || (it->accuracyClass==3 && melee))?slots[0]:id;
                if(check==0xffff) check=609;
                bool immobile=unit(target).flags&16 || unit(target).status&4;
                if(!immobile && it->accuracyClass && roll(100)>=setup.gear[unk22FC[check].unk20].accuracy) continue;
                if(int(roll(100))<(immobile || !it->accuracyClass?0:miss) || blocked(target,id)) continue;
                s32 swing[3]{};
                int flags=it->kind==4?1:it->effect==67?2:it->effect==68?4:it->effect==69?8:0;
                auto res=func_005621A0(user,target,id,swing,u8(flags));
                critical|=(res&1)!=0;
                int rate=it->kind==6?scale[k-first]:it->rate==9?(3+roll(6))*100:
                         it->rate==10?(2+roll(4))*100:rates[it->rate];
                for(int j=0;j<3;++j) damage[j]+=swing[j]*rate/100;
                pending|=effectMask(target,{it->effect,it->effect2,it->effect3});
                if(res&2) pending|=unit(target).status&16?1u<<24:1u<<25;
            }
            func_00562538(user,target,damage);
            if(damage[0]<0) {
                code=u8(13+critical);
                if(!Naibu_HpZogen(target,damage[0])) code+=5;
            }
            if(unit(target).hp) commitEffects(target,pending);
            act->hit[target][0]=code;
            out.hits.push_back({user,target,code,caster.charge,item,damage[0],unit(target).hp,
                                false,it->id==43 || (it->kind!=6 && !it->chooseGun()),it->name});
        }
    }
    void useTechnique(SentoComd* c,SentoActResult* act) {
        u8 user=c->unk0;
        auto& list=setup.techniques.at(user);
        auto it=std::find_if(list.begin(),list.end(),[&](auto& t){return t.id==c->unkE;});
        require(it!=list.end());
        const auto& tech=*it;
        out.techniqueSeed=D_00437DD0.lcg[0];
        auto order=shuffleTargets();
        auto valid=[&](u8 id){return id<11 && SentoNaibu_SelectTechTaishoChk(user,id,tech.id)==0;};
        if(SentoNaibu_TechShiyoChk(user,tech.id)!=0) { skipAction(user,tech.name,0,act); return; }
        std::array<u8,8> targets{};
        int count=0;
        if(tech.group()) {
            for(u8 id=0;id<11;++id) if(valid(id) && Naibu_GetNowHp(id)>0) targets.at(count++)=id;
        } else {
            auto id=c->unk1[0];
            if(!valid(id) || (!Naibu_GetNowHp(id) && !tech.revive())) {
                if(!tech.offensive()) id=user;
                else for(auto other:order) if(valid(other)) { id=other; break; }
            }
            if(valid(id)) targets[count++]=id;
        }
        require(count>0);
        int hits[8]={1,1,1,1,1,1,1,1};
        if(tech.target==10) {
            // Bit, Funnel, High Funnel and Fin Funnel. Allocate at least one per target.
            constexpr int totals[]={6,12,9,6};
            int total=totals[tech.id-40];
            for(int i=0;i<count-1;++i) {
                int remaining=count-1-i;
                int n=int(roll(total))+1;
                if(total-n<remaining) n=int(roll(total-remaining))+1;
                hits[i]=n; total-=n;
            }
            hits[count-1]=total;
            if(count>1) for(int n=0;n<20;) {
                auto a=roll(count),b=roll(count);
                if(a!=b) { std::swap(hits[a],hits[b]); ++n; }
            }
        }
        auto& caster=unit(user);
        caster.tp-=u16(tech.tp);
        bool energy=tech.id==38 || tech.id==39;
        if(!energy || targets[0]!=user) --caster.charge;
        std::memset(act->chara,255,sizeof act->chara);
        act->chara[0]=user;
        for(int i=0;i<count;++i) {
            auto target=targets[i];
            auto& recipient=unit(target);
            int before=recipient.hp;
            s32 dmg[3]{};
            bool landed=func_005638E8(user,target,tech.id,0)!=0;
            if(tech.statusOnly()) {
                if(landed) resolveStatusTech(target,tech.effects);
            } else if(tech.offensive()) {
                for(int k=0;k<hits[i];++k) func_00563530(user,tech.id,dmg);
                auto flags=setup.suitFlags[user];
                int bonus=tech.id==41?(flags&0x4000?15:flags&0x8000?30:0):
                          tech.id==42?(flags&0x10000?15:flags&0x20000?30:0):
                          tech.id==43 && (flags&0x40000)?30:0;
                dmg[0]+=dmg[0]*bonus/100;
                func_00562538(user,target,dmg);
                if(setup.enemyFlags[target-6]&0x2000) dmg[0]=0;
            } else if(energy) {
                int max=SentoNaibu_GetMaxCharge(target);
                recipient.charge=u8(std::min(max,recipient.charge+(tech.id==38?3:max)));
            } else if(!tech.revive() || !before) {
                dmg[0]=ComonNaibu_GetTechKaihukuryo(user,target,tech.id);
                if(tech.revive()) { roll(100); recipient.flags&=~0x40; }
            }
            int after=Naibu_HpZogen(target,dmg[0]);
            if(after && tech.id>=6 && tech.id<=11 && func_005638E8(user,target,tech.id,1))
                applyEffects(target,tech.effects);
            u8 code=!landed?12:!after?22:tech.offensive()?21:23;
            act->chara[1+i]=target; act->hit[target][0]=code;
            out.hits.push_back({user,target,code,caster.charge,tech.id,dmg[0],after,false,false,
                                landed?tech.name:tech.name+" - Miss",energy?int(recipient.charge):-1});
        }
    }
    // Basic attacks retain the original target shuffle.
    // Retain the random target shuffle even with one eligible target.
    void func_00557128(SentoComd* c,SentoActResult* act,u8 counter,u8 confused) {
        if(!setup.logic && c->unkD==0) { skipAction(c->unk0,"Unable to act",0,act); return; }
        if(setup.logic && c->unkD!=4) {
            auto actor=c->unk0;
            int hp[11]{},en[11]{};
            auto present=[&](int i) { return i<6 ? mikata[i]!=255 : i<11 && teki[i-6].id!=65535; };
            for(int i=0;i<11;++i) if(present(i)) {
                hp[i]=unit(i).hp; en[i]=unit(i).charge;
            }
            std::memset(act->target,255,sizeof act->target);
            std::memset(act->unk1D,255,sizeof act->unk1D);
            // Capture the same pre-shuffle state as the standalone technique path.
            if(c->unkD==2 && actor<3) out.techniqueSeed=D_00437DD0.lcg[0];
            resolveRetail(c,act,counter,confused);
            auto kind=c->unkD;
            auto move=c->unkE;
            auto text=[&](int index,int stride,int length) {
                auto bytes=table(setup.logic->global,index,(move+1)*stride).subspan(move*stride,length);
                return std::string(bytes.begin(),std::find(bytes.begin(),bytes.end(),0));
            };
            std::string name=kind==1?text(2,40,30):kind==2?text(6,34,24):kind==3?text(7,35,24):
                kind==5?"Defend":kind==6?"Charge":"Unable to act";
            name.erase(std::remove(name.begin(),name.end(),'\r'),name.end());
            std::replace(name.begin(),name.end(),'\n',' ');
            u16 item=kind==1 || kind==2?move:kind==3?(c->unk10==32767?609:c->unk10):65535;
            const bool energy=kind==2 && (move==38 || move==39);
            bool close=kind==1?func_00562130(move)==0:kind==3 && SK_ChargeTypeCheck(move,c->unk10,1)==1;
            bool shown[11]{};
            auto emit=[&](u8 id) {
                if(!present(id) || shown[id]) return;
                shown[id]=true;
                auto& v=unit(id);
                auto delta=v.hp-hp[id];
                if(v.hp==0 && act->unk174[id][0]<delta) delta=act->unk174[id][0];
                out.hits.push_back({actor,id,act->hit[id][0],unit(actor).charge,item,delta,v.hp,
                                    counter!=0,close && (actor<6)!=(id<6),name,energy || en[id]!=v.charge?v.charge:-1});
            };
            for(auto id:act->target) if(id!=255) emit(id);
            for(u8 i=0;i<11;++i) if(present(i) && hp[i]!=unit(i).hp) emit(i);
            if(std::none_of(shown,shown+11,[](bool v){return v;})) emit(actor);
            return;
        }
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
        if(c->unkD==3) { useBoost(c,act); return; }
        if(c->unkD==2) {
            useTechnique(c,act);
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
        require(c->unkD==1 && c->unkE<983);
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
        require(item.item==c->unkE && (confused || target!=user) && (counter || unit(user).charge>=item.cost));
        act->chara[0]=user; act->chara[1]=target;
        for(int n=0;n<20;) {
            auto a=roll(11),b=roll(11);
            if(a!=b) ++n;
        }
        if(!counter && (unit(user).flags&4)) { skipAction(user,"Overheated",item.cost,act); return; }
        if (!counter) unit(user).charge-=item.cost;
        if(user>=6 && target<3 && setup.terrain) {
            bool ranged=func_00562130(c->unkE)!=0;
            if(intercept(user,ranged?7:counter?5:6,act)) return;
            if(!ranged && !counter) for(u8 j=0;j<3;++j)
                if(SentoNaibu_SentoTokushuChk(j,4)>0 && unit(j).hp) {
                    target=act->chara[1]=j; break;
                }
        }
        int miss=std::clamp((SentoNaibu_GetHayasa(target)/SentoNaibu_GetHayasa(user))*10-10,0,50);
        s32 dmg[3]{};
        u8 code=12;
        bool immobile=user==target || unit(target).flags&16 || unit(target).status&4;
        if ((roll(100)<item.accuracy || immobile) && int(roll(100))>=(immobile?0:miss) &&
            !(counter?func_005641F8(target):blocked(target,item.item))) {
            auto result=func_005621A0(user,target,c->unkE,dmg,0);
            func_00562538(user,target,dmg);
            if(!func_00562130(item.item) && SentoNaibu_SentoTokushuChk(target,4)>0) dmg[0]/=2;
            code=dmg[0]<0?u8(13+(result&1)):255;
            if (!Naibu_HpZogen(target,dmg[0])) code=u8(18+(result&1));
            else if(result&2) Naibu_SetCharJyotaiIjyo(target,unit(target).status&16?5:4);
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
            if(order->kind==3) {
                require(who<3 && order->item<49 && (order->targets[0]==who ||
                        (order->targets[0]>=6 && order->targets[0]<=10)) && Naibu_GetNowHp(order->targets[0])>0);
                cmd[who]=std::bit_cast<SentoComd>(*order);
                continue;
            }
            if(order->kind==4 || order->kind==2) {
                require(who<3 && Naibu_GetNowHp(who)>0);
                if(order->kind==2) {
                    require(order->item<70 && SentoNaibu_SelectTechTaishoChk(who,order->targets[0],order->item)==0);
                } else require(order->targets[0]<3 && TekiMikataHantei(order->targets[0])==1);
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
        if(setup.logic) {
            for(auto& action:cmd) if(action.unk10==0x7fff) action.unk10=65535;
            decide(cmd);
            out.afterDecision=D_00437DD0.lcg[0];
            revise(cmd);
        } else if(setup.terrain) {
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
        if(!setup.logic) SK_ConfusionCheck(cmd);
        SK_SentoKeisanMain(cmd);
        memory.cancel=D_005EC5B8; memory.charge=D_005EC5B9;
        out.history=memory;
        out.rng=D_00437DD0.lcg[0];
        SentoNaibu_JyotaiJikko();
        syncTimers(true);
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
