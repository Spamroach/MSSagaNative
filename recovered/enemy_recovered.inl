void func_00525598(void)
{
    MikataData data;
    s8 list[0x20];
    BlgMember *m;
    s32 n;
    s32 i;
    s32 j;
    s32 count;
    u16 chara;
    s32 no;
    GlbRec1DA8 *ms{};
    s32 type;
    s32 kakutoNum;
    s32 kakutoSum;
    s32 shagekiNum;
    s32 shagekiSum;
    u8 tp;

    n = 0;
    for (i = 0; i < 3; i++) {
        if (memberData(i,data) < 0) {
            continue;
        }
        if (GLB_DATA->unkB89[i] == 0xFF) {
            continue;
        }
        if (Naibu_MsJyotaiChk(i, 6) == 1) {
            continue;
        }
        m = &BLGV_man->unkA4[n];
        m->id = i;
        m->no = n;
        chara = data.chara->unk0;
        m->charNo = chara;
        m->nowTp = Naibu_GetNowTp(i);
        m->maxTp = Naibu_GetMaxTp(i);
        m->charNo2 = chara;
        m->nowHp = Naibu_GetNowHp(i);
        m->maxHp = Naibu_GetMaxHp(i);
        m->nowCharge = SentoNaibu_GetNowCharge(i);
        m->maxCharge = SentoNaibu_GetMaxCharge(i);
        if (m->maxHp != 0) {
            m->hpRate = m->nowHp * 100 / m->maxHp;
        }
        count = Naibu_GetCharJyotaiIjyo(i, list);
        for (j = 0; j < count; j++) {
            if (list[j] == 0) {
                m->charaJyotai |= 0x8000;
            } else if (list[j] == 1) {
                m->charaJyotai |= 0x4000;
            } else if (list[j] == 2) {
                m->charaJyotai |= 0x2000;
            } else if (list[j] == 4 || list[j] == 5) {
                m->charaJyotai |= 0x1000;
            } else if (list[j] == 3) {
                m->charaJyotai |= 0x80;
            } else if (list[j] == 6) {
                m->charaJyotai |= 0x40;
            } else if (list[j] == 7) {
                m->charaJyotai |= 0x20;
            } else if (list[j] == 8) {
                m->charaJyotai |= 0x10;
            }
        }
        count = Naibu_GetMsJyotaiIjyo(i, list);
        for (j = 0; j < count; j++) {
            if (list[j] == 0) {
                m->msJyotai |= 0x80000000;
            } else if (list[j] == 1) {
                m->msJyotai |= 0x40000000;
            } else if (list[j] == 2) {
                m->msJyotai |= 0x20000000;
            } else if (list[j] == 3) {
                m->msJyotai |= 0x10000000;
            } else if (list[j] == 4) {
                m->msJyotai |= 0x8000000;
            } else if (list[j] == 5) {
                m->msJyotai |= 0x4000000;
            } else if (list[j] == 7 || list[j] == 9) {
                m->msJyotai |= 0x800000;
            } else if (list[j] == 8 || list[j] == 10) {
                m->msJyotai |= 0x400000;
            } else if (list[j] == 11 || list[j] == 13) {
                m->msJyotai |= 0x200000;
            } else if (list[j] == 12 || list[j] == 14) {
                m->msJyotai |= 0x100000;
            } else if (list[j] == 15 || list[j] == 17) {
                m->msJyotai |= 0x80000;
            } else if (list[j] == 16 || list[j] == 18) {
                m->msJyotai |= 0x40000;
            }
        }
        ms = data.msRec;
        if (ms->unk74 & 0x3) {
            m->msJyotai |= 0x40000000;
        }
        if (ms->unk74 & 0xC) {
            m->msJyotai |= 0x10000000;
        }
        if (ms->unk74 & 0x30) {
            m->msJyotai |= 0x4000000;
        }
        if (ms->unk74 & 0xC0) {
            m->charaJyotai |= 0x10;
        }
        m->kakutoKogeki = 0;
        m->shagekiKogeki = 0;
        shagekiNum = 0;
        shagekiSum = 0;
        kakutoNum = 0;
        kakutoSum = 0;
        for (j = 0; j < 6; j++) {
            no = data.msRec->unk22[j].part;
            if (no == 0xFFFF) {
                continue;
            }
            if (!(GLB_DATA->unk22FC[no].unk1F & 1)) {
                continue;
            }
            type = BLGF_QueryWeapon(GLB_DATA->unkBFA8[GLB_DATA->unk22FC[no].unk20].unkF);
            if (type < 0) {
                continue;
            }
            if (type == 0) {
                kakutoNum++;
                kakutoSum += SentoNaibu_GetKakutoKogeki(i, no);
            } else {
                shagekiNum++;
                shagekiSum += SentoNaibu_GetShagekiKogeki(i, no);
            }
        }
        if (kakutoNum != 0) {
            m->kakutoKogeki = kakutoSum / kakutoNum;
        }
        if (shagekiNum != 0) {
            m->shagekiKogeki = shagekiSum / shagekiNum;
        }
        m->soko = Naibu_GetMsSoko(i);
        m->chiryoku = Naibu_GetCharChiryoku(i);
        m->seishin = Naibu_GetCharSeishin(i);
        m->hayasa = SentoNaibu_GetHayasa(i);
        for (j = 0; j < 28; j++) {
            no = data.charRec->unk20[j];
            if (no == 0xFFFF) {
                continue;
            }
            if (no < 0x12) {
                continue;
            }
            if (no >= 0x16 && no != 0x34) {
                continue;
            }
            tp = GLB_DATA->unk116D8[no].unk18;
            if (m->nowTp >= tp && m->maxTechTp < tp) {
                m->maxTechTp = tp;
            }
        }
        n++;
    }
    BLGV_man->unk2 = n;
}

/* from ovl/sento/work/q0007/func_00525BD0.c */
/* Fills the battle logic's enemy table with the parameters of every active enemy (HP, TP, status flags, attack powers, weapon lists). */
void func_00525BD0(void)
{
    TekiData data;
    s8 list[0x20];
    BlgManager *man;
    BlgEnemy *e;
    s32 n;
    s32 i;
    s32 j;
    s32 count;
    s32 id;
    GlbRec1BAE8 *ms{};
    s32 no; /* weapon part number, then pilot technique number */
    s32 val; /* scratch value: weapon type, then the flag stored to unk45 */
    s32 kakutoNum;
    s32 kakutoSum;
    s32 shagekiNum;
    s32 shagekiSum;
    u8 tp;
    s32 kind;
    s32 tekiNo;
    s32 msNo;
    s32 r;
    u16 *save;

    man = BLGV_man;
    man->turn = Sento_GetSentoTurn() + 1;
    if (man->turn == 1 && man->unk8C == 0) {
        memory = {};
    }
    for (i = 0, n = 0; i < 5; i++) {
        id = i + 6;
        if (enemyData(id,data) < 0) {
            continue;
        }
        kind = this->teki[i].id;
        if (kind == 0xFFFF) {
            continue;
        }
        r = Naibu_MsJyotaiChk(id, 6);
        if (r == 1) {
            man->unk8A |= r << i;
            continue;
        }
        msNo = GLB_DATA->unk12FB0[kind].unk2;
        e = &BLGV_man->unk158[n];
        e->msNo = msNo;
        e->unkA = GLB_DATA->unk1BAE8[msNo].unk3A[0];
        e->nowHp = Naibu_GetNowHp(id);
        e->maxHp = Naibu_GetMaxHp(id);
        e->nowCharge = SentoNaibu_GetNowCharge(id);
        e->maxCharge = SentoNaibu_GetMaxCharge(id);
        if (e->maxHp != 0) {
            e->hpRate = e->nowHp * 100 / e->maxHp;
        }
        e->id = i;
        e->no = n;
        tekiNo = GLB_DATA->unk12FB0[kind].unk4;
        e->tekiNo = tekiNo;
        e->nowTp = e->maxTp = Naibu_GetMaxTp(id);
        count = Naibu_GetCharJyotaiIjyo(id, list);
        for (j = 0; j < count; j++) {
            if (list[j] == 0) {
                e->charaJyotai |= 0x8000;
            } else if (list[j] == 1) {
                e->charaJyotai |= 0x4000;
            } else if (list[j] == 2) {
                e->charaJyotai |= 0x2000;
            } else if (list[j] == 4 || list[j] == 5) {
                e->charaJyotai |= 0x1000;
            } else if (list[j] == 3) {
                e->charaJyotai |= 0x80;
            } else if (list[j] == 6) {
                e->charaJyotai |= 0x40;
            } else if (list[j] == 7) {
                e->charaJyotai |= 0x20;
            } else if (list[j] == 8) {
                e->charaJyotai |= 0x10;
            }
        }
        count = Naibu_GetMsJyotaiIjyo(id, list);
        for (j = 0; j < count; j++) {
            if (list[j] == 0) {
                e->msJyotai |= 0x80000000;
            } else if (list[j] == 1) {
                e->msJyotai |= 0x40000000;
            } else if (list[j] == 2) {
                e->msJyotai |= 0x20000000;
            } else if (list[j] == 3) {
                e->msJyotai |= 0x10000000;
            } else if (list[j] == 4) {
                e->msJyotai |= 0x8000000;
            } else if (list[j] == 5) {
                e->msJyotai |= 0x4000000;
            } else if (list[j] == 7 || list[j] == 9) {
                e->msJyotai |= 0x800000;
            } else if (list[j] == 8 || list[j] == 10) {
                e->msJyotai |= 0x400000;
            } else if (list[j] == 11 || list[j] == 13) {
                e->msJyotai |= 0x200000;
            } else if (list[j] == 12 || list[j] == 14) {
                e->msJyotai |= 0x100000;
            } else if (list[j] == 15 || list[j] == 17) {
                e->msJyotai |= 0x80000;
            } else if (list[j] == 16 || list[j] == 18) {
                e->msJyotai |= 0x40000;
            }
        }
        ms = data.ms;
        if (ms->unk5C & 0x3) {
            e->msJyotai |= 0x40000000;
        }
        if (ms->unk5C & 0xC) {
            e->msJyotai |= 0x10000000;
        }
        if (ms->unk5C & 0x30) {
            e->msJyotai |= 0x4000000;
        }
        if (ms->unk5C & 0xC0) {
            e->charaJyotai |= 0x10;
        }
        e->kakutoKogeki = 0;
        e->shagekiKogeki = 0;
        shagekiNum = 0;
        shagekiSum = 0;
        kakutoNum = 0;
        kakutoSum = 0;
        for (j = 0; j < 6; j++) {
            no = data.ms->unk22[j].part;
            if (no == 0xFFFF) {
                continue;
            }
            if (!(GLB_DATA->unk22FC[no].unk1F & 1)) {
                continue;
            }
            val = BLGF_QueryWeapon(GLB_DATA->unkBFA8[GLB_DATA->unk22FC[no].unk20].unkF);
            if (val < 0) {
                continue;
            }
            if (val == 0) {
                kakutoNum++;
                kakutoSum += SentoNaibu_GetKakutoKogeki(id, no);
            } else {
                shagekiNum++;
                shagekiSum += SentoNaibu_GetShagekiKogeki(id, no);
            }
        }
        if (kakutoNum != 0) {
            e->kakutoKogeki = kakutoSum / kakutoNum;
        }
        if (shagekiNum != 0) {
            e->shagekiKogeki = shagekiSum / shagekiNum;
        }
        e->soko = Naibu_GetMsSoko(id);
        e->chiryoku = Naibu_GetCharChiryoku(id);
        e->seishin = Naibu_GetCharSeishin(id);
        e->hayasa = SentoNaibu_GetHayasa(id);
        for (j = 0; j < 28; j++) {
            no = data.kind->unk1C[j];
            if (no == 0xFFFF) {
                continue;
            }
            if (no < 0x12) {
                continue;
            }
            if (no >= 0x16 && no != 0x34) {
                continue;
            }
            tp = GLB_DATA->unk116D8[no].unk18;
            if (e->nowTp >= tp && e->maxTechTp < tp) {
                e->maxTechTp = tp;
            }
        }
        if (man->turn == 1 && man->unk8C == 0) {
            save = D_0060A380[e->id];
            for (j = 0; j < 14; j++) {
                save[j] = (save[j] & 1) | (GLB_DATA->unk144C8[e->tekiNo].unk54[j] << 1);
            }
        }
        e->unk44 = GLB_DATA->unk12FB0[kind].unk11;
        e->unk45 = GLB_DATA->unk12FB0[kind].unk10;
        e->unk46 = GLB_DATA->unk12FB0[kind].unk12;
        e->unk47 = GLB_DATA->unk12FB0[kind].unk13;
        if (e->charaJyotai & 0x4000) {
            e->unk44 = 0;
            val = 1; /* through the scratch variable: a literal 1 here gets hoisted out of the enemy loop */
            e->unk45 = val;
        }
        e->maxWeaponCharge = 0;
        func_005263D0(e, msNo);
        func_005266F8(e, tekiNo);
        func_005269D8(e, tekiNo);
        n++;
    }
    BLGV_man->unk3 = n;
}

/* from ovl/sento/work/n014/func_005263D0.c */
/* Builds an enemy's melee/ranged weapon lists from its MS parts (usable with its charge), shuffles equal-cost ones and picks the list with the dearest weapon. */
void func_005263D0(BlgEnemy *e, s32 msNo)
{
    BlgWeapon saved[6];
    s8 keys[6];
    s8 order[6];
    BlgWeaponList *list;
    BlgWeapon *entry;
    u16 weaponNo;
    s32 i;
    s32 j;
    s32 n;
    s32 r;
    s32 type;
    s8 tmp;
    u16 part{};
    s32 best;
    s32 bestList;

    for (i = 0; i < 6; i++) {
        part = GLB_DATA->unk1BAE8[msNo].unk22[i].part;
        if (part == 0xFFFF) {
            continue;
        }
        type = -1;
        if (!(GLB_DATA->unk22FC[part].unk1F & 1)) {
            continue;
        }
        weaponNo = GLB_DATA->unk22FC[part].unk20;
        r = BLGF_QueryWeapon(GLB_DATA->unkBFA8[weaponNo].unkF);
        if (r >= 0) {
            if (r == 0) {
                type = 0;
            } else {
                type = 1;
            }
        }
        if (type < 0) {
            continue;
        }
        if (e->maxWeaponCharge < GLB_DATA->unkBFA8[weaponNo].unk0) {
            e->maxWeaponCharge = GLB_DATA->unkBFA8[weaponNo].unk0;
        }
        if (e->nowCharge < GLB_DATA->unkBFA8[weaponNo].unk0) {
            continue;
        }
        list = &e->weapons[type];
        if (list->count < 6) {
            list->entry[list->count].part = part;
            list->entry[list->count].charge = GLB_DATA->unkBFA8[weaponNo].unk0;
            list->entry[list->count].flag = 0;
            if (GLB_DATA->unk1BAE8[msNo].unk22[i].type == 4) {
                list->entry[list->count].flag = 1;
            }
            list->count++;
        }
    }

    bestList = -1;
    best = -1;
    for (i = 0; i < 2; i++) {
        list = &e->weapons[i];
        entry = list->entry;
        if (list->count == 0) {
            continue;
        }
        for (j = 0; j < list->count; j++) {
            keys[j] = entry[j].charge;
            order[j] = j;
            saved[j] = entry[j];
        }
        BLGF_InsSortS8(keys, order, list->count, 0);
        for (n = 1; n < list->count && keys[0] == keys[n]; n++) {
        }
        for (j = 0; j < n; j++) {
            r = BLGF_Rand(0, n - 1);
            tmp = order[r];
            order[r] = order[j];
            order[j] = tmp;
        }
        for (j = 0; j < list->count; j++) {
            entry[j] = saved[order[j]];
        }
        if (best < entry[0].charge) {
            best = entry[0].charge;
            bestList = i;
        }
    }
    e->bestList = bestList;
}

/* from ovl/sento/work/q0008/func_005266F8.c */
/* Builds an enemy's technique lists by category from its MS's learned techniques, sorts/shuffles them and picks the list with the best priority. */
void func_005266F8(BlgEnemy *e, s32 msNo)
{
    BlgCmd saved[8];
    s8 keys[8];
    s8 order[8];
    BlgTechList *list;
    BlgCmd *cmd;
    s32 i;
    s32 j;
    s32 n;
    s32 r;
    s32 kind;
    s32 effect{};
    s8 tmp;
    s32 tech;
    s32 best;
    s32 bestList;

    if (SentoNaibu_TechCmdChk(e->id + 6) < 0) {
        return;
    }
    for (i = 0; i < 28; i++) {
        tech = GLB_DATA->unk144C8[msNo].unk1C[i];
        if (tech == 0xFFFF) {
            continue;
        }
        if (SentoNaibu_TechShiyoChk(e->id + 6, tech) < 0) {
            continue;
        }
        effect = 0xFF;
        kind = func_00526E78(tech, &effect);
        if (kind < 0) {
            continue;
        }
        list = &e->techs[kind];
        if (list->count < 8) {
            cmd = &list->entry[list->count];
            cmd->f.no = tech;
            cmd->f.priority = GLB_DATA->unk116D8[tech].unk18;
            cmd->f.target = BLGF_GetTarget(GLB_DATA->unk116D8[tech].unk1B);
            cmd->f.effect = effect;
            list->count++;
        }
    }

    bestList = -1;
    best = -1;
    for (i = 0; i < 16; i++) {
        list = &e->techs[i];
        cmd = list->entry;
        if (list->count == 0) {
            continue;
        }
        for (j = 0; j < list->count; j++) {
            keys[j] = cmd[j].f.priority;
            order[j] = j;
            saved[j].w[0] = cmd[j].w[0];
            saved[j].w[1] = cmd[j].w[1];
        }
        BLGF_InsSortS8(keys, order, list->count, 0);
        n = list->count;
        if (i < 9 || i > 13) {
            for (j = 0; j < n; j++) {
                r = BLGF_Rand(0, n - 1);
                tmp = order[r];
                order[r] = order[j];
                order[j] = tmp;
            }
        }
        for (j = 0; j < list->count; j++) {
            cmd[j].w[0] = saved[order[j]].w[0];
            cmd[j].w[1] = saved[order[j]].w[1];
        }
        if (best < cmd[0].f.priority) {
            best = cmd[0].f.priority;
            bestList = i;
        }
    }
    e->bestTechs = bestList;
}

/* from ovl/sento/work/q0008/func_005269D8.c */
/* Builds an enemy's charge-skill lists by category (with the weapon to use for each), shuffles equal-priority ones and picks the best list. */
void func_005269D8(BlgEnemy *e, s32 msNo)
{
    BlgCmd saved[14];
    s8 keys[14];
    s8 order[14];
    u8 flag;
    s32 r;
    s32 kind;
    s32 wtype;
    s32 best;
    s32 charge;
    s32 n;
    s32 weapon;
    s32 bestList;
    s32 i;
    s32 j;
    s32 k;
    BlgCmd *cmd;
    BlgChargeList *list;
    s8 tmp;
    s32 effect{};
    BlgWeaponList *wlist;
    u16 part{};
    s32 noWeapon; /* -1: the skill has no usable weapon list */

    if (SentoNaibu_ChargeCmdChk(e->id + 6) < 0) {
        return;
    }
    for (i = 0; i < 14; i++) {
        charge = GLB_DATA->unk144C8[msNo].unk54[i];
        if (charge == 0xFFFF) {
            continue;
        }
        if (BLGF_QueryHistoryCharge(e, charge, 0) == 1) {
            continue;
        }
        if (e->maxWeaponCharge < GLB_DATA->unk12024[charge].unk18) {
            e->maxWeaponCharge = GLB_DATA->unk12024[charge].unk18;
        }
        if (SentoNaibu_ChargeShiyoChk(e->id + 6, charge) < 0) {
            continue;
        }
        effect = 0xFF;
        kind = func_00526FB8(charge, &effect, &weapon);
        if (kind < 0) {
            continue;
        }
        list = &e->charges[kind];
        if (list->count < 14) {
            cmd = &list->entry[list->count];
            wlist = &list->weapons[list->count];
            cmd->f.no = charge;
            cmd->f.priority = GLB_DATA->unk12024[charge].unk18;
            cmd->f.target = BLGF_GetTarget(GLB_DATA->unk12024[charge].unk1B);
            cmd->f.effect = effect;
            cmd->f.weaponIdx = list->count;
            if (weapon >= 0 && e->weapons[weapon].count == 0) {
                noWeapon = -1;
                weapon = noWeapon;
            }
            wtype = weapon;
            cmd->f.weaponList = wtype;
            if (wtype >= 0) {
                if (wlist->count < 6) {
                    part = e->weapons[wtype].entry[0].part;
                    k = 0;
                    if (wtype == 1) {
                        /* ranged: the first weapon this charge skill can be used with */
                        while (k < e->weapons[wtype].count) {
                            part = e->weapons[wtype].entry[k].part;
                            if (SentoNaibu_ChargeBukiChk(e->id + 6, part, charge) == 0) {
                                break;
                            }
                            k++;
                        }
                        if (k == e->weapons[wtype].count) {
                            k = 0;
                            part = e->weapons[wtype].entry[0].part;
                        }
                    }
                    flag = e->weapons[wtype].entry[k].flag;
                    wlist->entry[wlist->count].part = part;
                    wlist->entry[wlist->count].charge = 0;
                    wlist->entry[wlist->count].flag = flag;
                    wlist->count++;
                }
            } else {
                noWeapon = -1;
                cmd->f.weaponIdx = noWeapon;
            }
            list->count++;
        }
    }

    bestList = -1;
    best = -1;
    for (i = 0; i < 11; i++) {
        list = &e->charges[i];
        if (list->count == 0) {
            continue;
        }
        cmd = list->entry;
        for (j = 0; j < list->count; j++) {
            keys[j] = cmd[j].f.priority;
            order[j] = j;
            saved[j].w[0] = cmd[j].w[0];
            saved[j].w[1] = cmd[j].w[1];
        }
        BLGF_InsSortS8(keys, order, list->count, 0);
        for (n = 1; n < list->count && keys[0] == keys[n]; n++) {
        }
        for (j = 0; j < n; j++) {
            r = BLGF_Rand(0, n - 1);
            tmp = order[r];
            order[r] = order[j];
            order[j] = tmp;
        }
        for (j = 0; j < list->count; j++) {
            cmd[j].w[0] = saved[order[j]].w[0];
            cmd[j].w[1] = saved[order[j]].w[1];
        }
        if (best < cmd[0].f.priority) {
            best = cmd[0].f.priority;
            bestList = i;
        }
    }
    e->bestCharges = bestList;
}

/* from ovl/sento/work/n015/func_00526E78.c */
/* Returns the AI category of a technique (by its type byte in the technique table); optionally the category of its effects. */
s32 func_00526E78(s32 techNo, s32 *effectKind)
{
    s32 kind;

    switch (GLB_DATA->unk116D8[techNo].unk1A) {
    case 0:
        kind = 0;
        break;
    case 1:
    case 16:
    case 17:
        kind = 1;
        break;
    case 2:
        kind = 3;
        goto get_effect;
    case 3:
        kind = 2;
        goto get_effect;
    case 5:
        kind = 4;
        goto get_effect;
    case 4:
        kind = 6;
        goto get_effect;
    case 6:
        kind = 5;
        goto get_effect;
    case 11:
        kind = 8;
        goto get_effect;
    case 12:
        kind = 7;
        goto get_effect;
    case 7:
    case 8:
        switch (techNo) {
        case 0x12:
        case 0x13:
        case 0x14:
        case 0x15:
        case 0x34:
        case 0x40:
            kind = 0xB;
            break;
        case 0x16:
        case 0x17:
        case 0x41:
            kind = 0xC;
            break;
        case 0x26:
        case 0x27:
        case 0x43:
        case 0x44:
        case 0x45:
            kind = 0xD;
            break;
        default:
            kind = 0xA;
            goto get_effect;
        }
        break;
    case 9:
    case 10:
        kind = 9;
        goto get_effect;
    case 13:
        kind = 0xE;
    get_effect:
        /* techniques with an effect list also report its category */
        if (effectKind != NULL) {
            *effectKind = func_00527128(GLB_DATA->unk116D8[techNo].unk1C, 3);
        }
        break;
    case 14:
        kind = 0xF;
        break;
    default:
        kind = -1;
        break;
    }
    return kind;
}

/* from ovl/sento/work/n015/func_00526FB8.c */
/* Returns the AI category of a charge skill (by its type byte), sets *weaponList to the weapon list it uses (0 melee, 1 ranged, -1 none), optionally the effect category. */
s32 func_00526FB8(s32 chargeNo, s32 *effectKind, s32 *weaponList)
{
    s32 kind;

    *weaponList = -1;
    switch (GLB_DATA->unk12024[chargeNo].unk1A) {
    case 0:
    case 2:
    case 4:
    case 5:
    case 7:
        *weaponList = 0;
        kind = 0;
        break;
    case 1:
    case 3:
    case 8:
        kind = 1;
        *weaponList = 1;
        break;
    case 6:
        switch (chargeNo) {
        case 0x2C:
        case 0x2D:
        case 0x2E:
        case 0x2F:
        case 0x30:
        case 0x36:
        case 0x37:
        case 0x4E:
        case 0x51:
        case 0x63:
            kind = 3;
            *weaponList = 1;
            break;
        default:
            *weaponList = 0;
            kind = 2;
            break;
        }
        break;
    case 14:
        kind = 4;
        goto get_effect;
    case 13:
        kind = 6;
        goto get_effect;
    case 15:
        kind = 5;
        goto get_effect;
    case 12:
        kind = 7;
        goto get_effect;
    case 9:
        kind = 8;
        goto set_weapon;
    case 11:
        kind = 9;
        goto set_weapon;
    case 10:
        kind = 0xA;
    set_weapon:
        switch (chargeNo) {
        case 0x0F:
        case 0x5B:
            *weaponList = 0;
            break;
        case 0x1C:
        case 0x1D:
        case 0x1E:
        case 0x1F:
        case 0x20:
        case 0x21:
        case 0x22:
            *weaponList = 1;
            break;
        }
    get_effect:
        /* charge skills with an effect list also report its category */
        if (effectKind != NULL) {
            *effectKind = func_00527128(GLB_DATA->unk12024[chargeNo].unk1C, 3);
        }
        break;
    default:
        kind = -1;
        break;
    }
    return kind;
}

/* from ovl/sento/work/n015/func_00527128.c */
/* Scans a list of effect codes (0xFF = empty) and returns the category of the first valid one, -1 if none. */
s32 func_00527128(u8 *effects, s32 num)
{
    s32 kind;
    s32 i;

    kind = -1;
    for (i = 0; i < num; i++) {
        if (effects[i] == 0xFF) {
            continue;
        }
        switch (effects[i]) {
        case 0x15:
        case 0x16:
        case 0x29:
            kind = 0;
            break;
        case 0x17:
        case 0x2A:
            kind = 1;
            break;
        case 0x18:
        case 0x19:
        case 0x1A:
        case 0x2B:
            kind = 2;
            break;
        case 0x1B:
        case 0x1C:
        case 0x2C:
            kind = 3;
            break;
        case 0x23:
            kind = 9;
            break;
        case 0x1D:
            kind = 7;
            break;
        case 0x1E:
            kind = 8;
            break;
        case 0x1F:
            kind = 6;
            break;
        case 0x2D:
            kind = 4;
            break;
        case 0x2E:
            kind = 5;
            break;
        case 0x0C:
        case 0x20:
        case 0x24:
            kind = 0xA;
            break;
        case 0x0D:
        case 0x0E:
        case 0x0F:
        case 0x10:
        case 0x21:
        case 0x25:
            kind = 0xB;
            break;
        case 0x11:
        case 0x12:
        case 0x13:
        case 0x14:
        case 0x22:
        case 0x26:
            kind = 0xC;
            break;
        case 0x00:
        case 0x01:
        case 0x06:
        case 0x07:
            kind = 0xF;
            break;
        case 0x02:
        case 0x03:
        case 0x08:
        case 0x09:
            kind = 0x10;
            break;
        case 0x04:
        case 0x05:
        case 0x0A:
        case 0x0B:
            kind = 0x11;
            break;
        case 0x28:
            kind = 0xD;
            break;
        case 0x2F:
        case 0x3C:
            kind = 0x12;
            break;
        case 0x33:
            kind = 0x13;
            break;
        case 0x32:
            kind = 0x14;
            break;
        case 0x30:
        case 0x36:
        case 0x39:
            kind = 0x15;
            break;
        case 0x31:
        case 0x37:
        case 0x3B:
            kind = 0x16;
            break;
        case 0x38:
            kind = 0x17;
            break;
        case 0x3A:
            kind = 0x18;
            break;
        case 0x34:
            kind = 0x19;
            break;
        case 0x35:
            kind = 0x1A;
            break;
        default:
            kind = 0xFF;
            break;
        }
        if (kind >= 0) {
            break;
        }
    }
    return kind;
}

