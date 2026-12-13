void GLB_SetCharaUnitSobiIchi(GlbCharaUnit *unit, s32 slot)
{
    u16 ichi = 0xFFFF;
    u16 equipNo;
    s32 i;

    if (unit->sobi[slot].itemNo == 0xFFFF) {
        unit->sobi[slot].ichi = 0xFFFF;
        return;
    }
    equipNo = GLB_ITEM(unit->sobi[slot].itemNo)->infoNo;
    switch (equipment.at(equipNo).unkE) {
    case 0:
        ichi = 0;
        break;
    case 1:
        ichi = 1;
        break;
    case 2:
        ichi = 2;
        break;
    case 3:
        ichi = 4;
        for (i = 0; i < 6; i++) {
            if (unit->sobi[i].itemNo != 0xFFFF && unit->sobi[i].ichi == 4) {
                ichi = 3;
                break;
            }
        }
        break;
    case 4:
        ichi = 4;
        break;
    case 5:
        ichi = 5;
        if (equipment.at(equipNo).unkF < 5 || equipment.at(equipNo).unkF == 0x23) {
            ichi = 0;
        }
        if ((u8)(equipment.at(equipNo).unkF - 0x1F) < 4) {
            if (GLB_PARTS(unit->parts[4]).unkE == unit->sobi[slot].itemNo) {
                if (GLB_PARTS(unit->parts[3]).unkE == unit->sobi[slot].itemNo) {
                    ichi = 4;
                    for (i = 0; i < 6; i++) {
                        if (unit->sobi[i].itemNo != 0xFFFF && unit->sobi[i].ichi == 4) {
                            ichi = 3;
                            break;
                        }
                    }
                } else {
                    ichi = 4;
                }
            } else if (GLB_PARTS(unit->parts[3]).unkE == unit->sobi[slot].itemNo) {
                ichi = 3;
            }
        }
        break;
    }
    unit->sobi[slot].ichi = ichi;
}
void func_0051BAA8(GlbCharaUnit *unit, s32 slot)
{
    u16 ichi = 0xFFFF;
    u16 equipNo;
    u16 partNo;
    s32 i;

    if (unit->sobi[slot].itemNo == 0xFFFF) {
        unit->sobi[slot].ichi = 0xFFFF;
        return;
    }
    equipNo = GLB_ITEM_INFONO_OF(unit->sobi[slot].itemNo);
    switch (equipment.at(equipNo).unkE) {
    case 0:
        ichi = 0;
        break;
    case 1:
        ichi = 1;
        break;
    case 2:
        ichi = 2;
        break;
    case 3:
        ichi = 4;
        for (i = 0; i < 6; i++) {
            if (unit->sobi[i].itemNo != 0xFFFF && unit->sobi[i].ichi == 4) {
                ichi = 3;
                break;
            }
        }
        break;
    case 4:
        ichi = 4;
        break;
    case 5:
        ichi = 5;
        if (equipment.at(equipNo).unkF < 5 || equipment.at(equipNo).unkF == 0x23) {
            ichi = 0;
        }
        if ((u8)(equipment.at(equipNo).unkF - 0x1F) < 4) {
            if (unit->parts[4] != 0xFFFF) {
                if (parts[unit->parts[4]].unkE == unit->sobi[slot].itemNo) {
                    ichi = 4;
                    if (parts[unit->parts[3]].unkE == unit->sobi[slot].itemNo) {
                        for (i = 0; i < 6; i++) {
                            if (unit->sobi[i].itemNo != 0xFFFF && unit->sobi[i].ichi == 4) {
                                ichi = 3;
                                break;
                            }
                        }
                    }
                } else if (parts[unit->parts[3]].unkE == unit->sobi[slot].itemNo) {
                    ichi = 3;
                }
            } else {
                ichi = 4;
                for (i = 0; i < 6; i++) {
                    if (unit->sobi[i].itemNo != 0xFFFF && unit->sobi[i].ichi == 4) {
                        ichi = 3;
                        break;
                    }
                }
            }
        }
        break;
    }
    unit->sobi[slot].ichi = ichi;
}
void GLB_SetCharaUnitExSobi(LdmsUnitModel *unit)
{
    s32 i;
    u16 exSobi;

    exSobi = GLB_PARTS_EXSOBI(GLB_ITEM_INFONO_OF(unit->parts[3]));
    if (exSobi != 0xFFFF) {
        if (exSobi == 0x260) {
            for (i = 0; i < 6 && !(unit->sobi[i].ichi == 0 && unit->sobi[i].itemNo < 0x261); i++) {
                if (unit->sobi[i].ichi == 0xFFFF || (u32)(unit->sobi[i].itemNo - 0x261) < 9) {
                    unit->sobi[i].ichi = 0;
                    unit->sobi[i].itemNo = exSobi;
                    break;
                }
            }
        } else {
            for (i = 0; i < 6 && unit->sobi[i].ichi != 3; i++) {
                if (unit->sobi[i].ichi == 0xFFFF) {
                    unit->sobi[i].ichi = 3;
                    unit->sobi[i].itemNo = exSobi;
                    break;
                }
            }
        }
    }
    exSobi = GLB_PARTS_EXSOBI(GLB_ITEM_INFONO_OF(unit->parts[4]));
    if (exSobi != 0xFFFF) {
        for (i = 0; i < 6 && unit->sobi[i].ichi != 4; i++) {
            if (unit->sobi[i].ichi == 0xFFFF) {
                unit->sobi[i].ichi = 4;
                unit->sobi[i].itemNo = exSobi;
                break;
            }
        }
    }
    exSobi = GLB_PARTS_EXSOBI(GLB_ITEM_INFONO_OF(unit->parts[0]));
    if (exSobi != 0xFFFF) {
        for (i = 0; i < 6; i++) {
            if (unit->sobi[i].ichi == 0xFFFF) {
                unit->sobi[i].ichi = 5;
                unit->sobi[i].itemNo = exSobi;
                break;
            }
        }
    }
}
void GLB_SetCharaUnitStatus(GlbCharaUnit *unit)
{
    s16 cost;
    s16 hp;
    s16 atk;
    s16 def;
    s16 spd;
    s16 en;
    s32 i;
    const GlbEquipInfo *equip;

    cost = GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unk4;
    if (unit->parts[1] != 0xFFFF) {
        cost += GLB_PARTS(GLB_ITEM(unit->parts[1])->infoNo).unk4;
    }
    if (unit->parts[2] != 0xFFFF) {
        cost += GLB_PARTS(GLB_ITEM(unit->parts[2])->infoNo).unk4;
    }
    cost += GLB_PARTS(GLB_ITEM(unit->parts[3])->infoNo).unk4;
    cost += GLB_PARTS(GLB_ITEM(unit->parts[4])->infoNo).unk4;
    cost += GLB_PARTS(GLB_ITEM(unit->parts[5])->infoNo).unk4;
    for (i = 0; i < 4; i++) {
        if (unit->weapons[i] != 0xFFFF) {
            cost += GLB_PARTS(GLB_ITEM(unit->weapons[i])->infoNo).unk4;
        }
    }
    unit->unk15 = static_cast<u8>(cost);

    hp = GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unk2;
    atk = GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unk6;
    def = GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unk8;
    spd = GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unkA;
    en = GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unkC;
    if (unit->parts[1] != 0xFFFF) {
        hp += GLB_PARTS(GLB_ITEM(unit->parts[1])->infoNo).unk2;
        atk += GLB_PARTS(GLB_ITEM(unit->parts[1])->infoNo).unk6;
        def += GLB_PARTS(GLB_ITEM(unit->parts[1])->infoNo).unk8;
        spd += GLB_PARTS(GLB_ITEM(unit->parts[1])->infoNo).unkA;
        en += GLB_PARTS(GLB_ITEM(unit->parts[1])->infoNo).unkC;
    }
    if (unit->parts[2] != 0xFFFF) {
        hp += GLB_PARTS(GLB_ITEM(unit->parts[2])->infoNo).unk2;
        atk += GLB_PARTS(GLB_ITEM(unit->parts[2])->infoNo).unk6;
        def += GLB_PARTS(GLB_ITEM(unit->parts[2])->infoNo).unk8;
        spd += GLB_PARTS(GLB_ITEM(unit->parts[2])->infoNo).unkA;
        en += GLB_PARTS(GLB_ITEM(unit->parts[2])->infoNo).unkC;
    }
    hp += GLB_PARTS(GLB_ITEM(unit->parts[3])->infoNo).unk2;
    atk += GLB_PARTS(GLB_ITEM(unit->parts[3])->infoNo).unk6;
    def += GLB_PARTS(GLB_ITEM(unit->parts[3])->infoNo).unk8;
    spd += GLB_PARTS(GLB_ITEM(unit->parts[3])->infoNo).unkA;
    en += GLB_PARTS(GLB_ITEM(unit->parts[3])->infoNo).unkC;
    hp += GLB_PARTS(GLB_ITEM(unit->parts[4])->infoNo).unk2;
    atk += GLB_PARTS(GLB_ITEM(unit->parts[4])->infoNo).unk6;
    def += GLB_PARTS(GLB_ITEM(unit->parts[4])->infoNo).unk8;
    spd += GLB_PARTS(GLB_ITEM(unit->parts[4])->infoNo).unkA;
    en += GLB_PARTS(GLB_ITEM(unit->parts[4])->infoNo).unkC;
    hp += GLB_PARTS(GLB_ITEM(unit->parts[5])->infoNo).unk2;
    atk += GLB_PARTS(GLB_ITEM(unit->parts[5])->infoNo).unk6;
    def += GLB_PARTS(GLB_ITEM(unit->parts[5])->infoNo).unk8;
    spd += GLB_PARTS(GLB_ITEM(unit->parts[5])->infoNo).unkA;
    en += GLB_PARTS(GLB_ITEM(unit->parts[5])->infoNo).unkC;
    for (i = 0; i < 4; i++) {
        if (unit->weapons[i] != 0xFFFF) {
            hp += GLB_PARTS(GLB_ITEM(unit->weapons[i])->infoNo).unk2;
            atk += GLB_PARTS(GLB_ITEM(unit->weapons[i])->infoNo).unk6;
            def += GLB_PARTS(GLB_ITEM(unit->weapons[i])->infoNo).unk8;
            spd += GLB_PARTS(GLB_ITEM(unit->weapons[i])->infoNo).unkA;
            en += GLB_PARTS(GLB_ITEM(unit->weapons[i])->infoNo).unkC;
        }
    }
    unit->unk16 = hp;
    unit->unk18 = atk;
    unit->unk1A = def;
    unit->unk1C = spd;
    unit->unk1E = en;

    unit->unk16 += (GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unk2 / 10 + 10) * unit->unk12;
    unit->unk18 += (GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unk6 / 20 + 3) * unit->unk13;
    unit->unk1A += (GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unk8 / 20 + 3) * unit->unk13;
    unit->unk1E += ((s16)(GLB_PARTS(GLB_ITEM(unit->parts[0])->infoNo).unkC * 8 / 100) + 2) * unit->unk14;
    for (i = 0; i < 6; i++) {
        if (unit->sobi[i].ichi != 0xFFFF) {
            /* equip record, addressed as the fixed data moved by the record offset (as GLB_PARTS) */
            equip = &equipment.at(GLB_ITEM(unit->sobi[i].itemNo)->infoNo);
            unit->unk18 += equip->unk8;
            unit->unk1C += equip->unkA;
            unit->unk1E += equip->unkC;
        }
    }
}
void start() {
    GLB_DATA->unkB90[0].unk0 = 0;
    GLB_DATA->unkB90[0].unk1 = GLB_DATA->unk1DA8[0].unk15;
    GLB_DATA->unkB90[0].unk2 = GLB_DATA->unk1880[0].unk14[0];
    GLB_DATA->unkB90[0].unk4 = GLB_DATA->unk1DA8[0].unk16[0];

    s32 i;
    s8 charge;
    for (i = 0; i < 5; i++) {
        if (GLB_DATA->unk12F54[i] == 0xFFFF) {
            GLB_DATA->unk12F60[i].unk0 = 0xFFFF;
        } else {
            GLB_DATA->unk12F60[i].unk0 = GLB_DATA->unk12F54[i];
            GLB_DATA->unk12F60[i].unk4 = GLB_DATA->unk1BAE8[GLB_DATA->unk12FB0[GLB_DATA->unk12F60[i].unk0].unk2].unk14;
            GLB_DATA->unk12F60[i].unk2 = GLB_DATA->unk144C8[GLB_DATA->unk12FB0[GLB_DATA->unk12F60[i].unk0].unk4].unk10[0];
            charge = GLB_DATA->unk1BAE8[GLB_DATA->unk12FB0[GLB_DATA->unk12F60[i].unk0].unk2].unk13;
            if (charge > 10) {
                SentoNaibu_SetMaxCharge(i + 6, charge);
            }
            GLB_DATA->unk12F60[i].unk8 = charge;
            GLB_DATA->unk12F60[i].unkC = 0;
            GLB_DATA->unk12F60[i].unkA = 0;
        }
    }
    for (i = 0; i < 6; i++) {
        if (GLB_DATA->unkB89[i] != 0xFF) {
            GLB_DATA->unkB90[GLB_DATA->unkB89[i]].unk1 = GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[i]].unk0].unk15;
        }
    }

}
