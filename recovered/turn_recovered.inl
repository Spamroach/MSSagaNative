u32 RND_Godo0(void)
{
    return D_00437DD0.lcg[0] = D_00437DD0.lcg[0] * 0x10DCD + 1;
}
s32 BLGF_Rand(s32 min, s32 max)
{
    if (min >= max) {
        return min;
    }
    return (RND_Godo0() >> 1) % (u32)(max - min + 1) + min;
}
s32 BLGF_PercentTest(s32 range, s32 percent)
{
    s32 start;
    s32 end;
    s32 wrap;
    s32 roll;

    wrap = -1;
    if (percent == 0) {
        return 0;
    }
    if (range < 2) {
        return 1;
    }
    start = BLGF_Rand(0, range - 1);
    end = start + (percent - 1);
    if (end >= range) {
        wrap = end - range;
        end = range - 1;
    }
    roll = BLGF_Rand(0, range - 1);
    if (wrap < 0) {
        if (roll >= start && roll <= end) {
            return 1;
        }
        return 0;
    }
    if (roll <= wrap || roll >= start) {
        return 1;
    }
    return 0;
}
void BLGF_InsSortS8(s8 *keys, s8 *values, s8 count, s32 order)
{
    s8 i;
    s8 j;
    s8 key;
    s8 value;

    if (order == 1) {
        for (i = 1; i < count; i++) {
            key = keys[i];
            value = values[i];
            for (j = i - 1; j >= 0 && keys[j] >= key; j--) {
                keys[j + 1] = keys[j];
                values[j + 1] = values[j];
            }
            keys[j + 1] = key;
            values[j + 1] = value;
        }
    } else {
        for (i = 1; i < count; i++) {
            key = keys[i];
            value = values[i];
            for (j = i - 1; j >= 0 && keys[j] <= key; j--) {
                keys[j + 1] = keys[j];
                values[j + 1] = values[j];
            }
            keys[j + 1] = key;
            values[j + 1] = value;
        }
    }
}
s32 SentoNaibu_GetHayasa(u8 id)
{
    s8 list[16];
    s32 hayasa;
    s32 count;
    s32 change;
    s32 work; /* the pilot's reaction, then the negative-speed flag */
    s32 i;

    hayasa = Naibu_GetMsSpeed(id);
    if (hayasa < 0) {
        hayasa = 0;
    }
    work = Naibu_GetCharHanno(id);
    if (work == 0) {
        throw std::runtime_error("Invalid SENTO combat state");
    }
    hayasa += work;
    count = Naibu_GetMsJyotaiIjyo(id, list);
    work = 1;
    if (hayasa >= 0) {
        work = 0;
    }
    for (i = 0; i < count; i++) {
        if (list[i] == 15) {
            change = hayasa * 40 / 100;
            if (work) {
                hayasa -= change;
            } else {
                hayasa += change;
            }
            break;
        }
        if (list[i] == 16) {
            change = hayasa * 40 / 100;
            if (work) {
                hayasa += change;
            } else {
                hayasa -= change;
            }
            break;
        }
        if (list[i] == 17) {
            change = hayasa / 5;
            if (work) {
                hayasa -= change;
            } else {
                hayasa += change;
            }
            break;
        }
        if (list[i] == 18) {
            change = hayasa / 5;
            if (work) {
                hayasa += change;
            } else {
                hayasa -= change;
            }
            break;
        }
    }
    return hayasa;
}
s32 SentoNaibu_GetKakutoCritical(u8 id)
{
    s32 hayasa = SentoNaibu_GetHayasa(id);

    return hayasa + (s16)Naibu_GetCharKakuto(id);
}
s32 SentoNaibu_GetShagekiCritical(u8 id)
{
    s32 hayasa = SentoNaibu_GetHayasa(id);

    return hayasa + (s16)Naibu_GetCharShageki(id);
}
s32 SentoNaibu_GetKakutoKogeki(u8 id, u16 bukiNo)
{
    s8 list[16];
    s32 kogeki;
    s32 count;
    s32 change;
    s32 minus;
    s32 i;

    kogeki = Naibu_GetMsKakuto(id);
    if (kogeki < 0) {
        kogeki = 0;
    }
    if (bukiNo != 0x7FFF) {
        if (bukiNo < 983) {
            kogeki += (s16)GLB_DATA->unkBFA8[GLB_DATA->unk22FC[bukiNo].unk20].unk2;
        } else {
            PS2_SysError2("S-Naibu:bukiNo Error %d (GetKakutoKogeki)\n", bukiNo);
        }
    }
    kogeki += Naibu_GetCharKakuto(id);
    count = Naibu_GetMsJyotaiIjyo(id, list);
    minus = 1;
    if (kogeki >= 0) {
        minus = 0;
    }
    for (i = 0; i < count; i++) {
        if (list[i] == 7) {
            change = kogeki / 4;
            if (minus) {
                kogeki -= change;
            } else {
                kogeki += change;
            }
            break;
        }
        if (list[i] == 8) {
            change = kogeki / 4;
            if (minus) {
                kogeki += change;
            } else {
                kogeki -= change;
            }
            break;
        }
        if (list[i] == 9) {
            change = kogeki * 15 / 100;
            if (minus) {
                kogeki -= change;
            } else {
                kogeki += change;
            }
            break;
        }
        if (list[i] == 10) {
            change = kogeki * 15 / 100;
            if (minus) {
                kogeki += change;
            } else {
                kogeki -= change;
            }
            break;
        }
    }
    return kogeki;
}
s32 SentoNaibu_GetShagekiKogeki(u8 id, u16 bukiNo)
{
    s8 list[16];
    s32 kogeki;
    s32 count;
    s32 change;
    s32 minus;
    s32 i;

    kogeki = Naibu_GetMsShageki(id);
    if (kogeki < 0) {
        kogeki = 0;
    }
    kogeki += (s16)GLB_DATA->unkBFA8[GLB_DATA->unk22FC[bukiNo].unk20].unk2;
    kogeki += Naibu_GetCharShageki(id);
    count = Naibu_GetMsJyotaiIjyo(id, list);
    minus = 1;
    if (kogeki >= 0) {
        minus = 0;
    }
    for (i = 0; i < count; i++) {
        if (list[i] == 7) {
            change = kogeki / 4;
            if (minus) {
                kogeki -= change;
            } else {
                kogeki += change;
            }
            break;
        }
        if (list[i] == 8) {
            change = kogeki / 4;
            if (minus) {
                kogeki += change;
            } else {
                kogeki -= change;
            }
            break;
        }
        if (list[i] == 9) {
            change = kogeki * 15 / 100;
            if (minus) {
                kogeki -= change;
            } else {
                kogeki += change;
            }
            break;
        }
        if (list[i] == 10) {
            change = kogeki * 15 / 100;
            if (minus) {
                kogeki += change;
            } else {
                kogeki -= change;
            }
            break;
        }
    }
    return kogeki;
}
s32 func_00562130(u16 waza)
{
    u8 kind;

    if (waza == 0x7FFF) {
        return 0;
    }
    waza &= 0x7FFF;
    kind = GLB_EQUIP[GLB_DATA->unk22FC[waza].unk20].unkF;
    if (kind < 5 || kind == 0x1B || kind == 0x1C || kind == 0x23) {
        return 0;
    }
    return 1;
}
u8 func_005621A0(u8 attacker, u8 target, u16 waza, s32 *damage, u8 flags)
{
    GlbRecBFA8 *equip;
    u8 sure;
    s32 i;
    s32 power;
    s32 soko;
    s32 jitter;
    s32 rate;
    s32 resist;
    s32 result;

    result = 0;
    if (flags & 2) {
        rate = 20;
    } else if (flags & 4) {
        rate = 40;
    } else if (flags & 8) {
        rate = 60;
    } else {
        rate = 0;
    }
    sure = (((RND_Godo0() >> 8) * 100) >> 24) < rate;
    for (i = 2; i >= 0; i--) {
        damage[i] = 0;
    }
    if (waza == 0x7FFF) {
        power = SentoNaibu_GetKakutoKogeki(attacker, 0x7FFF);
        rate = SentoNaibu_GetKakutoCritical(attacker) / 50;
    } else {
        equip = &GLB_EQUIP[GLB_DATA->unk22FC[waza].unk20];
        if (func_00562130(waza) == 0) {
            power = SentoNaibu_GetKakutoKogeki(attacker, waza);
            rate = SentoNaibu_GetKakutoCritical(attacker) / 50 + equip->unk5;
        } else {
            power = SentoNaibu_GetShagekiKogeki(attacker, waza);
            rate = SentoNaibu_GetShagekiCritical(attacker) / 50 + equip->unk5;
        }
    }
    if (sure == 1 || (((RND_Godo0() >> 8) * 100) >> 24) < rate) {
        result = 1;
        soko = 0;
        if ((((RND_Godo0() >> 8) * 100) >> 24) < 50 && SentoNaibu_SentoTokushuChk(target, 0xE) == 0) {
            if (target < 6) {
                resist = GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[target]].unk0].unk74;
                if (resist & 0x100) {
                    if ((((RND_Godo0() >> 8) * 100) >> 24) < 50) {
                        result = 3;
                    }
                } else if (!(resist & 0x200)) {
                    result = 3;
                }
            } else {
                resist = GLB_DATA->unk1BAE8[GLB_DATA->unk12FB0[this->teki[target - 6].id].unk2].unk5C;
                if (resist & 0x100) {
                    if ((((RND_Godo0() >> 8) * 100) >> 24) < 50) {
                        result = 3;
                    }
                } else if (!(resist & 0x200)) {
                    result = 3;
                }
            }
        }
    } else {
        soko = 0;
        if (!(flags & 1)) {
            soko = Naibu_GetMsSoko(target);
        }
    }
    if (result & 1) {
        rate = (((RND_Godo0() >> 8) * 11) >> 24) + 115;
    } else {
        rate = (((RND_Godo0() >> 8) * 11) >> 24) + 95;
    }
    jitter = (((RND_Godo0() >> 8) * 3) >> 24) - 1;
    *damage -= power * rate / 100 - soko + jitter;

    if (*damage > 0) {
        *damage = 0;
    }
    return result;
}
void func_00562538(u8 attacker, u8 target, s32 *damage)
{
    if (SentoNaibu_SentoTokushuChk(attacker, 0xF) > 0) {
        damage[0] += Naibu_GetCharSeishin(attacker);
    }
    if (SentoNaibu_SentoTokushuChk(attacker, 0x10) > 0) {
        damage[0] += Naibu_GetCharSeishin(attacker) * 2;
    }
    if (SentoNaibu_SentoTokushuChk(target, 0xD) > 0) {
        damage[0] /= 5;
        damage[1] /= 5;
        damage[2] /= 5;
    }
    if (SentoNaibu_SentoTokushuChk(target, 0xE) > 0) {
        damage[0] = 0;
        damage[1] = 0;
        damage[2] = 0;
    }
    if (D_005EC4C0[target] == 1) {
        damage[0] /= 2;
        damage[1] /= 2;
        damage[2] /= 2;
    }
    if (damage[0] < -9999) {
        damage[0] = -9999;
    }
    if (damage[0] > 9999) {
        damage[0] = 9999;
    }
    if (damage[1] < -9999) {
        damage[1] = -9999;
    }
    if (damage[1] > 9999) {
        damage[1] = 9999;
    }
    if (damage[2] < -9999) {
        damage[2] = -9999;
    }
    if (damage[2] > 9999) {
        damage[2] = 9999;
    }
}
void SK_ConfusionCheck(SentoComd *cmd)
{
    SentoComd *dst;
    s32 i;
    s32 j;

    dst = D_005EC4E0;
    for (i = 0; i < 12; i++) {
        dst->unk0 = cmd[i].unk0;
        for (j = 0; j < 0xC; j++) {
            dst->unk1[j] = cmd[i].unk1[j];
        }
        dst->unkD = cmd[i].unkD;
        dst->unkE = cmd[i].unkE;
        dst->unk10 = cmd[i].unk10;
        dst++;
    }
    for (i = 0; i < 11; i++) {
        D_005EC4D0[i] = 0;
        if (cmd[i].unk0 != 0xFF) {
            func_005645E0(&cmd[i]);
        }
    }
}
void SK_TurnUserMake(u8 *order, SentoComd *cmd)
{
    s32 speed[11];
    s32 tie[11];
    s32 i;
    s32 j;
    s32 k;
    s32 hayasa;
    s32 best;
    s32 bestSpeed;
    s32 tmpSpeed;
    u8 tmpOrder;
    s32 tieNum;
    s32 tieStart = 0;
    s32 a;
    s32 b;
    s32 tmp;
    u16 waza;

    for (i = 0; i < 11; i++, cmd++) {
        speed[i] = -1;
        order[i] = i;
        if (i >= 3 && i < 6) {
            continue;
        }
        if (cmd->unk0 == 0xFF) {
            continue;
        }
        speed[i] = hayasa = SentoNaibu_GetHayasa(i);
        if (cmd->unkD == 3) {
            waza = cmd->unkE;
            if (waza >= 0x31) {
                if (waza == 0x4E || waza == 0x51 || waza == 0x61 || waza == 0x63 || waza == 0x5F
                    || waza == 0x60 || waza == 0x68 || waza == 0x67 || waza == 0x6E || waza == 0x52) {
                    speed[i] += 0x11170;
                    continue;
                }
                waza = D_0059DE20[waza - 0x31];
            }
            for (j = 0; j < 5; j++) {
                if (waza == D_0059DE60[j]) {
                    speed[i] += 0x11170;
                    goto next;
                }
            }
            for (j = 0; j < 8; j++) {
                if (waza == D_0059DE70[j]) {
                    speed[i] += 30000;
                    goto next;
                }
            }
        } else if (cmd->unkD == 5) {
            speed[i] = hayasa + 10000;
        }
    next:;
    }

    for (i = 0; i < 11; i++) {
        bestSpeed = speed[i];
        best = i;
        for (j = i; j < 11; j++) {
            if (bestSpeed < speed[j]) {
                bestSpeed = speed[j];
                best = j;
            }
        }
        tmpSpeed = speed[i];
        tmpOrder = order[i];
        speed[i] = speed[best];
        order[i] = order[best];
        speed[best] = tmpSpeed;
        order[best] = tmpOrder;
    }

    tmpSpeed = speed[0];
    tieNum = 0;
    for (i = 1; i < 11; i++) {
        if (tmpSpeed == speed[i]) {
            if (tieNum == 0) {
                tieStart = i - 1;
                tieNum = 1;
                tie[0] = order[tieStart];
            }
            tie[tieNum++] = order[i];
        } else {
            if (tieNum > 0) {
                for (k = 0; k < 20; k++) {
                    a = (RND_Godo0() >> 8) * tieNum >> 24;
                    b = (RND_Godo0() >> 8) * tieNum >> 24;
                    if (a != b) {
                        tmp = tie[a];
                        tie[a] = tie[b];
                        tie[b] = tmp;
                    }
                }
                for (k = 0; k < tieNum; k++) {
                    order[tieStart++] = tie[k];
                }
                tieNum = 0;
            }
            tmpSpeed = speed[i];
        }
    }

    for (i = 0; i < 11; i++) {
        if (speed[i] == -1) {
            order[i] = 0xFF;
        }
    }
}
s32 func_00562018(SentoActResult *act)
{
    s32 i;
    u8 no;
    u8 mikata;
    u8 teki;

    for (i = 0; i < 11; i++) {
        if (act->hit[i][0] == 8) {
            return 1;
        }
        if (act->hit[i][0] == 9) {
            return 0;
        }
    }
    mikata = 0;
    for (no = 0; no < 3; no++) {
        if (Naibu_GetNowHp(no) > 0) {
            mikata++;
        }
    }
    teki = 0;
    for (no = 6; no < 11; no++) {
        if (this->teki[no - 6].id != 0xFFFF && Naibu_GetNowHp(no) > 0) {
            teki++;
        }
    }
    if (mikata != 0 && teki != 0) {
        return 0;
    }
    return 1;
}
u8 SK_SentoKeisanMain(SentoComd *cmd)
{
    u8 order[16];
    u8 done[16];
    u16 items[8];
    s16 kinds[8];
    u16 list[8];
    u16 listKind[8];
    u16 weapons[16];
    SentoComd counter;
    SentoActResult *act;
    SentoComd *c;
    SentoComd *tc;
    u8 *targets;
    u8 i;
    u8 id;
    u8 turn;
    u8 loop;
    u8 count;
    u8 cnt;
    u8 best = 0;
    u8 noUnit;
    u8 acted;
    s32 k;
    s32 n;
    s32 kodo;
    s32 busy;
    s32 noCounter;
    s16 maxv;
    s16 v;

    i = 0;
    func_00556B60();
    do {
        D_005EC4C0[i] = 0;
        if ((i < 3 || i >= 6) && cmd[i].unk0 != 0xFF) {
            done[i] = 0;
        } else {
            do {
                done[i] = 1;
            } while (0);
        }
        i++;
    } while (i < 11);
    D_005EC5C8[1] = 0;
    D_005EC5C8[0] = 0;
    loop = 0;
    turn = 0;
    do {
        acted = 0;
        D_005EC5C0[1] = 0;
        counterUser[turn] = 0;
        D_005EC5C0[0] = 0;
        SK_TurnUserMake(order, cmd);
        i = 0;
        do {
            id = order[i];
            act = &actionResult[turn];
            if (id == 0xFF) {
                break;
            }
            if (done[id] == 1) {
                goto next;
            }
            if (D_005EC4D0[id] == 1 && Naibu_CharJyotaiChk(id, 1) == 0) {
                /* restore the command saved before the unit was disabled */
                cmd[id].unk0 = D_005EC4E0[id].unk0;
                for (k = 0; k < 12; k++) {
                    cmd[id].unk1[k] = D_005EC4E0[id].unk1[k];
                }
                cmd[id].unkD = D_005EC4E0[id].unkD;
                cmd[id].unkE = D_005EC4E0[id].unkE;
                cmd[id].unk10 = D_005EC4E0[id].unk10;
                D_005EC4D0[id] = 0;
            }
            c = &cmd[id];
            kodo = SentoNaibu_KodoKanoChk(c->unk0);
            if (kodo != 0) {
                if (TekiMikataHantei(c->unk0) != -1 && Naibu_MsJyotaiChk(c->unk0, 6) != 1) {
                    c->unkD = 0;
                    kodo = 0;
                }
                if (kodo < 0) {
                    goto next;
                }
            }
            if (D_005EC4D0[id] == 0) {
                func_005645E0(c);
            }
            func_00557128(c, act, 0, D_005EC4D0[id]);
            SK_WeaponTypeSet(c->unk0, weapons);
            if (((c->unkD == 1 && func_00562130(c->unkE) == 0 && (u32)(c->unkE - 0x34F) >= 4 &&
                  act->hit[c->unk0][0] == 0xFF) ||
                 (c->unkD == 3 && SentoNaibu_ChargeHangekiChk(c->unkE) == 1 &&
                  (weapons[0] != 0xFFFF || weapons[1] != weapons[0]) && act->hit[c->unk0][0] == 0xFF)) &&
                (GLB_DATA->unk12F53 == 1 || Sento_GetSentoTurn() > 0)) {
                /* the targets that can still act strike back */
                count = 0;
                if (SentoNaibu_KodoKanoChk(act->chara[0]) == 0) {
                    i = 0;
                    do {
                        targets = &act->chara[1];
                        if (targets[i] == 0xFF) {
                            break;
                        }
                        if (act->chara[0] < 6) {
                            if (targets[i] < 6) {
                                goto nextTarget;
                            }
                        } else {
                            if (targets[i] >= 6) {
                                goto nextTarget;
                            }
                        }
                        if (SentoNaibu_KodoKanoChk(targets[i]) != 0) {
                            goto nextTarget;
                        }
                        if (Naibu_MsJyotaiChk(targets[i], 2) != 0) {
                            goto nextTarget;
                        }
                        tc = &cmd[targets[i]];
                        busy = 0;
                        if (tc->unkD == 5 || tc->unkD == 6 || (tc->unkD == 3 && tc->unkE == 0x2A) || tc->unkD == 8) {
                            busy = 1;
                        }
                        if (busy) {
                            goto nextTarget;
                        }
                        targets = &act->chara[1];
                        n = SentoNaibu_GetSobiBuki(targets[i], items, (u16 *)kinds);
                        cnt = 0;
                        for (k = 0; k < n; k++) {
                            if (kinds[k] == 0) {
                                list[cnt] = items[k];
                                listKind[cnt++] = kinds[k];
                            }
                        }
                        if (cnt == 0) {
                            goto nextTarget;
                        }
                        noCounter = 0;
                        if (c->unkD == 3) {
                            for (k = 0; k < 3; k++) {
                                if (GLB_DATA->unk12024[c->unkE].unk1C[k] == 0x38) {
                                    noCounter = 1;
                                    break;
                                }
                            }
                        }
                        if (noCounter) {
                            goto nextTarget;
                        }
                        counter.unk0 = targets[i];
                        counter.unk1[0] = act->chara[0];
                        noUnit = 0xFF;
                        counter.unk1[1] = noUnit;
                        noCounter = 1;
                        counter.unkD = noCounter;
                        maxv = 0;
                        for (k = 0; k < cnt; k++) {
                            v = (s16)GLB_DATA->unkBFA8[GLB_DATA->unk22FC[list[k]].unk20].unk2;
                            if (v >= maxv) {
                                maxv = v;
                                best = k;
                            }
                        }
                        counter.unkE = list[best];
                        if (listKind[best] == 4) {
                            counter.unkE |= 0x8000;
                        }
                        counter.unk10 = 0xFFFF;
                        func_00557128(&counter, &counterResult[turn][i], 1, 0);
                        count++;
                    nextTarget:
                        i++;
                    } while (i < 12);
                }
                counterUser[turn] = count;
            }
            if (func_00562018(act) == 0 && Naibu_MsJyotaiChk(id, 0) == 1) {
                /* HP drain of the unit */
                act->unk174[id][1] = -(Naibu_GetMaxHp(id) / 10);
                if (Naibu_GetNowHp(id) + act->unk174[id][1] <= 0) {
                    act->unk174[id][1] = 1 - Naibu_GetNowHp(id);
                }
                act->hp[id][1] = Naibu_HpZogen(id, act->unk174[id][1]);
                act->tp[id][1] = Naibu_GetNowTp(id);
                act->unk48C[id][1] = SentoNaibu_GetNowCharge(id);
                act->hit[id][1] = 0x20;
            }
            acted = 1;
            done[id] = acted;
            turn++;
            break;
        next:
            i++;
        } while (i < 8);
        for (k = 0; k < 11 && done[k] != 0; k++) {
        }
        if (k == 11 || func_00562018(act) == 1) {
            if (turn < 7) {
                act = &actionResult[turn + 1];
                noUnit = 0xFF;
                act->chara[0] = noUnit;
            }
            break;
        }
        loop++;
    } while (loop < 8);
    return turn;
}
s32 TekiMikataHantei(u8 id)
{
    u8 teki;

    if (id < 6) {
        return (NAIBU_DATA->mikata[id] != 0xFF) ? 1 : -1;
    }
    teki = id - 6;
    if (teki >= 5) {
        return -1;
    }
    return (NAIBU_DATA->teki[teki].id != 0xFFFF) ? 2 : -1;
}
s32 Naibu_GetNowHp(u8 id)
{
    s32 side = TekiMikataHantei(id);

    if (side == 1) {
        return NAIBU_DATA->chara[NAIBU_DATA->mikata[id]].hp;
    }
    if (side == 2) {
        return NAIBU_DATA->teki[id - 6].hp;
    }
    return -1;
}
s32 Naibu_GetMaxHp(u8 id)
{
    s32 side = TekiMikataHantei(id);

    if (side == 1) {
        return NAIBU_DATA->msHp[NAIBU_DATA->chara[NAIBU_DATA->mikata[id]].msNo].maxHp;
    }
    if (side == 2) {
        id -= 6;
        return NAIBU_DATA->tekiHp[NAIBU_DATA->tekiKind[NAIBU_DATA->teki[id].id].hpNo].maxHp;
    }
    return -1;
}
s32 Naibu_HpZogen(u8 id, s32 amount)
{
    s32 maxHp = Naibu_GetMaxHp(id);
    s32 side = TekiMikataHantei(id);
    s32 hp;
    s32 idx = 0;

    if (side == 1) {
        idx = NAIBU_DATA->mikata[id];

        hp = NAIBU_DATA->chara[idx].hp;
        hp += amount;
        if (hp > maxHp) {
            hp = maxHp;
        } else if (hp <= 0) {
            hp = 0;
            Naibu_SetMsJyotaiIjyo(id, 6);
        }
        NAIBU_DATA->chara[idx].hp = hp;
    } else if (side == 2) {
        idx = id - 6;

        hp = NAIBU_DATA->teki[idx].hp;
        hp += amount;
        if (hp > maxHp) {
            hp = maxHp;
        } else if (hp <= 0) {
            hp = 0;
            Naibu_SetMsJyotaiIjyo(id, 6);
        }
        NAIBU_DATA->teki[idx].hp = hp;
    } else {
        return -1;
    }
    return hp;
}
s32 Naibu_GetNowTp(u8 id)
{
    s32 side = TekiMikataHantei(id);

    if (side == 1) {
        return NAIBU_DATA->chara[NAIBU_DATA->mikata[id]].tp;
    }
    if (side == 2) {
        id -= 6;
        return NAIBU_DATA->teki[id].tp;
    }
    return -1;
}
s32 SentoNaibu_GetNowCharge(u8 id)
{
    s32 side = TekiMikataHantei(id);

    if (side == 1) {
        return NAIBU_DATA->chara[NAIBU_DATA->mikata[id]].charge;
    }
    if (side == 2) {
        id -= 6;
        return NAIBU_DATA->teki[id].charge;
    }
    return -1;
}
s32 SentoNaibu_GetMaxCharge(u8 id)
{
    s32 side = TekiMikataHantei(id);

    if (side == 1) {
        return 10;
    }
    if (side == 2) {
        id -= 6;
        return D_005DD8F0[id];
    }
    return -1;
}
s32 Naibu_GetMsJyotaiIjyo(u8 no, s8 *dst)
{
    s32 side;
    s32 flags;
    s32 count;
    s32 bit;
    s32 i;

    side = TekiMikataHantei(no);
    if (side == 1) {
        flags = chara[mikata[no]].flags;
    } else if (side == 2) {
        flags = this->teki[no - 6].flags;
    } else {
        return -1;
    }
    count = 0;
    bit = 1;
    if (dst == NULL) {
        if (flags & 1) {
            count = 1;
        }
        i = 0;
        while (1) {
            i++;
            bit <<= 1;
            if (i >= 0x13) {
                break;
            }
            if (flags & bit) {
                count++;
                if (count >= 6) {
                    break;
                }
            }
        }
    } else {
        i = 0;
        if (flags & 1) {
            dst[0] = 0;
            count = 1;
        }
        while (1) {
            i++;
            bit <<= 1;
            if (i >= 0x13) {
                break;
            }
            if (flags & bit) {
                dst[count] = i;
                count++;
                if (count >= 6) {
                    break;
                }
            }
        }
        if (count < 6) {
            dst[count] = -1;
        }
    }
    return count;
}
s32 Naibu_MsJyotaiChk(u8 no, s8 jyotai)
{
    s8 list[6];
    s32 count;
    s32 i;

    count = Naibu_GetMsJyotaiIjyo(no, list);
    if (count == -1) {
        return -1;
    }
    if (jyotai == 0x16) {
        return count > 0;
    }
    for (i = 0; i < count; i++) {
        if (list[i] == jyotai) {
            return 1;
        }
    }
    return 0;
}
s32 Naibu_GetCharJyotaiIjyo(u8 no, s8 *dst)
{
    s32 side;
    u16 flags;
    s32 count;
    s32 bit;
    s32 i;

    side = TekiMikataHantei(no);
    if (side == 1) {
        flags = chara[mikata[no]].status;
    } else if (side == 2) {
        flags = this->teki[no - 6].status;
    } else {
        return -1;
    }
    count = 0;
    bit = 1;
    i = 0;
    if (flags & 1) {
        dst[0] = 0;
        count = 1;
    }
    while (1) {
        i++;
        bit <<= 1;
        if (i >= 9) {
            break;
        }
        if (flags & bit) {
            dst[count] = i;
            count++;
            if (count >= 4) {
                break;
            }
        }
    }
    if (count < 4) {
        dst[count] = -1;
    }
    return count;
}
s32 Naibu_CharJyotaiChk(u8 no, s8 jyotai)
{
    s8 list[6];
    s32 count;
    s32 i;

    count = Naibu_GetCharJyotaiIjyo(no, list);
    if (count == -1) {
        return -1;
    }
    if (jyotai == 10) {
        return count > 0;
    }
    for (i = 0; i < count; i++) {
        if (list[i] == jyotai) {
            return 1;
        }
    }
    return 0;
}
s32 SentoNaibu_KodoKanoChk(u8 id)
{
    s32 side;
    s32 flags;
    u16 status;

    side = TekiMikataHantei(id);
    if (side == 1) {
        if (id >= 3 && id < 6) {
            return -1;
        }
        flags = chara[mikata[id]].flags;
        status = chara[mikata[id]].status;
    } else if (side == 2) {
        id -= 6;
        status = this->teki[id].status;
        flags = this->teki[id].flags;
    } else {
        return -1;
    }
    if (flags & 0x10) {
        return -1;
    }
    if (flags & 0x40) {
        return -1;
    }
    if (status & 4) {
        return -1;
    }
    return 0;
}
s32 SentoNaibu_SelectTechTaishoChk(u8 userNo, u8 targetNo, u16 techNo)
{
    s32 userSide;
    s32 targetSide;
    s32 status;
    u16 flags;
    s64 konran;
    s32 cost;
    s32 slot;
    s64 one;

    userSide = TekiMikataHantei(userNo);
    targetSide = TekiMikataHantei(targetNo);
    if (userSide == -1) {
        return -1;
    }
    if (targetSide == -1) {
        return -1;
    }
    konran = 0;
    if (targetSide == 1) {
        slot = NAIBU_DATA->mikata[targetNo];
        status = chara[slot].flags;
    } else {
        slot = targetNo - 6;
        status = teki[slot].flags;
    }
    if (userSide == 1) {
        flags = chara[mikata[userNo]].status;
    } else {
        flags = teki[userNo - 6].status;
    }
    one = 1;
    do {
        flags &= 2;
    } while (0);
    if (flags) {
        konran = one;
    }
    cost = GLB_DATA->unk116D8[techNo].unk18;
    if (userSide == 1) {
        if (NAIBU_DATA->chara[NAIBU_DATA->mikata[userNo]].tp < cost) {
            return -1;
        }
    } else {
        if (NAIBU_DATA->teki[userNo - 6].tp < cost) {
            return -1;
        }
    }
    switch (techNo) {
    case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
    case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20: case 0x21:
    case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        /* own side only (any side when confused) */
        if (userSide == targetSide || konran) {
            return 0;
        }
        break;
    case 0x34: case 0x35: case 0x36: case 0x37: case 0x38:
        if (userSide == targetSide || konran) {
            return 0;
        }
        break;
    case 0x3F: case 0x40: case 0x41:
        if (userSide == targetSide || konran) {
            return 0;
        }
        break;
    case 0x43: case 0x44: case 0x45:
        if (userSide == targetSide || konran) {
            return 0;
        }
        break;
    case 0x39:
        /* party member on an enemy (any target when confused) */
        if ((userSide == 1 && targetSide == 2) || konran) {
            return (status & 0x40) ? -1 : 0;
        }
        return -1;
    case 0x3A:
        return GLB_DATA->unk12F5E ? -1 : 0;
    case 0x28: case 0x2C: case 0x2D: case 0x2E: case 0x2F: case 0x30: case 0x31:
        if (userSide != targetSide || konran) {
            if (status & 0x40) {
                return -1;
            }
            return 0;
        }
        return -1;
    case 0x32:
        /* party member on the party (any target when confused) */
        if ((userSide == targetSide && userSide == 1) || konran) {
            if (status & 0x40) {
                return -1;
            }
            return 0;
        }
        return -1;
    case 0x29: case 0x2A: case 0x2B:
        /* other side only */
        if (userSide != targetSide) {
            if (status & 0x40) {
                return -1;
            }
            return 0;
        }
        return -1;
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
    case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F:
    case 0x10: case 0x11: case 0x42:
        /* other side only (any side when confused) */
        if (userSide != targetSide || konran) {
            if (status & 0x40) {
                return -1;
            }
            return 0;
        }
        return -1;
    case 0x33:
        if (status & 0x40) {
            return -1;
        }
        return 0;
    }
    return -1;
}
s32 SentoNaibu_TechShiyoChk(u8 id, u16 techNo)
{
    s8 msJyotai[16];
    s8 charJyotai[16];
    s32 side;
    s32 tp;
    s32 msNum;
    s32 charNum;
    s32 i;

    side = TekiMikataHantei(id);
    if (side == 1) {
        tp = NAIBU_DATA->chara[NAIBU_DATA->mikata[id]].tp;
    } else if (side == 2) {
        tp = NAIBU_DATA->teki[id - 6].tp;
    } else {
        return -3;
    }
    if (tp < GLB_DATA->unk116D8[techNo].unk18) {
        return -1;
    }
    if (side == 1) {
        if (NAIBU_DATA->chara[NAIBU_DATA->mikata[id]].charge <= 0) {
            return -2;
        }
    } else if (side == 2) {
        if (NAIBU_DATA->teki[id - 6].charge <= 0) {
            return -2;
        }
    }
    msNum = Naibu_GetMsJyotaiIjyo(id, msJyotai);
    charNum = Naibu_GetCharJyotaiIjyo(id, charJyotai);
    for (i = 0; i < msNum; i++) {
        if (msJyotai[i] == 4) {
            return -1;
        }
    }
    for (i = 0; i < charNum; i++) {
        if (charJyotai[i] == 2) {
            return -1;
        }
        if (charJyotai[i] == 0 && side == 1) {
            return -1;
        }
    }
    for (i = 0; i < 11; i++) {
        if (SentoNaibu_SelectTechTaishoChk(id, i, techNo) == 0) {
            return 0;
        }
    }
    return -1;
}
s32 ComonNaibu_GetTechKaihukuryo(u8 userNo, u8 targetNo, u16 techNo)
{
    s32 chiryoku;
    s32 nowHp;
    s32 maxHp;
    s32 min = 0;
    s32 max = 0;
    s32 amount;
    s32 kind;
    s32 result;
    s32 rest;

    chiryoku = Naibu_GetCharChiryoku(userNo);
    nowHp = Naibu_GetNowHp(targetNo);
    maxHp = Naibu_GetMaxHp(targetNo);
    kind = GLB_DATA->unk116D8[techNo].unk21;
    switch (kind) {
    case 11:
        break;
    case 12:
        min = 180;
        max = 200;
        break;
    case 13:
        min = 220;
        max = 250;
        break;
    case 14:
        min = 35;
        max = 45;
        chiryoku /= 2;
        break;
    default:
        return -1;
    }
    if (kind == 11) {
        result = maxHp - nowHp;
    } else {
        amount = min + (((RND_Godo0() >> 8) * (max - min + 1)) >> 24) + chiryoku;
        if (techNo == 0x13 || techNo == 0x15) {
            amount = amount * 1.5;
        }
        rest = maxHp - nowHp;
        if (rest >= amount) {
            result = amount;
        } else {
            result = rest;
        }
    }
    return result;
}
void func_00563530(u8 charNo, u16 techNo, s32 *value)
{
    s16 chiryoku;
    s16 seishin;
    GlbRec116D8 *tech;

    tech = &GLB_DATA->unk116D8[techNo];
    chiryoku = Naibu_GetCharChiryoku(charNo);
    /* called through an int-returning prototype, as in the original build */
    seishin = Naibu_GetCharSeishin(charNo);
    switch (tech->unk21) {
    case 0: {
        u32 roll = ((RND_Godo0() >> 8) * 50 >> 24);
        s32 bonus = chiryoku * 2 + 200;
        *value -= roll + bonus;
        break;
    }
    case 1: {
        u32 roll = ((RND_Godo0() >> 8) * 50 >> 24);
        s32 bonus = chiryoku * 150 / 100 + 200;
        *value -= roll + bonus;
        break;
    }
    case 2: {
        u32 roll = ((RND_Godo0() >> 8) * 30 >> 24);
        s32 bonus = chiryoku + 120;
        *value -= roll + bonus;
        break;
    }
    case 3: {
        u32 roll = ((RND_Godo0() >> 8) * 30 >> 24);
        s32 bonus = chiryoku + 120;
        *value -= roll + bonus;
        break;
    }
    case 4: {
        u32 roll = ((RND_Godo0() >> 8) * 10 >> 24);
        s32 bonus = chiryoku / 4 + 40;
        *value -= roll + bonus;
        break;
    }
    case 5: {
        u32 roll = ((RND_Godo0() >> 8) * 10 >> 24);
        s32 bonus = chiryoku / 4 + 40;
        *value -= roll + bonus;
        break;
    }
    case 6: {
        u32 roll = ((RND_Godo0() >> 8) * 20 >> 24);
        s32 bonus = seishin / 2 + 150;
        *value -= roll + bonus;
        break;
    }
    case 7: {
        u32 roll = ((RND_Godo0() >> 8) * 40 >> 24);
        s32 bonus = seishin / 3 + 100;
        *value -= roll + bonus;
        break;
    }
    case 8: {
        u32 roll = ((RND_Godo0() >> 8) * 20 >> 24);
        s32 bonus = seishin / 5 + 60;
        *value -= roll + bonus;
        break;
    }
    case 9: {
        u32 roll = ((RND_Godo0() >> 8) * 20 >> 24);
        s32 bonus = seishin / 6 + 40;
        *value -= roll + bonus;
        break;
    }
    case 17: {
        u32 roll = ((RND_Godo0() >> 8) * 10 >> 24);
        s32 bonus = chiryoku / 4 + 30;
        *value -= roll + bonus;
        break;
    }
    case 18: {
        u32 roll = ((RND_Godo0() >> 8) * 20 >> 24);
        s32 bonus = chiryoku / 3 + 70;
        *value -= roll + bonus;
        break;
    }
    case 19: {
        u32 roll = ((RND_Godo0() >> 8) * 30 >> 24);
        s32 bonus = chiryoku / 2 + 120;
        *value -= roll + bonus;
        break;
    }
    case 20: {
        u32 roll = ((RND_Godo0() >> 8) * 10 >> 24);
        s32 bonus = chiryoku / 6 + 20;
        *value -= roll + bonus;
        break;
    }
    case 21: {
        u32 roll = ((RND_Godo0() >> 8) * 20 >> 24);
        s32 bonus = chiryoku / 5 + 40;
        *value -= roll + bonus;
        break;
    }
    case 22: {
        u32 roll = ((RND_Godo0() >> 8) * 30 >> 24);
        s32 bonus = chiryoku / 5 + 60;
        *value -= roll + bonus;
        break;
    }
    }
}
s32 SentoNaibu_ChargeHangekiChk(u16 charNo)
{
    GlbRec12024 *chara;
    s32 i;

    if (charNo >= 0x6F) {
        return -1;
    }
    chara = &GLB_DATA->unk12024[charNo];
    switch (chara->unk1A) {
    case 0:
    case 2:
    case 4:
    case 6:
    case 7:
        for (i = 0; i < 3; i++) {
            if (chara->unk1C[i] == 0x38) {
                goto cannot;
            }
        }
        return 1;
    }
cannot:
    return 0;
}
s32 Naibu_SetMsJyotaiIjyo(u8 no, s8 jyotai)
{
    s8 list[6];
    s32 count;
    s32 i;
    s32 side;
    s32 *flags;

    count = Naibu_GetMsJyotaiIjyo(no, list);
    for (i = 0; i < count; i++) {
        if (list[i] == jyotai) {
            return 2;
        }
    }
    side = TekiMikataHantei(no);
    if (side == 1) {
        flags = &chara[mikata[no]].flags;
    } else if (side == 2) {
        flags = &this->teki[no - 6].flags;
    } else {
        return -1;
    }
    switch (jyotai) {
    case 0:
        if (*flags & 2) {
            return 2;
        }
        if (Naibu_GetMsTokushu(no, 1) != 0) {
            return 3;
        }
        *flags |= 1;
        return 1;
    case 1:
        if (Naibu_GetMsTokushu(no, 1) != 0) {
            return 2;
        }
        if (*flags & 2) {
            return 2;
        }
        *flags = (*flags & 0xFFFFFFFE) | 2;
        return 1;
    case 6:
        if (*flags & 0x40) {
            return 2;
        }
        *flags = 0x40;
        if (side == 1) {
            chara[mikata[no]].status &= 0x30;
        } else {
            this->teki[no - 6].status &= 0x30;
        }
        return 1;
    default:
        if (GLB_DATA->unk225AD == 5) {
            return SentoNaibu_SetMsJyotaiIjyo(no, jyotai);
        }
        return -1;
    }
}
s32 Naibu_SetCharJyotaiIjyo(u8 no, s8 jyotai)
{
    s8 list[4];
    s32 count;
    s32 i;
    s32 side;
    u16 *flags;

    count = Naibu_GetCharJyotaiIjyo(no, list);
    for (i = 0; i < count; i++) {
        if (list[i] == jyotai) {
            return 2;
        }
    }
    side = TekiMikataHantei(no);
    if (side == 1) {
        flags = &chara[mikata[no]].status;
    } else if (side == 2) {
        flags = &this->teki[no - 6].status;
    } else {
        return -1;
    }
    switch (jyotai) {
    case 4:
        if (Naibu_GetMsTokushu(no, 9) != 0) {
            return 3;
        }
        if (*flags & 0x10) {
            *flags = (*flags & 0xFFEF) | 0x20;
        } else {
            if (*flags & 0x20) {
                return 2;
            }
            *flags |= 0x10;
        }
        return 1;
    case 5:
        if (*flags & 0x20) {
            return 2;
        }
        if (Naibu_GetMsTokushu(no, 9) != 0) {
            return 3;
        }
        *flags = (*flags & 0xFFEF) | 0x20;
        return 1;
    default:
        if (GLB_DATA->unk225AD == 5) {
            return SentoNaibu_SetCharJyotaiIjyo(no, jyotai);
        }
        return -1;
    }
}
s32 Naibu_SetMsJyotaiKaijyo(u8 id, s8 jyotai)
{
    s32 side;
    s32 *flags;
    s32 bit;
    s32 i;

    side = TekiMikataHantei(id);
    if (side == 1) {
        flags = &chara[mikata[id]].flags;
    } else if (side == 2) {
        flags = &this->teki[id - 6].flags;
    } else {
        return -1;
    }
    switch (jyotai) {
    case 0:
        if (*flags & 1) {
            *flags &= 0xFFFFFFFE;
            return 1;
        }
        return 0;
    case 6:
        if (*flags & 0x40) {
            *flags &= 0xFFFFFFBF;
            return 1;
        }
        return 0;
    case 22:
        if (*flags == 0) {
            return 0;
        }
        bit = 1;
        if (*flags & 0x40) {
            Naibu_HpZogen(id, 1);
        }
        for (i = 0; i < 19; i++) {
            if (GLB_DATA->unk225AD == 5) {
                SentoNaibu_DelMsTurn(id, jyotai);
            }
            *flags &= ~bit;
            bit <<= 1;
        }
        return 1;
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
        if (GLB_DATA->unk225AD == 5) {
            return SentoNaibu_SetMsJyotaiKaijyo(id, jyotai);
        }
        return -1;
    }
    return -1;
}
s32 Naibu_SetCharJyotaiKaijyo(u8 id, s8 jyotai)
{
    s32 side;
    u16 *flags;

    side = TekiMikataHantei(id);
    if (side == 1) {
        flags = &chara[mikata[id]].status;
    } else if (side == 2) {
        flags = &this->teki[id - 6].status;
    } else {
        return -1;
    }
    if (jyotai == 10) {
        if (*flags != 0) {
            *flags = 0;
            if (GLB_DATA->unk225AD == 5) {
                SentoNaibu_DelCharTurn(id, 10);
                return 1;
            }
        }
    } else if (jyotai == 4) {
        if (*flags & 0x10) {
            *flags &= ~0x10;
            return 1;
        }
    } else if (jyotai == 5) {
        if (*flags & 0x20) {
            *flags &= ~0x20;
            *flags |= 0x10;
            return 1;
        }
    } else if (GLB_DATA->unk225AD == 5) {
        return SentoNaibu_SetCharJyotaiKaijyo(id, jyotai);
    }
    return 0;
}
s32 SentoNaibu_SetMsJyotaiIjyo(u8 no, s8 jyotai)
{
    s32 side;
    u32 *flags;

    side = TekiMikataHantei(no);
    if (side == 1) {
        flags = (u32 *)&chara[mikata[no]].flags;
    } else if (side == 2) {
        flags = (u32 *)&this->teki[no - 6].flags;
    } else {
        return -1;
    }
    switch (jyotai) {
    case 2:
        if (*flags & 8) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 3) != 0) {
            return 3;
        }
        *flags |= 4;
        func_00520218(no, jyotai);
        return 1;
    case 3:
        if (Naibu_GetMsTokushu(no, 3) == 0) {
            if (!(*flags & 8)) {
                *flags = (*flags & ~4) | 8;
                SentoNaibu_DelMsTurn(no, 2);
                return 1;
            }
        }
        return 2;
    case 4:
        if (*flags & 0x20) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 5) != 0) {
            return 3;
        }
        *flags |= 0x10;
        func_00520218(no, jyotai);
        return 1;
    case 5:
        if (Naibu_GetMsTokushu(no, 5) == 0) {
            if (!(*flags & 0x20)) {
                *flags = (*flags & ~0x10) | 0x20;
                SentoNaibu_DelMsTurn(no, 4);
                return 1;
            }
        }
        return 2;
    case 7:
        switch (*flags & 0x780) {
        case 0x80:
            return 2;
        case 0x200:
            *flags = (*flags & ~0x200) | 0x80;
            return 1;
        case 0x400:
            *flags = (*flags & ~0x400) | 0x200;
            return 1;
        case 0x100:
            *flags &= ~0x100;
            return 1;
        default:
            *flags |= 0x80;
            return 1;
        }
    case 8:
        if (*flags & 0x100) {
            return 2;
        }
        if (Naibu_GetMsTokushu(no, 0x1E) != 0) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 0x21) != 0) {
            return 3;
        }
        switch (*flags & 0x780) {
        case 0x100:
            return 2;
        case 0x80:
            *flags &= ~0x80;
            return 1;
        case 0x200:
            *flags = (*flags & ~0x200) | 0x400;
            return 1;
        case 0x400:
            *flags = (*flags & ~0x400) | 0x100;
            return 1;
        default:
            *flags |= 0x100;
            return 1;
        }
    case 9:
        switch (*flags & 0x780) {
        case 0x80:
            return 3;
        case 0x200:
            return 2;
        case 0x400:
            *flags &= ~0x400;
            return 1;
        case 0x100:
            *flags = (*flags & ~0x100) | 0x400;
            return 1;
        default:
            *flags |= 0x200;
            return 1;
        }
    case 10:
        if (Naibu_GetMsTokushu(no, 0x1E) != 0) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 0x21) != 0) {
            return 3;
        }
        switch (*flags & 0x780) {
        case 0x80:
            *flags = (*flags & ~0x80) | 0x200;
            return 1;
        case 0x100:
            return 3;
        case 0x200:
            *flags &= ~0x200;
            return 1;
        case 0x400:
            return 2;
        default:
            *flags |= 0x400;
            return 1;
        }
    case 11:
        if (*flags & 0x800) {
            return 2;
        }
        switch (*flags & 0x7800) {
        case 0x800:
            return 2;
        case 0x2000:
            *flags = (*flags & ~0x2000) | 0x800;
            return 1;
        case 0x4000:
            *flags = (*flags & ~0x4000) | 0x2000;
            return 1;
        case 0x1000:
            *flags &= ~0x1000;
            return 1;
        default:
            *flags |= 0x800;
            return 1;
        }
    case 12:
        if (*flags & 0x1000) {
            return 2;
        }
        if (Naibu_GetMsTokushu(no, 0x1F) != 0) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 0x21) != 0) {
            return 3;
        }
        switch (*flags & 0x7800) {
        case 0x1000:
            return 2;
        case 0x800:
            *flags &= ~0x800;
            return 1;
        case 0x2000:
            *flags = (*flags & ~0x2000) | 0x4000;
            return 1;
        case 0x4000:
            *flags = (*flags & ~0x4000) | 0x1000;
            return 1;
        default:
            *flags |= 0x1000;
            return 1;
        }
    case 13:
        switch (*flags & 0x7800) {
        case 0x800:
            return 3;
        case 0x2000:
            return 2;
        case 0x4000:
            *flags &= ~0x4000;
            return 1;
        case 0x1000:
            *flags = (*flags & ~0x1000) | 0x4000;
            return 1;
        default:
            *flags |= 0x2000;
            return 1;
        }
    case 14:
        if (Naibu_GetMsTokushu(no, 0x1F) != 0) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 0x21) != 0) {
            return 3;
        }
        switch (*flags & 0x7800) {
        case 0x800:
            *flags = (*flags & ~0x800) | 0x2000;
            return 1;
        case 0x1000:
            return 3;
        case 0x2000:
            *flags &= ~0x2000;
            return 1;
        case 0x4000:
            return 2;
        default:
            *flags |= 0x4000;
            return 1;
        }
    case 15:
        if (!(*flags & 0x8000)) {
            switch (*flags & 0x78000) {
            case 0x8000:
                return 2;
            case 0x20000:
                *flags = (*flags & ~0x20000) | 0x8000;
                return 1;
            case 0x40000:
                *flags = (*flags & ~0x40000) | 0x20000;
                return 1;
            case 0x10000:
                *flags &= ~0x10000;
                return 1;
            default:
                *flags |= 0x8000;
                return 1;
            }
        }
        return 2;
    case 16:
        if (*flags & 0x10000) {
            return 2;
        }
        if (Naibu_GetMsTokushu(no, 0x20) != 0) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 0x21) != 0) {
            return 3;
        }
        switch (*flags & 0x78000) {
        case 0x10000:
            return 2;
        case 0x8000:
            *flags &= ~0x8000;
            return 1;
        case 0x20000:
            *flags = (*flags & ~0x20000) | 0x40000;
            return 1;
        case 0x40000:
            *flags = (*flags & ~0x40000) | 0x10000;
            return 1;
        default:
            *flags |= 0x10000;
            return 1;
        }
    case 17:
        switch (*flags & 0x78000) {
        case 0x8000:
            return 3;
        case 0x20000:
            return 2;
        case 0x40000:
            *flags &= ~0x40000;
            return 1;
        case 0x10000:
            *flags = (*flags & ~0x10000) | 0x40000;
            return 1;
        default:
            *flags |= 0x20000;
            return 1;
        }
    case 18:
        if (Naibu_GetMsTokushu(no, 0x20) != 0) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 0x21) != 0) {
            return 3;
        }
        switch (*flags & 0x78000) {
        case 0x8000:
            *flags = (*flags & ~0x8000) | 0x20000;
            return 1;
        case 0x10000:
            return 3;
        case 0x20000:
            *flags &= ~0x20000;
            return 1;
        case 0x40000:
            return 2;
        default:
            *flags |= 0x40000;
            return 1;
        }
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
s32 SentoNaibu_SetCharJyotaiIjyo(u8 no, s8 jyotai)
{
    s32 side;
    u16 *flags;

    side = TekiMikataHantei(no);
    if (side == 1) {
        flags = &chara[mikata[no]].status;
    } else if (side == 2) {
        flags = &this->teki[no - 6].status;
    } else {
        return -1;
    }
    switch (jyotai) {
    case 0:
        if (*flags & 0x104) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 7) != 0) {
            return 3;
        }
        *flags |= 1;
        func_005202F0(no, 0);
        return 1;
    case 1:
        if (*flags & 0x104) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 7) != 0) {
            return 3;
        }
        *flags |= 2;
        func_005202F0(no, 1);
        return 1;
    case 2:
        if (*flags & 0x100) {
            return 3;
        }
        if (Naibu_GetMsTokushu(no, 7) != 0) {
            return 3;
        }
        *flags |= 4;
        func_005202F0(no, 2);
        return 1;
    case 8:
        if (Naibu_GetMsTokushu(no, 7) != 0) {
            return 2;
        }
        if (*flags & 0x100) {
            return 2;
        }
        *flags |= 0x100;
        return 1;
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
s32 SentoNaibu_SetMsJyotaiKaijyo(u8 id, s8 jyotai)
{
    s32 side;
    u32 *flags;

    side = TekiMikataHantei(id);
    if (side == 1) {
        flags = (u32 *)&chara[mikata[id]].flags;
    } else if (side == 2) {
        flags = (u32 *)&this->teki[id - 6].flags;
    } else {
        return -1;
    }
    switch (jyotai) {
    case 0:
        if (*flags & 0x1) {
            *flags &= 0xFFFFFFFE;
            return 1;
        }
        return 0;
    case 1:
        if (*flags & 0x2) {
            *flags &= 0xFFFFFFFD;
            return 1;
        }
        return 0;
    case 2:
        if (*flags & 0x4) {
            *flags &= 0xFFFFFFFB;
            SentoNaibu_DelMsTurn(id, jyotai);
            return 1;
        }
        return 0;
    case 3:
        if (*flags & 0x8) {
            *flags &= 0xFFFFFFF7;
            return 1;
        }
        return 0;
    case 4:
        if (*flags & 0x10) {
            *flags &= 0xFFFFFFEF;
            SentoNaibu_DelMsTurn(id, jyotai);
            return 1;
        }
        return 0;
    case 5:
        if (*flags & 0x20) {
            *flags &= 0xFFFFFFDF;
            return 1;
        }
        return 0;
    case 20:
        if (*flags & 0x15) {
            *flags &= 0xFFFFFFFE;
            *flags &= 0xFFFFFFFB;
            *flags &= 0xFFFFFFEF;
            SentoNaibu_DelMsTurn(id, 2);
            SentoNaibu_DelMsTurn(id, 4);
            return 1;
        }
        return 0;
    case 21:
        if (*flags & 0x7FF80) {
            *flags &= 0xFFF8007F;
            return 1;
        }
        return 0;
    case 8:
        if (*flags & 0x80) {
            *flags &= 0xFFFFFF7F;
            return 1;
        }
        return 0;
    case 9:
        if (*flags & 0x100) {
            *flags &= 0xFFFFFEFF;
            return 1;
        }
        return 0;
    case 10:
        if (*flags & 0x200) {
            *flags &= 0xFFFFFDFF;
            return 1;
        }
        return 0;
    case 11:
        if (*flags & 0x400) {
            *flags &= 0xFFFFFBFF;
            return 1;
        }
        return 0;
    case 12:
        if (*flags & 0x800) {
            *flags &= 0xFFFFF7FF;
            return 1;
        }
        return 0;
    case 13:
        if (*flags & 0x1000) {
            *flags &= 0xFFFFEFFF;
            return 1;
        }
        return 0;
    case 14:
        if (*flags & 0x2000) {
            *flags &= 0xFFFFDFFF;
            return 1;
        }
        return 0;
    case 15:
        if (*flags & 0x4000) {
            *flags &= 0xFFFFBFFF;
            return 1;
        }
        return 0;
    case 16:
        if (*flags & 0x8000) {
            *flags &= 0xFFFF7FFF;
            return 1;
        }
        return 0;
    case 17:
        if (*flags & 0x10000) {
            *flags &= 0xFFFEFFFF;
            return 1;
        }
        return 0;
    case 18:
        if (*flags & 0x20000) {
            *flags &= 0xFFFDFFFF;
            return 1;
        }
        return 0;
    case 19:
        if (*flags & 0x40000) {
            *flags &= 0xFFFBFFFF;
            return 1;
        }
        return 0;
    case 6:
        if (*flags & 0x40) {
            *flags &= 0xFFFFFFBF;
            return 1;
        }
        return 0;
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
s32 SentoNaibu_SetCharJyotaiKaijyo(u8 id, s8 jyotai)
{
    s32 side;
    u16 *flags;

    side = TekiMikataHantei(id);
    if (side == 1) {
        flags = &chara[mikata[id]].status;
    } else if (side == 2) {
        flags = &this->teki[id - 6].status;
    } else {
        return -1;
    }
    if (jyotai == 9) {
        if (*flags & 7) {
            *flags &= 0xFFFE;
            SentoNaibu_DelCharTurn(id, 0);
            *flags &= 0xFFFD;
            SentoNaibu_DelCharTurn(id, 1);
            *flags &= 0xFFFB;
            SentoNaibu_DelCharTurn(id, 2);
            return 1;
        }
        return 0;
    }
    switch (jyotai) {
    case 0:
        if (*flags & 1) {
            *flags &= 0xFFFE;
            SentoNaibu_DelCharTurn(id, 0);
            return 1;
        }
        return 0;
    case 1:
        if (*flags & 2) {
            *flags &= 0xFFFD;
            SentoNaibu_DelCharTurn(id, 1);
            return 1;
        }
        return 0;
    case 2:
        if (*flags & 4) {
            *flags &= 0xFFFB;
            SentoNaibu_DelCharTurn(id, 2);
            return 1;
        }
        return 0;
    case 8:
        if (*flags & 0x100) {
            *flags &= 0xFEFF;
            return 1;
        }
        return 0;
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
s32 Naibu_GetMsTokushu(u8 no, s8 kind)
{
    s32 side;
    s32 flags;
    u16 msNo;

    side = TekiMikataHantei(no);
    if (side == 1) {
        if (kind < 30) {
            msNo = GLB_DATA->unkB90[GLB_DATA->unkB89[no]].unk0;
            flags = GLB_DATA->unk1DA8[msNo].unk74;
        } else {
            return 0;
        }
    } else if (side == 2) {
        msNo = GLB_DATA->unk12FB0[this->teki[no - 6].id].unk2;
        if (kind < 30) {
            flags = GLB_DATA->unk1BAE8[msNo].unk5C;
        } else {
            kind -= 30;
            flags = GLB_DATA->unk1BAE8[msNo].unk60;
        }
    } else {
        return 0;
    }
    if ((1 << kind) & flags) {
        return 1;
    }
    return 0;
}
void func_00520218(u8 id, s8 kind)
{
    s32 side;
    u8 slot = 0;

    if (id >= 11) {
        throw std::runtime_error("Invalid SENTO combat state");
    }
    side = TekiMikataHantei(id);
    if (side == 1) {
        slot = NAIBU_DATA->mikata[id];
    } else if (side == 2) {
        slot = id;
    }
    switch (kind) {
    case 2:
        D_005DD808[slot][0] = 3;
        break;
    case 4:
        D_005DD808[slot][1] = 3;
        break;
    }
}
void func_005202F0(u8 id, s8 kind)
{
    s32 side;
    u8 slot = 0;

    if (id >= 11) {
        throw std::runtime_error("Invalid SENTO combat state");
    }
    side = TekiMikataHantei(id);
    if (side == 1) {
        slot = NAIBU_DATA->mikata[id];
    } else if (side == 2) {
        slot = id;
    }
    switch (kind) {
    case 0:
        D_005DD820[slot][0] = 5;
        break;
    case 1:
        D_005DD820[slot][1] = 3;
        break;
    case 2:
        D_005DD820[slot][2] = 1;
        break;
    }
}
void SentoNaibu_DelMsTurn(u8 id, s8 kind)
{
    s32 side;
    u8 idx = 0;

    if (id >= 11) {
        throw std::runtime_error("Invalid SENTO combat state");
    }
    side = TekiMikataHantei(id);
    if (side == 1) {
        idx = GLB_DATA->unkB89[id];
    } else if (side == 2) {
        idx = id;
    } else {
        return;
    }
    switch (kind) {
    case 2:
        D_005DD808[idx][0] = 0xFF;
        break;
    case 4:
        D_005DD808[idx][1] = 0xFF;
        break;
    case 0x16:
        D_005DD808[idx][0] = 0xFF;
        D_005DD808[idx][1] = 0xFF;
        break;
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
void SentoNaibu_DelCharTurn(u8 id, s8 kind)
{
    s32 side;
    u8 idx = 0;

    if (id >= 11) {
        throw std::runtime_error("Invalid SENTO combat state");
    }
    side = TekiMikataHantei(id);
    if (side == 1) {
        idx = GLB_DATA->unkB89[id];
    } else if (side == 2) {
        idx = id;
    }
    switch (kind) {
    case 0:
        D_005DD820[idx][0] = 0xFF;
        break;
    case 1:
        D_005DD820[idx][1] = 0xFF;
        break;
    case 2:
        D_005DD820[idx][2] = 0xFF;
        break;
    case 10:
        D_005DD820[idx][0] = 0xFF;
        D_005DD820[idx][1] = 0xFF;
        D_005DD820[idx][2] = 0xFF;
        D_005DD820[idx][3] = 0xFF;
        break;
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
s32 SentoNaibu_SentoTokushuChk(u8 id, s8 kind)
{
    s32 side;
    u8 slot = 0;

    side = TekiMikataHantei(id);
    if (side == 1) {
        slot = NAIBU_DATA->mikata[id];
    } else if (side == 2) {
        slot = id;
    } else {
        return -1;
    }
    if (kind < 19) {
        return D_005DD850[slot] & (1 << kind);
    }
    kind -= 19;
    return D_005DD880[slot * 10 + kind] != 0;
}
s32 SentoNaibu_SetSentoTokushu(u8 id, s8 kind)
{
    s32 side;
    u8 slot = 0;
    s32 idx = 0;

    side = TekiMikataHantei(id);
    if (side == 1) {
        slot = NAIBU_DATA->mikata[id];
    } else if (side == 2) {
        slot = id;
    } else {
        return -1;
    }
    if (kind < 19) {
        s32 bit = 1 << kind;
        s32 *flags = &D_005DD850[slot];

        if (*flags & bit) {
            return 2;
        }
        *flags |= bit;
        return 1;
    }

    switch (kind) {
    case 19:
    case 21:
    case 23:
        kind -= 19;
        idx = slot * 10 + kind;
        D_005DD880[idx] = 6;
        return 1;
    case 20:
    case 22:
    case 24:
        kind -= 19;
        idx = slot * 10 + kind;
        D_005DD880[idx] = 2;
        return 1;
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
s32 SentoNaibu_SentoTokushuKaijyo(u8 id, s8 kind)
{
    s32 side;
    u8 slot = 0;
    s32 row;
    s32 no; /* the flag bit, then the turn counter index */
    side = TekiMikataHantei(id);
    if (side == 1) {
        slot = NAIBU_DATA->mikata[id];
    } else if (side == 2) {
        slot = id;
    } else {
        return -1;
    }
    if (kind < 19) {
        s32 *flags = &D_005DD850[slot];
        no = 1 << kind;
        if (*flags & no) {
            *flags &= ~no;
            return 1;
        }
        return 0;
    }
    no = kind - 19;
    row = slot * 10;
    switch (kind) {
    case 19:
        return SentoNaibu_SetMsJyotaiKaijyo(id, 16);
    case 20:
    case 22:
        if (D_005DD880[row + no] == 0) {
            return 0;
        }
        D_005DD880[row + no] = 0;
        return 1;
    case 21:
        if (D_005DD880[row + no] != 0) {
            SentoNaibu_SetMsJyotaiKaijyo(id, 16);
            SentoNaibu_SetMsJyotaiKaijyo(id, 8);
            D_005DD880[row + no] = 0;
            return 1;
        }
        return 0;
    case 23:
        if (D_005DD880[row + no] != 0) {
            SentoNaibu_SetMsJyotaiKaijyo(id, 16);
            SentoNaibu_SetMsJyotaiKaijyo(id, 12);
            SentoNaibu_SetMsJyotaiKaijyo(id, 8);
            D_005DD880[row + no] = 0; /* sic: clears an entry of the next unit */
            return 1;
        }
        return 0;
    case 24:
        if (D_005DD880[row + no] == 0) {
            return 0;
        }
        D_005DD880[row + no] = 0;
        return 1;
    default:
        throw std::runtime_error("Invalid SENTO combat state");
    }
}
void SentoNaibu_JyotaiJikko(void)
{
    s32 i;
    s32 j;
    s32 side;
    s32 slot;
    s32 *flags;
    u16 *status;

    for (i = 0; i < 11; i++) {
        side = TekiMikataHantei(i);
        if (side == 1) {
            slot = GLB_DATA->unkB89[i];
            flags = &chara[slot].flags;
            status = &chara[slot].status;
        } else if (side == 2) {
            flags = &this->teki[i - 6].flags;
            status = &this->teki[i - 6].status;
            slot = i;
        } else {
            continue;
        }
        if (*flags & 4) {
            if (--D_005DD808[slot][0] == 0) {
                *flags &= 0xFFFFFFFB;
                D_005DD808[slot][0] = 0xFF;
            }
        }
        if (*flags & 0x10) {
            if (--D_005DD808[slot][1] == 0) {
                *flags &= 0xFFFFFFEF;
                D_005DD808[slot][1] = 0xFF;
            }
        }
        if (*status & 1) {
            if (--D_005DD820[slot][0] == 0) {
                *status &= ~1;
                D_005DD820[slot][0] = 0xFF;
            }
        }
        if (*status & 2) {
            if (--D_005DD820[slot][1] == 0) {
                *status &= ~2;
                D_005DD820[slot][1] = 0xFF;
            }
        }
        if (*status & 4) {
            if (--D_005DD820[slot][2] == 0) {
                *status &= ~4;
                D_005DD820[slot][2] = 0xFF;
            }
        }
        for (j = 0; j < 10; j++) {
            if (D_005DD880[slot * 10 + j] != 0) {
                if (--D_005DD880[slot * 10 + j] == 0) {
                    SentoNaibu_SentoTokushuKaijyo(i, j + 0x13);
                }
            }
        }
    }
}
s32 Naibu_GetMsSoko(u8 id)
{
    s8 list[16];
    s32 side;
    s32 soko;
    s32 count;
    s32 change;
    s32 minus;
    s32 i;

    side = TekiMikataHantei(id);
    if (side == 1) {
        soko = stats(id).armor;
    } else if (side == 2) {
        soko = stats(id).armor;
    } else {
        return -1;
    }
    minus = 0;
    if (soko < 0) {
        minus = 1;
    }
    count = Naibu_GetMsJyotaiIjyo(id, list);
    for (i = 0; i < count; i++) {
        if (list[i] == 11) {
            change = soko * 40 / 100;
            if (minus) {
                soko -= change;
            } else {
                soko += change;
            }
            break;
        }
        if (list[i] == 12) {
            change = soko * 40 / 100;
            if (minus) {
                soko += change;
            } else {
                soko -= change;
            }
            break;
        }
        if (list[i] == 13) {
            change = soko / 5;
            if (minus) {
                soko -= change;
            } else {
                soko += change;
            }
            break;
        }
        if (list[i] == 14) {
            change = soko / 5;
            if (minus) {
                soko += change;
            } else {
                soko -= change;
            }
            break;
        }
    }
    return soko;
}
s32 func_005641F8(u8 id)
{
    if (SentoNaibu_SentoTokushuChk(id, 9) > 0 || Naibu_GetMsTokushu(id, 0x24) > 0 ||
        (Sento_GetSentoTurn() == 0 && Naibu_GetMsTokushu(id, 0x1C) > 0)) {
        return 1;
    }
    return 0;
}
s32 func_00564268(u8 id)
{
    if (SentoNaibu_SentoTokushuChk(id, 0xB) > 0 || (Sento_GetSentoTurn() == 0 && Naibu_GetMsTokushu(id, 0x1C) > 0)) {
        return 1;
    }
    return 0;
}
s32 func_005642C8(u8 id, u16 itemNo)
{
    GlbRecBFA8 *rec;
    s32 kind;

    if (itemNo == 0xFFFF || itemNo == 0x7FFF) {
        return 0;
    }
    rec = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo & 0x7FFF].unk20];
    if (SentoNaibu_SentoTokushuChk(id, 0xA) > 0 || Naibu_GetMsTokushu(id, 0x22) > 0 ||
        (Sento_GetSentoTurn() == 0 && (Naibu_GetMsTokushu(id, 0x1D) > 0 || Naibu_GetMsTokushu(id, 0x1C) > 0))) {
        kind = rec->unk14 & 0x1F;
        if ((u32)(kind - 5) < 4 || kind == 15) {
            return 1;
        }
    }
    return 0;
}
s32 func_005643C0(u8 id, u16 itemNo)
{
    GlbRecBFA8 *rec;

    if (itemNo == 0xFFFF || itemNo == 0x7FFF) {
        return 0;
    }
    rec = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo & 0x7FFF].unk20];
    if (SentoNaibu_SentoTokushuChk(id, 0x18) > 0 || Naibu_GetMsTokushu(id, 0x23) > 0 ||
        (Sento_GetSentoTurn() == 0 && Naibu_GetMsTokushu(id, 0x1C) > 0)) {
        if ((rec->unk14 & 0x1F) < 5) {
            return 1;
        }
    }
    return 0;
}
s32 func_005638E8(u8 userNo, u8 targetNo, u16 techNo, u8 strong)
{
    s16 userChiryoku;
    s16 userSeishin;
    s16 userHanno;
    s16 targetChiryoku;
    s16 targetSeishin;
    GlbRec116D8 *tech;
    s32 chance = 0;

    if (Naibu_MsJyotaiChk(targetNo, 4) == 1 || Naibu_CharJyotaiChk(targetNo, 2) == 1) {
        return 1;
    }
    /* called through int-returning prototypes, as in the original build */
    userChiryoku = Naibu_GetCharChiryoku(userNo);
    userSeishin = Naibu_GetCharSeishin(userNo);
    userHanno = Naibu_GetCharHanno(userNo);
    targetChiryoku = Naibu_GetCharChiryoku(targetNo);
    targetSeishin = Naibu_GetCharSeishin(targetNo);
    tech = &GLB_DATA->unk116D8[techNo];
    switch (tech->unk1F) {
    case 0:
    case 13:
        return 1;
    case 8:
        if (strong == 0) {
            return 1;
        }
    case 1:
        chance = userChiryoku / 4 + 90 - (targetChiryoku / 8 + userHanno / 8);
        break;
    case 9:
        if (strong == 0) {
            return 1;
        }
        chance = userChiryoku / 4 + 80 - (targetChiryoku / 8 + userHanno / 8);
        break;
    case 10:
        if (strong == 0) {
            return 1;
        }
    case 2:
        chance = userChiryoku / 4 + 70 - (targetChiryoku / 8 + userHanno / 8);
        break;
    case 11:
        if (strong == 0) {
            return 1;
        }
        chance = userChiryoku / 4 + 60 - (targetChiryoku / 8 + userHanno / 8);
        break;
    case 12:
        if (strong == 0) {
            return 1;
        }
        chance = userChiryoku / 4 + 50 - (targetChiryoku / 8 + userHanno / 8);
        break;
    case 3:
        chance = userSeishin / 4 + 90 - (targetSeishin / 8 + userHanno / 8);
        break;
    case 4:
        chance = userSeishin / 4 + 80 - (targetSeishin / 8 + userHanno / 8);
        break;
    case 5:
        chance = userSeishin / 4 + 70 - (targetSeishin / 8 + userHanno / 8);
        break;
    case 6:
        chance = userSeishin / 4 + 60 - (targetSeishin / 8 + userHanno / 8);
        break;
    case 7:
        chance = userSeishin / 4 + 50 - (targetSeishin / 8 + userHanno / 8);
        break;
    }
    return ((RND_Godo0() >> 8) * 100 >> 24) < chance;
}