/* from ovl/sento/work/q0042/func_00527268.c */
/* Collects battle statistics: which member/enemy has the lowest/highest stats, status slots, side averages and damage/speed ratios. */
void func_00527268(void)
{
    BlgManager *man;
    BlgMember *mem;
    BlgEnemy *ene;
    s32 i;
    s32 flags;
    s32 lowHp, lowCharge, lowKakuto, lowShageki, lowSoko, lowChiryoku, lowSeishin, lowHayasa;
    s32 topTechTp, topHp, topKakuto, topShageki, topSoko, topChiryoku, topSeishin, topHayasa;

    man = BLGV_man;

    lowHp = 0x7FFF;
    lowCharge = lowKakuto = lowShageki = lowSoko = lowChiryoku = lowSeishin = lowHayasa = 0x7FFFFFFF;
    topTechTp = 0;
    man->memTopTechTp = -1;
    for (i = 0; i < man->unk2; i++) {
        mem = &BLGV_man->unkA4[i];
        if (mem->nowHp < lowHp) {
            lowHp = mem->nowHp;
            man->memLowHp = i;
        }
        if (mem->nowCharge < lowCharge) {
            lowCharge = mem->nowCharge;
            man->memLowCharge = i;
        }
        if (mem->kakutoKogeki < lowKakuto) {
            lowKakuto = mem->kakutoKogeki;
            man->memLowKakuto = i;
        }
        if (mem->shagekiKogeki < lowShageki) {
            lowShageki = mem->shagekiKogeki;
            man->memLowShageki = i;
        }
        if (mem->soko < lowSoko) {
            lowSoko = mem->soko;
            man->memLowSoko = i;
        }
        if (mem->chiryoku < lowChiryoku) {
            lowChiryoku = mem->chiryoku;
            man->memLowChiryoku = i;
        }
        if (mem->seishin < lowSeishin) {
            lowSeishin = mem->seishin;
            man->memLowSeishin = i;
        }
        if (mem->hayasa < lowHayasa) {
            lowHayasa = mem->hayasa;
            man->memLowHayasa = i;
        }
        if (topTechTp < mem->maxTechTp) {
            topTechTp = mem->maxTechTp;
            man->memTopTechTp = i;
        }
        man->memAvg.hp += mem->nowHp;
        man->memAvg.charge += mem->nowCharge;
        man->memAvg.kakuto += mem->kakutoKogeki;
        man->memAvg.shageki += mem->shagekiKogeki;
        man->memAvg.soko += mem->soko;
        man->memAvg.chiryoku += mem->chiryoku;
        man->memAvg.seishin += mem->seishin;
        man->memAvg.hayasa += mem->hayasa;
    }

    lowHp = 0x7FFF;
    lowCharge = lowKakuto = lowShageki = lowSoko = lowChiryoku = lowSeishin = lowHayasa = 0x7FFFFFFF;
    topTechTp = topHp = topKakuto = topShageki = topSoko = topChiryoku = topSeishin = topHayasa = 0;
    man->eneTopTechTp = -1;
    man->eneJyotaiA[0] = -1;
    man->eneJyotaiA[1] = -1;
    man->eneJyotaiA[2] = -1;
    man->eneJyotaiA[3] = -1;
    man->eneJyotaiA[4] = -1;
    man->eneJyotaiB[0] = -1;
    man->eneJyotaiB[1] = -1;
    man->eneJyotaiB[2] = -1;
    man->eneJyotaiB[3] = -1;
    man->eneFirstA = -1;
    man->eneFirstB = -1;
    for (i = 0; i < man->unk3; i++) {
        ene = &BLGV_man->unk158[i];
        if (ene->nowHp < lowHp) {
            lowHp = ene->nowHp;
            man->eneLowHp = i;
        }
        if (ene->nowCharge < lowCharge) {
            lowCharge = ene->nowCharge;
            man->eneLowCharge = i;
        }
        if (ene->kakutoKogeki < lowKakuto) {
            lowKakuto = ene->kakutoKogeki;
            man->eneLowKakuto = i;
        }
        if (ene->shagekiKogeki < lowShageki) {
            lowShageki = ene->shagekiKogeki;
            man->eneLowShageki = i;
        }
        if (ene->soko < lowSoko) {
            lowSoko = ene->soko;
            man->eneLowSoko = i;
        }
        if (ene->chiryoku < lowChiryoku) {
            lowChiryoku = ene->chiryoku;
            man->eneLowChiryoku = i;
        }
        if (ene->seishin < lowSeishin) {
            lowSeishin = ene->seishin;
            man->eneLowSeishin = i;
        }
        if (ene->hayasa < lowHayasa) {
            lowHayasa = ene->hayasa;
            man->eneLowHayasa = i;
        }
        if (topTechTp < ene->maxTechTp) {
            topTechTp = ene->maxTechTp;
            man->eneTopTechTp = i;
        }
        if (topHp < ene->nowHp) {
            topHp = ene->nowHp;
            man->eneTopHp = i;
        }
        if (topKakuto < ene->kakutoKogeki) {
            topKakuto = ene->kakutoKogeki;
            man->eneTopKakuto = i;
        }
        if (topShageki < ene->shagekiKogeki) {
            topShageki = ene->shagekiKogeki;
            man->eneTopShageki = i;
        }
        if (topSoko < ene->soko) {
            topSoko = ene->soko;
            man->eneTopSoko = i;
        }
        if (topChiryoku < ene->chiryoku) {
            topChiryoku = ene->chiryoku;
            man->eneTopChiryoku = i;
        }
        if (topSeishin < ene->seishin) {
            topSeishin = ene->seishin;
            man->eneTopSeishin = i;
        }
        if (topHayasa < ene->hayasa) {
            topHayasa = ene->hayasa;
            man->eneTopHayasa = i;
        }
        flags = ene->msJyotai & 0xF000;
        if (flags != 0) {
            if (man->eneJyotaiA[0] < 0 && flags == 0x8000) {
                man->eneJyotaiA[0] = i;
            } else if (man->eneJyotaiA[1] < 0 && flags == 0x4000) {
                man->eneJyotaiA[1] = i;
            } else if (man->eneJyotaiA[2] < 0 && flags == 0x2000) {
                man->eneJyotaiA[2] = i;
            } else if (man->eneJyotaiA[3] < 0 && flags == 0x1000) {
                man->eneJyotaiA[3] = i;
            } else if (man->eneJyotaiA[4] < 0) {
                man->eneJyotaiA[4] = i;
            }
        }
        flags = ene->msJyotai & 0xA8000000;
        if (flags != 0) {
            if (man->eneJyotaiB[0] < 0 && flags == 0x80000000) {
                man->eneJyotaiB[0] = i;
            } else if (man->eneJyotaiB[1] < 0 && flags == 0x20000000) {
                man->eneJyotaiB[1] = i;
            } else if (man->eneJyotaiB[2] < 0 && (flags & 0x08000000)) {
                man->eneJyotaiB[2] = i;
            } else if (man->eneJyotaiB[3] < 0) {
                man->eneJyotaiB[3] = i;
            }
        }
        man->eneAvg.hp += ene->nowHp;
        man->eneAvg.charge += ene->nowCharge;
        man->eneAvg.kakuto += ene->kakutoKogeki;
        man->eneAvg.shageki += ene->shagekiKogeki;
        man->eneAvg.soko += ene->soko;
        man->eneAvg.chiryoku += ene->chiryoku;
        man->eneAvg.seishin += ene->seishin;
        man->eneAvg.hayasa += ene->hayasa;
        if (man->eneFirstA < 0 && ene->unk45 == 1 && ene->unk46 != 7) {
            man->eneFirstA = i;
        }
        if (man->eneFirstB < 0 && ene->unk45 == 3 && ene->maxTechTp != 0) {
            man->eneFirstB = i;
        }
    }

    man->memAvg.hp /= man->unk2;
    man->memAvg.charge /= man->unk2;
    man->memAvg.kakuto /= man->unk2;
    man->memAvg.shageki /= man->unk2;
    man->memAvg.soko /= man->unk2;
    man->memAvg.chiryoku /= man->unk2;
    man->memAvg.seishin /= man->unk2;
    man->memAvg.hayasa /= man->unk2;
    man->eneAvg.hp /= man->unk3;
    man->eneAvg.charge /= man->unk3;
    man->eneAvg.kakuto /= man->unk3;
    man->eneAvg.shageki /= man->unk3;
    man->eneAvg.soko /= man->unk3;
    man->eneAvg.chiryoku /= man->unk3;
    man->eneAvg.seishin /= man->unk3;
    man->eneAvg.hayasa /= man->unk3;

    man->memKakutoDmg = man->memAvg.kakuto - man->eneAvg.soko;
    if (man->memKakutoDmg < 0) {
        man->memKakutoDmg = 0;
    }
    man->memShagekiDmg = man->memAvg.shageki - man->eneAvg.soko;
    if (man->memShagekiDmg < 0) {
        man->memShagekiDmg = 0;
    }
    man->eneKakutoDmg = man->eneAvg.kakuto - man->memAvg.soko;
    if (man->eneKakutoDmg < 0) {
        man->eneKakutoDmg = 0;
    }
    man->eneShagekiDmg = man->eneAvg.shageki - man->memAvg.soko;
    if (man->eneShagekiDmg < 0) {
        man->eneShagekiDmg = 0;
    }
    if (man->memKakutoDmg != 0) {
        man->kakutoDmgRate = man->eneKakutoDmg * 100 / man->memKakutoDmg;
    }
    if (man->memShagekiDmg != 0) {
        man->shagekiDmgRate = man->eneShagekiDmg * 100 / man->memShagekiDmg;
    }
    man->dmgRate = (man->kakutoDmgRate + man->shagekiDmgRate) / 2;
    if (man->memAvg.hayasa != 0) {
        man->hayasaRate = man->eneAvg.hayasa * 100 / man->memAvg.hayasa;
    }
}

/* from ovl/sento/work/n016/BLGF_GetTarget.c */
/* Returns the target side of an action kind: 1 = own side, 2 = enemy side. */
s32 BLGF_GetTarget(s32 kind)
{
    s32 target{};

    target = 1;
    switch (kind) {
    case 1:
    case 4:
    case 5:
    case 6:
    case 10:
        target = 2;
        break;
    }
    return target;
}

/* from ovl/sento/work/n016/BLGF_QueryWeapon.c */
/* Classifies a weapon kind: 0 = melee, 1 = shooting, -1 = unknown. */
s32 BLGF_QueryWeapon(s32 kind)
{
    switch (kind) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 35:
        return 0;
    case 5:
    case 6:
    case 7:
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
    case 22:
    case 23:
    case 24:
    case 25:
    case 26:
    case 31:
    case 32:
    case 33:
    case 34:
    case 36:
        return 1;
    }
    return -1;
}

/* from ovl/sento/work/n016/BLGF_QueryBullet.c */
/* Classifies a bullet kind: 0 for kinds 0-4, 1 for kinds 5-8, -1 otherwise. */
s32 BLGF_QueryBullet(s32 kind)
{
    if (kind < 5) {
        return 0;
    }
    if (kind < 9) {
        return 1;
    }
    return -1;
}

/* from ovl/sento/work/q0009/BLGF_GetTechnicCategory.c */
/* Finds the technic group that holds command id and returns its category (0-3, 15 = other), -1 if not found. */
s32 BLGF_GetTechnicCategory(BlgEnemy *e, s32 id)
{
    BlgCmd *entry;
    s32 num;
    s32 group;
    s32 i;

    for (group = 0; group < 16; group++) {
        num = e->techs[group].count;
        entry = e->techs[group].entry;
        for (i = 0; i < num; i++, entry++) {
            if (id == entry->f.no) {
                if ((u32)group < 5) {
                    return 0;
                }
                if ((u32)(group - 5) < 4) {
                    return 1;
                }
                if ((u32)(group - 9) < 5) {
                    return 2;
                }
                if (group == 14) {
                    return 3;
                }
                return 15;
            }
        }
    }
    return -1;
}

/* from ovl/sento/work/q0009/BLGF_GetTechnicAttckDamage.c */
/* Returns 1 if command id is in one of the first two (attack damage) technic groups, else 0. */
s32 BLGF_GetTechnicAttckDamage(BlgEnemy *e, s32 id)
{
    BlgCmd *entry;
    s32 num;
    s32 group;
    s32 i;

    for (group = 0; group < 16; group++) {
        num = e->techs[group].count;
        entry = e->techs[group].entry;
        for (i = 0; i < num; i++, entry++) {
            if (id == entry->f.no) {
                if ((u32)group < 2) {
                    return 1;
                }
                return 0;
            }
        }
    }
    return 0;
}

/* from ovl/sento/work/q0009/BLGF_GetChargeCategory.c */
/* Finds the charge group that holds command id and returns its category (0-2), -1 if not found. */
s32 BLGF_GetChargeCategory(BlgEnemy *e, s32 id)
{
    BlgCmd *entry;
    s32 num;
    s32 group;
    s32 i;

    for (group = 0; group < 11; group++) {
        num = e->charges[group].count;
        entry = e->charges[group].entry;
        for (i = 0; i < num; i++, entry++) {
            if (id == entry->f.no) {
                if ((u32)group < 5) {
                    return 0;
                }
                if ((u32)(group - 5) < 3) {
                    return 1;
                }
                return 2;
            }
        }
    }
    return -1;
}

/* from ovl/sento/work/n017/BLGF_QueryHistoryCharge.c */
/* Looks up a charge part in the enemy's charge history: mode 1 marks it used (clearing all marks once enough were used), -1 unmarks it, otherwise returns whether it is marked. */
s32 BLGF_QueryHistoryCharge(BlgEnemy *e, s32 partNo, s32 mode)
{
    u16 *history;
    s32 i;
    s32 j;
    s32 usable;
    s32 used;

    history = D_0060A380[e->id];
    if (BLGV_man->unk8C == 0 || mode == -1) {
        for (i = 0; i < 14; i++) {
            if ((history[i] >> 1) == partNo) {
                if (mode == 1) {
                    history[i] |= 1;
                    usable = 0;
                    used = 0;
                    for (j = 0; j < 14; j++) {
                        used += history[j] & 1;
                        if ((history[j] & 0xFFFE) != 0xFFFE && func_00527E60(history[j] >> 1) != 2) {
                            usable++;
                        }
                    }
                    if (used >= usable || used >= 5) {
                        for (j = 0; j < 14; j++) {
                            history[j] &= 0xFFFE;
                        }
                    }
                    return 0;
                } else if (mode == -1) {
                    history[i] &= 0xFFFE;
                } else if (history[i] & 1) {
                    return 1;
                }
                break;
            }
        }
    }
    return 0;
}

/* from ovl/sento/work/n017/func_00527E60.c */
/* Classifies a part by its use category: 0 for categories below 5, 1 for 5..7, 2 otherwise. */
s32 func_00527E60(s32 partNo)
{
    s32 effectKind;
    s32 flag;
    u32 kind;

    kind = func_00526FB8(partNo, &effectKind, &flag);
    if (kind < 5) {
        return 0;
    }
    if (kind - 5 < 3) {
        return 1;
    }
    return 2;
}

/* from ovl/sento/work/n017/func_00527EA8.c */
/* Writes each enemy's decided action into its battle command (kind, target list, technique) and its action code into tekiKodo. */
void func_00527EA8(SentoComd *cmd, s8 *tekiKodo)
{
    BlgManager *man;
    BlgEnemy *e;
    BlgDecision *d;
    SentoComd *c;
    s8 *kodo;
    s32 i;
    s32 n;
    s32 k;

    man = BLGV_man;
    e = man->unk158;
    d = man->unk8650;
    if (man->unk8C == 0) {
        memset(cmd, 0xFF, 0x5A);
        memset(tekiKodo, 0xFF, 5);
    }
    for (i = 0; i < man->unk3; i++, e++, d++) {
        c = &cmd[e->id];
        if (man->unk8C != 0) {
            if (e->unk45 == 0 || d->kind != 3) {
                continue;
            }
            memset(c, 0xFF, 0x12);
        }
        kodo = NULL;
        if (tekiKodo != NULL) {
            kodo = &tekiKodo[e->id];
        }
        c->unk0 = e->id + 6;
        c->unkD = d->kind;
        if (d->target < 11) {
            if (d->target < 6) {
                c->unk1[0] = BLGV_man->unkA4[d->target].id;
            } else if ((man->unk8B >> e->no) & 1) {
                c->unk1[0] = d->target;
            } else {
                c->unk1[0] = BLGV_man->unk158[d->target - 6].id + 6;
            }
            c->unk1[1] = 0xFF;
        } else if (d->target == 11) {
            for (n = 0; n < man->unk2; n++) {
                c->unk1[n] = BLGV_man->unkA4[n].id;
            }
            c->unk1[n] = 0xFF;
        } else if (d->target == 12) {
            if ((man->unk8B >> e->no) & 1) {
                for (k = 0, n = 0; k < 5; k++) {
                    if ((BLGV_man->unk8A >> k) & 1) {
                        c->unk1[n++] = k + 6;
                    }
                }
            } else {
                for (n = 0; n < man->unk3; n++) {
                    c->unk1[n] = BLGV_man->unk158[n].id + 6;
                }
            }
            c->unk1[n] = 0xFF;
        } else if (d->target == 13) {
            for (n = 0; n < man->unk2; n++) {
                c->unk1[n] = BLGV_man->unkA4[n].id;
            }
            for (; n < man->unk2 + man->unk3; n++) {
                c->unk1[n] = BLGV_man->unk158[n - man->unk2].id + 6;
            }
            c->unk1[n] = 0xFF;
        } else {
            c->unk1[0] = 0xFF;
        }
        c->unkE = d->waza;
        c->unk10 = d->unk4;
        if (d->kodo != 5 && kodo != NULL) {
            *kodo = d->kodo;
        }
    }
}

/* from ovl/sento/work/n018/func_005282A0.c */
/* Collects the turn's statistics for the battle logic: which party members attack with which weapon
 * classes and at which enemies, which enemies attack with melee weapons, and each enemy's decision. */
void func_005282A0(SentoComd *cmd)
{
    BlgManager *man = BLGV_man;
    u8 order[16];
    SentoComd *c;
    SentoComd *tekiCmd;
    BlgMember *m;
    BlgEnemy *e;
    BlgDecision *d;
    s32 weapon;
    s32 type;
    s32 i;
    s32 j;
    s32 n;
    s32 mikata;
    s32 teki{};

    i = 0;
    SK_TurnUserMake(order, cmd);
    n = 0;
    if (order[0] != 0xFF) {
        do {
            if (order[i] < 6 && n < 3) {
                m = BLGV_man->unkA4;
                for (j = 0; j < man->unk2; j++, m++) {
                    if (m->id == order[i]) {
                        man->unk9F[n++] = m->no;
                    }
                }
            }
            i++;
        } while (i < 11 && order[i] != 0xFF);
    }

    m = BLGV_man->unkA4;
    for (i = 0; i < man->unk2; i++, m++) {
        c = &cmd[m->id];
        if (c->unkD == 1) {
            weapon = GLB_DATA->unk22FC[c->unkE & 0x7FFF].unk20;
        } else if (c->unkD == 3 && c->unk10 != 0xFFFF && func_00527E60(c->unkE) != 2) {
            weapon = GLB_DATA->unk22FC[c->unk10 & 0x7FFF].unk20;
        } else {
            continue;
        }
        type = BLGF_QueryWeapon(GLB_DATA->unkBFA8[weapon].unkF);
        if (type == 0) {
            man->unk8D++;
            man->unk8E |= 1 << m->no;
            for (j = 0; c->unk1[j] != 0xFF; j++) {
                if (c->unk1[j] - 6 >= 0 && !((man->unk98 >> func_005289B8(c->unk1[j])) & 1)) {
                    man->unk97++;
                    man->unk98 |= 1 << func_005289B8(c->unk1[j]);
                }
            }
        } else if (type == 1) {
            man->unk8F++;
            man->unk90 |= 1 << m->no;
            for (j = 0; c->unk1[j] != 0xFF; j++) {
                if (c->unk1[j] - 6 >= 0 && !((man->unk9A >> func_005289B8(c->unk1[j])) & 1)) {
                    man->unk99++;
                    man->unk9A |= 1 << func_005289B8(c->unk1[j]);
                }
            }
            type = BLGF_QueryBullet(GLB_DATA->unkBFA8[weapon].unk14);
            if (type == 0) {
                man->unk91++;
                man->unk92 |= 1 << m->no;
                for (j = 0; c->unk1[j] != 0xFF; j++) {
                    if (c->unk1[j] - 6 >= 0 && !((man->unk9C >> func_005289B8(c->unk1[j])) & 1)) {
                        man->unk9B++;
                        man->unk9C |= 1 << func_005289B8(c->unk1[j]);
                    }
                }
            } else if (type == 1) {
                man->unk93++;
                man->unk94 |= 1 << m->no;
                for (j = 0; c->unk1[j] != 0xFF; j++) {
                    if (c->unk1[j] - 6 >= 0 && !((man->unk9E >> func_005289B8(c->unk1[j])) & 1)) {
                        man->unk9D++;
                        man->unk9E |= 1 << func_005289B8(c->unk1[j]);
                    }
                }
            }
        }
    }

    tekiCmd = cmd + 6;
    e = BLGV_man->unk158;
    for (i = 0; i < man->unk3; i++, e++) {
        c = &tekiCmd[e->id];
        if (c->unkD == 1) {
            weapon = GLB_DATA->unk22FC[c->unkE & 0x7FFF].unk20;
        } else if (c->unkD == 3 && c->unk10 != 0xFFFF && func_00527E60(c->unkE) != 2) {
            weapon = GLB_DATA->unk22FC[c->unk10 & 0x7FFF].unk20;
        } else {
            continue;
        }
        if (BLGF_QueryWeapon(GLB_DATA->unkBFA8[weapon].unkF) == 0) {
            man->unk95++;
            man->unk96 |= 1 << e->no;
        }
    }

    d = BLGV_man->unk8650;
    e = BLGV_man->unk158;
    for (i = 0; i < man->unk3; i++, e++, d++) {
        c = &tekiCmd[e->id];
        mikata = 0;
        teki = 0;
        d->kind = c->unkD;
        for (j = 0; c->unk1[j] != 0xFF; j++) {
            if (c->unk1[j] < 6) {
                mikata++;
            } else {
                teki++;
            }
        }
        if (mikata != 0 && teki != 0) {
            d->target = 0xD;
        } else if (mikata >= 2 && teki == 0) {
            d->target = 0xB;
        } else if (mikata == 0 && teki >= 2) {
            d->target = 0xC;
        } else if (mikata != 0) {
            d->target = func_005289B8(c->unk1[0]);
        } else if (teki != 0) {
            d->target = func_005289B8(c->unk1[0]) + 6;
        } else {
            d->target = 0xE;
        }
        d->waza = c->unkE;
        d->unk4 = c->unk10;
    }
}

/* from ovl/sento/work/n018/func_005289B8.c */
/* Maps a battle id to its slot number: ids 0-5 are party members, 6 and up are enemies (0 if not found). */
u8 func_005289B8(s32 id)
{
    BlgManager *man = BLGV_man;
    s32 tekiId = id - 6;
    s32 i;

    if (tekiId >= 0) {
        BlgEnemy *e = man->unk158;
        for (i = 0; i < man->unk3; i++, e++) {
            if (tekiId == e->id) {
                return e->no;
            }
        }
    } else {
        BlgMember *m = man->unkA4;
        for (i = 0; i < man->unk2; i++, m++) {
            if (id == m->id) {
                return m->no;
            }
        }
    }
    return 0;
}

/* from ovl/sento/work/q0043/func_00528A40.c */
/* Decides every enemy's action for the turn: enemies act in speed order (kind-7 enemies last), each runs
 * its charge logic and then its logic pattern; the save block's per-enemy flag bits are updated. */
void func_00528A40(void)
{
    BlgManager *man = BLGV_man;
    s32 speed[8];
    s32 order[8];
    s8 last[8];
    BlgEnemy *e;
    BlgDecision *d;
    BlgLogicPtn *ptn;
    s32 ptnNo{};
    s32 n;
    s32 i;
    s32 idx;
    s8 nLast;

    i = 0;
    nLast = 0;
    BLGF_LogicReviseClearFlag();
    e = BLGV_man->unk158;
    n = 0;
    for (i = 0; i < man->unk3; i++, e++) {
        if (e->unk46 == 7) {
            last[nLast++] = i;
        } else {
            speed[n] = e->hayasa;
            order[n] = i;
            n++;
        }
    }
    i = 0;
    BLGF_InsSortS32(speed, order, man->unk3 - nLast, 0);
    for (i = 0; i < nLast; i++) {
        order[man->unk3 - nLast + i] = last[i];
    }

    for (i = 0; i < man->unk3; i++) {
        idx = order[i];
        d = &BLGV_man->unk8650[idx];
        e = &BLGV_man->unk158[idx];
        d->target = 14;
        d->kodo = 5;
        d->kind = 0;
        d->waza = 0xFFFF;
        d->unk4 = 0xFFFF;
        d->unk7 = 9;
        if ((e->charaJyotai & 0x2000) || (e->msJyotai & 0x8000000)) {
            memory.bossFlag |= 1 << e->id;
            continue;
        }
        if (!(e->charaJyotai & 0xC000) && !(e->msJyotai & 0x20000000) && ((memory.unkB6 >> e->id) & 1)) {
            memory.bossFlag |= 1 << e->id;
        }
        if ((memory.condFlag >> e->id) & 1) {
            memory.bossFlag |= 1 << e->id;
        }
        if ((SK_GetCancelEnemy() >> e->id) & 1) {
            memory.bossFlag |= 1 << e->id;
        }
        if ((SK_GetChargeEnemy() >> e->id) & 1) {
            memory.bossFlag |= 1 << e->id;
        }
        e->usableCharge = BLGF_LogicGetUsableCharge(e);
        if (e->usableCharge < 0) {
            if (BLGF_LogicCharge(e, d) == 1) {
                goto decided;
            }
            e->usableCharge = e->nowCharge;
        }
        switch (e->unk45) {
        case 0:
            ptnNo = 0;
            break;
        case 1:
            ptnNo = 1;
            break;
        case 2:
            ptnNo = 2;
            break;
        case 3:
            ptnNo = 3;
            break;
        case 4:
            ptnNo = 4;
            break;
        }
        for (ptn = BLGA_logptn_idx[ptnNo]; ptn->logic != -1; ptn++) {
            if (pattern(e,ptn,d) == 1) {
                break;
            }
        }
        if (d->kind == 3) {
            BLGF_QueryHistoryCharge(e, d->waza, 1);
            BLGF_LogicOrgBoneChargeWeapon(e, d);
        }
    decided:
        if ((e->charaJyotai & 0xC000) || (e->msJyotai & 0x20000000)) {
            memory.unkB6 |= 1 << e->id;
        } else {
            memory.unkB6 &= ~(1 << e->id);
        }
        memory.bossFlag &= ~(1 << e->id);
    }
}

/* from ovl/sento/work/q0010/func_00528E98.c */
/* Lets the revise logic adjust each enemy's charge decision when it has a charge list 8-10; restores the decision if the revise fails. */
void func_00528E98(void)
{
    BlgManager *man = BLGV_man;
    BlgEnemy *e;
    BlgDecision *d;
    BlgDecision saved;
    u8 savedFlag;
    s32 i;
    s32 k;

    for (i = 0; i < man->unk3; i++) {
        e = &BLGV_man->unk158[i];
        d = &BLGV_man->unk8650[i];
        if (e->unk45 == 0 || (e->charaJyotai & 0x4000) || d->kind != 3) {
            continue;
        }
        for (k = 8; k < 11; k++) {
            if (e->charges[k].count != 0) {
                saved = *d;
                savedFlag = e->unk47;
                if (BLGF_LogicRevise(e, d) == 0) {
                    *d = saved;
                    e->unk47 = savedFlag;
                }
                break;
            }
        }
    }
}

