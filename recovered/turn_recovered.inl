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
BlgWeapon *func_0052B770(BlgEnemy *e, s32 list, BlgDecision *d)
{
    s32 count = e->weapons[list].count;
    BlgWeapon *w = e->weapons[list].entry;
    s32 i;

    for (i = 0; i < count; i++, w++) {
        if (e->usableCharge >= w->charge) {
            break;
        }
    }
    if (i != count) {
        d->kind = 1;
        d->waza = w->part;
        if (list == 0) {
            d->kodo = 1;
        } else {
            d->kodo = 0;
        }
        d->unk7 = 0;
        d->waza |= w->flag << 15;
        func_0052C1A8(e, 1, d);
        return w;
    }
    d->kind = 0;
    return NULL;
}
s32 func_0052AE18(BlgEnemy *e, BlgDecision *d)
{
    s32 order[2] = { 1, 0 };
    u32 i;
    u32 k;

    func_0052C048(e, e->unk46, d);
    for (i = 0; i < 2; i++) {
        if (order[i] == 0) {
            if (e->unk47 == 7) {
                continue;
            }
            func_0052B770(e, 0, d);
        } else if (order[i] == 1) {
            s32 lists[2] = { 2, 0 };

            for (k = 0; k < 2; k++) {
                if (func_0052B8E0(e, lists[k], d) != NULL) {
                    break;
                }
            }
            if (e->unk47 == 7 && d->kind == 0) {
                s32 lists2[2] = { 3, 0 };

                for (k = 0; k < 2; k++) {
                    if (func_0052B8E0(e, lists2[k], d) != NULL) {
                        break;
                    }
                }
            }
        }
        if (d->kind != 0) {
            return 1;
        }
    }
    return 0;
}
s32 func_0052AFB0(BlgEnemy *e, BlgDecision *d)
{
    s32 order[2] = { 1, 0 };
    u32 i;
    u32 k;

    func_0052C048(e, e->unk46, d);
    for (i = 0; i < 2; i++) {
        if (order[i] == 0) {
            if (e->unk47 == 7) {
                continue;
            }
            func_0052B770(e, 1, d);
        } else if (order[i] == 1) {
            s32 lists[2] = { 3, 0 };

            for (k = 0; k < 2; k++) {
                if (func_0052B8E0(e, lists[k], d) != NULL) {
                    break;
                }
            }
            if (e->unk47 == 7 && d->kind == 0) {
                s32 lists2[2] = { 2, 0 };

                for (k = 0; k < 2; k++) {
                    if (func_0052B8E0(e, lists2[k], d) != NULL) {
                        break;
                    }
                }
            }
        }
        if (d->kind != 0) {
            return 1;
        }
    }
    return 0;
}
s32 func_0052B148(BlgEnemy *e, BlgDecision *d)
{
    s32 order[4] = { 0, 1, 2, 3 };
    u32 i;
    u32 j;
    s32 r;
    s32 tmp;

    for (i = 0; i < 4; i++) {
        r = BLGF_Rand(0, 3);
        tmp = order[r];
        order[r] = order[i];
        order[i] = tmp;
    }
    for (i = 0; i < 4; i++) {
        if (order[i] == 0) {
            s32 lists[1] = { 6 };

            if (e->unk47 == 7) {
                continue;
            }
            for (j = 0; j < 1; j++) {
                r = BLGF_Rand(0, 0);
                tmp = lists[r];
                lists[r] = lists[j];
                lists[j] = tmp;
            }
            for (j = 0; j < 1; j++) {
                if (func_0052BA08(e, lists[j], d)) {
                    break;
                }
            }
        } else if (order[i] == 1) {
            s32 lists[1] = { 6 };

            if (e->unk47 == 6) {
                continue;
            }
            for (j = 0; j < 1; j++) {
                r = BLGF_Rand(0, 0);
                tmp = lists[r];
                lists[r] = lists[j];
                lists[j] = tmp;
            }
            for (j = 0; j < 1; j++) {
                if (func_0052BD48(e, lists[j], d)) {
                    break;
                }
            }
            if (e->unk47 == 7 && d->kind == 0 && func_0052AFB0(e, d) == 0) {
                func_0052AE18(e, d);
            }
        } else if (order[i] == 2) {
            if (e->unk47 == 7) {
                continue;
            }
            func_0052BA08(e, 13, d);
        } else if (order[i] == 3) {
            s32 lists[2] = { 8, 9 };

            if (e->unk47 == 6) {
                continue;
            }
            for (j = 0; j < 2; j++) {
                r = BLGF_Rand(0, 1);
                tmp = lists[r];
                lists[r] = lists[j];
                lists[j] = tmp;
            }
            for (j = 0; j < 2; j++) {
                if (func_0052A6A0(e, d, lists[j]) == 1) {
                    break;
                }
            }
            if (e->unk47 == 7 && d->kind == 0 && func_0052AFB0(e, d) == 0) {
                func_0052AE18(e, d);
            }
        }
        if (d->kind != 0) {
            return 1;
        }
    }
    return 0;
}
s32 func_0052B480(BlgEnemy *e, BlgDecision *d)
{
    s32 order[3] = { 0, 1, 2 };
    u32 i;
    u32 j;
    s32 r;
    s32 tmp;

    func_0052C048(e, e->unk46, d);
    for (i = 0; i < 3; i++) {
        r = BLGF_Rand(0, 2);
        tmp = order[r];
        order[r] = order[i];
        order[i] = tmp;
    }
    for (i = 0; i < 3; i++) {
        if (order[i] == 0) {
            s32 lists[2] = { 0, 1 };

            for (j = 0; j < 2; j++) {
                r = BLGF_Rand(0, 1);
                tmp = lists[r];
                lists[r] = lists[j];
                lists[j] = tmp;
            }
            for (j = 0; j < 2; j++) {
                if (func_0052B830(e, lists[j], d)) {
                    break;
                }
            }
        } else if (order[i] == 1) {
            s32 lists[3] = { 2, 3, 4 };

            for (j = 0; j < 3; j++) {
                r = BLGF_Rand(0, 2);
                tmp = lists[r];
                lists[r] = lists[j];
                lists[j] = tmp;
            }
            for (j = 0; j < 3; j++) {
                if (func_0052BA08(e, lists[j], d)) {
                    break;
                }
            }
        } else if (order[i] == 2) {
            s32 lists[1] = { 4 };

            if (e->unk47 == 6) {
                continue;
            }
            for (j = 0; j < 1; j++) {
                r = BLGF_Rand(0, 0);
                tmp = lists[r];
                lists[r] = lists[j];
                lists[j] = tmp;
            }
            for (j = 0; j < 1; j++) {
                if (func_0052B8E0(e, lists[j], d)) {
                    break;
                }
            }
            if (e->unk47 == 7 && d->kind == 0 && func_0052AFB0(e, d) == 0) {
                func_0052AE18(e, d);
            }
        }
        if (d->kind != 0) {
            return 1;
        }
    }
    return 0;
}
s32 func_0052AC08(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    s8 chance[4];
    s8 logic[4];
    s32 range;
    s32 round;
    s32 i;
    s32 no;
    s32 hit;

    for (no = 0; no < 4; no++) {
        chance[no] = D_0058FD40[e->unk47][no];
        logic[no] = no;
    }
    BLGF_InsSortS8(chance, logic, 4, 0);
    for (round = 0; round < 4; round++) {
        range = 100 - round * 10;
        if (range < logic[0]) { /* (sic) compares with the first logic number, not its chance */
            range = logic[0];
        }
        for (i = 0; i < 4; i++) {
            no = logic[i];
            hit = BLGF_PercentTest(range, chance[i]);
            if (hit == 1 && dispatch(no, e, d) == hit) {
                break;
            }
        }
        if (d->kind != 0) {
            return 1;
        }
    }
    if (BLGF_PercentTest(100, 50) == 1) {
        switch (e->unk47) {
        case 0:
        case 7:
            if (func_0052AFB0(e, d) == 0) {
                func_0052AE18(e, d);
            }
            break;
        case 1:
        case 4:
            func_0052AE18(e, d);
            break;
        case 2:
        case 5:
            func_0052AFB0(e, d);
            break;
        case 3:
        case 6:
            func_0052B480(e, d);
            break;
        }
        if (d->kind != 0) {
            return 1;
        }
    }
    BLGF_LogicCharge(e, d);
    return 1;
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
        while (1) {
        }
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
    s32 idx;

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
