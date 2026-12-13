// Exercise the same two passes and action dispatcher used by field encounters.
// Only the PCSX2 comparisons below modify the learned slots of a disposable pilot.
void verifyEnemyLogic(const Bytes& global,const Bytes& overlay,const EnemyModelFlags& flags) {
    Story story{};
    auto encounter=[&](unsigned id) {
        auto s=firstBattle(global,overlay,{65535,65535,id,65535,65535},0,42,&story,nullptr);
        s.modelFlags=flags;
        return s;
    };
    using F=FirstTurn;
    BattleCommand defend{};
    defend.actor=0; defend.kind=5; defend.targets[0]=0; defend.targets[1]=255;
    bool tested[111]{};
    unsigned actions=0,confused=0;
    for(unsigned i=0;i<270;++i) {
        auto s=encounter(i);
        for(unsigned round=0;round<8;++round) {
            if(round==1) s.opponents[2].charge=s.opponents[2].maxCharge;
            if(round==6) s.player.status=s.opponents[2].status=2;
            auto calc=std::make_unique<F>(s);
            auto turn=calc->calculate(defend,0x12345678+round*1985);
            require(turn.enemyCommands[2]<=6);
            actions|=1u<<turn.enemyCommands[2];
            if(round>=6) for(int id:{0,8}) if(calc->D_005EC4D0[id]) confused|=1u<<unsigned(id==8);
            for(auto& hit:turn.hits) require((hit.actor==0 || hit.actor==8) &&
                (hit.target==0 || hit.target==8) && hit.hp>=0 &&
                hit.charge<=(hit.actor==0?10:std::max(turn.enemy.maxCharge,s.opponents[2].maxCharge)));
            s.history=turn.history;
            ++s.round;
        }
        // Inspect every eligible charge list at full EN, independently of how
        // often the tactics script rolls that move. Keep the real mount mapping.
        s=encounter(i);
        s.opponents[2].charge=s.opponents[2].maxCharge;
        auto lists=std::make_unique<F>(s);
        lists->D_00437DD0.lcg[0]=0x12345678;
        lists->func_00525598(); lists->func_00525BD0();
        auto& enemy=lists->manager.unk158[0];
        for(auto& list:enemy.charges) for(int j=0;j<list.count;++j) {
            auto a=list.entry[j].f;
            require(a.no<111);
            if(a.no<49 || tested[a.no]) continue;
            F::BlgDecision d{3,0,a.no,65535};
            if(a.weaponIdx>=0) d.unk4=list.weapons[a.weaponIdx].entry[0].part;
            lists->BLGF_LogicOrgBoneChargeWeapon(&enemy,&d);
            auto battle=std::make_unique<F>(s);
            battle->D_00437DD0.lcg[0]=0x12345678;
            F::SentoComd order{8,{0,255},3,a.no,d.unk4};
            battle->func_00556B60();
            auto& act=battle->actionResult[0];
            battle->func_00557128(&order,&act,0,0);
            require(act.kind==3 && act.waza==a.no && act.unk28==-a.priority &&
                    act.unk32==s.opponents[2].charge-a.priority && !battle->out.hits.empty());
            require(act.hit[0][0]!=31 && (a.no==91 || act.unk174[0][0]<0));
            tested[a.no]=true;
        }
    }
    require((actions&0x6e)==0x6e && confused==3);
    for(int i=49;i<=110;++i) require(tested[i]==(i!=49 && i!=54 && i!=93));

    // Consecutive live turns through the menu, including a scripted enemy
    // and two other occupied slots. A preview must never advance the script.
    BattleMenu menu;
    menu.setup=firstBattle(global,overlay,{166,65535,168,65535,166},0,42,&story,nullptr);
    menu.setup.modelFlags=flags;
    menu.setup.playerMax=menu.setup.player.hp=9999;
    for(int round=0; round<6; ++round) {
        auto cursor=menu.setup.history.cur[2];
        auto seed=menu.seed;
        menu.previewEnemies();
        auto intents=menu.setup.intents;
        menu.previewEnemies();
        require(intents==menu.setup.intents && seed==menu.seed && cursor==menu.setup.history.cur[2]);
        menu.command=defend;
        menu.submit();
        require(menu.step==BattleMenu::Playback && menu.turn.history.cur[2]);
        for(menu.action=0;menu.action<menu.turn.hits.size();++menu.action) {
            auto focus=menu.focus();
            require(focus>=0 && focus<5 && menu.setup.opponents[focus].id!=65535);
            require(menu.shownHp(focus)>=0 && menu.allyShown(0).hp>=0);
        }
        menu.step=BattleMenu::Pending;
        require(!menu.won() && !menu.defeated());
        menu.advanceRound();
        require(menu.setup.round==unsigned(round+1) && menu.setup.history.cur[2]==menu.turn.history.cur[2]);
    }

    // No retail pilot learns these three entries. Enable them only in a local
    // copy, on enemy 8 with its two real weapons, to cover the dormant records.
    for(u16 move:{49,54,93}) {
        auto s=encounter(8);
        s.opponents[2].charge=10;
        auto calc=std::make_unique<F>(s);
        calc->unk144C8[calc->unk12FB0[8].unk4].unk54[0]=move;
        calc->D_00437DD0.lcg[0]=0x12345678;
        F::SentoComd order{8,{0,255},3,move,u16(move==93?531:596)};
        calc->func_00556B60();
        auto& act=calc->actionResult[0];
        calc->func_00557128(&order,&act,0,0);
        require(act.unk174[0][0]==(move==49?-51:move==54?-71:-122));
        require(act.unk32==(move==49?5:move==54?2:3));
    }

    // PCSX2 slot 23. Keep the opening Zaku's equipment, substitute the
    // Repair GM pilot, tactics and HP limit before the menu decision.
    {
        auto s=encounter(166), repair=encounter(16);
        s.round=1;
        s.player.hp=99; s.player.charge=10;
        s.opponents[2].hp=30; s.opponents[2].tp=999; s.opponents[2].charge=10;
        auto& u=s.units[2];
        auto& donor=repair.units[2];
        u.maxHp=donor.maxHp;
        u.stats.pilotMelee=donor.stats.pilotMelee;
        u.stats.pilotRanged=donor.stats.pilotRanged;
        u.stats.reaction=donor.stats.reaction;
        u.intelligence=donor.intelligence;
        u.spirit=donor.spirit;
        auto calc=std::make_unique<F>(s);
        auto data=std::make_unique<F>(repair);
        // Only the pilot and tactics change. The suit index selects
        // the Zaku's counter weapon even when its pilot orders Repair.
        auto ms=calc->unk12FB0[166].unk2;
        calc->unk12FB0[166]=data->unk12FB0[16];
        calc->unk12FB0[166].unk2=ms;
        calc->unk144C8[16]=data->unk144C8[16];
        calc->tpLimit[8]=data->tpLimit[8];
        BattleCommand cmd{};
        cmd.actor=0; cmd.kind=1; cmd.item=609; cmd.extra=255;
        cmd.targets[0]=8; cmd.targets[1]=255;
        auto turn=calc->calculate(cmd,0x96745a1b);
        auto& heal=calc->actionResult[0];
        auto& hit=calc->actionResult[1];
        require(turn.afterDecision==0x9d9e5f1a && heal.unit==8 && heal.target[0]==8 &&
                heal.kind==2 && heal.waza==18 && heal.unk174[8][0]==56 && heal.hit[8][0]==23 &&
                heal.unk32==9 && hit.unit==0 && hit.unk174[8][0]==-13 && hit.hit[8][0]==13 &&
                turn.enemies[2].hp==73 && turn.enemies[2].tp==997 &&
                turn.hits.size()==3 && turn.hits[0].charge==9 && turn.hits[2].counter &&
                turn.hits[2].delta==-25 && turn.player.hp==74);
    }

    // US windowed slots 25 and 27. Slot 25 kept the Zaku's suit and
    // counter weapon. Slot 27 supplied the boss pilot, HP and resistances.
    for(bool zam:{false,true}) {
        auto s=encounter(zam?177:166);
        auto donor=encounter(61);
        if(!zam) {
            auto& u=s.units[2];
            const auto& pilot=donor.units[2];
            u.maxHp=pilot.maxHp;
            u.stats.pilotMelee=pilot.stats.pilotMelee;
            u.stats.pilotRanged=pilot.stats.pilotRanged;
            u.stats.reaction=pilot.stats.reaction;
            u.intelligence=pilot.intelligence;
            u.spirit=pilot.spirit;
        }
        s.round=1;
        s.player.hp=99; s.player.charge=10; s.player.pilotTurns[1]=3;
        s.opponents[2].hp=s.units[2].maxHp; s.opponents[2].tp=999; s.opponents[2].charge=10;
        s.count[0]=3; s.equipped[0][2]=23;
        for(int k=0;k<3;++k) {
            u16 item=k==0?609:k==1?(zam?508:478):479;
            s.gear[s.equipped[0][k]].item=item;
            s.aiMounts[0][2*k]=s.positions[0][k]=k?1:0;
            s.aiMounts[0][2*k+1]=item;
        }
        auto calc=std::make_unique<F>(s);
        if(!zam) {
            auto data=std::make_unique<F>(donor);
            auto ms=calc->unk12FB0[166].unk2;
            calc->unk12FB0[166]=data->unk12FB0[61];
            calc->unk12FB0[166].unk2=ms;
            calc->unk144C8[61]=data->unk144C8[61];
            calc->tpLimit[8]=data->tpLimit[8];
        }
        BattleCommand cmd{};
        cmd.actor=0; cmd.kind=1; cmd.item=zam?508:609; cmd.extra=255;
        cmd.targets[0]=8; cmd.targets[1]=255;
        uint32_t seed=0x96745a1b;
        auto turn=calc->calculate(cmd,seed);
        auto& first=calc->actionResult[0];
        auto& second=calc->actionResult[1];
        require(first.unit==8 && second.unit==0 && second.waza==cmd.item);
        if(zam) {
            require(turn.afterDecision==0x96745a1b && first.kind==2 && first.waza==32 &&
                    first.hit[8][0]==24 && first.unk32==9 && second.hit[8][0]==20 &&
                    !second.unk174[8][0] && second.unk32==8 && turn.player.hp==99 &&
                    turn.enemies[2].hp==7000 && turn.enemies[2].tp==995);
        } else {
            require(turn.afterDecision==0x9483d299 && first.kind==3 && first.waza==2 &&
                    first.unk174[0][0]==-60 && first.unk32==4 && second.unk174[8][0]==-16 &&
                    turn.hits.size()==4 && turn.hits[1].counter && turn.hits[1].delta==-18 &&
                    turn.hits[3].counter && turn.hits[3].delta==-28 &&
                    turn.player.hp==11 && turn.enemies[2].hp==496);
        }
    }

    // Windowed US PCSX2, after the opening exchange. Slot 14 has Daze,
    // slot 17 gives the Zaku the tactics of enemy 27 and Shot Burst.
    for(bool daze:{true,false}) {
        auto s=encounter(166);
        s.round=1;
        s.player.hp=99; s.player.charge=10;
        s.opponents[2].hp=50; s.opponents[2].tp=999; s.opponents[2].charge=daze?3:10;
        s.count[0]=3; s.equipped[0][2]=23;
        for(int k=0;k<3;++k) {
            u16 item=u16(k?477+k:609);
            s.gear[s.equipped[0][k]].item=item;
            s.aiMounts[0][2*k]=s.positions[0][k]=k?1:0;
            s.aiMounts[0][2*k+1]=item;
        }
        if(daze) { s.player.status=2; s.player.pilotTurns[1]=3; }
        auto calc=std::make_unique<F>(s);
        for(int k=0;k<14;++k) calc->unk1880[0].unk58[k]=u16(28+k);
        if(!daze) {
            auto r=table(global,8,270*20).subspan(27*20);
            auto& ai=calc->unk12FB0[166];
            ai.unk10=r[16]; ai.unk11=r[17]; ai.unk12=r[18]; ai.unk13=r[19];
            calc->unk144C8[166].unk54[0]=53;
        }
        BattleCommand cmd{};
        cmd.actor=0; cmd.kind=1; cmd.item=609; cmd.extra=255;
        cmd.targets[0]=8; cmd.targets[1]=255;
        auto turn=calc->calculate(cmd,0x96745a1b);
        auto& a=calc->actionResult[0];
        if(daze) {
            require(turn.afterDecision==0x8f560275 && turn.enemyMoves[2]==550 && calc->D_005EC4D0[0]);
            require(a.kind==3 && a.waza==32 && a.unk10==478 && a.target[0]==8 &&
                a.unk174[8][0]==-51 && a.hit[8][0]==18 && a.unk32==2 && turn.enemy.hp==0 &&
                turn.player.hp==99 && turn.player.pilotTurns[1]==2);
        } else {
            auto& b=calc->actionResult[1];
            require(calc->intent[2]==2);
            require(turn.afterDecision==0xa773ee21 && turn.enemyCommands[2]==3 && turn.enemyMoves[2]==53);
            require(turn.hits.size()==3 && a.unk174[8][0]==-15 && turn.hits[1].counter &&
                turn.hits[1].delta==-9 && b.unk10==478 && b.unk174[0][0]==-15 &&
                b.hit[0][0]==13 && b.unk32==3 && turn.player.hp==75 && turn.enemy.hp==35);

            // Slot 18 starts at that same menu, with Daze on the enemy after
            // the first decision. Its counter survives, its Boost is cancelled.
            s.opponents[2].status=2;
            s.opponents[2].pilotTurns[1]=3;
            auto retry=std::make_unique<F>(s);
            retry->unk12FB0[166]=calc->unk12FB0[166];
            retry->unk144C8[166].unk54[0]=53;
            F::SentoComd orders[12]{};
            orders[0]=std::bit_cast<F::SentoComd>(cmd);
            orders[8]={8,{0,255},3,53,478};
            retry->D_00437DD0.lcg[0]=turn.afterDecision;
            retry->revise(orders);
            retry->SK_SentoKeisanMain(orders);
            require(retry->D_005EC4D0[8] && !orders[8].unkD && orders[8].unk1[0]==255);
            require(retry->actionResult[1].hit[8][0]==30 && retry->counterResult[0][0].unk174[0][0]==-14 &&
                retry->unit(0).hp==85 && retry->unit(8).hp==35 && retry->unit(8).charge==10);

            // Slot 19 gives the enemy Grenade and pins the menu RNG. It targets
            // its own side. This must display as damage even though both IDs match.
            auto grenade=std::make_unique<F>(s);
            grenade->unk12FB0[166]=calc->unk12FB0[166];
            grenade->unk144C8[166].unk54[0]=53;
            grenade->unk144C8[166].unk1C[0]=0;
            orders[0]=std::bit_cast<F::SentoComd>(cmd);
            orders[8]={8,{0,255},3,53,478};
            grenade->D_00437DD0.lcg[0]=0x43734;
            grenade->revise(orders);
            grenade->SK_SentoKeisanMain(orders);
            auto& hit=grenade->out.hits.back();
            require(orders[8].unkD==2 && hit.item==0 && hit.target==8 && hit.actor==8 && !hit.healing());
            require(hit.delta==-41 && hit.code==22 && hit.charge==9 && grenade->unit(8).tp==996 &&
                !grenade->unit(8).hp && grenade->unit(0).hp==87);
        }
    }
}