/* from ovl/sento/work/q0044/func_00528FD8.c */
/* Boss logic: runs the enemy's logic script (conditions 0x4x, plan steps 0x0x-0x3x, jumps 0x5x) and fills in its battle decision. */
s32 func_00528FD8(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    s32 out{};            /* target found by the condition / charge checks */
    u8 *resume;         /* where the charge search may stop when the plan is retried */
    u8 *mark{};           /* last 0x0x step looked at */
    s32 stuck;          /* how often a full-charge step was skipped */
    s32 forced;         /* the step forces its technic even without a target */
    s32 found;          /* a condition (0x4x) matched */
    s32 param;          /* the matched condition's 24-bit parameter */
    u8 *p;
    u8 *next;
    u8 *q;
    s32 done;
    s32 first;          /* first step after a boss change; later reused as a target limit */
    s32 gotKind;
    s32 wazaNo;
    s32 kind;
    s32 type;
    s32 arg;
    s32 n;
    s32 code;
    s32 op;
    s32 level;
    s32 ok;
    s32 res{};
    s32 target{};
    s32 weaponKind;
    s32 category;
    s32 count;
    s32 i;
    s32 j;
    s32 k;
    u16 *wazaList;
    BlgWeapon *we;
    BlgWeapon *cwe;
    BlgCmd *cmd;
    BlgScriptAct *act;

    d->target = 0xE;
    d->kodo = 5;
    d->kind = 0;
    d->waza = 0xFFFF;
    d->unk4 = 0xFFFF;
    d->unk7 = 9;
    int budget = 4096;
    stuck = 0;
    forced = 0;
    found = 0;
    param = -1;
    if (BLG_SAVE->cur[e->id] == NULL) {
        BLG_SAVE->cur[e->id] = BLG_SAVE->start[e->id] = D_00592DF0[BLGF_LogicBoss_EnemyToBoss(e->tekiNo, 0)];
    }

    /* 1: scan the conditions (0x4x) of the script; the first one that holds decides the action */
restart:
    resume = NULL;
    if (!(e->charaJyotai & 0xC000)) {
        done = 0;
        p = BLG_SAVE->start[e->id];
        for (;;) { if (--budget < 0 || p < setup.logic->image.data() + (0x58fe70-0x516a80) || p >= setup.logic->image.data() + (0x592df0-0x516a80)) throw std::runtime_error("Invalid SENTO script");
            for (;;) { if (--budget < 0 || p < setup.logic->image.data() + (0x58fe70-0x516a80) || p >= setup.logic->image.data() + (0x592df0-0x516a80)) throw std::runtime_error("Invalid SENTO script");
                if ((*p & 0xF0) == 0x40) {
                    break;
                }
                if ((*p & 0xF0) == 0x50) {
                    done = 1;
                    break;
                }
                p += *p & 0xF;
            }
            if (done) {
                break;
            }
            kind = p[1];
            param = (p[4] << 16) | (p[3] << 8) | p[2];
            type = D_0058FE48[kind].type;
            arg = p[5];
            if (type == 0) {
                if (kind == 9) {
                    if (param >= e->nowHp) {
                        found = 0;
                        param = -1;
                        BLG_SAVE->cur[e->id] = BLG_SAVE->start[e->id] = D_00592DF0[BLGF_LogicBoss_EnemyToBoss(e->tekiNo, arg)];
                        BLG_SAVE->bossFlag |= 1 << e->id;
                        goto restart;
                    }
                } else if (func_0052C478(e, D_0058FE48[kind].waza, e->no + 6, &out, param) != 0) {
                    found = 1;
                } else if (arg != 8) {
                    if (func_0052C478(e, D_0058FE48[kind].waza, 0xC, &out, param) != 0) {
                        found = 1;
                    }
                }
            } else if (type == 1) {
                if (func_0052C478(e, D_0058FE48[kind].waza, e->no + 6, &out, param + 1) != 0) {
                    found = 1;
                } else if (arg != 8) {
                    if (func_0052C478(e, D_0058FE48[kind].waza, 0xC, &out, param + 1) != 0) {
                        found = type;
                    }
                }
            }
            if (found) {
                act = &D_0058FE48[kind];
                code = act->kind;
                d->target = out + 6;
                d->kind = code;
                d->waza = act->waza;
                BLG_SAVE->condFlag |= 1 << e->id;
                goto decide;
            }
            p += *p & 0xF;
        }
    }

    /* 2: run the steps of the plan from the current position */
run:
    first = (BLG_SAVE->bossFlag >> e->id) & 1;
    BLG_SAVE->condFlag &= ~(1 << e->id);
    wazaNo = 0;
    forced = 0;
    done = 0;
    gotKind = 0;
    p = BLG_SAVE->cur[e->id];
    for (;;) { if (--budget < 0 || p < setup.logic->image.data() + (0x58fe70-0x516a80) || p >= setup.logic->image.data() + (0x592df0-0x516a80)) throw std::runtime_error("Invalid SENTO script");
        switch (*p >> 4) {
        case 0:
            wazaNo = 0;
            if (gotKind) {
                done = 1;
                break;
            }
            if (e->nowCharge >= e->maxCharge - 2) {
                next = p + (*p & 0xF);
                if ((next[0] & 0xF0) == 0x10 && next[1] == 6) {
                    p = next;
                    if (++stuck < 9) {
                        break;
                    }
                    p += next[0] & 0xF;
                    goto fullCharge;
                }
            }
            mark = p;
            if (first) {
                first = 0;
            } else if (e->nowCharge >= mark[1] && mark[1] != 0) {
                break;
            }
        check:
            if (p[1] == 0) {
                next = p + (*p & 0xF);
                if ((next[0] & 0xF0) == 0x10 && next[1] == 2) {
                    next += next[0] & 0xF;
                    if ((next[0] & 0xF0) == 0x20) {
                        code = next[1] | (next[2] << 8);
                        if (code == 0x43 || code == 0x44 || code == 0x45) {
                            forced = 1;
                            break;
                        }
                        if ((code == 0x26 || code == 0x27) && e->nowCharge < e->maxCharge) {
                            forced = 1;
                            break;
                        }
                    }
                }
            }
            q = NULL;
            for (level = e->nowCharge; level > 0; level--) {
                q = func_00529B28(e, p, resume, level);
                if (q != NULL) {
                    break;
                }
            }
            if (q != NULL) {
                p = q;
                break;
            }
            if (e->nowCharge >= e->maxCharge - 2) {
            fullCharge:
                d->kind = 5;
            } else {
                d->kind = 6;
            }
            done = 1;
            break;
        case 1:
            if (!gotKind) {
                if ((e->charaJyotai & 0x4000) && (p[1] == 2 || p[1] == 3)) {
                    goto check;
                }
                d->kind = p[1];
                gotKind = 1;
            } else {
                done = 1;
            }
            break;
        case 2:
            if (wazaNo >= 2) throw std::runtime_error("Invalid SENTO script operand");
            (wazaNo++ ? d->unk4 : d->waza) = p[1] | (p[2] << 8);
            break;
        case 3:
            func_0052C048(e, p[1], d);
            break;
        case 5:
            n = p[1];
            p = BLG_SAVE->start[e->id];
            for (;;) { if (--budget < 0 || p < setup.logic->image.data() + (0x58fe70-0x516a80) || p >= setup.logic->image.data() + (0x592df0-0x516a80)) throw std::runtime_error("Invalid SENTO script");
                op = *p;
                if ((op & 0xF0) == 0) {
                    n--;
                }
                if (n == 0) {
                    break;
                }
                p += op & 0xF;
            }
            continue;
        }
        if (done) {
            break;
        }
        p += *p & 0xF;
    }
    BLG_SAVE->cur[e->id] = p;

    /* 3: check the chosen action and fill in its target */
decide:
    switch (d->kind) {
    case 1:
        weaponKind = BLGF_QueryWeapon(GLB_DATA->unkBFA8[GLB_DATA->unk22FC[d->waza].unk20].unkF);
        if (weaponKind >= 0) {
            if (weaponKind == 0) {
                d->kodo = 1;
                i = 0;
            } else {
                d->kodo = 0;
                i = 1;
            }
            d->unk7 = 0;
            count = e->weapons[i].count;
            we = e->weapons[i].entry;
            for (j = 0; j < count; j++, we++) {
                if (d->waza == we->part) {
                    d->waza |= we->flag << 15;
                    break;
                }
            }
        }
        func_0052C1A8(e, 1, d);
        break;
    case 3:
        ok = 1;
        res = 0;
        if (BLGF_GetChargeCategory(e, d->waza) == 1) {
            target = 0xC;
            if (e->unk46 == 8) {
                target = e->no + 6;
            }
            if (found) {
                target = d->target;
            }
            res = func_0052CCF8(e, d->waza, target, &out);
            if (res != 0) {
                d->target = out + 6;
            } else {
                ok = 0;
            }
        }
        if (!ok) {
            resume = resume ? resume : mark;
            goto run;
        }
        goto chargeSearch;
    chargeHit:
        d->unk4 |= cwe->flag << 15;
        goto weaponDone;
    chargeSearch:
        func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk12024[d->waza].unk1B), d);
        func_0052C268(d, res);
        for (i = 0; i < 11; i++) {
            count = e->charges[i].count;
            cmd = e->charges[i].entry;
            for (j = 0; j < count; j++, cmd++) {
                if (d->waza == cmd->f.no && cmd->f.weaponIdx >= 0) {
                    /* written as integer arithmetic: the original computes the index part first */
                    cwe = e->charges[i].weapons[cmd->f.weaponIdx].entry;
                    for (k = 0; k < count; k++, cwe++) {
                        if (d->unk4 == cwe->part) {
                            goto chargeHit;
                        }
                    }
                }
            }
        }
    weaponDone:
        d->kodo = 2;
        d->unk7 = 9;
        if (BLGF_GetChargeCategory(e, d->waza) == 0) {
            d->unk7 = 0;
        }
        break;
    case 2:
        res = 0;
        ok = 1;
        category = BLGF_GetTechnicCategory(e, d->waza);
        first = -1;     /* target limit for func_0052C478 */
        switch (category) {
        case 0:
            if (BLGF_GetTechnicAttckDamage(e, d->waza) == 0) {
                res = func_0052C478(e, d->waza, d->target, &out, -1);
                if (res == 0) {
                    res = func_0052C478(e, d->waza, 0xB, &out, -1);
                    if (res != 0) {
                        d->target = out;
                    } else {
                        ok = 0;
                    }
                }
            }
            break;
        case 1:
        case 2:
            target = 0xC;
            if (e->unk46 == 8) {
                target = e->no + 6;
            }
            if (found) {
                target = d->target;
                first = param;
            }
            res = func_0052C478(e, d->waza, target, &out, first);
            if (res != 0) {
                d->target = out + 6;
            } else if (!forced) {
                ok = 0;
            }
            break;
        }
        if (!ok) {
            resume = resume ? resume : mark;
            goto run;
        }
        func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk116D8[d->waza].unk1B), d);
        func_0052C268(d, res);
        d->kodo = 3;
        d->unk7 = 9;
        if (res == 1) {
            BLGV_man->unk8B |= res << e->no;
        }
        if (BLGF_GetTechnicCategory(e, d->waza) == 0) {
            d->unk7 = 0;
        }
        break;
    case 5:
    case 6:
        d->target = 0xE;
        d->waza = 0xFFFF;
        d->kodo = 4;
        if (d->kind == 5) {
            d->unk7 = 2;
        } else {
            d->unk7 = 1;
        }
        break;
    }
    return 1;
}

/* from ovl/sento/work/n020/BLGF_LogicBoss_EnemyToBoss.c */
/* Returns the boss table index of the nth occurrence of chara in BLGA_BossCharaNo (-1 terminated), or -1. */
s32 BLGF_LogicBoss_EnemyToBoss(s32 chara, s32 nth)
{
    s32 index;
    s32 found = 0;
    s32 id;

    for (index = 0; (id = BLGA_BossCharaNo[index]) >= 0; index++) {
        if (id == chara) {
            if (found == nth) {
                return index;
            }
            found++;
        }
    }
    return -1;
}

/* from ovl/sento/work/n021/func_00529B28.c */
/* Scans an enemy's logic script from p up to end for an entry with the given code (following 0x5x jumps); returns it or NULL. */
u8 *func_00529B28(BlgEnemy *e, u8 *p, u8 *end, s32 code)
{
    u8 *start = p;
    s32 steps = 0;
    u8 *next;

    while (end != p) { if (steps >= 4096) throw std::runtime_error("SENTO script cycle");
        if ((*p & 0xF0) == 0x00) {
            if (p[1] == code) {
                next = p + (*p & 0xF);
                if ((next[0] & 0xF0) != 0x10 || !(e->charaJyotai & 0x4000) || (u8)(next[1] - 2) >= 2) {
                    return p;
                }
            }
        } else if ((*p & 0xF0) == 0x50) {
            p = D_0060A36C[e->id];
            goto moved;
        }
        p += *p & 0xF;
    moved:
        steps++;
        if (end == p) {
            break;
        }
        if (steps != 0 && start == p) {
            break;
        }
    }
    return NULL;
}

/* from ovl/sento/work/q0045/BLGF_LogicCharge.c */
/* Decides an enemy's charge action: uses its charge technique when it has one, otherwise charges or waits by chance; always returns 1. */
s32 BLGF_LogicCharge(BlgEnemy *e, BlgDecision *d)
{
    if (e->nowCharge < e->maxCharge - 2) {
        if (e->techs[13].count != 0) {
            if (e->maxWeaponCharge >= 3) {
                d->kind = 2;
                d->target = e->no + 6;
                d->waza = e->techs[13].entry[0].f.no;
                d->kodo = 3;
                d->unk7 = 3;
                if (e->techs[13].entry[0].f.target >= 2) {
                    d->target = 12;
                }
                return 1;
            }
        } else if (BLGF_PercentTest(100, D_0058FD30[e->unk45][0]) != 1) {
            goto wait;
        }
    }
    d->kind = 5;
    d->unk7 = 2;
    goto done;
wait:
    d->unk7 = 1;
    d->kind = 6;
done:
    d->target = 14;
    d->waza = 0xFFFF;
    d->kodo = 4;
    return 1;
}

/* from ovl/sento/work/q0045/BLGF_LogicGetUsableCharge.c */
/* Picks how much charge an enemy will use this turn from its charge rule; -1 means it skips charging. */
s32 BLGF_LogicGetUsableCharge(BlgEnemy *e)
{
    BlgChargeRule *rule;
    s32 kind;
    s32 percent;
    s32 high;
    s32 low;
    s32 charge;

    kind = e->unk44;
    if (e->unk45 == 0) {
        return 0;
    }
    if (BLGV_man->turn >= 2) {
        if (kind == 6) {
            kind = 0;
        } else if (kind == 7) {
            kind = 1;
        }
    }
    if (kind == 8 && e->nowCharge >= e->maxWeaponCharge) {
        kind = 0;
    }
    rule = &D_0058FD08[kind];
    e->chargeKind = kind;
    if (e->nowCharge < e->maxCharge) {
        percent = rule->base - e->nowCharge * rule->step;
        percent += memory.chargeBonus[e->id];
        if (percent >= 100) {
            percent = 100;
        }
        if (BLGF_PercentTest(100, percent) == 1) {
            memory.chargeBonus[e->id] = 0;
            return -1;
        }
        memory.chargeBonus[e->id] = percent;
    }
    low = rule->low;
    if (low == 0) {
        return e->nowCharge;
    }
    high = rule->high;
    if (high == 0) {
        high = e->nowCharge;
    } else if (high < 0) {
        high = e->nowCharge - high;
    }
    charge = BLGF_Rand((high - low < 4) ? low : high - 3, high);
    if (e->nowCharge < e->maxCharge) {
        return charge;
    }
    return e->nowCharge;
}

/* from ovl/sento/work/q0045/func_00529E70.c */
/* Logic pattern: when the enemy's HP rate is low enough, by chance uses a technique of list 11 (own-side ones first). */
s32 func_00529E70(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    BlgCmd *entry;
    BlgCmd *cmd;
    s32 count;
    s32 i;

    if (e->hpRate <= ptn->hpRate) {
        if (BLGF_PercentTest(100, ptn->percent) == 1 && !(e->unk24 & 8)) {
            cmd = entry = e->techs[11].entry;
            count = e->techs[11].count;
            for (i = 0; i < count; i++, cmd++) {
                if (cmd->f.target < 2) {
                    break;
                }
            }
            if (i == count) {
                cmd = entry;
                for (i = 0; i < count; i++, cmd++) {
                    if (cmd->f.target >= 2) {
                        break;
                    }
                }
                if (i == count) {
                    return 0;
                }
            }
            d->kind = 2;
            d->target = e->no + 6;
            d->waza = cmd->f.no;
            d->kodo = 3;
            d->unk7 = 3;
            func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk116D8[d->waza].unk1B), d);
            func_0052C268(d, 8);
            return 1;
        }
        return 0;
    }
    return 0;
}

/* from ovl/sento/work/q0045/func_00529FC0.c */
/* Logic pattern: when some enemy's HP rate is low enough, by chance uses a technique of list 11 on the weakest of them. */
s32 func_00529FC0(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    BlgManager *man = BLGV_man;
    BlgEnemy *other;
    BlgCmd *entry;
    BlgCmd *cmd;
    BlgCmd *found;
    s32 lowest;
    s32 weakest{};
    u32 hits;
    s32 count;
    s32 i;

    lowest = 0x7FFFFFFF;
    hits = 0;
    found = NULL;
    other = man->unk158;
    for (i = 0; i < man->unk3; i++, other++) {
        if (other->hpRate <= ptn->hpRate && !(other->unk24 & 8)) {
            hits++;
            if (other->hpRate < lowest) {
                lowest = other->hpRate;
                weakest = i;
            }
        }
    }
    if (hits == 0) {
        return 0;
    }
    if (BLGF_PercentTest(100, ptn->percent) != 1) {
        return 0;
    }
    cmd = entry = e->techs[11].entry;
    count = e->techs[11].count;
    for (i = 0; i < count; i++, cmd++) {
        if (cmd->f.target < 2) {
            found = cmd;
            break;
        }
    }
    if (i == count || hits >= 2) {
        cmd = entry;
        for (i = 0; i < count; i++, cmd++) {
            if (cmd->f.target >= 2) {
                break;
            }
        }
    }
    if (i == count) {
        if (found == NULL) {
            goto none;
        }
        cmd = found;
    }
    d->kind = 2;
    d->target = weakest + 6;
    d->waza = cmd->f.no;
    d->kodo = 3;
    d->unk7 = 3;
    func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk116D8[d->waza].unk1B), d);
    func_0052C268(d, 8);
    return 1;
none:
    return 0;
}

/* from ovl/sento/work/q0045/func_0052A198.c */
/* Logic pattern: when the enemy has a bad status, by chance uses a technique of lists 9-10 that cures it. */
s32 func_0052A198(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    BlgCmd *cmd;
    s32 count;
    s32 effect{};
    s32 i;
    s32 k;

    if ((e->charaJyotai & 0xF000) || (e->msJyotai & 0xA8540000)) {
        if (BLGF_PercentTest(100, ptn->percent) != 1) {
            return 0;
        }
        if (e->unk24 & 0xA854F000) {
            return 0;
        }
        for (k = 9; k < 11; k++) {
            count = e->techs[k].count;
            for (cmd = e->techs[k].entry, i = 0; i < count; i++, cmd++) {
                if (cmd->f.target < 2) {
                    effect = func_0052C478(e, cmd->f.no, e->no + 6, NULL, -1);
                    if (effect != 0) {
                        break;
                    }
                }
            }
            if (i == count) {
                for (cmd = e->techs[k].entry, i = 0; i < count; i++, cmd++) {
                    if (cmd->f.target >= 2) {
                        effect = func_0052C478(e, cmd->f.no, e->no + 6, NULL, -1);
                        if (effect != 0) {
                            break;
                        }
                    }
                }
                if (i == count) {
                    continue;
                }
            }
            d->kind = 2;
            d->target = e->no + 6;
            d->waza = cmd->f.no;
            d->kodo = 3;
            d->unk7 = 3;
            func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk116D8[d->waza].unk1B), d);
            func_0052C268(d, effect);
            return 1;
        }
    }
    return 0;
}

/* from ovl/sento/work/q0045/func_0052A3A8.c */
/* Logic pattern: when some enemy has a bad status, by chance uses a technique of lists 9-10 that cures it on that enemy. */
s32 func_0052A3A8(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    BlgManager *man = BLGV_man;
    BlgEnemy *enemies;
    BlgCmd *cmd;
    BlgCmd *found;
    s32 result{};
    u32 hits;
    s32 count;
    s32 effect{};
    s32 i;
    s32 k;

    found = NULL;
    hits = 0;
    enemies = man->unk158;
    for (i = 0; i < man->unk3; i++) {
        if ((enemies[i].charaJyotai & 0xF000) || (enemies[i].msJyotai & 0xA8540000)) {
            if (!(enemies[i].unk24 & 0xA854F000)) {
                hits++;
            }
        }
    }
    if (hits == 0) {
        return 0;
    }
    if (BLGF_PercentTest(100, ptn->percent) != 1) {
        return 0;
    }
    for (k = 9; k < 11; k++) {
        count = e->techs[k].count;
        for (cmd = e->techs[k].entry, i = 0; i < count; i++, cmd++) {
            if (cmd->f.target < 2) {
                effect = func_0052C478(e, cmd->f.no, 12, &result, -1);
                if (effect != 0) {
                    found = cmd;
                    break;
                }
            }
        }
        if (i == count || hits >= 2) {
            for (cmd = e->techs[k].entry, i = 0; i < count; i++, cmd++) {
                if (cmd->f.target >= 2) {
                    effect = func_0052C478(e, cmd->f.no, 12, &result, -1);
                    if (effect != 0) {
                        break;
                    }
                }
            }
        }
        if (i == count) {
            if (found == NULL) {
                continue;
            }
            cmd = found;
        }
        d->kind = 2;
        d->target = result + 6;
        d->waza = cmd->f.no;
        d->kodo = 3;
        d->unk7 = 3;
        func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk116D8[d->waza].unk1B), d);
        func_0052C268(d, effect);
        return 1;
    }
    return 0;
}

/* from ovl/sento/work/n021/func_0052A620.c */
/* Logic pattern: when the enemy's HP rate is low enough, by chance picks a charge command (func_0052A6A0, any of lists 7-9). */
s32 func_0052A620(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    s32 hit{};

    if (e->hpRate <= ptn->hpRate) {
        hit = BLGF_PercentTest(100, ptn->percent);
        if (hit != 1) {
            return 0;
        }
        if (func_0052A6A0(e, d, -1) == hit) {
            return 1;
        }
    }
    return 0;
}

/* from ovl/sento/work/q0046/func_0052A6A0.c */
/* Picks a charge command from charge list `listNo` (or lists 7-9 when negative), preferring single-target ones, and fills a charge decision with it. */
s32 func_0052A6A0(BlgEnemy *e, BlgDecision *d, s32 listNo)
{
    BlgCmd *cmd;
    s32 last;
    s32 j;
    s32 count;

    if (e->unk24 & 2) {
        return 0;
    }
    last = listNo;
    if (listNo < 0) {
        listNo = 7;
        last = 9;
    }
    for (; listNo <= last; listNo++) {
        count = e->charges[listNo].count;
        cmd = e->charges[listNo].entry;
        for (j = 0; j < count; j++, cmd++) {
            if (cmd->f.target < 2) {
                break;
            }
        }
        if (j == count) {
            cmd = e->charges[listNo].entry;
            for (j = 0; j < count; j++, cmd++) {
                if (cmd->f.target >= 2) {
                    break;
                }
            }
            if (j == count) {
                continue;
            }
        }
        if (BLGV_man->unk8C == 0 && cmd->f.no == 0x1D) {
            continue;
        }
        if (func_0052D560(cmd->f.no, -1) == 0) {
            continue;
        }
        d->kind = 3;
        d->waza = cmd->f.no;
        d->kodo = 2;
        d->unk7 = 6;
        func_0052D4D0(e, cmd, d);
        if (cmd->f.weaponIdx >= 0) {
            d->unk4 = e->charges[listNo].weapons[cmd->f.weaponIdx].entry[0].part;
            d->unk4 |= e->charges[listNo].weapons[cmd->f.weaponIdx].entry[0].flag << 15;
        }
        return 1;
    }
    return 0;
}

/* from ovl/sento/work/q0046/func_0052A888.c */
/* Logic pattern: when enough enemies are at or below the pattern's HP rate, maybe (by percent) picks a charge command from lists 7-9 (single-target ones only while just one enemy is weak). */
s32 func_0052A888(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    BlgManager *man = BLGV_man;
    BlgEnemy *other;
    BlgCmd *found = NULL;
    BlgCmd *cmd;
    u32 weak = 0;
    s32 listNo;
    s32 count;
    s32 i;

    other = man->unk158;
    for (i = 0; i < man->unk3; i++, other++) {
        if (ptn->hpRate >= other->hpRate) {
            if (!(other->unk24 & 2)) {
                weak++;
                if (other != e) { /* a weak ally other than itself: only clears scratch variables, no effect */
                    cmd = NULL;
                    count = 0;
                }
            }
        }
    }
    if (weak == 0) {
        return 0;
    }
    if (BLGF_PercentTest(100, ptn->percent) != 1) {
        return 0;
    }
    for (listNo = 7; listNo < 10; listNo++) {
        count = e->charges[listNo].count;
        cmd = e->charges[listNo].entry;
        for (i = 0; i < count; i++, cmd++) {
            if (cmd->f.target < 2) {
                found = cmd;
                break;
            }
        }
        if (i == count || weak >= 2) {
            cmd = e->charges[listNo].entry;
            for (i = 0; i < count; i++, cmd++) {
                if (cmd->f.target >= 2) {
                    break;
                }
            }
        }
        if (i == count) {
            if (found == NULL) {
                continue;
            }
            cmd = found;
        }
        if (func_0052D560(cmd->f.no, -1) == 0) {
            continue;
        }
        d->kind = 3;
        d->waza = cmd->f.no;
        d->kodo = 2;
        d->unk7 = 6;
        func_0052D4D0(e, cmd, d);
        if (cmd->f.weaponIdx >= 0) {
            d->unk4 = e->charges[listNo].weapons[cmd->f.weaponIdx].entry[0].part;
            d->unk4 |= e->charges[listNo].weapons[cmd->f.weaponIdx].entry[0].flag << 15;
        }
        return 1;
    }
    return 0;
}

/* from ovl/sento/work/n022/func_0052AAB8.c */
/* Logic pattern: once the enemy's HP rate is at or below the pattern's threshold, it may spend all its current charge; never decides an action. */
s32 func_0052AAB8(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    if (ptn->hpRate >= e->hpRate) {
        e->usableCharge = e->nowCharge;
    }
    return 0;
}

/* from ovl/sento/work/q0046/func_0052AAE8.c */
/* Logic pattern: at or below the pattern's HP rate, maybe (by percent) uses a technique from technique list 15 on itself (single-target ones first) or on the whole side. */
s32 func_0052AAE8(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    BlgCmd *cmd;
    s32 j;
    s32 count;

    if (e->hpRate <= ptn->hpRate) {
        if (BLGF_PercentTest(100, ptn->percent) != 1) {
            return 0;
        }
        count = e->techs[15].count;
        cmd = e->techs[15].entry;
        for (j = 0; j < count; j++, cmd++) {
            if (cmd->f.target < 2) {
                break;
            }
        }
        if (j == count) {
            cmd = e->techs[15].entry;
            for (j = 0; j < count; j++, cmd++) {
                if (cmd->f.target >= 2) {
                    break;
                }
            }
        }
        if (j != count) {
            d->kind = 2;
            d->target = e->no + 6;
            d->waza = cmd->f.no;
            d->kodo = 3;
            d->unk7 = 8;
            if (cmd->f.target >= 2) {
                d->target = 12;
            }
            return 1;
        }
    }
    return 0;
}

/* from ovl/sento/work/n022/func_0052AC08.c */
/* Logic pattern: tries the four sub-logics in order of the enemy kind's chances (relaxing the chance range each round), then a kind-specific fallback, then charging; always decides. */
s32 func_0052AC08(BlgEnemy *e, BlgLogicPtn *ptn, BlgDecision *d)
{
    s8 chance[4];
    s8 logic[4];
    s32 range;
    s32 round;
    s32 i;
    s32 no;
    s32 hit{};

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

/* from ovl/sento/work/n022/func_0052AE18.c */
/* Fallback decision: tries technique lists 2/0 (then 3/0 for kind-7 enemies) first, then weapon list 0; returns 1 once a decision was made. */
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
                s32 lists2[2] = { rangedLists[0], rangedLists[1] };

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

/* from ovl/sento/work/n022/func_0052AFB0.c */
/* Fallback decision: tries technique lists 3/0 (then 2/0 for kind-7 enemies) first, then weapon list 1; returns 1 once a decision was made. */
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
            s32 lists[2] = { rangedLists[0], rangedLists[1] };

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

/* from ovl/sento/work/n023/func_0052B148.c */
/* Tries four decision makers (func_0052BA08 list 6, func_0052BD48 list 6, func_0052BA08 list 13, func_0052A6A0 lists 8/9) in random order, honouring the enemy's unk47 restriction; returns 1 once one fills the decision. */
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

/* from ovl/sento/work/n023/func_0052B480.c */
/* Prepares the decision for the enemy's logic kind (func_0052C048), then tries technique, weapon and charge lists in random order until one yields a decision; returns 1 if one was found. */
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

/* from ovl/sento/work/q0046/func_0052B770.c */
/* Picks the first weapon of weapon list `list` the enemy can afford with its usable charge and fills an attack decision with it. */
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

/* from ovl/sento/work/q0046/func_0052B830.c */
/* Takes the first technique of technique list `list` and fills a technique decision with it. */
BlgCmd *func_0052B830(BlgEnemy *e, s32 list, BlgDecision *d)
{
    s32 count = e->techs[list].count;
    BlgTechList *techs = &e->techs[list];
    BlgCmd *cmd = techs->entry;

    if (count != 0) {
        d->kind = 2;
        d->waza = techs->entry[0].f.no;
        d->kodo = 3;
        d->unk7 = 0;
        func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk116D8[d->waza].unk1B), d);
        return cmd;
    }
    d->kind = 0;
    return NULL;
}

/* from ovl/sento/work/q0046/func_0052B8E0.c */
/* Picks the first charge attack of charge list `list` the enemy can afford with its usable charge and fills a charge decision with it. */
BlgCmd *func_0052B8E0(BlgEnemy *e, s32 list, BlgDecision *d)
{
    s32 count = e->charges[list].count;
    BlgCmd *cmd = e->charges[list].entry;
    s32 i;

    for (i = 0; i < count; i++, cmd++) {
        if (e->usableCharge >= cmd->f.priority) {
            break;
        }
    }
    if (i != count) {
        d->kind = 3;
        d->waza = cmd->f.no;
        d->kodo = 2;
        d->unk7 = 0;
        if (cmd->f.weaponIdx >= 0) {
            d->unk4 = e->charges[list].weapons[cmd->f.weaponIdx].entry[0].part;
            d->unk4 |= e->charges[list].weapons[cmd->f.weaponIdx].entry[0].flag << 15;
        }
        func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk12024[d->waza].unk1B), d);
        return cmd;
    }
    d->kind = 0;
    return NULL;
}

/* from ovl/sento/work/q0046/func_0052BA08.c */
/* Picks the first usable technique of technique list `list` (non-self ones first; group techniques try the enemies in sort order) and fills a technique decision with it. */
BlgCmd *func_0052BA08(BlgEnemy *e, s32 list, BlgDecision *d)
{
    BlgManager *man = BLGV_man;
    BlgEnemy *ene = man->unk158;
    s32 keys[5];
    s32 ids[5];
    s32 count = e->techs[list].count;
    BlgCmd *cmd;
    s32 *id;
    s32 target{};
    s32 hit{};
    s32 i;
    s32 j;

    if (count != 0) {
        for (i = 0; i < man->unk3; i++, ene++) {
            keys[i] = ene->unk45;
            ids[i] = ene->no;
        }
        BLGF_InsSortS32(keys, ids, man->unk3, 1);

        cmd = e->techs[list].entry;
        for (i = 0; i < count; i++, cmd++) {
            if (cmd->f.target == 1) {
                continue;
            }
            if (BLGF_GetTechnicCategory(e, cmd->f.no) == 0) {
                target = d->target;
                hit = func_0052C478(e, cmd->f.no, target, NULL, -1);
                if (hit != 0) {
                    break;
                }
            } else {
                id = ids;
                for (j = 0; j < man->unk3; id++, j++) {
                    target = *id + 6;
                    hit = func_0052C478(e, cmd->f.no, target, NULL, -1);
                    if (hit != 0) {
                        break;
                    }
                }
                if (j != man->unk3) {
                    break;
                }
            }
        }
        if (i == count) {
            cmd = e->techs[list].entry;
            for (i = 0; i < count; i++, cmd++) {
                if (cmd->f.target != 1) {
                    continue;
                }
                if (BLGF_GetTechnicCategory(e, cmd->f.no) == 0) {
                    target = d->target;
                    hit = func_0052C478(e, cmd->f.no, target, NULL, -1);
                    if (hit != 0) {
                        break;
                    }
                } else {
                    id = ids;
                    for (j = 0; j < man->unk3; id++, j++) {
                        target = *id + 6;
                        hit = func_0052C478(e, cmd->f.no, target, NULL, -1);
                        if (hit != 0) {
                            break;
                        }
                    }
                    if (j != man->unk3) {
                        break;
                    }
                }
            }
        }
        if (i != count) {
            d->target = target;
            d->kind = 2;
            d->waza = cmd->f.no;
            d->kodo = 3;
            d->unk7 = 4;
            if (list >= 2) {
                if (list >= 5) {
                    if (list == 13) {
                        d->unk7 = 3;
                    }
                } else {
                    d->unk7 = 5;
                }
            }

            func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk116D8[d->waza].unk1B), d);
            func_0052C268(d, hit);
            return cmd;
        }
    }
    d->kind = 0;
    return NULL;
}

/* from ovl/sento/work/q0047/func_0052BD48.c */
/* Picks the first affordable charge attack of charge list `list` (non-self ones first, enemies tried in sort order) and fills a charge decision with it. */
BlgCmd *func_0052BD48(BlgEnemy *e, s32 list, BlgDecision *d)
{
    BlgManager *man = BLGV_man;
    BlgEnemy *ene = man->unk158;
    s32 keys[5];
    s32 ids[5];
    s32 count = e->charges[list].count;
    BlgCmd *cmd;
    s32 *id;
    s32 target{};
    s32 hit{};
    s32 i;
    s32 j;

    if (count != 0) {
        for (i = 0; i < man->unk3; i++, ene++) {
            keys[i] = ene->unk45;
            ids[i] = ene->no;
        }
        BLGF_InsSortS32(keys, ids, man->unk3, 1);

        cmd = e->charges[list].entry;
        for (i = 0; i < count; i++, cmd++) {
            if (e->usableCharge < cmd->f.priority) {
                continue;
            }
            if (cmd->f.target == 1) {
                continue;
            }
            id = ids;
            for (j = 0; j < man->unk3; id++, j++) {
                target = *id + 6;
                hit = func_0052CCF8(e, cmd->f.no, target, NULL);
                if (hit != 0) {
                    break;
                }
            }
            if (j != man->unk3) {
                break;
            }
        }
        if (i == count) {
            cmd = e->charges[list].entry;
            for (i = 0; i < count; i++, cmd++) {
                if (e->usableCharge < cmd->f.priority) {
                    continue;
                }
                if (cmd->f.target != 1) {
                    continue;
                }
                id = ids;
                for (j = 0; j < man->unk3; id++, j++) {
                    target = *id + 6;
                    hit = func_0052CCF8(e, cmd->f.no, target, NULL);
                    if (hit != 0) {
                        break;
                    }
                }
                if (j != man->unk3) {
                    break;
                }
            }
        }
        if (i != count) {
            d->target = target;
            d->kind = 3;
            d->waza = cmd->f.no;
            d->kodo = 2;
            d->unk7 = 4;
            if (cmd->f.weaponIdx >= 0) {
                d->unk4 = e->charges[list].weapons[cmd->f.weaponIdx].entry[0].part;
                d->unk4 |= e->charges[list].weapons[cmd->f.weaponIdx].entry[0].flag << 15;
            }
            func_0052C1A8(e, BLGF_GetTarget(GLB_DATA->unk12024[d->waza].unk1B), d);
            func_0052C268(d, hit);
            return cmd;
        }
    }
    d->kind = 0;
    return NULL;
}

/* from ovl/sento/work/q0047/func_0052C048.c */
/* Sets the decision's target from the logic's target kind: a random member, a member with the lowest/highest stat, a member another enemy targets, or the enemy itself. */
void func_0052C048(BlgEnemy *e, s32 kind, BlgDecision *d)
{
    BlgManager *man = BLGV_man;
    s32 target = 14;

    switch (kind) {
    case 0:
        target = BLGF_Rand(0, man->unk2 - 1);
        break;
    case 1:
        target = man->memLowHp;
        break;
    case 2:
        target = man->memLowSoko;
        break;
    case 3:
        target = man->memLowChiryoku;
        break;
    case 4:
        target = man->memLowSeishin;
        break;
    case 5:
        target = man->memLowKakuto;
        break;
    case 6:
        if (man->memTopTechTp >= 0) {
            target = man->memTopTechTp;
        } else {
            target = BLGF_Rand(0, man->unk2 - 1);
        }
        break;
    case 7:
        target = func_0052C110(e);
        break;
    case 8:
        target = e->no + 6;
        break;
    }
    d->target = target;
}

/* from ovl/sento/work/n024/func_0052C110.c */
/* Returns the member another enemy has already chosen as its single target, or a random member if none has. */
s32 func_0052C110(BlgEnemy *e)
{
    BlgDecision *dec = BLGV_man->unk8650;
    s32 target{};
    s32 i;

    for (i = 0; i < BLGV_man->unk3; i++) {
        if (i != e->no && (u8)(dec[i].kind - 1) < 3) {
            target = dec[i].target;
            if (target < 6) {
                return target;
            }
        }
    }
    return BLGF_Rand(0, BLGV_man->unk2 - 1);
}

/* from ovl/sento/work/n024/func_0052C1A8.c */
/* Adjusts the decision's target to the technique's target side: the enemy itself, a random single target for an "all" target, or the whole side for a single target. */
void func_0052C1A8(BlgEnemy *e, s32 target, BlgDecision *d)
{
    if (target == 0) {
        if (d->target != e->no + 6) {
            d->target = e->no + 6;
        }
    } else if (target == 1) {
        if (d->target == 11) {
            d->target = BLGF_Rand(0, BLGV_man->unk2 - 1);
        } else if (d->target == 12) {
            d->target = BLGF_Rand(0, BLGV_man->unk3 - 1) + 6;
        }
    } else if (d->target < 6) {
        d->target = 11;
    } else if (d->target < 11) {
        d->target = 12;
    }
}

/* from ovl/sento/work/n024/func_0052C268.c */
/* ORs `flags` into the flag word of the decision's target: one member or enemy, or every member/enemy for an "all" target. */
void func_0052C268(BlgDecision *d, s32 flags)
{
    BlgManager *man = BLGV_man;
    BlgMember *mem = man->unkA4;
    BlgEnemy *ene = man->unk158;
    s32 i;

    if (d->target == 11) {
        for (i = 0; i < man->unk2; i++) {
            mem[i].unk20 |= flags;
        }
    } else if (d->target == 12) {
        for (i = 0; i < man->unk3; i++) {
            ene[i].unk24 |= flags;
        }
    } else if (d->target < 6) {
        mem[d->target].unk20 |= flags;
    } else if (d->target < 11) {
        ene[d->target - 6].unk24 |= flags;
    }
}

/* from ovl/sento/work/n024/BLGF_LogicConfuseTarget.c */
/* Confusion: with a 70% chance turns the decision's target to the wrong side (attacks hit the own side, support goes to the members). */
void BLGF_LogicConfuseTarget(BlgEnemy *e, BlgDecision *d)
{
    BlgManager *man = BLGV_man;

    if (BLGF_PercentTest(100, 70) == 0) {
        return;
    }
    if (d->kind == 1) {
        if (d->target == 11) {
            d->target = 12;
        } else if (d->target < 6) {
            if (d->kodo == 1) {
                d->target = e->no + 6;
            } else {
                d->target = BLGF_Rand(0, man->unk3 - 1) + 6;
            }
        }
    } else if (d->kind == 2) {
        if (d->target == 11) {
            d->target = 12;
        } else if (d->target == 12) {
            d->target = 11;
        } else if (d->target < 6) {
            d->target = BLGF_Rand(0, man->unk3 - 1) + 6;
        } else if (d->target < 11) {
            d->target = BLGF_Rand(0, man->unk2 - 1);
        }
    }
}

/* from ovl/sento/work/q0015/func_0052C478.c */
/* Finds the technique `waza` in the enemy's technique lists and checks whether it is useful on the
 * target (any target for kind 11 = party, 12 = enemies): healing needs a wounded target, status
 * techniques a target without (or with, for cures) the status from the effect tables. Returns the
 * effect value (0 = not useful) and stores the chosen target in *outTarget. `flags` holds the masked
 * status bits of the candidate while they are compared with the full mask. */
s32 func_0052C478(BlgEnemy *e, s32 waza, s32 kind, s32 *outTarget, s32 limit)
{
    BlgMember *members = BLGV_man->unkA4;
    BlgEnemy *enemies = BLGV_man->unk158;
    BlgEnemy *en;
    BlgMember *mem;
    BlgCmd *cmd;
    BlgEffectMask *p;
    s32 count;
    u32 result{};
    s32 target{};
    s32 lim;
    s32 t;
    s32 j;
    u32 flags;

    if (kind == 14) {
        return 0;
    }
    result = 0;
    target = kind;
    if (kind >= 6) {
        target = kind - 6;
    }
    if (outTarget != NULL) {
        *outTarget = -1;
    }
    for (t = 0; t < 16; t++) {
        count = e->techs[t].count;
        cmd = e->techs[t].entry;
        for (j = 0; j < count; j++, cmd++) {
            if (waza == cmd->f.no) {
                break;
            }
        }
        if (j == count) {
            continue;
        }
        switch (t) {
        case 11:
            /* HP recovery */
            if (kind == 12) {
                for (j = 0; j < BLGV_man->unk3; j++) {
                    if (!(enemies[j].unk24 & 8) && enemies[j].nowHp != enemies[j].maxHp) {
                        lim = limit;
                        if (lim <= -1) {
                            lim = enemies[j].maxHp;
                        }
                        if (enemies[j].nowHp < lim) {
                            target = j;
                            result = 4;
                            break;
                        }
                    }
                }
            } else if (!(enemies[target].unk24 & 8) && enemies[target].nowHp != enemies[target].maxHp) {
                lim = limit;
                if (lim <= -1) {
                    lim = enemies[target].maxHp;
                }
                result = (enemies[target].nowHp < lim) * 4;
            }
            break;
        case 9:
            for (p = D_00593350; p->effect != -1; p++) {
                if (cmd->f.effect == p->effect) {
                    if (kind == 12) {
                        for (j = 0; j < BLGV_man->unk3; j++) {
                            if (!(enemies[j].unk24 & p->mask) && (enemies[j].charaJyotai & p->mask)) {
                                result = p->mask;
                                target = j;
                                break;
                            }
                        }
                    } else {
                        if (!(enemies[target].unk24 & p->mask) && (enemies[target].charaJyotai & p->mask)) {
                            result = p->mask;
                        }
                    }
                    break;
                }
            }
            break;
        case 10:
            for (p = D_00593388; p->effect != -1; p++) {
                if (cmd->f.effect == p->effect) {
                    if (kind == 12) {
                        for (j = 0; j < BLGV_man->unk3; j++) {
                            if (!(enemies[j].unk24 & p->mask) && (enemies[j].msJyotai & p->mask)) {
                                result = p->mask;
                                target = j;
                                break;
                            }
                        }
                    } else {
                        if (!(enemies[target].unk24 & p->mask) && (enemies[target].msJyotai & p->mask)) {
                            result = p->mask;
                        }
                    }
                    break;
                }
            }
            break;
        case 13:
            /* charge recovery */
            if (kind == 12) {
                for (j = 0; j < BLGV_man->unk3; j++) {
                    if (!(enemies[j].unk24 & 4)) {
                        lim = limit;
                        if (lim < 0) {
                            lim = enemies[j].maxCharge - 2;
                        }
                        if (enemies[j].nowCharge < lim && func_0052CCA8(e, &enemies[j], 13) == 1) {
                            target = j;
                            result = 4;
                            break;
                        }
                    }
                }
            } else {
                en = &enemies[target];
                if (!(en->unk24 & 4)) {
                    lim = limit;
                    if (lim < 0) {
                        lim = en->maxCharge - 2;
                    }
                    if (en->nowCharge < lim) {
                        result = (func_0052CCA8(e, en, 13) == 1) ? 4 : 0;
                    }
                }
            }
            break;
        case 6:
            for (p = D_005933D0; p->effect != -1; p++) {
                if (cmd->f.effect == p->effect) {
                    if (kind == 12) {
                        for (j = 0; j < BLGV_man->unk3; j++) {
                            flags = enemies[j].unk24 & p->mask;
                            if (flags != p->mask) {
                                flags = enemies[j].msJyotai & p->mask;
                                if (flags != p->mask) {
                                    result = p->mask;
                                    target = j;
                                    break;
                                }
                            }
                        }
                    } else {
                        flags = enemies[target].unk24 & p->mask;
                        if (flags != p->mask) {
                            flags = enemies[target].msJyotai & p->mask;
                            if (flags != p->mask) {
                                result = p->mask;
                            }
                        }
                    }
                    break;
                }
            }
            break;
        case 2:
            for (p = D_00593350; p->effect != -1; p++) {
                if (cmd->f.effect == p->effect) {
                    if (kind == 11) {
                        for (j = 0; j < BLGV_man->unk2; j++) {
                            flags = members[j].unk20 & p->mask;
                            if (flags != p->mask) {
                                flags = members[j].charaJyotai & p->mask;
                                if (flags != p->mask) {
                                    result = p->mask;
                                    target = j;
                                    break;
                                }
                            }
                        }
                    } else {
                        flags = members[target].unk20 & p->mask;
                        if (flags != p->mask) {
                            flags = members[target].charaJyotai & p->mask;
                            if (flags != p->mask) {
                                result = p->mask;
                            }
                        }
                    }
                    break;
                }
            }
            break;
        case 3:
        case 4:
            for (p = D_00593388; p->effect != -1; p++) {
                if (cmd->f.effect == p->effect) {
                    if (kind == 11) {
                        for (j = 0; j < BLGV_man->unk2; j++) {
                            flags = members[j].unk20 & p->mask;
                            if (flags != p->mask) {
                                flags = members[j].msJyotai & p->mask;
                                if (flags != p->mask) {
                                    result = p->mask;
                                    target = j;
                                    break;
                                }
                            }
                        }
                    } else {
                        flags = members[target].unk20 & p->mask;
                        if (flags != p->mask) {
                            flags = members[target].msJyotai & p->mask;
                            if (flags != p->mask) {
                                result = p->mask;
                            }
                        }
                    }
                    break;
                }
            }
            break;
        case 12:
            /* revive: pick the first enemy slot flagged in unk8A */
            if (!(e->charaJyotai & 0x4000) && e->unk45 == 0 && BLGV_man->unk8B == 0 && BLGV_man->unk8A != 0) {
                for (j = 0; j < 5; j++) {
                    if ((BLGV_man->unk8A >> j) & 1) {
                        result = 1;
                        target = j;
                        break;
                    }
                }
            }
            break;
        }
        break;
    }
    if (outTarget != NULL && result != 0) {
        *outTarget = target;
    }
    return result;
}

/* from ovl/sento/work/q0015/func_0052CCA8.c */
/* Target filter for kind 13: an enemy of the same type in state 2 or 3 is excluded, otherwise the
 * candidate needs a charge count of at least 3. */
s32 func_0052CCA8(BlgEnemy *other, BlgEnemy *e, s32 kind)
{
    if (kind == 13) {
        if (other->tekiNo == e->tekiNo && (u32)(other->unk45 - 2) < 2) {
            return 0;
        }
        if (e->maxWeaponCharge < 3) {
            return 0;
        }
    }
    return 1;
}

/* from ovl/sento/work/q0015/func_0052CCF8.c */
/* Finds the charge command `waza` in the enemy's charge lists; for one in list 6 whose effect is in the
 * D_005933D0 table, returns its status mask if the target (any enemy for kind 12) does not have that
 * status yet, and stores the target in *outTarget. Returns 0 otherwise. */
s32 func_0052CCF8(BlgEnemy *e, s32 waza, s32 kind, s32 *outTarget)
{
    BlgEnemy *enemies = BLGV_man->unk158;
    s32 count;
    BlgCmd *cmd;
    BlgEffectMask *p;
    BlgEnemy *en;
    u32 result{};
    s32 target{};
    s32 c;
    s32 j;

    if (kind == 14) {
        return 0;
    }
    result = 0;
    target = kind;
    if (kind >= 6) {
        target = kind - 6;
    }
    if (outTarget != NULL) {
        *outTarget = -1;
    }
    for (c = 0; c < 11; c++) {
        count = e->charges[c].count;
        cmd = e->charges[c].entry;
        for (j = 0; j < count; j++, cmd++) {
            if (waza == cmd->f.no) {
                break;
            }
        }
        if (j == count) {
            continue;
        }
        if (c == 6) {
            for (p = D_005933D0; p->effect != -1; p++) {
                if (cmd->f.effect == p->effect) {
                    if (kind == 12) {
                        for (j = 0; j < BLGV_man->unk3; j++) {
                            if (!(enemies[j].unk24 & p->mask) && !(enemies[j].msJyotai & p->mask)) {
                                result = p->mask;
                                target = j;
                                break;
                            }
                        }
                    } else {
                        en = &enemies[target];
                        if (!(en->unk24 & p->mask) && !(en->msJyotai & p->mask)) {
                            result = p->mask;
                        }
                    }
                    break;
                }
            }
        }
        break;
    }
    if (outTarget != NULL && result != 0) {
        *outTarget = target;
    }
    return result;
}

/* from ovl/sento/work/n025/BLGF_LogicOrgBoneChargeWeapon.c */
/* For an original-bone enemy's charge decision: looks up the weapon part its technique uses in
 * BLGA_orgbone_chgwpn and stores it (with the weapon's flag bit 15 if the enemy carries it). */
void BLGF_LogicOrgBoneChargeWeapon(BlgEnemy *e, BlgDecision *d)
{
    BlgOrgBoneChgWpn *tbl;
    BlgWeapon *wpn;
    s32 count;
    s32 i;
    s32 j;
    s32 k;
    u32 n;

    if (d->kind == 3) {
        for (n = 0; n < 41; n++) {
            tbl = &BLGA_orgbone_chgwpn[n];
            if (tbl->tekiNo == e->unkA) {
                for (i = 0; i < 5; i++) {
                    if (tbl->waza[i].waza == d->waza) {
                        if (tbl->waza[i].part < 0) {
                            d->unk4 = 0xFFFF;
                            return;
                        }
                        d->unk4 = tbl->waza[i].part;
                        for (k = 0; k < 2; k++) {
                            count = e->weapons[k].count;
                            wpn = e->weapons[k].entry;
                            for (j = 0; j < count; j++, wpn++) {
                                if (d->unk4 == wpn->part) {
                                    d->unk4 |= wpn->flag << 15;
                                    break;
                                }
                            }
                        }
                        return;
                    }
                }
                return;
            }
        }
    }
}

/* from ovl/sento/work/n026/BLGF_LogicGetOrgBoneChargeWeapon.c */
/* Finds the original-bone charge weapon table entry of the enemy that battle id `id` refers to. */
BlgOrgBoneChgWpn *BLGF_LogicGetOrgBoneChargeWeapon(s32 id)
{
    u32 n;
    BlgEnemy *enemies;
    s32 tekiNo;
    s32 i;

    id -= 6;
    tekiNo = -1;
    enemies = BLGV_man->unk158;
    for (i = 0; i < BLGV_man->unk3; i++) {
        if (enemies[i].id == id) {
            tekiNo = enemies[i].unkA;
            break;
        }
    }
    if (tekiNo < 0) {
        return NULL;
    }
    for (n = 0; n < 41; n++) {
        if (BLGA_orgbone_chgwpn[n].tekiNo == tekiNo) {
            return &BLGA_orgbone_chgwpn[n];
        }
    }
    return NULL;
}

/* from ovl/sento/work/q0016/BLGF_LogicRevise.c */
/* Revise logic: depending on how many members/enemies are in bad states (counts at 0x8D..0x9D, as signed bytes),
 * picks a revise charge set for the enemy, then the general set and set 11; failing all of those, a charge decision
 * the enemy has in lists 8-10 is handed to func_0052B148. Returns 1 when the decision was revised. */
s32 BLGF_LogicRevise(BlgEnemy *e, BlgDecision *d)
{
    BlgManager *man = BLGV_man;
    BlgCmd *cmd;
    s32 kind = -1;
    s32 tryAll = 1;
    s32 listNo;
    s32 count;
    s32 j;

    if ((s8)man->unk8D >= 2) {
        kind = 1;
        if ((s8)man->unk97 < 2) {
            if ((man->unk98 >> e->no) & 1) {
                kind = 0;
            }
        }
    } else if ((s8)man->unk91 >= 2) {
        kind = 3;
        if ((s8)man->unk9B < 2) {
            if ((man->unk9C >> e->no) & 1) {
                kind = 2;
            }
        }
    } else if ((s8)man->unk93 >= 2) {
        kind = 5;
        if ((s8)man->unk9D < 2) {
            if ((man->unk9E >> e->no) & 1) {
                kind = 4;
            }
        }
    } else if ((s8)man->unk8F >= 2) {
        kind = 7;
        if ((s8)man->unk99 < 2) {
            if ((man->unk9A >> e->no) & 1) {
                kind = 6;
            }
        }
    } else {
        tryAll = 0;
        if ((s8)man->unk9B >= 2) {
            kind = 8;
        } else if ((s8)man->unk9D >= 2) {
            kind = 9;
        } else if ((s8)man->unk99 >= 2) {
            kind = 10;
        }
    }
    if (func_0052D308(e, kind, d) == 1) {
        return 1;
    }
    if (tryAll) {
        kind = -1;
        if ((s8)man->unk9B >= 2) {
            kind = 8;
        } else if ((s8)man->unk9D >= 2) {
            kind = 9;
        } else if ((s8)man->unk99 >= 2) {
            kind = 10;
        }
        if (func_0052D308(e, kind, d) == 1) {
            return 1;
        }
    }
    if ((s8)man->unk95 > 0 && man->unk96 != (1 << e->no)) {
        if (func_0052D308(e, 11, d) == 1) {
            return 1;
        }
    }
    if (d->kind == 3) {
        for (listNo = 8; listNo < 11; listNo++) {
            count = e->charges[listNo].count;
            cmd = e->charges[listNo].entry;
            for (j = 0; j < count; j++, cmd++) {
                if (d->waza == cmd->f.no) {
                    e->unk47 = 7;
                    return func_0052B148(e, d) == 1;
                }
            }
        }
    }
    return 0;
}

/* from ovl/sento/work/q0047/func_0052D308.c */
/* Revise logic: picks the first charge of revise set `kind` that the enemy has in its charge lists 8-10 and that
 * may be used this turn, and turns the decision into that charge (returns 1), else returns 0. */
s32 func_0052D308(BlgEnemy *e, s32 kind, BlgDecision *d)
{
    BlgCmd *cmd;
    s32 i;
    s32 listNo;
    s32 j;
    s32 count;
    u16 waza;

    if (kind >= 0) {
        for (i = 0; i < 5; i++) {
            waza = D_0058FD60[kind][i + 1];
            if (waza == 0xFFFF) {
                break;
            }
            for (listNo = 8; listNo < 11; listNo++) {
                count = e->charges[listNo].count;
                cmd = e->charges[listNo].entry;
                for (j = 0; j < count; j++, cmd++) {
                    if (waza != cmd->f.no) {
                        continue;
                    }
                    if (func_0052D4D0(e, cmd, d) != 1 || func_0052D560(waza, d->waza) != 1) {
                        return 0;
                    }
                    BLGF_QueryHistoryCharge(e, d->waza, -1);
                    d->kind = 3;
                    d->waza = cmd->f.no;
                    d->kodo = 2;
                    d->unk7 = 7;
                    if (cmd->f.weaponIdx >= 0) {
                        d->unk4 = e->charges[listNo].weapons[cmd->f.weaponIdx].entry[0].part;
                        d->unk4 |= e->charges[listNo].weapons[cmd->f.weaponIdx].entry[0].flag << 15;
                    }
                    BLGF_LogicOrgBoneChargeWeapon(e, d);
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* from ovl/sento/work/n026/func_0052D4D0.c */
/* Sets the target of a charge decision for the charges that always hit the enemy itself or all enemies;
 * returns 1 when the charge is one of those. */
s32 func_0052D4D0(BlgEnemy *e, BlgCmd *cmd, BlgDecision *d)
{
    switch (cmd->f.no) {
    case 0xF:
    case 0x1D:
    case 0x1F:
    case 0x21:
    case 0x2A:
    case 0x5B:
        d->target = e->no + 6;
        break;
    case 0x23:
    case 0x24:
    case 0x27:
        d->target = 0xC;
        break;
    default:
        return 0;
    }
    return 1;
}

/* from ovl/sento/work/n026/BLGF_LogicReviseClearFlag.c */
/* Clears the "already used this turn" flag of every revise-logic charge entry. */
void BLGF_LogicReviseClearFlag(void)
{
    BlgReviseFlag *flag = D_0058FDF0;

    do {
        flag->used = 0;
        flag++;
    } while (flag < &D_0058FDF0[7]);
}

/* from ovl/sento/work/n026/func_0052D560.c */
/* Revise logic: checks whether charge wazaNo may be used this turn (none of its group is used yet) and marks it
 * used; the entry of charge `slot` (the previous choice, -1 for none) is released first and re-marked on failure. */
s32 func_0052D560(s32 wazaNo, s32 slot)
{
    BlgReviseFlag *prev = NULL;
    u32 i;
    s32 j;
    u32 k;
    u32 n;
    u16 group;

    if (slot >= 0) {
        for (k = 0; k < 7; k++) {
            if (D_0058FDF0[k].waza == slot) {
                D_0058FDF0[k].used = 0;
                prev = &D_0058FDF0[k];
            }
        }
    }
    for (i = 0; i < 7; i++) {
        if (D_0058FDF0[i].waza == wazaNo) {
            if (D_0058FDF0[i].used == 0) {
                for (j = 0; j < 4; j++) {
                    group = D_0058FDF0[i].group[j];
                    if (group == 0xFFFF) {
                        break;
                    }
                    for (n = 0; n < 7; n++) {
                        if (D_0058FDF0[n].waza == group && D_0058FDF0[n].used != 0) {
                            if (prev != NULL) {
                                prev->used = 1;
                            }
                            return 0;
                        }
                    }
                }
                D_0058FDF0[i].used = 1;
                return 1;
            }
            if (prev != NULL) {
                prev->used = 1;
            }
            return 0;
        }
    }
    return 1;
}
void BLGF_InsSortS32(s32 *keys, s32 *values, s32 count, s32 order)
{
    s32 i;
    s32 j;
    s32 key;
    s32 value;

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
s32 func_005203F8(u8 id, u16 techNo)
{
    u16 items[8];
    u16 kinds[8];
    GlbRec1DA8 *ms{};
    GlbRec1BAE8 *teki{};
    GlbPartEntry *part;
    GlbRecBFA8 *info;
    u16 msKind{};
    u16 infoA;
    u16 infoB;
    s32 side;
    s32 count;
    s32 found;
    s32 i;
    u8 type;
    FirstTurn *glb;

    if (techNo >= 0x6F) {
        throw std::runtime_error("Invalid SENTO command");
    }
    side = TekiMikataHantei(id);
    if (side == 1) {
        ms = &GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[id]].unk0];
        count = SentoNaibu_GetSobiBuki(id, items, kinds);
        part = ms->unk22;
    } else if (side == 2) {
        msKind = GLB_DATA->unk12FB0[this->teki[id - 6].id].unk2;
        count = SentoNaibu_GetSobiBuki(id, items, kinds);
        teki = &GLB_DATA->unk1BAE8[msKind];
        part = teki->unk22;
    } else {
        return -1;
    }

    glb = GLB_DATA;
    switch (glb->unk12024[techNo].unk19) {
    case 0:
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if (info->unkE == 0 && (info->unkF == 1 || info->unkF == 2)) {
                return 0;
            }
        }
        break;
    case 1:
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if (info->unkE == 0) {
                if (info->unkF == 1) {
                    return 0;
                }
                if (info->unkF == 3) {
                    return 0;
                }
            }
        }
        break;
    case 2:
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if (info->unk0 < 4) {
                type = info->unkF;
                if ((type >= 5 && type <= 0x1A) || (type >= 0x1F && type <= 0x22) || type == 0x24) {
                    return 0;
                }
            }
        }
        break;
    case 3:
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if (info->unk0 < 5) {
                type = info->unkF;
                if ((type >= 5 && type <= 0x1A) || (type >= 0x1F && type <= 0x22) || type == 0x24) {
                    return 0;
                }
            }
        }
        break;
    case 4:
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if (info->unk0 < 6) {
                type = info->unkF;
                if ((type >= 5 && type <= 0x1A) || (type >= 0x1F && type <= 0x22) || type == 0x24) {
                    return 0;
                }
            }
        }
        break;
    case 5:
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            type = info->unkF;
            if ((type >= 5 && type <= 0x1A) || (type >= 0x1F && type <= 0x22) || type == 0x24) {
                return 0;
            }
        }
        break;
    case 6:
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if (info->unk0 < 4 && (u32)(info->unkF - 5) < 0xC) {
                return 0;
            }
        }
        break;
    case 7:
        found = 0;
        for (i = 0; i < 6; i++) {
            if (part[i].type == 0xFFFF) {
                continue;
            }
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[part[i].part].unk20];
            if (part[i].type == 3 && (info->unkF == 0x1E || part[i].part == 0x1BD)) {
                if (found) {
                    return 0;
                }
                found = 1;
            }
            if (part[i].type == 4 && (u32)(part[i].part - 0x19C) < 0x22) {
                if (found) {
                    return 0;
                }
                found = 1;
            }
        }
        break;
    case 8:
        if (side == 1) {
            infoB = glb->unk22FC[ms->unk52[4]].unk20;
            infoA = glb->unk22FC[ms->unk52[3]].unk20;
        } else if (LDMS_CheckEnemyMS(msKind) == 0) {
            infoB = glb->unk22FC[teki->unk3A[4]].unk20;
            infoA = glb->unk22FC[teki->unk3A[3]].unk20;
        } else {
            return 0;
        }
        for (i = 0; i < count; i++) {
            if (kinds[i] >= 3 && kinds[i] <= 4
                && (GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20].unk10 & 1)) {
                return -1;
            }
        }
        if (GLB_DATA->unkF6A8[infoB].unk10 & 0x40000000) {
            return -1;
        }
        return (GLB_DATA->unkF6A8[infoA].unk10 & 0x40000000) ? -1 : 0;
    case 9:
        found = 0;
        for (i = 0; i < count; i++) {
            if (kinds[i] >= 3 && kinds[i] <= 4) {
                info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
                type = info->unkF;
                if ((type >= 0x11 && type <= 0x18) || (type >= 0x1F && type <= 0x22)) {
                    if (found) {
                        return 0;
                    }
                    found = 1;
                }
            }
        }
        break;
    case 10:
        found = 0;
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if ((u32)(info->unkF - 5) < 0xC) {
                if (found) {
                    return 0;
                }
                found = 1;
            }
        }
        break;
    case 11:
        found = 0;
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            type = info->unkF;
            if ((type >= 0x11 && type <= 0x18) || (type >= 0x1F && type <= 0x22)) {
                if (found == 2) {
                    return 0;
                } else if (found == 1) {
                    found = 2;
                } else {
                    found = 1;
                }
            }
        }
        break;
    case 12:
        found = 0;
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            type = info->unkF;
            if ((type >= 5 && type <= 0x1A) || (type >= 0x1F && type <= 0x22) || type == 0x24) {
                if (found == 3) {
                    return 0;
                } else if (found == 2) {
                    found = 3;
                } else if (found == 1) {
                    found = 2;
                } else {
                    found = 1;
                }
            }
        }
        break;
    case 13:
        found = 0;
        for (i = 0; i < count; i++) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
            if (info->unk4 != 0) {
                if (found == 3) {
                    return 0;
                } else if (found == 2) {
                    found = 3;
                } else if (found == 1) {
                    found = 2;
                } else {
                    found = 1;
                }
            }
        }
        break;
    case 18:
        for (i = 0; i < count; i++) {
            if (kinds[i] == 0) {
                return 0;
            }
        }
        break;
    case 19:
        for (i = 0; i < count; i++) {
            if (ComonNaibu_NaizoKakutoChk(items[i]) != 0) {
                info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20];
                if (info->unkF == 0) {
                    return 0;
                }
                if (info->unkF == 4) {
                    return 0;
                }
            }
        }
        break;
    case 0xFF:
        return 0;
    default:
        return -1;
    }
    return -1;
}
s32 SentoNaibu_ChargeShiyoChk(u8 id, u16 chargeNo)
{
    s8 msJyotai[16];
    s8 charJyotai[16];
    s32 side;
    u8 needCharge;
    s32 msCount;
    s32 charCount;
    s32 i;

    side = TekiMikataHantei(id);
    if (side < 0) {
        return -1;
    }
    if (SentoNaibu_ChargeCmdChk(id) == -1) {
        return -1;
    }
    needCharge = GLB_DATA->unk12024[chargeNo].unk18;
    if ((u8)SentoNaibu_GetNowCharge(id) < needCharge) {
        return -1;
    }
    msCount = Naibu_GetMsJyotaiIjyo(id, msJyotai);
    charCount = Naibu_GetCharJyotaiIjyo(id, charJyotai);
    for (i = 0; i < msCount; i++) {
        if (msJyotai[i] == 4) {
            return -1;
        }
        if (msJyotai[i] == 2 && side == 1) {
            return -1;
        }
    }
    for (i = 0; i < charCount; i++) {
        if (charJyotai[i] == 2) {
            return -1;
        }
    }
    return func_005203F8(id, chargeNo);
}
s32 SentoNaibu_ChargeBukiChk(u8 id, u16 bukiNo, u16 chargeNo)
{
    u16 bukiIdx;
    u8 kind;
    u8 needCharge;

    if (SentoNaibu_KogekiCmdChk(id) == -1) {
        return -1;
    }
    bukiIdx = GLB_DATA->unk22FC[bukiNo].unk20;
    needCharge = GLB_DATA->unkBFA8[bukiIdx].unk0;
    kind = GLB_DATA->unkBFA8[bukiIdx].unkF;
    SentoNaibu_GetNowCharge(id);
    switch (chargeNo) {
    case 0x15:
    case 0x16:
        if (!(kind >= 5 && kind <= 0x1A) && !(kind >= 0x1F && kind <= 0x22)) {
            if (kind != 0x24) {
                return -1;
            }
        }
        if (needCharge > 3) {
            return -1;
        }
        return 0;
    case 0x17:
    case 0x18:
        if (!(kind >= 5 && kind <= 0x1A) && !(kind >= 0x1F && kind <= 0x22)) {
            if (kind != 0x24) {
                return -1;
            }
        }
        if (needCharge > 4) {
            return -1;
        }
        return 0;
    case 0x19:
        if (!(kind >= 5 && kind <= 0x1A) && !(kind >= 0x1F && kind <= 0x22)) {
            if (kind != 0x24) {
                return -1;
            }
        }
        if (needCharge > 5) {
            return -1;
        }
        return 0;
    case 0x1A:
    case 0x1B:
        if (!(kind >= 5 && kind <= 0x1A) && !(kind >= 0x1F && kind <= 0x22)) {
            if (kind != 0x24) {
                return -1;
            }
        }
        return 0;
    case 0x1C:
    case 0x1D:
    case 0x1E:
    case 0x1F:
    case 0x20:
    case 0x21:
    case 0x22:
        if (!(kind >= 5 && kind <= 0x10)) {
            return -1;
        }
        if (needCharge > 3) {
            return -1;
        }
        return 0;
    case 0x31:
    case 0x32:
    case 0x33:
    case 0x34:
    case 0x35:
    case 0x39:
    case 0x3C:
    case 0x3D:
    case 0x3E:
    case 0x3F:
    case 0x40:
    case 0x41:
    case 0x43:
    case 0x44:
    case 0x45:
    case 0x48:
    case 0x49:
    case 0x4C:
    case 0x4D:
    case 0x4F:
    case 0x52:
    case 0x53:
    case 0x55:
    case 0x59:
    case 0x60:
    case 0x64:
    case 0x66:
    case 0x69:
    case 0x6B:
    case 0x6E:
        return 0;
    default:
        return -1;
    }
}
s32 SentoNaibu_ChargeCmdChk(u8 id)
{
    u16 list[16];

    TekiMikataHantei(id);
    if (SentoNaibu_GetShutokuCharge(id, list)) {
        return 0;
    }
    return -1;
}
s32 SentoNaibu_TechCmdChk(u8 id)
{
    u16 tech[32];
    s32 num;
    s32 i;

    num = SentoNaibu_GetShutokuTech(id, tech);
    if (num == 0) {
        return -1;
    }
    for (i = 0; i < num; i++) {
        if (func_00520F18(tech[i]) != 0) {
            return 0;
        }
    }
    return -1;
}
s32 SentoNaibu_KogekiCmdChk(u8 id)
{
    s8 msIjyo[16];
    s8 charIjyo[16];
    u16 items[8];
    u16 kinds[8];
    s32 found;
    s32 side;
    s32 charge;
    s32 msNum;
    s32 charNum;
    s32 i;

    side = TekiMikataHantei(id);
    if (side == 1) {
        charge = NAIBU_DATA->chara[NAIBU_DATA->mikata[id]].charge;
        SentoNaibu_GetSobiBuki(id, items, kinds);
    } else if (side == 2) {
        charge = NAIBU_DATA->teki[id - 6].charge;
        SentoNaibu_GetSobiBuki(id, items, kinds);
    } else {
        return -1;
    }
    found = 0;
    for (i = 0; i < 7 && items[i] != 0xFFFF; i++) {
        if (GLB_DATA->unkBFA8[GLB_DATA->unk22FC[items[i]].unk20].unk0 <= charge && KogekiKanoBukiChk(items[i])) {
            found = 1;
            break;
        }
    }
    if (!found) {
        return -1;
    }
    msNum = Naibu_GetMsJyotaiIjyo(id, msIjyo);
    charNum = Naibu_GetCharJyotaiIjyo(id, charIjyo);
    if (msNum == 0 && charNum == 0) {
        return 0;
    }
    for (i = 0; i < msNum; i++) {
        if (msIjyo[i] == 4) {
            return -1;
        }
        if (msIjyo[i] == 2 && side == 1) {
            return -1;
        }
    }
    for (i = 0; i < charNum; i++) {
        if (charIjyo[i] == 2) {
            return -1;
        }
    }
    return 0;
}
s32 SentoNaibu_SelectChargeTaishoChk(u8 id, u8 target, u16 chargeNo)
{
    s8 msJyotai[16];

    if (Naibu_GetMsJyotaiIjyo(target, msJyotai) == -1) {
        return -1;
    }
    if (SentoNaibu_ChargeShiyoChk(id, chargeNo) == -1) {
        return -1;
    }
    /* a destroyed target (status 6) only takes the revival-type skills; "while" is what the original compiled from */
    while (msJyotai[0] == 6) {
        if (chargeNo == 0x23 || chargeNo == 0x24 || chargeNo == 0x27) {
            return 0;
        }
        return -1;
    }
    return 0;
}
s32 SentoNaibu_SelectBukiTaishoChk(u8 id, u8 target, u16 bukiNo)
{
    s8 msJyotai[16];
    s8 charJyotai[16];
    s32 i;

    Naibu_GetMsJyotaiIjyo(target, msJyotai);
    if (Naibu_GetCharJyotaiIjyo(target, charJyotai) == -1) {
        return -1;
    }
    if (SentoNaibu_BukiShiyoChk(id, bukiNo) == -1) {
        return -1;
    }
    for (i = 0; i < 6; i++) {
        if (msJyotai[i] == 6) {
            return -1;
        }
    }
    return 0;
}
s32 SentoNaibu_BukiShiyoChk(u8 id, u16 bukiNo)
{
    u16 bukiIdx;
    u8 needCharge;
    u8 nowCharge;

    if (SentoNaibu_KogekiCmdChk(id) == -1) {
        return -1;
    }
    bukiIdx = GLB_DATA->unk22FC[bukiNo].unk20;
    needCharge = GLB_DATA->unkBFA8[bukiIdx].unk0;
    nowCharge = SentoNaibu_GetNowCharge(id);
    if (bukiNo >= 0x19C && bukiNo < 0x1BE && GLB_DATA->unkBFA8[bukiIdx].unk4 == 0) {
        return -1;
    }
    return (nowCharge < needCharge) ? -1 : 0;
}
s32 Sento_GetShagekiChk(u16 no)
{
    s32 kinds[6] = { 2, 3, 4, 5, 6, -1 };
    s32 i;
    u8 key = GLB_DATA->unk12024[no].unk19;

    for (i = 0; kinds[i] >= 0; i++) {
        if (key == kinds[i]) {
            return 1;
        }
    }
    return 0;
}
s32 KogekiKanoBukiChk(u16 itemNo)
{
    if (itemNo - 0x19C < 0x22U) {
        return GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unk4 != 0;
    }
    return 1;
}
s32 func_00520F18(u16 itemNo)
{
    if (itemNo - 0x3B < 2U || itemNo == 0x3E || itemNo == 0x3D) {
        return 0;
    }
    return 1;
}
s32 SentoNaibu_GetShutokuTech(u8 id, u16 *list)
{
    u16 *tech;
    s32 count;
    s32 i;
    s32 side;

    side = TekiMikataHantei(id);
    if (side == 1) {
        tech = GLB_DATA->unk1880[GLB_DATA->unkB90[GLB_DATA->unkB89[id]].unk0].unk20;
    } else if (side != 2) {
        return -1;
    } else {
        id -= 6;
        tech = GLB_DATA->unk144C8[GLB_DATA->unk12FB0[this->teki[id].id].unk4].unk1C;
    }
    if (list == NULL) {
        count = 0;
        for (i = 0; i < 28; i++) {
            if (tech[i] != 0xFFFF) {
                if (func_00520F18(tech[i]) != 0) {
                    count++;
                }
            }
        }
    } else {
        count = 0;
        for (i = 0; i < 28; i++) {
            if (tech[i] != 0xFFFF) {
                if (func_00520F18(tech[i]) != 0) {
                    list[count++] = tech[i];
                }
            }
        }
        if (count < 0xE) {
            list[count] = 0xFFFF;
        }
    }
    return count;
}
s32 SentoNaibu_GetShutokuCharge(u8 id, u16 *list)
{
    s32 side = TekiMikataHantei(id);
    u16 *charge;
    s32 count;
    s32 i;

    if (side == 1) {
        charge = GLB_DATA->unk1880[GLB_DATA->unkB90[GLB_DATA->unkB89[id]].unk0].unk58;
    } else if (side == 2) {
        id -= 6;
        charge = GLB_DATA->unk144C8[GLB_DATA->unk12FB0[this->teki[id].id].unk4].unk54;
    } else {
        return -1;
    }
    if (list == NULL) {
        count = 0;
        for (i = 0; i < 14; i++) {
            if (charge[i] != 0xFFFF) {
                count++;
            }
        }
        return count;
    }
    count = 0;
    for (i = 0; i < 14; i++) {
        if (charge[i] != 0xFFFF) {
            list[count] = charge[i];
            count++;
        }
    }
    if (count < 14) {
        list[count] = 0xFFFF;
    }
    return count;
}
s32 ComonNaibu_NaizoKakutoChk(u16 itemNo)
{
    s32 no = itemNo;

    while (no >= 0x260) {
        if (no >= 0x26B) {
            if (no >= 0x354) {
                break;
            }
            if (no < 0x343) {
                break;
            }
        }
        return 1;
    }
    return 0;
}
s32 ComonNaibu_GetNackle(u16 armNo)
{
    switch (armNo) {
    case 0x75:
    case 0xA6:
        return 0x262;
    case 0x7A:
    case 0xA9:
        return 0x263;
    case 0x78:
        return 0x264;
    case 0x7B:
    case 0xAA:
        return 0x265;
    case 0x7E:
    case 0xAD:
        return 0x266;
    case 0x6C:
    case 0x9D:
        return 0x267;
    case 0x6D:
    case 0x9E:
        return 0x268;
    case 0x73:
    case 0xA4:
        return 0x269;
    case 0x57:
        return 0x260;
    case 0x88:
        return 0x261;
    default:
        return 0x261;
    }
}
void retailWeapons(u8 unit, u16 *weapons)
{
    u16 items[8];
    u16 kinds[8];
    GlbRecBFA8 *part{};
    GlbRec1DA8 *member;
    GlbRec1BAE8 *ms{};
    s32 num;
    s32 i;
    s32 noNackle;
    u16 arm;
    u16 msArm;
    u8 type;

    noNackle = 0;
    for (i = 0; i < 9; i++) {
        weapons[i] = 0xFFFF;
    }
    num = SentoNaibu_GetSobiBuki(unit, items, kinds);
    for (i = 0; i < num && (s16)items[i] != -1; i++) {
        part = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[(s16)items[i]].unk20];
        switch ((s16)kinds[i]) {
        case 0:
            weapons[0] = items[i];
            break;
        case 1:
            if (weapons[2] == 0xFFFF) {
                weapons[2] = items[i];
            } else if ((s16)part->unk2 < (s16)GLB_DATA->unkBFA8[GLB_DATA->unk22FC[weapons[2]].unk20].unk2) {
                weapons[3] = weapons[2];
                weapons[2] = items[i];
            } else {
                weapons[3] = items[i];
            }
            break;
        case 2:
            weapons[6] = items[i];
            break;
        case 3:
            if (part->unk1A != 0 && part->unkF != 0x1E) {
                weapons[4] = items[i];
            }
            break;
        case 4:
            if (part->unk1A != 0) {
                type = part->unkF - 0x1B;
                if (type >= 4) {
                    weapons[5] = items[i];
                } else if (type < 2) {
                    if ((s16)items[i] == 0x1BD) {
                        weapons[1] = 0x26A;
                    } else {
                        weapons[1] = items[i];
                    }
                }
            }
            if (part->unk10 & 1) {
                noNackle = 1;
            }
            break;
        case 5:
            if (weapons[7] == 0xFFFF) {
                weapons[7] = items[i];
            } else if ((s16)part->unk2 < (s16)GLB_DATA->unkBFA8[GLB_DATA->unk22FC[weapons[7]].unk20].unk2) {
                weapons[8] = weapons[7];
                weapons[7] = items[i];
            } else {
                weapons[8] = items[i];
            }
            break;
        }
    }
    if (weapons[1] == 0xFFFF) {
        if (unit < 6) {
            member = &GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[unit]].unk0];
            if (member->unk52[4] != 0xFFFF) {
                arm = member->unk52[4];
                if (!(GLB_DATA->unkF6A8[arm].unk10 & 0x40000000) && noNackle == 0) {
                    weapons[1] = ComonNaibu_GetNackle(arm);
                }
            }
        } else {
            ms = &GLB_DATA->unk1BAE8[GLB_DATA->unk12FB0[this->teki[unit - 6].id].unk2];
            if (ms->unk3A[4] != 0xFFFF) {
                msArm = ms->unk3A[4];
                if (!(GLB_DATA->unkF6A8[msArm].unk10 & 0x40000000) && noNackle == 0) {
                    weapons[1] = ComonNaibu_GetNackle(msArm);
                }
            } else if (ms->unk3A[5] == 0xFFFF && ms->unk3A[3] == 0xFFFF && weapons[0] != 0xFFFF) {
                weapons[1] = weapons[0];
            }
        }
    }
}
s32 SK_ChargeTypeCheck(u16 skill, u16 weapon, u8 kind)
{
    GlbRec12024 *waza;
    GlbRecBFA8 *part{};
    u8 wazaKind;
    s32 partKind;

    if (skill >= 0x31) {
        skill = D_0059DE20[skill - 0x31];
    }
    waza = &unk12024[skill];
    if (weapon != 0xFFFF && weapon != 0x7FFF) {
        part = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[weapon & 0x7FFF].unk20];
    }
    if (kind & 1) {
        wazaKind = waza->unk1A;
        if (wazaKind == 0 || wazaKind == 2 || wazaKind == 4 || wazaKind == 5 || wazaKind == 7) {
            return 1;
        }
        if (wazaKind == 6) {
            if (skill == 0x2B) {
                return 1;
            }
            if (weapon == 0xFFFF || weapon == 0x7FFF) {
                return 0;
            }
            if ((part->unk14 & 0x1F) >= 9 && (part->unk14 & 0x1F) < 15) {
                return 1;
            }
        }
    }
    if (kind & 2) {
        wazaKind = waza->unk1A;
        if (wazaKind == 1 || wazaKind == 3) {
            return 1;
        }
        if (wazaKind == 6 && skill != 0x2B) {
            return 1;
        }
    }
    if (kind & 4) {
        if (weapon == 0xFFFF || weapon == 0x7FFF) {
            return 0;
        }
        partKind = part->unk14 & 0x1F;
        if ((partKind >= 5 && partKind < 9) || partKind == 0xF) {
            return 1;
        }
    }
    if (kind & 8) {
        if (weapon == 0xFFFF || weapon == 0x7FFF) {
            return 0;
        }
        if ((part->unk14 & 0x1F) < 5) {
            return 1;
        }
    }
    return 0;
}
void confuseRetail(SentoComd *cmd)
{
    u8 order[4];
    u16 bukiList[8];
    s16 posList[8];
    u16 cand[32];
    u16 techList[32];
    u16 chargeList[16];
    s32 i;
    s8 useOrgBone;
    s32 nBuki;
    SentoComd *c;
    u8 id;
    s32 side;
    u8 roll;
    s32 mode;
    s32 k;
    s32 tries;
    s32 nTech;
    s32 nCharge;
    u32 src;
    u32 dst;
    u8 swap;
    u8 nCand;
    u8 target{};
    u16 tech;
    u16 charge;
    u8 kind;
    BlgOrgBoneChgWpn *bone;

    c = cmd;
    id = c->unk0;
    if (Naibu_CharJyotaiChk(id, 1) == 0) {
        return;
    }
    useOrgBone = 0;
    if (id < 6) {
        side = 0;
        useOrgBone = 0;
    } else {
        side = 1;
        useOrgBone = (LDMS_CheckEnemyMS(GLB_DATA->unk12FB0[this->teki[id - 6].id].unk2) != 2) ? 0 : side;
    }
    /* roll is reused: action percentage, then swap counter, then the picked candidate index */
    roll = RND_Godo0() >> 25;
    if (roll < D_0059E080[side][0]) {
        return;
    }
    mode = roll >= D_0059E080[side][1];
    for (i = 0; i < 4; i++) {
        order[i] = D_0059E078[i];
    }
    roll = 0;
    do {
        src = RND_Godo0() >> 30;
        dst = RND_Godo0() >> 30;
        if (src != dst) {
            swap = order[src];
            order[src] = order[dst];
            order[dst] = swap;
            roll++;
        }
    } while (roll < 20);
    nBuki = SentoNaibu_GetSobiBuki(id, bukiList, (u16 *)posList);
    for (i = 0; i < 4; i++) {
        nCand = 0;
        switch (order[i]) {
        case 1:
        {
            u16 work;

            for (k = 0; k < nBuki; k++) {
                if (SentoNaibu_BukiShiyoChk(id, bukiList[k]) == 0) {
                    cand[nCand] = bukiList[k];
                    if (posList[k] == 4) {
                        cand[nCand] |= 0x8000;
                    }
                    nCand++;
                }
            }
            if (nCand == 0) {
                break;
            }
            roll = ((RND_Godo0() >> 8) * nCand) >> 24;
            work = 1;
            c->unkD = work;
            work = cand[roll];
            c->unkE = work;
            if ((id < 6 && mode == 0) || (id >= 6 && mode == 1)) {
                if (func_00562130(cand[roll]) == 0 && mode == 1) {
                    if (id == 6) {
                        target = (RND_Godo0() >> 31) + 6;
                    } else if (id == 10) {
                        target = (RND_Godo0() >> 31) + 9;
                    } else {
                        target = id + (((RND_Godo0() >> 8) * 3) >> 24) - 1;
                    }
                    if (SentoNaibu_SelectBukiTaishoChk(id, target, cand[roll] & 0x7FFF) == -1) {
                        target = id;
                    }
                } else {
                    target = (((RND_Godo0() >> 8) * 5) >> 24) + 6;
                    for (tries = 6; tries < 11; tries++) {
                        if (SentoNaibu_SelectBukiTaishoChk(id, target, cand[roll] & 0x7FFF) == 0) {
                            break;
                        }
                        target++;
                        if (target >= 11) {
                            target = 6;
                        }
                    }
                }
            } else if ((id < 6 && mode == 1) || (id >= 6 && mode == 0)) {
                if (func_00562130(cand[roll]) == 0 && mode == 1) {
                    if (id == 0) {
                        target = RND_Godo0() >> 31;
                    } else if (id == 1) {
                        target = ((RND_Godo0() >> 8) * 3) >> 24;
                    } else {
                        target = id + (RND_Godo0() >> 31) - 1;
                    }
                    if (SentoNaibu_SelectBukiTaishoChk(id, target, cand[roll] & 0x7FFF) == -1) {
                        target = id;
                    }
                } else {
                    target = ((RND_Godo0() >> 8) * 3) >> 24;
                    for (tries = 0; tries < 3; tries++) {
                        if (SentoNaibu_SelectBukiTaishoChk(id, target, cand[roll] & 0x7FFF) == 0) {
                            break;
                        }
                        target++;
                        if (target >= 3) {
                            target = 0;
                        }
                    }
                }
            }
            c->unk1[0] = target;
            c->unk1[1] = 0xFF;
            goto done;
        }
        case 2:
        {
            u16 work;

            nTech = SentoNaibu_GetShutokuTech(id, techList);
            for (k = 0; k < nTech; k++) {
                if (SentoNaibu_TechShiyoChk(id, techList[k]) == 0) {
                    if (id < 6) {
                        if (techList[k] >= 0x3B && techList[k] <= 0x3E) {
                            continue;
                        }
                        if (mode != 0 && ((techList[k] >= 0x28 && techList[k] <= 0x2B) || techList[k] == 0x39 || techList[k] == 0x3A)) {
                            continue;
                        }
                        cand[nCand++] = techList[k];
                    } else {
                        if (((techList[k] >= 0x28 && techList[k] <= 0x2B) || techList[k] == 0x42) && mode == 1) {
                            continue;
                        }
                        cand[nCand++] = techList[k];
                    }
                }
            }
            if (nCand == 0) {
                break;
            }
            roll = ((RND_Godo0() >> 8) * nCand) >> 24;
            tech = cand[roll];
            /* kind: the technique's kind, then 0 = single target / 1 = whole side */
            kind = GLB_DATA->unk116D8[tech].unk1A;
            if (tech == 0x39 || kind == 0 || kind == 1 || kind == 2 || kind == 3 || kind == 5) {
                kind = 0;
            } else {
                kind = 1;
            }
            work = 2;
            c->unkD = work;
            work = cand[roll];
            c->unkE = work;
            if ((id < 6 && mode == 0 && kind == 0) || (id < 6 && mode == 1 && kind == 1) ||
                (id >= 6 && mode == 0 && kind == 1) || (id >= 6 && mode == 1 && kind == 0)) {
                target = (((RND_Godo0() >> 8) * 5) >> 24) + 6;
                for (tries = 6; tries < 11; tries++) {
                    if (SentoNaibu_SelectTechTaishoChk(id, target, cand[roll]) == 0) {
                        break;
                    }
                    target++;
                    if (target >= 11) {
                        target = 6;
                    }
                }
            } else if ((id < 6 && mode == 0 && kind == 1) || (id < 6 && mode == 1 && kind == 0) ||
                       (id >= 6 && mode == 0 && kind == 0) || (id >= 6 && mode == 1 && kind == 1)) {
                target = ((RND_Godo0() >> 8) * 3) >> 24;
                for (tries = 0; tries < 3; tries++) {
                    if (SentoNaibu_SelectTechTaishoChk(id, target, cand[roll]) == 0) {
                        break;
                    }
                    target++;
                    if (target >= 3) {
                        target = 0;
                    }
                }
            }
            c->unk1[0] = target;
            c->unk1[1] = 0xFF;
            goto done;
        }
        case 3:
        {
            u16 work;

            if (mode != 0) {
                break;
            }
            nCharge = SentoNaibu_GetShutokuCharge(id, chargeList);
            for (k = 0; k < nCharge; k++) {
                if (SentoNaibu_ChargeShiyoChk(id, chargeList[k]) == 0) {
                    cand[nCand++] = chargeList[k];
                }
            }
            if (nCand == 0) {
                break;
            }
            roll = ((RND_Godo0() >> 8) * nCand) >> 24;
            charge = cand[roll];
            if (Sento_GetShagekiChk(charge) == 1 || charge >= 0x31) {
                if (!useOrgBone) {
                    nCand = 0;
                    for (k = 0; k < nBuki; k++) {
                        if (SentoNaibu_ChargeBukiChk(id, bukiList[k], charge) == 0) {
                            cand[nCand++] = bukiList[k];
                        }
                    }
                    if (nCand == 0) {
                        break;
                    }
                    roll = ((RND_Godo0() >> 8) * nCand) >> 24;
                    c->unk10 = cand[roll];
                } else {
                    bone = BLGF_LogicGetOrgBoneChargeWeapon(id);
                    for (k = 0; k < 5; k++) {
                        if (bone && bone->waza[k].waza == charge) {
                            c->unk10 = bone->waza[k].part;
                            break;
                        }
                    }
                }
            } else {
                c->unk10 = 0xFFFF;
            }
            if (id < 6) {
                target = (((RND_Godo0() >> 8) * 5) >> 24) + 6;
                for (tries = 6; tries < 11; tries++) {
                    if (SentoNaibu_SelectChargeTaishoChk(id, target, charge) == 0) {
                        break;
                    }
                    target++;
                    if (target >= 11) {
                        target = 6;
                    }
                }
            } else {
                target = ((RND_Godo0() >> 8) * 3) >> 24;
                for (tries = 0; tries < 3; tries++) {
                    if (SentoNaibu_SelectChargeTaishoChk(id, target, charge) == 0) {
                        break;
                    }
                    target++;
                    if (target >= 3) {
                        target = 0;
                    }
                }
            }
            work = 3;
            c->unkD = work;
            work = charge;
            c->unkE = work;
            c->unk1[0] = target;
            c->unk1[1] = 0xFF;
            goto done;
        }
        case 0:
            c->unkD = 0;
            c->unk1[0] = 0xFF;
            goto done;
        }
    }
done:
    D_005EC4D0[id] = 1;
}
void func_00562710(u8 id, u16 techNo, u32 *status)
{
    GlbRecBFA8 *effect{};
    s32 resist;
    s32 resist2{};
    u8 count;
    s32 i;

    if (SentoNaibu_SentoTokushuChk(id, 14) > 0) {
        return;
    }
    if (techNo == 0xFFFF || techNo == 0x7FFF) {
        return;
    }
    effect = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[techNo & 0x7FFF].unk20];
    if (effect->unk6 == 0) {
        return;
    }
    if ((RND_Godo0() >> 8) * 100 >> 24 >= effect->unk7) {
        return;
    }
    if (SentoNaibu_SentoTokushuChk(id, 12) > 0) {
        return;
    }
    if (id < 6) {
        resist = GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[id]].unk0].unk74;
        resist2 = GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[id]].unk0].unk78;
    } else {
        resist = GLB_DATA->unk1BAE8[GLB_DATA->unk12FB0[this->teki[id - 6].id].unk2].unk5C;
        resist2 = GLB_DATA->unk1BAE8[GLB_DATA->unk12FB0[this->teki[id - 6].id].unk2].unk60;
    }

#define MS_REC(id) GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[id]].unk0]
#define COUNT_PARTS(mask)                                                                                \
    count = 0;                                                                                           \
    if (id < 6) {                                                                                        \
        for (i = 0; i < 4; i++) {                                                                        \
            u16 part = MS_REC(id).unk52[6 + i];                                                          \
            if (part != 0xFFFF && (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[part].unk20].unk10 & (mask))) {   \
                count++;                                                                                 \
            }                                                                                            \
        }                                                                                                \
        if (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[MS_REC(id).unk52[0]].unk20].unk10 & (mask)) {            \
            count++;                                                                                     \
        }                                                                                                \
        if (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[MS_REC(id).unk52[5]].unk20].unk10 & (mask)) {            \
            count++;                                                                                     \
        }                                                                                                \
        if (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[MS_REC(id).unk52[4]].unk20].unk10 & (mask)) {            \
            count++;                                                                                     \
        }                                                                                                \
        if (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[MS_REC(id).unk52[3]].unk20].unk10 & (mask)) {            \
            count++;                                                                                     \
        }                                                                                                \
        if (MS_REC(id).unk52[2] != 0xFFFF                                                                \
            && (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[MS_REC(id).unk52[2]].unk20].unk10 & (mask))) {       \
            count++;                                                                                     \
        }                                                                                                \
        if (MS_REC(id).unk52[1] != 0xFFFF                                                                \
            && (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[MS_REC(id).unk52[1]].unk20].unk10 & (mask))) {       \
            count++;                                                                                     \
        }                                                                                                \
    } else {                                                                                             \
        count = 1;                                                                                       \
    }                                                                                                    \
    if (count != 0) {                                                                                    \
        count = 64 / count;                                                                              \
    }                                                                                                    \
    if (RND_Godo0() >> 25 >= count) {                                                                    \
        return;                                                                                          \
    }

    switch (effect->unk6) {
    case 1:
        if (resist & 2) {
            return;
        }
        if (resist & 1) {
            COUNT_PARTS(1);
        }
        break;
    case 2:
        if (resist & 8) {
            return;
        }
        if (resist & 4) {
            COUNT_PARTS(4);
        }
        break;
    case 3:
        if (resist & 0x20) {
            return;
        }
        if (resist & 0x10) {
            COUNT_PARTS(0x10);
        }
        break;
    case 4:
    case 5:
    case 6:
        if (resist & 0x80) {
            return;
        }
        if (resist & 0x40) {
            COUNT_PARTS(0x40);
        }
        break;
    case 7:
        if (resist & 0x80) {
            return;
        }
        if (resist & 0x100) {
            COUNT_PARTS(0x100);
        }
        break;
    case 8:
        if (id >= 6 && (resist2 & 9)) {
            return;
        }
        break;
    case 9:
        if (id >= 6 && (resist2 & 0xA)) {
            return;
        }
        break;
    case 10:
        if (id >= 6 && (resist2 & 0xC)) {
            return;
        }
        break;
    }
#undef COUNT_PARTS
#undef MS_REC

    *status |= D_0059DF60[effect->unk6 - 1];
    if (*status & 0x02000000) {
        if (Naibu_CharJyotaiChk(id, 4) == 1) {
            *status |= 0x01000000;
        } else {
            *status |= 0x02000000;
        }
    }
}
s32 func_00563C90(u8 userNo, u8 targetNo, u16 chargeNo, u16 weapon)
{
    s16 items[8];
    s16 kinds[8];
    s32 i;
    GlbRec12024 *charge;

    if (Naibu_MsJyotaiChk(targetNo, 4) == 1 || Naibu_CharJyotaiChk(targetNo, 2) == 1) {
        return 1;
    }
    charge = &GLB_DATA->unk12024[chargeNo];
    switch (charge->unk1F) {
    case 0:
    case 4:
        return 1;
    case 3:
        if (func_00562130(weapon) == 1) {
            goto roll;
        }
    case 1:
        SentoNaibu_GetSobiBuki(userNo, (u16 *)items, (u16 *)kinds);
        weapon = 0xFFFF;
        for (i = 0; i < 6; i++) {
            if (items[i] == -1) {
                break;
            }
            if (kinds[i] == 0) {
                weapon = items[i];
                break;
            }
        }
        if (weapon == 0xFFFF || weapon == 0x7FFF) {
            weapon = 0x261;
        }
    case 2:
    roll:
        return ((RND_Godo0() >> 8) * 100 >> 24) < GLB_DATA->unkBFA8[GLB_DATA->unk22FC[weapon].unk20].unk4;
    default:
        return 0;
    }
}
u8 func_00563E08(u8 attacker, u8 target, u16 skill, u16 weapon, u8 level, s32 *total)
{
    GlbRec12024 *waza;
    s16 items[8];
    s16 kinds[8];
    s32 damage[3];
    u8 result{};
    u8 flags;
    s32 count;
    s32 i;
    u8 j;
    u16 rate;

    waza = &GLB_DATA->unk12024[skill];
    damage[2] = 0;
    damage[1] = 0;
    damage[0] = 0;
    result = 0;
    flags = 0;
    if (waza->unk1A == 6) {
        if (skill >= 0x31) {
            skill = D_0059DE20[skill - 0x31];
        }
        result = func_005621A0(attacker, target, weapon, damage, 0);
        rate = D_0059DFA0[skill - 0x2B][level];
        damage[0] = damage[0] * rate / 100;
        damage[1] = damage[1] * rate / 100;
        damage[2] = damage[2] * rate / 100;
    } else {
        switch (waza->unk1A) {
        case 4:
            flags = 1;
            /* fallthrough */
        case 0:
        case 2:
        case 5:
        case 7:
            weapon = 0x7FFF;
            /* fallthrough */
        case 1:
        case 3:
        case 8:
            if (weapon == 0x7FFF) {
                count = SentoNaibu_GetSobiBuki(attacker, (u16 *)items, (u16 *)kinds);
                weapon = 0xFFFF;
                for (i = 0; i < count && items[i] != -1; i++) {
                    if (kinds[i] == 0) {
                        if (items[i] == 0x260) {
                            weapon = 0x261;
                        } else {
                            weapon = items[i];
                        }
                        break;
                    }
                }
                if (weapon == 0xFFFF || weapon == 0x7FFF) {
                    if (attacker >= 6 && LDMS_CheckEnemyMS(GLB_DATA->unk12FB0[this->teki[attacker - 6].id].unk2) == 2) {
                        weapon = 0x7FFF;
                    } else {
                        weapon = 0x261;
                    }
                }
            }
            for (j = 0; j < 3 && waza->unk1C[j] != 0xFF; j++) {
                if (waza->unk1C[j] == 0x43) {
                    flags |= 2;
                    break;
                } else if (waza->unk1C[j] == 0x44) {
                    flags |= 4;
                    break;
                } else if (waza->unk1C[j] == 0x45) {
                    flags |= 8;
                    break;
                }
            }
            result = func_005621A0(attacker, target, weapon, damage, flags);
            if (waza->unk22 == 9) {
                rate = (((RND_Godo0() >> 8) * 6 >> 24) + 3) * 100;
            } else if (waza->unk22 == 10) {
                rate = ((RND_Godo0() >> 30) + 2) * 100;
            } else {
                rate = D_0059DF88[waza->unk22];
            }
            damage[0] = damage[0] * rate / 100;
            damage[1] = damage[1] * rate / 100;
            damage[2] = damage[2] * rate / 100;
            break;
        case 15: /* kinds 9-15 deal no damage */
            break;
        }
    }
    total[0] += damage[0];
    total[1] += damage[1];
    total[2] += damage[2];
    return result;
}
s32 func_00564490(u8 id)
{
    s8 msList[16];
    s8 charList[16];
    s32 flags;
    s32 count;
    s32 i;

    flags = 0;
    count = Naibu_GetMsJyotaiIjyo(id, msList);
    for (i = 0; i < count; i++) {
        flags |= D_0059E000[msList[i]];
    }
    if (Naibu_GetMsTokushu(id, 1) == 1) {
        flags |= 0x8;
    }
    if (Naibu_GetMsTokushu(id, 5) == 1) {
        flags |= 0x20;
    }
    if (Naibu_GetMsTokushu(id, 3) == 1) {
        flags |= 0x10;
    }
    count = Naibu_GetCharJyotaiIjyo(id, charList);
    for (i = 0; i < count; i++) {
        flags |= D_0059E050[charList[i]];
    }
    if (Naibu_GetMsTokushu(id, 7) == 1) {
        flags |= 0x20000000;
    }
    if (Naibu_GetMsTokushu(id, 9) == 1) {
        flags |= 0x10000000;
    }
    return flags;
}
#define SENTO_RND(n) (((RND_Godo0() >> 8) * (n)) >> 24)
/* Result code of a unit for one hit (hit[unit] is a row of 12 codes). */
#define ACT_HIT(t, n) (act->hit[t][n])
/* MS record of a party member / data record of an enemy (member access, not a pointer: the field offset
 * then folds into the constant base address, as in the original). */
#define SENTO_MS(t) (GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[t]].unk0])
#define SENTO_TEKI(t) (GLB_DATA->unk1BAE8[GLB_DATA->unk12FB0[this->teki[(t) - 6].id].unk2])
/* Resistance flags of an equipped part. */
#define SENTO_PART_FLAGS(no) (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[no].unk20].unk10)
/* Number of the MS's parts that resist effects of the class mask, turned into a hit chance out of 128. */
#define SENTO_RESIST_CHANCE(cnt, friendly, t, mask)                                                \
    cnt = 0;                                                                                       \
    if (friendly) {                                                                                \
        for (j = 0; j < 4; j++) {                                                                  \
            if (SENTO_MS(t).unk52[6 + j] != 0xFFFF &&                                             \
                (SENTO_PART_FLAGS(SENTO_MS(t).unk52[6 + j]) & (mask))) {                          \
                cnt++;                                                                             \
            }                                                                                      \
        }                                                                                          \
        if (SENTO_PART_FLAGS(SENTO_MS(t).unk52[0]) & (mask)) {                                    \
            cnt++;                                                                                 \
        }                                                                                          \
        if (SENTO_PART_FLAGS(SENTO_MS(t).unk52[5]) & (mask)) {                                    \
            cnt++;                                                                                 \
        }                                                                                          \
        if (SENTO_PART_FLAGS(SENTO_MS(t).unk52[4]) & (mask)) {                                    \
            cnt++;                                                                                 \
        }                                                                                          \
        if (SENTO_PART_FLAGS(SENTO_MS(t).unk52[3]) & (mask)) {                                    \
            cnt++;                                                                                 \
        }                                                                                          \
        if (SENTO_MS(t).unk52[2] != 0xFFFF && (SENTO_PART_FLAGS(SENTO_MS(t).unk52[2]) & (mask))) { \
            cnt++;                                                                                 \
        }                                                                                          \
        if (SENTO_MS(t).unk52[1] != 0xFFFF && (SENTO_PART_FLAGS(SENTO_MS(t).unk52[1]) & (mask))) { \
            cnt++;                                                                                 \
        }                                                                                          \
    } else {                                                                                       \
        cnt = 1;                                                                                   \
    }                                                                                              \
    if (cnt != 0) {                                                                                \
        cnt = 64 / cnt;                                                                            \
    }

/* Resolves one battle command (attack, technique, charge, item, guard, escape...) into an action result:
 * picks the targets, rolls hits and counters, applies damage and status changes and records them. */
void resolveRetail(SentoComd *cmd, SentoActResult *act, u8 counter, u8 flag)
{
    u8 order[11];
    u8 msList[16];
    u8 charList[16];
    u8 hitCount[5];
    u16 weapons[16];
    SentoDamage dmg;
    u32 flags;
    s8 chargeNow;
    s8 chargeNew;
    u8 i;
    u8 num;
    u8 nHit;
    u8 user{};
    u8 target{};
    u8 hitMax;
    u8 nAlive;
    u8 a;
    u8 b;
    u8 hitNo;
    s32 res{};
    u8 crit;
    u8 nGuard;
    s32 applied;
    u8 escCount;
    u8 first;
    u8 last;
    u8 nSwing;
    u8 swing;
    u8 nNoHit;
    u8 nMiss;
    u8 countered;
    u8 cnt{};
    u16 waza;
    u16 weapon;
    s32 hayasa;
    s32 targetHayasa;
    u32 kaijyo;
    u32 tokushu;
    u32 resist2{};
    GlbRec116D8 *tech;
    GlbRec12024 *chg;
    GlbRecBC94 *item;
    u8 k;
    u8 val; /* small work value: status number in the effect loops, "evaded" flag of a counter or charge hit */
    u8 nMs;
    u8 nChar;
    s32 total{};
    u8 nOrder;
    u8 resistCnt;
    s32 j;
    s32 n;
    s32 start;
    s32 end;
    s32 effect{}; /* the technique takes effect on the target */
    s32 disabled;
    s32 guard;
    s32 skip;
    s32 miss;
    u32 bit;
    u32 resist;
    s32 ready; /* set when the target list is done; never read */
    s32 guardCharge; /* charge gained by a guard with the charge-up part */
    GlbRecBFA8 *equip;
    u8 other;
    u8 ally;
    f32 ratio;
    f32 rate;

    if (counter == 0) {
        /* a unit under a disabling special state cannot use some command kinds */
        disabled = 0;
        if (SentoNaibu_SentoTokushuChk(cmd->unk0, 3) > 0) {
            disabled = 1;
        } else if (SentoNaibu_SentoTokushuChk(cmd->unk0, 2) > 0) {
            if (cmd->unkD == 1) {
                disabled = 1;
            } else {
                disabled = 0;
            }
            if (cmd->unkD == 3) {
                if (SK_ChargeTypeCheck(cmd->unkE, cmd->unk10, 3) == 1) {
                    disabled = 1;
                }
            }
        } else if (SentoNaibu_SentoTokushuChk(cmd->unk0, 0) > 0) {
            if (cmd->unkD == 1) {
                if (func_00562130(cmd->unkE) == 0) {
                    disabled = 1;
                } else {
                    disabled = 0;
                }
            } else if (cmd->unkD == 3) {
                if (SK_ChargeTypeCheck(cmd->unkE, cmd->unk10, 1) == 1) {
                    disabled = 1;
                } else {
                    disabled = 0;
                }
            }
        } else if (SentoNaibu_SentoTokushuChk(cmd->unk0, 1) > 0) {
            if (cmd->unkD == 1) {
                if (func_00562130(cmd->unkE) == 1) {
                    disabled = 1;
                } else {
                    disabled = 0;
                }
            } else if (cmd->unkD == 3) {
                if (SK_ChargeTypeCheck(cmd->unkE, cmd->unk10, 2) == 1) {
                    disabled = 1;
                } else {
                    disabled = 0;
                }
            }
        }
        if (disabled == 1) {
            cmd->unkD = 0;
            cmd->unkE = 0xFFFF;
            cmd->unk10 = 0xFFFF;
            if (cmd->unk0 >= 6) {
                D_005EC5B8 |= disabled << (cmd->unk0 - 6);
            }
        }
    }

    act->unit = cmd->unk0;
    act->kind = cmd->unkD;
    act->waza = cmd->unkE;
    act->unk10 = cmd->unk10;
    cmd->unkE &= 0x7FFF;
    cmd->unk10 &= 0x7FFF;
    if (flag == 1) {
        act->unk68 |= 2;
    }
    i = 0;
    do {
        act->unk12[i] = 0;
        i++;
    } while (i < 11);

    j = k = hitNo = 0;
    for (i = 0; i < 12 && cmd->unk1[i] != 0xFF; i++) {
        if (cmd->unk1[i] < 3) {
            j++;
        } else {
            k++;
        }
    }
    num = i;
    hayasa = SentoNaibu_GetHayasa(cmd->unk0);

    /* the units that can still be targeted, in random order */
    nOrder = 0;
    i = 0;
    do {
        order[i] = 0xFF;
        if (i < 3) {
            if (GLB_DATA->unkB89[i] != 0xFF && Naibu_MsJyotaiChk(i, 6) == 0) {
                order[nOrder++] = i;
            } else {
                order[nOrder++] = 0xFF;
            }
        } else if (i >= 6) {
            if (this->teki[i - 6].id != 0xFFFF && Naibu_MsJyotaiChk(i, 6) == 0) {
                order[nOrder++] = i;
            } else {
                order[nOrder++] = 0xFF;
            }
        }
        i++;
    } while (i < 11);
    nOrder = 0;
    do {
        a = SENTO_RND(11);
        b = SENTO_RND(11);
        if (a != b) {
            target = order[a];
            order[a] = order[b];
            order[b] = target;
            nOrder++;
        }
    } while (nOrder < 20);

    switch (cmd->unkD) {
    case 1:
        /* weapon attack */
        waza = cmd->unkE;
        hitNo = 0;
        equip = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[waza].unk20];
        flags = 0;
        if (counter == 1 ||
            (counter == 0 && SentoNaibu_BukiShiyoChk(cmd->unk0, waza) == 0 && Naibu_MsJyotaiChk(cmd->unk0, 2) != 1)) {
            target = cmd->unk1[0];
            if (func_00562130(waza) == 0 && counter == 0) {
                /* a unit that covers its side takes the melee hit */
                start = 0;
                if (target < 6) {
                    end = 3;
                } else {
                    start = 6;
                    end = 11;
                }
                for (j = start; j < end; j++) {
                    if (SentoNaibu_SentoTokushuChk(j, 4) > 0 && Naibu_MsJyotaiChk(j, 6) == 0) {
                        target = j;
                        if (target < 6) {
                            D_005EC5C0[0] = 1;
                        } else {
                            D_005EC5C0[1] = 1;
                        }
                        break;
                    }
                }
            }
            if (counter == 0 && SentoNaibu_SelectBukiTaishoChk(cmd->unk0, target, waza) == -1) {
                for (j = 0; j < 11; j++) {
                    if (order[j] != 0xFF && SentoNaibu_SelectBukiTaishoChk(cmd->unk0, order[j], waza) != -1) {
                        if (target < 6) {
                            if (order[j] < 3) {
                                target = order[j];
                                break;
                            }
                        } else if (order[j] >= 6) {
                            target = order[j];
                            break;
                        }
                    }
                }
            }
            act->target[0] = target;
            targetHayasa = SentoNaibu_GetHayasa(target);
            if (counter == 0) {
                act->unk28 = -equip->unk0;
                act->unk32 = SentoNaibu_ChargeZogen(cmd->unk0, act->unk28);
            } else {
                act->unk28 = 0;
                act->unk32 = SentoNaibu_GetNowCharge(cmd->unk0);
            }
            user = cmd->unk0;
            if (func_00562130(waza) == 0) {
                if (counter == 0) {
                    /* melee: a unit of the target's side with a counter attack strikes first */
                    start = 0;
                    if (target < 6) {
                        end = 3;
                    } else {
                        start = 6;
                        end = 11;
                    }
                    for (j = start; j < end; j++) {
                        if (SentoNaibu_SentoTokushuChk(j, 6) > 0 && Naibu_MsJyotaiChk(j, 4) == 0 &&
                            Naibu_MsJyotaiChk(j, 2) == 0 && Naibu_MsJyotaiChk(j, 6) == 0 &&
                            Naibu_CharJyotaiChk(j, 2) == 0 && Naibu_CharJyotaiChk(j, 1) == 0) {
                            act->unk1D[0] = j;
                            act->unk174[j][hitNo] = 0;
                            act->unk384[j][hitNo] = 0;
                            act->unkED[j][0] = 0;
                            act->hp[j][hitNo] = Naibu_GetNowHp(j);
                            act->tp[j][hitNo] = Naibu_GetNowTp(j);
                            act->unk48C[j][0] = SentoNaibu_GetNowCharge(j);
                            ACT_HIT(j, 0) = 0x1C;
                            if (func_00564268(user) == 1) {
                                val = 1;
                            } else {
                                val = 0;
                            }
                            if (val == 0) {
                                if (func_005642C8(user, skCounterShotWeapon[j]) == 1) {
                                    val = 1;
                                } else {
                                    val = 0;
                                }
                            }
                            if (val == 0) {
                                if (func_005643C0(user, skCounterShotWeapon[j]) == 1) {
                                    val = 1;
                                } else {
                                    val = 0;
                                }
                            }
                            if (val == 0) {
                                res = func_005621A0(j, user, skCounterShotWeapon[j], (s32 *)&dmg, 0);
                                if (res & 2) {
                                    flags |= (Naibu_CharJyotaiChk(user, 4) == 1) ? 0x01000000 : 0x02000000;
                                }
                                act->unk2C = 0;
                                act->unk30 = 0;
                                act->unk34 = Naibu_GetNowHp(user);
                                act->unk38 = Naibu_GetNowTp(user);
                                func_00562538(j, user, (s32 *)&dmg);
                                act->unk174[user][hitNo] = dmg.hp;
                                act->unk384[user][hitNo] = dmg.tp;
                                act->unkED[user][0] = dmg.charge;
                                act->unk12[0]++;
                                if (res & 1) {
                                    ACT_HIT(user, 0) = 0xE;
                                } else {
                                    ACT_HIT(user, 0) = 0xD;
                                }
                                bit = 1;
                                nChar = 0;
                                nMs = 0;
                                func_00562710(user, skCounterShotWeapon[j], &flags);
                                val = 0;
                                do {
                                    if (flags & bit) {
                                        if (val < 21) {
                                            if (Naibu_SetMsJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                                msList[nMs++] = val;
                                                act->unk828[user][hitNo] |= bit;
                                            }
                                        } else if (Naibu_SetCharJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                            charList[nChar++] = val;
                                            act->unk828[user][hitNo] |= bit;
                                        }
                                    }
                                    val++;
                                    bit <<= 1;
                                } while (val < 32);
                            } else {
                                dmg.hp = 0;
                                act->unk174[user][hitNo] = 0;
                                dmg.tp = 0;
                                act->unk384[user][hitNo] = 0;
                                dmg.charge = 0;
                                act->unkED[user][0] = 0;
                                act->unk12[hitNo] += 1;
                                ACT_HIT(user, 0) = 0x14;
                            }
                            act->tp[user][hitNo] = Naibu_TpZogen(user, dmg.tp);
                            act->unk48C[user][0] = act->unk32;
                            if ((act->hp[user][hitNo] = Naibu_HpZogen(user, dmg.hp)) <= 0) {
                                if (res & 1) {
                                    ACT_HIT(user, 0) = 0x13;
                                } else {
                                    ACT_HIT(user, 0) = 0x12;
                                }
                            }
                            hitNo = 1;
                            break;
                        }
                    }
                } else {
                    /* a counter attack can itself be countered */
                    start = 0;
                    if (target < 6) {
                        end = 3;
                    } else {
                        start = 6;
                        end = 11;
                    }
                    for (j = start; j < end; j++) {
                        if (SentoNaibu_SentoTokushuChk(j, 5) > 0 && Naibu_MsJyotaiChk(j, 4) == 0 &&
                            Naibu_MsJyotaiChk(j, 2) == 0 && Naibu_MsJyotaiChk(j, 6) == 0 &&
                            Naibu_CharJyotaiChk(j, 2) == 0 && Naibu_CharJyotaiChk(j, 1) == 0) {
                            act->unk1D[0] = j;
                            act->unk174[j][hitNo] = 0;
                            act->unk384[j][hitNo] = 0;
                            act->unkED[j][0] = 0;
                            act->hp[j][hitNo] = Naibu_GetNowHp(j);
                            act->tp[j][hitNo] = Naibu_GetNowTp(j);
                            act->unk48C[j][0] = SentoNaibu_GetNowCharge(j);
                            ACT_HIT(j, 0) = 0x1B;
                            if (func_00564268(user) == 1) {
                                val = 1;
                            } else {
                                val = 0;
                            }
                            if (val == 0) {
                                if (func_005642C8(user, skCounterShotWeapon[j]) == 1) {
                                    val = 1;
                                } else {
                                    val = 0;
                                }
                            }
                            if (val == 0) {
                                if (func_005643C0(user, skCounterShotWeapon[j]) == 1) {
                                    val = 1;
                                } else {
                                    val = 0;
                                }
                            }
                            if (val == 0) {
                                res = func_005621A0(j, user, skCounterShotWeapon[j], (s32 *)&dmg, 0);
                                if (res & 2) {
                                    if (Naibu_CharJyotaiChk(user, 4) == 1) {
                                        flags |= 0x01000000;
                                    } else {
                                        flags |= 0x02000000;
                                    }
                                }
                                act->unk2C = 0;
                                act->unk30 = 0;
                                act->unk34 = Naibu_GetNowHp(user);
                                act->unk38 = Naibu_GetNowTp(user);
                                func_00562538(j, user, (s32 *)&dmg);
                                act->unk174[user][hitNo] = dmg.hp;
                                act->unk384[user][hitNo] = dmg.tp;
                                act->unkED[user][0] = dmg.charge;
                                act->unk12[0]++;
                                if (res & 1) {
                                    ACT_HIT(user, 0) = 0xE;
                                } else {
                                    ACT_HIT(user, 0) = 0xD;
                                }
                                bit = 1;
                                nChar = 0;
                                nMs = 0;
                                func_00562710(user, skCounterShotWeapon[j], &flags);
                                val = 0;
                                do {
                                    if (flags & bit) {
                                        if (val < 21) {
                                            if (Naibu_SetMsJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                                msList[nMs++] = val;
                                                act->unk828[user][hitNo] |= bit;
                                            }
                                        } else if (Naibu_SetCharJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                            charList[nChar++] = val;
                                            act->unk828[user][hitNo] |= bit;
                                        }
                                    }
                                    val++;
                                    bit <<= 1;
                                } while (val < 32);
                            } else {
                                dmg.hp = 0;
                                act->unk174[user][hitNo] = 0;
                                dmg.tp = 0;
                                act->unk384[user][hitNo] = 0;
                                dmg.charge = 0;
                                act->unkED[user][0] = 0;
                                act->unk12[hitNo] += 1;
                                ACT_HIT(user, 0) = 0x14;
                            }
                            act->tp[user][hitNo] = Naibu_TpZogen(user, dmg.tp);
                            act->unk48C[user][0] = SentoNaibu_ChargeZogen(user, dmg.charge);
                            if ((act->hp[user][hitNo] = Naibu_HpZogen(user, dmg.hp)) <= 0) {
                                if (res & 1) {
                                    ACT_HIT(user, 0) = 0x13;
                                } else {
                                    ACT_HIT(user, 0) = 0x12;
                                }
                            }
                            hitNo = 1;
                            break;
                        }
                    }
                }
            } else {
                /* shooting: a unit of the target's side with a counter shot fires back */
                start = 0;
                if (target < 6) {
                    end = 3;
                } else {
                    start = 6;
                    end = 11;
                }
                for (j = start; j < end; j++) {
                    if (SentoNaibu_SentoTokushuChk(j, 7) > 0 && Naibu_MsJyotaiChk(j, 4) == 0 &&
                        Naibu_MsJyotaiChk(j, 2) == 0 && Naibu_MsJyotaiChk(j, 6) == 0 &&
                        Naibu_CharJyotaiChk(j, 2) == 0 && Naibu_CharJyotaiChk(j, 1) == 0) {
                        act->unk1D[0] = j;
                        act->unk174[j][hitNo] = 0;
                        act->unk384[j][hitNo] = 0;
                        act->unkED[j][0] = 0;
                        act->hp[j][hitNo] = Naibu_GetNowHp(j);
                        act->tp[j][hitNo] = Naibu_GetNowTp(j);
                        act->unk48C[j][0] = SentoNaibu_GetNowCharge(j);
                        ACT_HIT(j, 0) = 0x1D;
                        if (func_00564268(user) == 1) {
                            val = 1;
                        } else {
                            val = 0;
                        }
                        if (val == 0) {
                            if (func_005642C8(user, skCounterShotWeapon[j]) == 1) {
                                val = 1;
                            } else {
                                val = 0;
                            }
                        }
                        if (val == 0) {
                            if (func_005643C0(user, skCounterShotWeapon[j]) == 1) {
                                val = 1;
                            } else {
                                val = 0;
                            }
                        }
                        if (val == 0) {
                            res = func_005621A0(j, user, skCounterShotWeapon[j], (s32 *)&dmg, 0);
                            if (res & 2) {
                                if (Naibu_CharJyotaiChk(user, 4) == 1) {
                                    flags |= 0x01000000;
                                } else {
                                    flags |= 0x02000000;
                                }
                            }
                            act->unk2C = 0;
                            act->unk30 = 0;
                            act->unk34 = Naibu_GetNowHp(user);
                            act->unk38 = Naibu_GetNowTp(user);
                            func_00562538(j, user, (s32 *)&dmg);
                            act->unk174[user][hitNo] = dmg.hp;
                            act->unk384[user][hitNo] = dmg.tp;
                            act->unkED[user][0] = dmg.charge;
                            act->unk12[0]++;
                            if (res & 1) {
                                ACT_HIT(user, 0) = 0xE;
                            } else {
                                ACT_HIT(user, 0) = 0xD;
                            }
                            bit = 1;
                            nChar = 0;
                            nMs = 0;
                            func_00562710(user, skCounterShotWeapon[j], &flags);
                            val = 0;
                            do {
                                if (flags & bit) {
                                    if (val < 21) {
                                        if (Naibu_SetMsJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                            msList[nMs++] = val;
                                            act->unk828[user][hitNo] |= bit;
                                        }
                                    } else if (Naibu_SetCharJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                        charList[nChar++] = val;
                                        act->unk828[user][hitNo] |= bit;
                                    }
                                }
                                val++;
                                bit <<= 1;
                            } while (val < 32);
                        } else {
                            dmg.hp = 0;
                            act->unk174[user][hitNo] = 0;
                            dmg.tp = 0;
                            act->unk384[user][hitNo] = 0;
                            dmg.charge = 0;
                            act->unkED[user][0] = 0;
                            act->unk12[hitNo] += 1;
                            ACT_HIT(user, 0) = 0x14;
                        }
                        act->tp[user][hitNo] = Naibu_TpZogen(user, dmg.tp);
                        act->unk48C[user][0] = SentoNaibu_ChargeZogen(user, dmg.charge);
                        if ((act->hp[user][hitNo] = Naibu_HpZogen(user, dmg.hp)) <= 0) {
                            if (res & 1) {
                                ACT_HIT(user, 0) = 0x13;
                            } else {
                                ACT_HIT(user, 0) = 0x12;
                            }
                        }
                        hitNo = 1;
                        break;
                    }
                }
            }
            if (ACT_HIT(user, 0) == 0xFF && ACT_HIT(target, 0) == 0xFF) {
                /* nobody countered: the attack itself */
                val = 0;
                act->unk12[0] = 1;
                if (Naibu_MsJyotaiChk(target, 4) == 1 || Naibu_CharJyotaiChk(target, 2) == 1 || user == target) {
                    val = 1;
                }
                if (SENTO_RND(100) < GLB_DATA->unkBFA8[GLB_DATA->unk22FC[waza].unk20].unk4 || val == 1) {
                    if (val == 0) {
                        miss = (targetHayasa / hayasa) * 10 - 10;
                        if (miss < 0) {
                            miss = 0;
                        }
                        if (miss > 50) {
                            miss = 50;
                        }
                    } else {
                        miss = 0;
                    }
                    if (SENTO_RND(100) >= miss) {
                        j = 0;
                        if (counter == 0) {
                            if (func_00562130(waza) == 0) {
                                j = func_005641F8(target) == 1;
                            } else {
                                if (func_00564268(target) == 1) {
                                    j = 1;
                                } else {
                                    j = 0;
                                }
                                if (j == 0) {
                                    if (func_005642C8(target, waza) == 1) {
                                        j = 1;
                                    } else {
                                        j = 0;
                                    }
                                    if (j == 0) {
                                        if (func_005643C0(target, waza) == 1) {
                                            j = 1;
                                        } else {
                                            j = 0;
                                        }
                                    }
                                }
                            }
                        } else if (SentoNaibu_SentoTokushuChk(target, 8) > 0 || func_005641F8(target) == 1) {
                            j = 1;
                        }
                        if (j == 0) {
                            res = func_005621A0(cmd->unk0, target, waza, (s32 *)&dmg, 0);
                            if (res & 2) {
                                if (Naibu_CharJyotaiChk(target, 4) == 1) {
                                    flags |= 0x01000000;
                                } else {
                                    flags |= 0x02000000;
                                }
                            }
                            func_00562538(cmd->unk0, target, (s32 *)&dmg);
                            if (func_00562130(waza) == 0 && SentoNaibu_SentoTokushuChk(target, 4) > 0) {
                                /* the covering unit takes half */
                                dmg.hp /= 2;
                                dmg.tp /= 2;
                                dmg.charge /= 2;
                            }
                            act->unk174[target][hitNo] = dmg.hp;
                            act->unk384[target][hitNo] = dmg.tp;
                            act->unkED[target][hitNo] = dmg.charge;
                            if (dmg.hp < 0) {
                                if (res & 1) {
                                    ACT_HIT(target, hitNo) = 0xE;
                                } else {
                                    ACT_HIT(target, hitNo) = 0xD;
                                }
                            }
                        } else {
                            dmg.hp = 0;
                            act->unk174[target][hitNo] = 0;
                            act->unk384[target][hitNo] = 0;
                            act->unkED[target][hitNo] = 0;
                            dmg.tp = 0;
                            dmg.charge = 0;
                            ACT_HIT(target, hitNo) = 0x14;
                        }
                        act->tp[target][hitNo] = Naibu_TpZogen(target, dmg.tp);
                        act->unk48C[target][hitNo] = SentoNaibu_ChargeZogen(target, dmg.charge);
                        act->hp[target][hitNo] = Naibu_HpZogen(target, dmg.hp);
                        if (j == 0) {
                            if (act->hp[target][hitNo] > 0) {
                                bit = 1;
                                nChar = 0;
                                nMs = 0;
                                func_00562710(target, waza, &flags);
                                val = 0;
                                do {
                                    if (flags & bit) {
                                        if (val < 21) {
                                            if (Naibu_SetMsJyotaiIjyo(target, D_0059DEF0[val]) == 1) {
                                                msList[nMs++] = val;
                                                act->unk828[target][hitNo] |= bit;
                                            }
                                        } else if (Naibu_SetCharJyotaiIjyo(target, D_0059DEF0[val]) == 1) {
                                            charList[nChar++] = val;
                                            act->unk828[target][hitNo] |= bit;
                                        }
                                    }
                                    val++;
                                    bit <<= 1;
                                } while (val < 32);
                            } else if (res & 1) {
                                ACT_HIT(target, hitNo) = 0x13;
                            } else {
                                ACT_HIT(target, hitNo) = 0x12;
                            }
                        }
                    } else {
                        /* dodged */
                        ACT_HIT(target, hitNo) = 0xF;
                        act->unk174[target][hitNo] = 10000;
                        act->unk384[target][hitNo] = 0;
                        act->unkED[target][hitNo] = 0;
                        act->hp[target][hitNo] = Naibu_GetNowHp(target);
                        act->tp[target][hitNo] = Naibu_GetNowTp(target);
                        act->unk48C[target][hitNo] = SentoNaibu_GetNowCharge(target);
                    }
                } else {
                    /* missed */
                    ACT_HIT(target, hitNo) = 0xC;
                    act->unk174[target][hitNo] = 10000;
                    act->unk384[target][hitNo] = 0;
                    act->unkED[target][hitNo] = 0;
                    act->hp[target][hitNo] = Naibu_GetNowHp(target);
                    act->tp[target][hitNo] = Naibu_GetNowTp(target);
                    act->unk48C[target][hitNo] = SentoNaibu_GetNowCharge(target);
                }
            }
        } else {
            /* the weapon cannot be used */
            user = cmd->unk0;
            act->target[0] = user;
            ACT_HIT(user, 0) = 0x1F;
            act->unk28 = -equip->unk0;
            act->unk32 = SentoNaibu_ChargeZogen(cmd->unk0, act->unk28);
            act->unk174[user][0] = 10000;
            act->unk384[user][0] = 0;
            act->unkED[user][0] = 0;
            act->hp[user][0] = Naibu_GetNowHp(user);
            act->tp[user][0] = Naibu_GetNowTp(user);
            act->unk48C[user][0] = SentoNaibu_GetNowCharge(user);
            if (Naibu_MsJyotaiChk(user, 4) == 1 || Naibu_CharJyotaiChk(user, 2) == 1) {
                act->unk68 |= 1;
            } else if (Naibu_MsJyotaiChk(user, 2) == 1) {
                act->unk68 |= 8;
            }
        }
        break;

    case 2:
        /* technique */
        waza = cmd->unkE;
        tech = &GLB_DATA->unk116D8[waza];
        if (SentoNaibu_TechShiyoChk(cmd->unk0, waza) == 0 && Naibu_CharJyotaiChk(cmd->unk0, 0) == 0) {
            if (tech->unk1A == 1) {
                if (waza == 40) {
                    total = 6;
                } else if (waza == 41) {
                    total = 12;
                } else if (waza == 42) {
                    total = 9;
                } else if (waza == 43) {
                    total = 6;
                } else if (waza == 66) {
                    total = 6;
                }
            }
            i = 0;
            if (tech->unk1B == 1 || tech->unk1B == 4 || tech->unk1B == 6 || tech->unk1B == 10) {
                if (cmd->unk1[0] < 6) {
                    for (j = 0; j < 3; j++) {
                        if (SentoNaibu_SelectTechTaishoChk(cmd->unk0, j, waza) == 0) {
                            cmd->unk1[i++] = j;
                        }
                    }
                    cmd->unk1[i] = 0xFF;
                } else {
                    for (j = 6; j < 11; j++) {
                        if (SentoNaibu_SelectTechTaishoChk(cmd->unk0, j, waza) == 0) {
                            cmd->unk1[i++] = j;
                        }
                    }
                    cmd->unk1[i] = 0xFF;
                }
            } else if (tech->unk1B == 5) {
                for (j = 0; j < 11; j++) {
                    if ((u32)(j - 3) >= 3 && SentoNaibu_SelectTechTaishoChk(cmd->unk0, j, waza) == 0) {
                        cmd->unk1[i++] = j;
                    }
                }
                cmd->unk1[i] = 0xFF;
            }
            if (i != 0) {
                num = i;
            }
            chargeNow = -1;
            nHit = 0;
            ready = 1;
            if (tech->unk1A == 1) {
                /* spread the hits of a multi-hit technique over the targets */
                for (j = 0; j < 5; j++) {
                    hitCount[j] = 0;
                }
                i = 0;
                if (num != 0) {
                    j = num - 1;
                    do {
                        if (i + 1 == num) {
                            cnt = total;
                        } else {
                            cnt = SENTO_RND(total) + 1;
                            if (total - cnt < j - i) {
                                cnt = SENTO_RND(total - (j - i)) + 1;
                            }
                            total = (u8)(total - cnt);
                        }
                        hitCount[i] = cnt;
                        i++;
                    } while (i < num);
                }
                if (num >= 2) {
                    nOrder = 0;
                    do {
                        a = SENTO_RND(num);
                        b = SENTO_RND(num);
                        if (a != b) {
                            total = hitCount[a];
                            hitCount[a] = hitCount[b];
                            hitCount[b] = total;
                            nOrder++;
                        }
                    } while (nOrder < 20);
                }
            }
            if (cmd->unk0 >= 6 && GLB_DATA->unk12FB0[this->teki[cmd->unk0 - 6].id].unk10 == 0 &&
                cmd->unkD == 2 && ((u32)(waza - 0x26) < 2 || waza == 0x43 || waza == 0x44 || waza == 0x45)) {
                cmd->unk1[0] = cmd->unk0;
            }
            for (i = 0; i < num; i++) {
                hitMax = 1;
                act->unk12[i] = hitMax;
                target = cmd->unk1[i];
                if (tech->unk1A == 1) {
                    cnt = hitCount[i];
                }
                for (hitNo = 0; hitNo < hitMax; hitNo++) {
                    dmg.charge = 0;
                    dmg.tp = 0;
                    applied = 0;
                    dmg.hp = 0;
                    if (SentoNaibu_SelectTechTaishoChk(cmd->unk0, target, waza) == -1 ||
                        Naibu_MsJyotaiChk(target, 6) == 1) {
                        /* the target is gone: look for another one */
                        if (tech->unk1B == 0 || tech->unk1B == 3) {
                            switch (tech->unk1A) {
                            case 0:
                            case 1:
                            case 2:
                            case 3:
                            case 5:
                            case 14:
                                if (waza == 0x39) {
                                    other = 11;
                                    for (j = 0; j < 11; j++) {
                                        if (order[j] != 0xFF &&
                                            SentoNaibu_SelectTechTaishoChk(cmd->unk0, order[j], waza) != -1 &&
                                            order[j] >= 6) {
                                            other = order[j];
                                            if (this->teki[target - 6].id == this->teki[other - 6].id) {
                                                break;
                                            }
                                        }
                                    }
                                    if (other != 11) {
                                        target = other;
                                    }
                                } else {
                                    for (j = 0; j < 11; j++) {
                                        if (order[j] != 0xFF &&
                                            SentoNaibu_SelectTechTaishoChk(cmd->unk0, order[j], waza) != -1) {
                                            if (target < 6) {
                                                if (order[j] < 3) {
                                                    target = order[j];
                                                    break;
                                                }
                                            } else if (order[j] >= 6) {
                                                target = order[j];
                                                break;
                                            }
                                        }
                                    }
                                }
                                break;
                            case 4:
                            case 6:
                            case 7:
                            case 8:
                            case 9:
                            case 10:
                            case 11:
                            case 12:
                                if (Naibu_MsJyotaiChk(target, 6) == 1) {
                                    for (j = 0; j < 3; j++) {
                                        if (GLB_DATA->unk116D8[waza].unk1C[j] == 0x27) {
                                            break;
                                        }
                                    }
                                    if (j >= 3) {
                                        target = cmd->unk0;
                                    }
                                } else {
                                    target = cmd->unk0;
                                }
                                break;
                            }
                        } else if (waza != 0x3A) {
                            continue;
                        }
                    }
                    act->target[nHit++] = target;
                    SentoNaibu_GetHayasa(target);
                    effect = func_005638E8(cmd->unk0, target, waza, 0);
                    if (effect == 1) {
                        flags = 0;
                        tokushu = flags;
                        kaijyo = 0;
                        skip = 0;
                        if (tech->unk1A == 14) {
                            flags = 0;
                            kaijyo = tokushu;
                            if (tech->unk1C[0] == 0x42) {
                                ACT_HIT(target, 0) = 8;
                            } else if (tech->unk1C[0] == 0x41) {
                                GLB_DATA->unk22463[GLB_DATA->unk12FB0[this->teki[target - 6].id].unk2] = 1;
                            }
                        } else {
                            if ((u8)(tech->unk1A - 7) < 2) {
                                /* healing */
                                if ((u32)(waza - 0x12) < 4 || waza == 0x34 || waza == 0x40 ||
                                    (((u16)(waza - 0x16) < 2 || waza == 0x41) && Naibu_MsJyotaiChk(target, 6) == 1)) {
                                    dmg.hp = ComonNaibu_GetTechKaihukuryo(cmd->unk0, target, waza);
                                    if (((u16)(waza - 0x16) < 2 || waza == 0x41) && Naibu_MsJyotaiChk(target, 6) == 1) {
                                        /* revived: the side's lasting effects come back */
                                        if (target < 6 && D_005EC5C8[0] != 0) {
                                            tokushu = (D_005EC5C8[0] & 1) << 9;
                                            if (D_005EC5C8[0] & 2) {
                                                tokushu |= 0x01000000;
                                            }
                                            if (D_005EC5C8[0] & 4) {
                                                tokushu |= 0x400;
                                            }
                                        } else if (target >= 6 && D_005EC5C8[1] != 0) {
                                            tokushu = (D_005EC5C8[1] & 1) << 9;
                                            if (D_005EC5C8[1] & 2) {
                                                tokushu |= 0x01000000;
                                            }
                                            if (D_005EC5C8[1] & 4) {
                                                tokushu |= 0x400;
                                            }
                                        }
                                    }
                                } else if ((u32)(waza - 0x26) < 2 || waza == 0x43 || waza == 0x44 || waza == 0x45) {
                                    if (waza == 0x26) {
                                    dmg.charge = 3;
                                    } else if (waza == 0x27) {
                                    dmg.charge = SentoNaibu_GetMaxCharge(target);
                                    } else if (waza == 0x43) {
                                    dmg.charge = 30;
                                    } else if (waza == 0x44) {
                                    dmg.charge = 50;
                                    } else if (waza == 0x45) {
                                    dmg.charge = 99;
                                    }
                                    if (target >= 6) {
                                        D_005EC5B9 |= 1 << (target - 6);
                                    }
                                }
                            } else if (tech->unk1A == 0 || tech->unk1A == 2) {
                                func_00563530(cmd->unk0, waza, (s32 *)&dmg);
                                applied = 1;
                                func_00562538(cmd->unk0, target, (s32 *)&dmg);
                                if (tech->unk1A == 2 && func_005638E8(cmd->unk0, target, waza, 1) == 0) {
                                    skip = applied;
                                }
                            } else if (tech->unk1A == 1) {
                                for (val = 0; val < cnt; val++) {
                                    func_00563530(cmd->unk0, waza, (s32 *)&dmg);
                                }
                                if (cmd->unk0 < 6) {
                                    resist = SENTO_MS(cmd->unk0).unk74;
                                } else {
                                    resist = SENTO_TEKI(cmd->unk0).unk5C;
                                }
                                if (waza == 41) {
                                if (resist & 0x4000) {
                                    dmg.hp += dmg.hp * 15 / 100;
                                } else if (resist & 0x8000) {
                                    dmg.hp += dmg.hp * 30 / 100;
                                }
                                } else if (waza == 42) {
                                if (resist & 0x10000) {
                                    dmg.hp += dmg.hp * 15 / 100;
                                } else if (resist & 0x20000) {
                                    dmg.hp += dmg.hp * 30 / 100;
                                }
                                } else if (waza == 43) {
                                if (resist & 0x40000) {
                                    dmg.hp += dmg.hp * 30 / 100;
                                }
                                }
                                applied = 1;
                                func_00562538(cmd->unk0, target, (s32 *)&dmg);
                            }
                            if (target < 6) {
                                resist = SENTO_MS(target).unk74;
                                resist2 = SENTO_MS(target).unk78;
                            } else {
                                resist = SENTO_TEKI(target).unk5C;
                                resist2 = SENTO_TEKI(target).unk60;
                            }
                            if (skip == 0) {
                                for (k = 0; k < 3 && tech->unk1C[k] != 0xFF; k++) {
                                    if (SENTO_RND(100) >= D_0059DE80[tech->unk1C[k]]) {
                                        continue;
                                    }
                                    switch (tech->unk1C[k]) {
                                    case 0x0:
                                        flags |= 0x80;
                                        break;
                                    case 0x1:
                                        flags |= 0x100;
                                        break;
                                    case 0x2:
                                        flags |= 0x200;
                                        break;
                                    case 0x3:
                                        flags |= 0x400;
                                        break;
                                    case 0x4:
                                        flags |= 0x800;
                                        break;
                                    case 0x5:
                                        flags |= 0x1000;
                                        break;
                                    case 0x6:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            flags |= 0x2000;
                                        }
                                        break;
                                    case 0x7:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            flags |= 0x4000;
                                        }
                                        break;
                                    case 0x8:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            flags |= 0x8000;
                                        }
                                        break;
                                    case 0x9:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            flags |= 0x10000;
                                        }
                                        break;
                                    case 0xA:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            flags |= 0x20000;
                                        }
                                        break;
                                    case 0xB:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            flags |= 0x40000;
                                        }
                                        break;
                                    case 0xC:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            if (resist & 1) {
                                                SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 1);
                                                if ((RND_Godo0() >> 25) < resistCnt) {
                                                    flags |= 1;
                                                }
                                            } else {
                                                flags |= 1;
                                            }
                                        }
                                        break;
                                    case 0xD:
                                    case 0xE:
                                    case 0xF:
                                    case 0x10:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            if (resist & 4) {
                                                SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 4);
                                                if ((RND_Godo0() >> 25) < resistCnt) {
                                                    flags |= 2;
                                                }
                                            } else {
                                                flags |= 2;
                                            }
                                        }
                                        break;
                                    case 0x11:
                                    case 0x12:
                                    case 0x13:
                                    case 0x14:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            if (resist & 0x10) {
                                                SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 0x10);
                                                if ((RND_Godo0() >> 25) < resistCnt) {
                                                    flags |= 4;
                                                }
                                            } else {
                                                flags |= 4;
                                            }
                                        }
                                        break;
                                    case 0x15:
                                    case 0x16:
                                    case 0x17:
                                    case 0x18:
                                    case 0x19:
                                    case 0x1A:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            if (resist & 0x40) {
                                                SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 0x40);
                                                if ((RND_Godo0() >> 25) >= resistCnt) {
                                                    break;
                                                }
                                            }
                                            if ((u8)(tech->unk1C[k] - 0x15) < 2) {
                                                flags |= 0x200000;
                                            } else if (tech->unk1C[k] == 0x17) {
                                                flags |= 0x400000;
                                            } else {
                                                flags |= 0x800000;
                                            }
                                        }
                                        break;
                                    case 0x1B:
                                    case 0x1C:
                                        if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                            if (resist & 0x100) {
                                                SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 0x100);
                                                if ((RND_Godo0() >> 25) >= resistCnt) {
                                                    break;
                                                }
                                            }
                                            flags |= (Naibu_CharJyotaiChk(target, 4) == 1) ? 0x01000000 : 0x02000000;
                                        }
                                        break;
                                    case 0x1D:
                                        flags |= 0x08000000;
                                        break;
                                    case 0x1E:
                                        flags |= 0x10000000;
                                        break;
                                    case 0x1F:
                                        flags |= 0x04000000;
                                        break;
                                    case 0x20:
                                        flags |= 8;
                                        break;
                                    case 0x21:
                                        flags |= 0x10;
                                        break;
                                    case 0x22:
                                        flags |= 0x20;
                                        break;
                                    case 0x23:
                                        flags |= 0x20000000;
                                        break;
                                    case 0x24:
                                        kaijyo |= 1;
                                        break;
                                    case 0x25:
                                        kaijyo |= 2;
                                        break;
                                    case 0x26:
                                        kaijyo |= 4;
                                        break;
                                    case 0x27:
                                        kaijyo |= 0x40;
                                        break;
                                    case 0x28:
                                        kaijyo |= 0x100000;
                                        break;
                                    case 0x29:
                                        kaijyo |= 0x200000;
                                        break;
                                    case 0x2A:
                                        kaijyo |= 0x400000;
                                        break;
                                    case 0x2B:
                                        kaijyo |= 0x800000;
                                        break;
                                    case 0x2C:
                                        if (Naibu_CharJyotaiChk(target, 5) == 1) {
                                            kaijyo |= 0x01000000;
                                        } else {
                                            kaijyo |= 0x02000000;
                                        }
                                        break;
                                    case 0x2D:
                                        kaijyo |= 0x40000000;
                                        break;
                                    case 0x2E:
                                        kaijyo |= 0x03E00000;
                                        break;
                                    case 0x2F:
                                        kaijyo |= 0x20001FB8;
                                        break;
                                    case 0x30:
                                        tokushu |= 1;
                                        break;
                                    case 0x31:
                                        tokushu |= 2;
                                        break;
                                    case 0x32:
                                        tokushu |= 4;
                                        break;
                                    case 0x33:
                                        tokushu |= 8;
                                        break;
                                    case 0x34:
                                        tokushu |= 0x10;
                                        break;
                                    case 0x35:
                                        tokushu |= 0x20;
                                        break;
                                    case 0x36:
                                        tokushu |= 0x40;
                                        break;
                                    case 0x37:
                                        tokushu |= 0x01000000;
                                        if (cmd->unk0 < 6) {
                                            D_005EC5C8[0] |= 2;
                                        } else {
                                            D_005EC5C8[1] |= 2;
                                        }
                                        break;
                                    case 0x38:
                                        tokushu |= 0x100;
                                        break;
                                    case 0x39:
                                        tokushu |= 0x200;
                                        if (cmd->unk0 < 6) {
                                            D_005EC5C8[0] |= 1;
                                        } else {
                                            D_005EC5C8[1] |= 1;
                                        }
                                        break;
                                    case 0x3A:
                                        tokushu |= 0x400;
                                        if (cmd->unk0 < 6) {
                                            D_005EC5C8[0] |= 4;
                                        } else {
                                            D_005EC5C8[1] |= 4;
                                        }
                                        break;
                                    case 0x3B:
                                        tokushu |= 0x800;
                                        break;
                                    case 0x3C:
                                        tokushu |= 0x1000;
                                        break;
                                    case 0x3D:
                                        tokushu |= 0x2000;
                                        break;
                                    case 0x3E:
                                        tokushu |= 0x4000;
                                        break;
                                    case 0x3F:
                                        tokushu |= 0x8000;
                                        break;
                                    case 0x40:
                                        tokushu |= 0x10000;
                                        break;
                                    case 0x41:
                                        tokushu |= 0x20000;
                                        break;
                                    case 0x42:
                                        tokushu |= 0x40000;
                                        break;
                                    }
                                }
                            } else {
                                flags = 0;
                                tokushu = 0;
                                kaijyo = 0;
                            }
                        }
                        if ((resist2 & 0x2000) && dmg.hp < 0) {
                            dmg.hp = 0;
                        }
                        act->unk174[target][hitNo] = dmg.hp;
                        act->unk384[target][hitNo] = dmg.tp;
                        act->unkED[target][hitNo] = dmg.charge;
                        act->tp[target][hitNo] = Naibu_TpZogen(target, dmg.tp);
                        if (dmg.charge >= 11) {
                            SentoNaibu_SetMaxCharge(target, dmg.charge);
                        }
                        if (cmd->unk0 == target) {
                            chargeNow = SentoNaibu_GetNowCharge(target);
                            if (dmg.charge <= 0) {
                                chargeNew = chargeNow - 1 + dmg.charge;
                                act->unk48C[target][hitNo] = SentoNaibu_ChargeZogen(target, chargeNew - chargeNow);
                            } else {
                                act->unk48C[target][hitNo] = SentoNaibu_ChargeZogen(target, dmg.charge);
                                chargeNow = dmg.charge + 1;
                            }
                        } else {
                            act->unk48C[target][hitNo] = SentoNaibu_ChargeZogen(target, dmg.charge);
                        }
                        act->hp[target][hitNo] = Naibu_HpZogen(target, dmg.hp);
                        if (act->hp[target][hitNo] > 0) {
                            bit = 1;
                            nChar = 0;
                            nMs = 0;
                            val = 0;
                            do {
                                if (flags & bit) {
                                    if (val < 21) {
                                        s32 set = Naibu_SetMsJyotaiIjyo(target, D_0059DEF0[val]);
                                        if (set == 1) {
                                            msList[nMs++] = val;
                                            act->unk828[target][hitNo] |= bit;
                                            if ((waza >= 0x1B && waza <= 0x1D) && act->unk174[target][hitNo] != 0) {
                                                act->unk174[target][hitNo] = 0;
                                            }
                                        } else if (set == 2) {
                                            if (val < 7) {
                                                if (dmg.hp == 0) {
                                                    act->unk174[target][hitNo] = 15000;
                                                }
                                            } else {
                                                act->unk174[target][hitNo] = 20000;
                                            }
                                            if ((waza >= 0x1B && waza <= 0x1D) && (act->unkA38[target][hitNo] & 0x38)) {
                                                act->unk174[target][hitNo] = 0;
                                            }
                                        } else if (set == 3) {
                                            if (applied == 0) {
                                                if (val == 7 || val == 9 || val == 11 || val == 13 || val == 15 || val == 17) {
                                                    if (Naibu_MsJyotaiChk(target, D_0059DEF0[val + 1]) == 1) {
                                                        act->unk174[target][hitNo] = 20000;
                                                    } else {
                                                        act->unk174[target][hitNo] = 25000;
                                                    }
                                                } else {
                                                    act->unk174[target][hitNo] = 25000;
                                                }
                                            }
                                            if ((waza >= 0x1B && waza <= 0x1D) && (act->unkA38[target][hitNo] & 0x38)) {
                                                act->unk174[target][hitNo] = 0;
                                            }
                                        }
                                    } else {
                                        s32 set = Naibu_SetCharJyotaiIjyo(target, D_0059DEF0[val]);
                                        if (set == 1) {
                                            charList[nChar++] = val;
                                            act->unk828[target][hitNo] |= bit;
                                        } else if (set == 2) {
                                            act->unk174[target][hitNo] = 20000;
                                        } else if (set == 3 && applied == 0) {
                                            act->unk174[target][hitNo] = 25000;
                                        }
                                    }
                                }
                                if (kaijyo & bit) {
                                    if (val < 21) {
                                        if (Naibu_SetMsJyotaiKaijyo(target, D_0059DF18[val]) == 1) {
                                            msList[nMs++] = val | 0x80;
                                            act->unkA38[target][hitNo] |= bit;
                                            if ((waza >= 0x1B && waza <= 0x1D) && act->unk174[target][hitNo] != 0) {
                                                act->unk174[target][hitNo] = 0;
                                            }
                                        } else if ((waza >= 0x1B && waza <= 0x1D) && (act->unk828[target][hitNo] & 0x38)) {
                                            act->unk174[target][hitNo] = 0;
                                        } else {
                                            act->unk174[target][hitNo] = 10000;
                                        }
                                    } else if (Naibu_SetCharJyotaiKaijyo(target, D_0059DF18[val]) == 1) {
                                        charList[nChar++] = val | 0x80;
                                        act->unkA38[target][hitNo] |= bit;
                                    } else if (waza == 0x32 && (act->unk828[target][hitNo] & 0x20000000)) {
                                        act->unk174[target][hitNo] = 0;
                                    } else if (act->unk174[target][hitNo] == 0) {
                                        act->unk174[target][hitNo] = 10000;
                                    }
                                }
                                val++;
                                bit <<= 1;
                            } while (val < 32);
                            if (act->unk174[target][hitNo] == 10000 &&
                                (act->unk828[target][hitNo] != 0 || act->unkA38[target][hitNo] != 0)) {
                                act->unk174[target][hitNo] = 0;
                            }
                            bit = 1;
                            val = 0;
                            do {
                                if (tokushu & bit) {
                                    SentoNaibu_SetSentoTokushu(target, val);
                                }
                                val++;
                                bit <<= 1;
                            } while (val < 25);
                            switch (tech->unk1A) {
                            case 0:
                            case 1:
                            case 2:
                                if (dmg.hp < 0) {
                                    ACT_HIT(target, hitNo) = 0x15;
                                }
                                break;
                            case 3:
                            case 5:
                                if (act->unk828[target][hitNo] != 0) {
                                    ACT_HIT(target, hitNo) = 0x15;
                                    break;
                                }
                                ACT_HIT(target, hitNo) = 0xC;
                                if (act->unk174[target][hitNo] != 15000 && act->unk174[target][hitNo] != 20000 &&
                                    act->unk174[target][hitNo] != 25000) {
                                    act->unk174[target][hitNo] = 10000;
                                }
                                act->unk384[target][hitNo] = 0;
                                act->unkED[target][hitNo] = 0;
                                act->hp[target][hitNo] = Naibu_GetNowHp(target);
                                act->tp[target][hitNo] = Naibu_GetNowTp(target);
                                act->unk48C[target][hitNo] = SentoNaibu_GetNowCharge(target);
                                break;
                            case 4:
                            case 6:
                            case 11:
                            case 12:
                            case 13:
                                ACT_HIT(target, hitNo) = 0x18;
                                break;
                            case 7:
                            case 8:
                            case 9:
                            case 10:
                                ACT_HIT(target, hitNo) = 0x17;
                                break;
                            case 14:
                            case 15:
                            case 16:
                            case 17:
                                break;
                            }
                        } else {
                            ACT_HIT(target, hitNo) = 0x16;
                        }
                    } else {
                        /* missed */
                        ACT_HIT(target, hitNo) = 0xC;
                        act->unk174[target][hitNo] = 10000;
                        act->unk384[target][hitNo] = 0;
                        act->unkED[target][hitNo] = 0;
                        act->hp[target][hitNo] = Naibu_GetNowHp(target);
                        act->tp[target][hitNo] = Naibu_GetNowTp(target);
                        act->unk48C[target][hitNo] = SentoNaibu_GetNowCharge(target);
                    }
                }
            }
            act->unk30 = -tech->unk18;
            act->unk38 = Naibu_TpZogen(cmd->unk0, act->unk30);
            act->unk28 = -1;
            if (chargeNow >= 0) {
                act->unk32 = chargeNow - 1;
            } else {
                act->unk32 = SentoNaibu_ChargeZogen(cmd->unk0, -1);
            }
            act->unk2C = 0;
            act->unk34 = Naibu_GetNowHp(cmd->unk0);
        } else {
            /* the technique cannot be used */
            user = cmd->unk0;
            act->target[0] = user;
            ACT_HIT(user, 0) = 0x1F;
            act->unk30 = -tech->unk18;
            act->unk38 = Naibu_TpZogen(cmd->unk0, act->unk30);
            act->unk28 = -1;
            act->unk32 = SentoNaibu_ChargeZogen(cmd->unk0, -1);
            act->unk174[user][0] = 10000;
            act->unk384[user][0] = 0;
            act->unkED[user][0] = 0;
            act->hp[user][0] = Naibu_GetNowHp(user);
            act->tp[user][0] = Naibu_GetNowTp(user);
            act->unk48C[user][0] = SentoNaibu_GetNowCharge(user);
            if (Naibu_MsJyotaiChk(user, 4) == 1 || Naibu_CharJyotaiChk(user, 2) == 1) {
                act->unk68 |= 1;
            } else if (Naibu_CharJyotaiChk(user, 0) == 1) {
                act->unk68 |= 4;
            }
        }
        break;

    case 3:
        /* charge attack */
        waza = cmd->unkE;
        chg = &GLB_DATA->unk12024[waza];
        if (SentoNaibu_ChargeShiyoChk(cmd->unk0, waza) == 0 && Naibu_MsJyotaiChk(cmd->unk0, 2) != 1) {
            ready = 1;
            i = 0;
            if (chg->unk1B == 1 || chg->unk1B == 4 || chg->unk1B == 6 || chg->unk1B == 10) {
                if (cmd->unk1[0] < 6) {
                    for (j = 0; j < 3; j++) {
                        if (SentoNaibu_SelectChargeTaishoChk(cmd->unk0, j, waza) == 0) {
                            cmd->unk1[i++] = j;
                        }
                    }
                    cmd->unk1[i] = 0xFF;
                } else {
                    for (j = 6; j < 11; j++) {
                        if (SentoNaibu_SelectChargeTaishoChk(cmd->unk0, j, waza) == 0) {
                            cmd->unk1[i++] = j;
                        }
                    }
                    cmd->unk1[i] = 0xFF;
                }
            } else if (chg->unk1B == 5) {
                for (j = 0; j < 11; j++) {
                    if (SentoNaibu_SelectChargeTaishoChk(cmd->unk0, j, waza) == 0) {
                        cmd->unk1[i++] = j;
                    }
                    cmd->unk1[i] = 0xFF;
                }
            }
            if (i != 0) {
                num = i;
            }
            nHit = 0;
            SK_WeaponTypeSet(cmd->unk0, weapons);
            countered = 0;
            for (i = 0; i < num; i++) {
                hitMax = 1;
                act->unk12[i] = hitMax;
                target = cmd->unk1[i];
                if (SK_ChargeTypeCheck(waza, cmd->unk10, 1) == 1 && chg->unk1A != 5) {
                    /* a melee charge is taken by a covering unit unless the side can counter */
                    start = 0;
                    if (target < 6) {
                        end = 3;
                    } else {
                        start = 6;
                        end = 11;
                    }
                    for (j = start; j < end; j++) {
                        if (SentoNaibu_SentoTokushuChk(j, 6) > 0) {
                            break;
                        }
                    }
                    if (j == end) {
                        for (j = start; j < end; j++) {
                            if (SentoNaibu_SentoTokushuChk(j, 4) > 0 && Naibu_MsJyotaiChk(j, 6) == 0) {
                                target = j;
                                if (target < 6) {
                                    D_005EC5C0[0] = 1;
                                } else {
                                    D_005EC5C0[1] = 1;
                                }
                                break;
                            }
                        }
                    }
                }
                for (hitNo = 0; hitNo < hitMax; hitNo++) {
                    dmg.charge = 0;
                    dmg.tp = 0;
                    dmg.hp = 0;
                    if (SentoNaibu_SelectChargeTaishoChk(cmd->unk0, target, waza) == -1) {
                        if (chg->unk1B != 0 && chg->unk1B != 3) {
                            continue;
                        }
                        for (j = 0; j < 11; j++) {
                            if (order[j] != 0xFF && SentoNaibu_SelectChargeTaishoChk(cmd->unk0, order[j], waza) != -1) {
                                if (target < 6) {
                                    if (order[j] < 3) {
                                        target = order[j];
                                        break;
                                    }
                                } else if (order[j] >= 6) {
                                    target = order[j];
                                    break;
                                }
                            }
                        }
                        if (j == 11) {
                            target = cmd->unk0;
                        }
                    }
                    act->target[nHit++] = target;
                    targetHayasa = SentoNaibu_GetHayasa(target);
                    tokushu = 0;
                    flags = 0;
                    kaijyo = 0;
                    if (chg->unk1A == 6) {
                        /* a combination: one swing per weapon slot of the table */
                        if (waza < 0x31) {
                            first = D_0059DF40[waza - 0x2B];
                            last = D_0059DF40[waza - 0x2A];
                        } else {
                            first = D_0059DF40[D_0059DE20[waza - 0x31] - 0x2B];
                            last = D_0059DF40[D_0059DE20[waza - 0x31] - 0x2A];
                        }
                    } else {
                        first = 0;
                        last = 1;
                    }
                    nGuard = 0;
                    nMiss = 0;
                    nNoHit = 0;
                    nSwing = last - first;
                    swing = 0;
                    crit = 0;
                    for (; first < last; first++, swing++) {
                        if (chg->unk1A == 6) {
                            weapon = weapons[D_0059DF48[first]];
                            if (weapon == 9 || weapon == 0xFFFF) {
                                continue;
                            }
                        } else {
                            weapon = cmd->unk10;
                        }
                        if (swing == 0) {
                            user = cmd->unk0;
                            if (SK_ChargeTypeCheck(waza, weapon, 1) == 1 && chg->unk1A != 5) {
                                start = 0;
                                if (target < 6) {
                                    end = 3;
                                } else {
                                    start = 6;
                                    end = 11;
                                }
                                for (j = start; j < end; j++) {
                                    if (SentoNaibu_SentoTokushuChk(j, 6) > 0) {
                                    if (Naibu_MsJyotaiChk(j, 4) == 0 &&
                                        Naibu_MsJyotaiChk(j, 2) == 0 && Naibu_MsJyotaiChk(j, 6) == 0 &&
                                        Naibu_CharJyotaiChk(j, 2) == 0 && Naibu_CharJyotaiChk(j, 1) == 0) {
                                        act->unk1D[hitNo] = j;
                                        act->unk174[j][hitNo] = 0;
                                        act->unkED[j][hitNo] = 0;
                                        act->hp[j][hitNo] = Naibu_GetNowHp(j);
                                        act->tp[j][hitNo] = Naibu_GetNowTp(j);
                                        act->unk48C[j][hitNo] = SentoNaibu_GetNowCharge(j);
                                        ACT_HIT(j, hitNo) = 0x1C;
                                        if (func_00564268(user) == 1) {
                                            val = 1;
                                        } else {
                                            val = 0;
                                        }
                                        if (val == 0) {
                                            if (func_005642C8(user, skCounterShotWeapon[j]) == 1) {
                                                val = 1;
                                            } else {
                                                val = 0;
                                            }
                                        }
                                        if (val == 0) {
                                            if (func_005643C0(user, skCounterShotWeapon[j]) == 1) {
                                                val = 1;
                                            } else {
                                                val = 0;
                                            }
                                        }
                                        if (val == 0) {
                                            res = func_005621A0(j, user, skCounterShotWeapon[j], (s32 *)&dmg, 0);
                                            if (res & 2) {
                                                flags |= (Naibu_CharJyotaiChk(user, 4) == 1) ? 0x01000000 : 0x02000000;
                                            }
                                            act->unk2C = 0;
                                            act->unk34 = Naibu_GetNowHp(user);
                                            act->unk30 = 0;
                                            act->unk38 = Naibu_GetNowTp(user);
                                            act->unk10 = weapon;
                                            func_00562538(j, user, (s32 *)&dmg);
                                            act->unk174[user][hitNo] = dmg.hp;
                                            act->unk384[user][hitNo] = dmg.tp;
                                            act->unkED[user][hitNo] = dmg.charge;
                                            if (res & 1) {
                                                ACT_HIT(user, hitNo) = 0xE;
                                            } else {
                                                ACT_HIT(user, hitNo) = 0xD;
                                            }
                                            bit = 1;
                                            nChar = 0;
                                            nMs = 0;
                                            func_00562710(user, skCounterShotWeapon[j], &flags);
                                            val = 0;
                                            do {
                                                if (flags & bit) {
                                                    if (val < 21) {
                                                        if (Naibu_SetMsJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                                            msList[nMs++] = val;
                                                            act->unk828[user][hitNo] |= bit;
                                                        }
                                                    } else if (Naibu_SetCharJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                                        charList[nChar++] = val;
                                                        act->unk828[user][hitNo] |= bit;
                                                    }
                                                }
                                                val++;
                                                bit <<= 1;
                                            } while (val < 32);
                                        } else {
                                            dmg.hp = 0;
                                            act->unk174[user][hitNo] = 0;
                                            act->unk384[user][hitNo] = 0;
                                            dmg.tp = 0;
                                            dmg.charge = 0;
                                            act->unkED[user][hitNo] = 0;
                                            ACT_HIT(user, hitNo) = 0x14;
                                        }
                                        act->tp[user][hitNo] = Naibu_TpZogen(user, dmg.tp);
                                        act->unk48C[user][hitNo] = SentoNaibu_ChargeZogen(user, dmg.charge);
                                        if ((act->hp[user][hitNo] = Naibu_HpZogen(user, dmg.hp)) <= 0) {
                                            if (res & 1) {
                                                ACT_HIT(user, hitNo) = 0x13;
                                            } else {
                                                ACT_HIT(user, hitNo) = 0x12;
                                            }
                                        }
                                        hitNo++;
                                    }
                                        break;
                                    }
                                }
                            } else if (SK_ChargeTypeCheck(waza, weapon, 2) == 1) {
                                start = 0;
                                if (target < 6) {
                                    end = 3;
                                } else {
                                    start = 6;
                                    end = 11;
                                }
                                for (j = start; j < end; j++) {
                                    if (SentoNaibu_SentoTokushuChk(j, 7) > 0) {
                                    if (Naibu_MsJyotaiChk(j, 4) == 0 &&
                                        Naibu_MsJyotaiChk(j, 2) == 0 && Naibu_MsJyotaiChk(j, 6) == 0 &&
                                        Naibu_CharJyotaiChk(j, 2) == 0 && Naibu_CharJyotaiChk(j, 1) == 0) {
                                        act->unk1D[hitNo] = j;
                                        act->unk174[j][hitNo] = 0;
                                        act->unkED[j][hitNo] = 0;
                                        act->hp[j][hitNo] = Naibu_GetNowHp(j);
                                        act->tp[j][hitNo] = Naibu_GetNowTp(j);
                                        act->unk48C[j][hitNo] = SentoNaibu_GetNowCharge(j);
                                        ACT_HIT(j, hitNo) = 0x1D;
                                        if (func_00564268(user) == 1) {
                                            val = 1;
                                        } else {
                                            val = 0;
                                        }
                                        if (val == 0) {
                                            if (func_005642C8(user, skCounterShotWeapon[j]) == 1) {
                                                val = 1;
                                            } else {
                                                val = 0;
                                            }
                                        }
                                        if (val == 0) {
                                            if (func_005643C0(user, skCounterShotWeapon[j]) == 1) {
                                                val = 1;
                                            } else {
                                                val = 0;
                                            }
                                        }
                                        if (val == 0) {
                                            res = func_005621A0(j, user, skCounterShotWeapon[j], (s32 *)&dmg, 0);
                                            if (res & 2) {
                                                flags |= (Naibu_CharJyotaiChk(user, 4) == 1) ? 0x01000000 : 0x02000000;
                                            }
                                            act->unk2C = 0;
                                            act->unk34 = Naibu_GetNowHp(user);
                                            act->unk30 = 0;
                                            act->unk38 = Naibu_GetNowTp(user);
                                            act->unk10 = weapon;
                                            func_00562538(j, user, (s32 *)&dmg);
                                            act->unk174[user][hitNo] = dmg.hp;
                                            act->unk384[user][hitNo] = dmg.tp;
                                            act->unkED[user][hitNo] = dmg.charge;
                                            if (res & 1) {
                                                ACT_HIT(user, hitNo) = 0xE;
                                            } else {
                                                ACT_HIT(user, hitNo) = 0xD;
                                            }
                                            bit = 1;
                                            nChar = 0;
                                            nMs = 0;
                                            func_00562710(user, skCounterShotWeapon[j], &flags);
                                            val = 0;
                                            do {
                                                if (flags & bit) {
                                                    if (val < 21) {
                                                        if (Naibu_SetMsJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                                            msList[nMs++] = val;
                                                            act->unk828[user][hitNo] |= bit;
                                                        }
                                                    } else if (Naibu_SetCharJyotaiIjyo(user, D_0059DEF0[val]) == 1) {
                                                        charList[nChar++] = val;
                                                        act->unk828[user][hitNo] |= bit;
                                                    }
                                                }
                                                val++;
                                                bit <<= 1;
                                            } while (val < 32);
                                        } else {
                                            dmg.hp = 0;
                                            act->unk174[user][hitNo] = 0;
                                            act->unk384[user][hitNo] = 0;
                                            dmg.tp = 0;
                                            dmg.charge = 0;
                                            act->unkED[user][hitNo] = 0;
                                            ACT_HIT(user, hitNo) = 0x14;
                                        }
                                        act->tp[user][hitNo] = Naibu_TpZogen(user, dmg.tp);
                                        act->unk48C[user][hitNo] = SentoNaibu_ChargeZogen(user, dmg.charge);
                                        if ((act->hp[user][hitNo] = Naibu_HpZogen(user, dmg.hp)) <= 0) {
                                            if (res & 1) {
                                                ACT_HIT(user, hitNo) = 0x13;
                                            } else {
                                                ACT_HIT(user, hitNo) = 0x12;
                                            }
                                        }
                                        hitNo++;
                                    }
                                        break;
                                    }
                                }
                            }
                            if (ACT_HIT(user, 0) != 0xFF || ACT_HIT(target, 0) != 0xFF) {
                                countered = 1;
                                break;
                            }
                        }
                        if (func_00563C90(cmd->unk0, target, waza, weapon) == 1) {
                        if (chg->unk20 == 0 || chg->unk20 == 4 || Naibu_MsJyotaiChk(target, 4) == 1 ||
                            Naibu_CharJyotaiChk(target, 2) == 1) {
                            miss = 0;
                        } else {
                            miss = (targetHayasa / hayasa) * 10 - 10;
                            if (miss < 0) {
                                miss = 0;
                            }
                            if (miss > 50) {
                                miss = 50;
                            }
                        }
                        if (SENTO_RND(100) >= miss) {
                        val = 0;
                        if (waza != 0x21 && waza != 0x1D && waza != 0x1F) {
                            if (func_005641F8(target) == 1 && SK_ChargeTypeCheck(waza, weapon, 1) == 1) {
                                val = 1;
                            }
                            if (val == 0) {
                                if (func_00564268(target) == 1 && SK_ChargeTypeCheck(waza, weapon, 2) == 1) {
                                    val = 1;
                                }
                                if (val == 0) {
                                    if (func_005642C8(target, weapon) == 1 && func_00562130(weapon) == 1 &&
                                        SK_ChargeTypeCheck(waza, weapon, 4) == 1) {
                                        val = 1;
                                    }
                                    if (val == 0) {
                                        if (func_005643C0(target, weapon) == 1 && func_00562130(weapon) == 1 &&
                                            SK_ChargeTypeCheck(waza, weapon, 4) == 0) {
                                            val = 1;
                                        }
                                    }
                                }
                            }
                        }
                        if (val == 0) {
                        res = func_00563E08(cmd->unk0, target, waza, weapon, swing, (s32 *)&dmg);
                        if (waza != 0x21 && waza != 0x1D && waza != 0x1F && (res & 2)) {
                            flags |= (Naibu_CharJyotaiChk(target, 4) == 1) ? 0x01000000 : 0x02000000;
                        }
                        if (res & 1) {
                            crit = 1;
                        }
                        if (SK_ChargeTypeCheck(waza, cmd->unk10, 1) == 1 && SentoNaibu_SentoTokushuChk(target, 4) > 0) {
                            dmg.hp /= 2;
                            dmg.tp /= 2;
                            dmg.charge /= 2;
                        }
                        if (target < 6) {
                            resist = SENTO_MS(target).unk74;
                            resist2 = SENTO_MS(target).unk78;
                        } else {
                            resist = SENTO_TEKI(target).unk5C;
                            resist2 = SENTO_TEKI(target).unk60;
                        }
                        for (k = 0; k < 3 && chg->unk1C[k] != 0xFF; k++) {
                            if (SENTO_RND(100) >= D_0059DE80[chg->unk1C[k]]) {
                                continue;
                            }
                            switch (chg->unk1C[k]) {
                            case 0x0:
                                flags |= 0x80;
                                break;
                            case 0x1:
                                flags |= 0x100;
                                break;
                            case 0x2:
                                flags |= 0x200;
                                break;
                            case 0x3:
                                flags |= 0x400;
                                break;
                            case 0x4:
                                flags |= 0x800;
                                break;
                            case 0x5:
                                flags |= 0x1000;
                                break;
                            case 0x6:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0 && (target < 6 || !(resist2 & 9)) &&
                                    SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x2000;
                                }
                                break;
                            case 0x7:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0 && (target < 6 || !(resist2 & 9)) &&
                                    SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x4000;
                                }
                                break;
                            case 0x8:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0 && (target < 6 || !(resist2 & 0xA)) &&
                                    SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x8000;
                                }
                                break;
                            case 0x9:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0 && (target < 6 || !(resist2 & 0xA)) &&
                                    SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x10000;
                                }
                                break;
                            case 0xA:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0 && (target < 6 || !(resist2 & 0xC)) &&
                                    SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x20000;
                                }
                                break;
                            case 0xB:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0 && (target < 6 || !(resist2 & 0xC)) &&
                                    SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x40000;
                                }
                                break;
                            case 0xC:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                    if (resist & 1) {
                                        SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 1);
                                        if ((RND_Godo0() >> 25) < resistCnt) {
                                            flags |= 1;
                                        }
                                    } else {
                                        flags |= 1;
                                    }
                                }
                                break;
                            case 0xD:
                            case 0xE:
                            case 0xF:
                            case 0x10:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                    if (resist & 4) {
                                        SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 4);
                                        if ((RND_Godo0() >> 25) < resistCnt) {
                                            flags |= 2;
                                        }
                                    } else {
                                        flags |= 2;
                                    }
                                }
                                break;
                            case 0x11:
                            case 0x12:
                            case 0x13:
                            case 0x14:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                    if (resist & 0x10) {
                                        SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 0x10);
                                        if ((RND_Godo0() >> 25) < resistCnt) {
                                            flags |= 4;
                                        }
                                    } else {
                                        flags |= 4;
                                    }
                                }
                                break;
                            case 0x15:
                            case 0x16:
                            case 0x17:
                            case 0x18:
                            case 0x19:
                            case 0x1A:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                    if (resist & 0x40) {
                                        SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 0x40);
                                        if ((RND_Godo0() >> 25) >= resistCnt) {
                                            break;
                                        }
                                    }
                                    if ((u8)(chg->unk1C[k] - 0x15) < 2) {
                                        flags |= 0x200000;
                                    } else if (chg->unk1C[k] == 0x17) {
                                        flags |= 0x400000;
                                    } else {
                                        flags |= 0x800000;
                                    }
                                }
                                break;
                            case 0x1B:
                            case 0x1C:
                                if (SentoNaibu_SentoTokushuChk(target, 0xE) <= 0) {
                                    if (resist & 0x100) {
                                        SENTO_RESIST_CHANCE(resistCnt, target < 6, target, 0x100);
                                        if ((RND_Godo0() >> 25) >= resistCnt) {
                                            break;
                                        }
                                    }
                                    flags |= (Naibu_CharJyotaiChk(target, 4) == 1) ? 0x01000000 : 0x02000000;
                                }
                                break;
                            case 0x1D:
                                if (SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x08000000;
                                }
                                break;
                            case 0x1E:
                                if (SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x10000000;
                                }
                                break;
                            case 0x1F:
                                if (SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x04000000;
                                }
                                break;
                            case 0x20:
                                if (SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 8;
                                }
                                break;
                            case 0x21:
                                if (SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x10;
                                }
                                break;
                            case 0x22:
                                if (SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x20;
                                }
                                break;
                            case 0x23:
                                if (SentoNaibu_SentoTokushuChk(target, 0xC) <= 0) {
                                    flags |= 0x20000000;
                                }
                                break;
                            case 0x24:
                                kaijyo |= 1;
                                break;
                            case 0x25:
                                kaijyo |= 2;
                                break;
                            case 0x26:
                                kaijyo |= 4;
                                break;
                            case 0x27:
                                kaijyo |= 0x40;
                                break;
                            case 0x28:
                                kaijyo |= 0x100000;
                                break;
                            case 0x29:
                                kaijyo |= 0x200000;
                                break;
                            case 0x2A:
                                kaijyo |= 0x400000;
                                break;
                            case 0x2B:
                                kaijyo |= 0x800000;
                                break;
                            case 0x2C:
                                if (Naibu_CharJyotaiChk(target, 5) == 1) {
                                    kaijyo |= 0x01000000;
                                } else {
                                    kaijyo |= 0x02000000;
                                }
                                break;
                            case 0x2D:
                                kaijyo |= 0x40000000;
                                break;
                            case 0x2E:
                                kaijyo |= 0x03E00000;
                                break;
                            case 0x2F:
                                kaijyo |= 0x20001FB8;
                                break;
                            case 0x30:
                                if (!(tokushu & 0xE0)) {
                                    tokushu |= 1;
                                }
                                break;
                            case 0x31:
                                if (!(tokushu & 0xE0)) {
                                    tokushu |= 2;
                                }
                                break;
                            case 0x32:
                                if (!(tokushu & 0xE0)) {
                                    tokushu |= 4;
                                }
                                break;
                            case 0x33:
                                if (!(tokushu & 0xE0)) {
                                    tokushu |= 8;
                                }
                                break;
                            case 0x34:
                                tokushu |= 0x10;
                                break;
                            case 0x35:
                                tokushu |= 0x20;
                                break;
                            case 0x36:
                                if (chg->unk1C[k + 1] == 0x30) {
                                    tokushu |= 0x40;
                                } else if (chg->unk1C[k + 1] == 0x31) {
                                    tokushu |= 0x80;
                                }
                                break;
                            case 0x37:
                                tokushu |= 0x01000000;
                                if (cmd->unk0 < 6) {
                                    D_005EC5C8[0] |= 2;
                                } else {
                                    D_005EC5C8[1] |= 2;
                                }
                                break;
                            case 0x39:
                                tokushu |= 0x200;
                                if (cmd->unk0 < 6) {
                                    D_005EC5C8[0] |= 1;
                                } else {
                                    D_005EC5C8[1] |= 1;
                                }
                                break;
                            case 0x3A:
                                tokushu |= 0x400;
                                if (cmd->unk0 < 6) {
                                    D_005EC5C8[0] |= 4;
                                } else {
                                    D_005EC5C8[1] |= 4;
                                }
                                break;
                            case 0x3B:
                                tokushu |= 0x800;
                                break;
                            case 0x3C:
                                tokushu |= 0x1000;
                                break;
                            case 0x3D:
                                tokushu |= 0x2000;
                                break;
                            case 0x3E:
                                tokushu |= 0x4000;
                                break;
                            case 0x3F:
                                tokushu |= 0x8000;
                                break;
                            case 0x40:
                                tokushu |= 0x10000;
                                break;
                            case 0x41:
                                tokushu |= 0x20000;
                                break;
                            case 0x42:
                                tokushu |= 0x40000;
                                break;
                            }
                        }
                        } else {
                            nGuard++;
                        }
                        } else {
                            nMiss++;
                        }
                        } else {
                            nNoHit++;
                        }
                    }
                    if (countered == 1) {
                        break;
                    }
                    func_00562538(cmd->unk0, target, (s32 *)&dmg);
                    if (nSwing == nNoHit) {
                        act->unk174[target][hitNo] = 10000;
                    } else if (nSwing == nMiss) {
                        act->unk174[target][hitNo] = 10000;
                    } else if (nSwing == nGuard) {
                        act->unk174[target][hitNo] = 25000;
                    } else {
                        act->unk174[target][hitNo] = dmg.hp;
                    }
                    act->unk384[target][hitNo] = dmg.tp;
                    act->unkED[target][hitNo] = dmg.charge;
                    if (dmg.hp < 0) {
                        if (crit == 1) {
                            ACT_HIT(target, hitNo) = 0xE;
                        } else {
                            ACT_HIT(target, hitNo) = 0xD;
                        }
                    }
                    act->tp[target][hitNo] = Naibu_TpZogen(target, dmg.tp);
                    act->unk48C[target][hitNo] = SentoNaibu_ChargeZogen(target, dmg.charge);
                    act->hp[target][hitNo] = Naibu_HpZogen(target, dmg.hp);
                    if (waza == 0x21 || waza == 0x1D || waza == 0x1F) {
                        skCounterShotWeapon[act->unit] = act->unk10;
                    }
                    if (act->unk174[target][hitNo] != 10000 && act->unk174[target][hitNo] != 25000) {
                        if (waza != 0xF && waza != 0x21 && waza != 0x1D && waza != 0x1F && waza != 0x2A &&
                            waza != 0x5B) {
                            func_00562710(target, act->unk10, &flags);
                        }
                        if (act->hp[target][hitNo] > 0) {
                            bit = 1;
                            nChar = 0;
                            nMs = 0;
                            val = 0;
                            do {
                                if (flags & bit) {
                                    if (val < 21) {
                                        if (Naibu_SetMsJyotaiIjyo(target, D_0059DEF0[val]) == 1) {
                                            msList[nMs++] = val;
                                            act->unk828[target][hitNo] |= bit;
                                        }
                                    } else if (Naibu_SetCharJyotaiIjyo(target, D_0059DEF0[val]) == 1) {
                                        charList[nChar++] = val;
                                        act->unk828[target][hitNo] |= bit;
                                    }
                                }
                                if (kaijyo & bit) {
                                    if (val < 21) {
                                        if (Naibu_SetMsJyotaiKaijyo(target, D_0059DF18[val]) == 1) {
                                            msList[nMs++] = val | 0x80;
                                            act->unkA38[target][hitNo] |= bit;
                                        }
                                    } else if (Naibu_SetCharJyotaiKaijyo(target, D_0059DF18[val]) == 1) {
                                        charList[nChar++] = val | 0x80;
                                        act->unkA38[target][hitNo] |= bit;
                                    }
                                }
                                val++;
                                bit <<= 1;
                            } while (val < 32);
                            if (act->unk174[target][hitNo] == 10000 &&
                                (act->unk828[target][hitNo] != 0 || act->unkA38[target][hitNo] != 0)) {
                                act->unk174[target][hitNo] = 0;
                            }
                            bit = 1;
                            val = 0;
                            do {
                                if (tokushu & bit) {
                                    if ((u32)(val - 4) < 4) {
                                        SentoNaibu_SetSentoTokushu(user, val);
                                    } else {
                                        SentoNaibu_SetSentoTokushu(target, val);
                                    }
                                }
                                val++;
                                bit <<= 1;
                            } while (val < 25);
                            if (waza == 35) {
                            SentoNaibu_SetSentoTokushu(target, 0x18);
                            } else if (waza == 36) {
                            SentoNaibu_SetSentoTokushu(target, 0x14);
                            } else if (waza == 38) {
                            SentoNaibu_SetSentoTokushu(target, 0x15);
                            } else if (waza == 39) {
                            SentoNaibu_SetSentoTokushu(target, 0x16);
                            } else if (waza == 41) {
                            SentoNaibu_SetSentoTokushu(target, 0x17);
                            }
                        } else if ((u32)(waza - 0x23) >= 2 && waza != 0x27) {
                            if (res & 1) {
                                ACT_HIT(target, hitNo) = 0x13;
                            } else {
                                ACT_HIT(target, hitNo) = 0x12;
                            }
                        }
                    }
                }
                if (countered == 1) {
                    break;
                }
            }
            act->unk28 = -chg->unk18;
            act->unk32 = SentoNaibu_ChargeZogen(cmd->unk0, act->unk28);
            act->unk2C = 0;
            act->unk34 = Naibu_GetNowHp(cmd->unk0);
            act->unk30 = 0;
            act->unk38 = Naibu_GetNowTp(cmd->unk0);
        } else {
            /* the charge attack cannot be used */
            user = cmd->unk0;
            act->target[0] = user;
            ACT_HIT(user, 0) = 0x1F;
            act->unk28 = -chg->unk18;
            act->unk32 = SentoNaibu_ChargeZogen(cmd->unk0, act->unk28);
            act->unk174[user][0] = 10000;
            act->unk384[user][0] = 0;
            act->unkED[user][0] = 0;
            act->hp[user][0] = Naibu_GetNowHp(user);
            act->tp[user][0] = Naibu_GetNowTp(user);
            act->unk48C[user][0] = SentoNaibu_GetNowCharge(user);
            if (Naibu_MsJyotaiChk(user, 4) == 1 || Naibu_CharJyotaiChk(user, 2) == 1) {
                act->unk68 |= 1;
            } else if (Naibu_MsJyotaiChk(user, 2) == 1) {
                act->unk68 |= 8;
            }
        }
        break;

    case 5:
        /* charge up */
        if (SentoNaibu_GetNowCharge(cmd->unk0) >= 0) {
            ACT_HIT(cmd->unk0, 0) = 4;
            act->unk28 = 0;
            act->unk48C[0][0] = act->unk32 = SentoNaibu_ChargeZogen(cmd->unk0, 0);
            act->unk12[0] = 1;
            D_005EC4C0[cmd->unk0] = 1;
            act->unk174[cmd->unk0][0] = 0;
            act->unk384[cmd->unk0][0] = 0;
            act->unkED[cmd->unk0][0] = act->unk28;
            act->hp[cmd->unk0][0] = Naibu_GetNowHp(cmd->unk0);
            act->tp[cmd->unk0][0] = Naibu_GetNowTp(cmd->unk0);
            act->unk48C[cmd->unk0][0] = act->unk32;
        } else {
            act->target[0] = cmd->unk0;
            act->unk174[0][0] = 0;
            act->unk384[0][0] = 0;
            act->unkED[0][0] = 0;
            act->hit[0][0] = 0xB;
            act->hp[0][0] = Naibu_GetNowHp(target);
            act->tp[0][0] = Naibu_GetNowTp(target);
            act->unk48C[0][0] = SentoNaibu_GetNowCharge(target);
        }
        break;

    case 6:
        /* guard */
        ACT_HIT(cmd->unk0, 0) = 5;
        act->unk28 = 0;
        if (act->unit < 6) {
            resist = SENTO_MS(act->unit).unk74;
        } else {
            resist = SENTO_TEKI(act->unit).unk5C;
        }
        guardCharge = 2;
        act->unk32 = SentoNaibu_ChargeZogen(act->unit, (resist & 0x04000000) ? guardCharge : 1);
        act->unk12[0] = 1;
        act->unk174[cmd->unk0][0] = 0;
        act->unk384[cmd->unk0][0] = 0;
        act->unkED[cmd->unk0][0] = 0;
        act->hp[cmd->unk0][0] = Naibu_GetNowHp(cmd->unk0);
        act->tp[cmd->unk0][0] = Naibu_GetNowTp(cmd->unk0);
        act->unk48C[cmd->unk0][0] = SentoNaibu_GetNowCharge(cmd->unk0);
        break;

    case 0:
        /* nothing */
        ACT_HIT(cmd->unk0, 0) = 0x1E;
        act->unk12[0] = 1;
        act->unk174[cmd->unk0][0] = 0;
        act->unk384[cmd->unk0][0] = 0;
        act->unkED[cmd->unk0][0] = 0;
        act->hp[cmd->unk0][0] = Naibu_GetNowHp(cmd->unk0);
        act->tp[cmd->unk0][0] = Naibu_GetNowTp(cmd->unk0);
        act->unk48C[cmd->unk0][0] = SentoNaibu_GetNowCharge(cmd->unk0);
        if (Naibu_MsJyotaiChk(cmd->unk0, 4) == 1 || Naibu_CharJyotaiChk(cmd->unk0, 2) == 1) {
            act->unk68 |= 1;
        }
        break;
    }

    if (counter == 1) {
        if (target < 6) {
            if (D_005EC5C0[1] == counter) {
                act->unk68 |= 0x10;
            }
        } else if (D_005EC5C0[0] == counter) {
            act->unk68 |= 0x10;
        }
    }
    if (Naibu_MsJyotaiChk(cmd->unk0, 4) == 1 || Naibu_CharJyotaiChk(cmd->unk0, 2) == 1) {
        D_005EC4C0[cmd->unk0] = 0;
    }
    for (j = 0; act->target[j] != 0xFF; j++) {
        if (Naibu_MsJyotaiChk(act->target[j], 4) == 1 || Naibu_CharJyotaiChk(act->target[j], 2) == 1) {
            D_005EC4C0[act->target[j]] = 0;
        }
    }
    i = 0;
    do {
        act->unk3C[i] = func_00564490(i);
        i++;
    } while (i < 11);
}
