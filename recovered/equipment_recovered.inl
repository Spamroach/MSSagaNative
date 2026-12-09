s32 SBMF_GlbQueryEqu_SobiJokenSPC(s32 flags, u16 partNo, u16 slotType, u16 itemNo, s32 mode)
{
#ifdef __mips__
    register s32 mask __asm__("t6") = flags;
#else
    s32 mask = flags;
#endif
    s32 result = -1;
    s32 i, row;
    u32 j;
    if (GLB_DATA->unk22FC[partNo].unk1F == 1) {
        switch (unkBFA8[GLB_DATA->unk22FC[partNo].unk20].unkE) {
        case 0: result = 8; break;
        case 1: result = 10; break;
        case 2: result = 18; break;
        case 5: break;
        case 4: result = 16; break;
        case 3:
            if (slotType == 3 && mode == 0) result = 12;
            else if (slotType == 4 && mode == 1) result = 14;
            break;
        }
    } else if (GLB_DATA->unk22FC[partNo].unk1F == 2) {
        switch (unkF6A8[GLB_DATA->unk22FC[partNo].unk20].unk0) {
        case 0: result = 22; break;
        case 1: break;
        case 2: if (mode == 0) result = 21; break;
        case 3: if (mode == 1) result = 21; break;
        case 4: if (mode == 0) result = 20; break;
        case 5: if (mode == 1) result = 20; break;
        default: result = 19; break;
        }
    }
    for (i = 0; i < 20; i++) {
        s32 bit = mask & (1 << i);
        row = -1;
        if (bit & 0x2) row = 0;
        else if (bit & 0x8) row = 1;
        else if (bit & 0x200) row = 4;
        else if (bit & 0x20) row = 2;
        else if (bit & 0x80) row = 3;
        else if (bit & 0x400) row = 5;
        else if (bit & 0x800) row = 6;
        else if (bit & 0x1000) row = 7;
        else if (bit & 0x2000) row = 8;
        else if (bit & 0x4000) row = 9;
        else if (bit & 0x8000) row = 10;
        else if (bit & 0x10000) row = 11;
        else if (bit & 0x20000) row = 12;
        if (row >= 0) {
            for (j = 0; j < 52; j++) {
                if (glb_sobiJoken[row][j] != 0xFFFF && glb_sobiJoken[row][j] == itemNo)
                    return result;
            }
        }
    }
    return -1;
}
s32 func_00682040(s32 flags, s32 kind, u16 partNo, u16 slotType, s32 mode)
{
    GlbRecBFA8 *info;
    s32 ret;
    u8 partKind;

    ret = -1;
    if (GLB_DATA->unk22FC[partNo].unk1F != 1) {
        return -1;
    }
    info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[partNo].unk20];
    partKind = info->unkE;
    if ((flags & 1) && partKind == 0 && info->unkF != 0 && partNo != 0x264) {
        if (kind != 3 || mode == 0) {
            ret = 7;
        }
    } else if ((flags & 4) && partKind == 1) {
        if (kind != 3 || mode == 0) {
            ret = 9;
        }
    } else if ((flags & 0x100) && partKind == 2) {
        ret = 0x11;
    } else if ((flags & 0x10) && partKind == 3) {
        if (slotType == 3) {
            ret = 0xB;
        } else if (slotType == 4) {
            ret = 0xD;
        }
    } else if ((flags & 0x40) && partKind == 4) {
        ret = 0xF;
    }
    return ret;
}
s32 func_00682160(u32 kind, s32 flags, u32 otherKind, s32 slotType)
{
    s32 ret;

    ret = -1;
    if ((flags & 1) && kind == 0) {
        ret = 0;
    } else if ((flags & 4) && kind == 1) {
        ret = 0;
    } else if ((flags & 0x100) && kind == 2) {
        ret = 0;
    } else if ((flags & 0x10) && kind == 3) {
        ret = 0;
    } else if ((flags & 0x40) && kind == 4) {
        ret = 0;
    }
    if (ret != -1) {
        ret = -1;
        switch (otherKind) {
        case 0:
            ret = 8;
            break;
        case 1:
            ret = 0xA;
            break;
        case 2:
            ret = 0x12;
            break;
        case 3:
            if (slotType == 3) {
                ret = 0xC;
            } else if (slotType == 4) {
                if (kind >= 2) {
                    ret = 0xE;
                }
            }
            break;
        case 4:
            ret = 0x10;
            break;
        case 5:
            break;
        }
    }
    return ret;
}
s32 func_00682248(GlbRec1DA8 *ms, s32 flags, s32 itemNo, u16 *out, s32 mode)
{
    u16 list[10];
    GlbRecBFA8 *newInfo;
    GlbRecF6A8 *opt;
    s32 ret;
    s32 i;

    ret = -1;
    for (i = 0; i < 6; i++) {
        if (ms->unk22[i].part == 0xFFFF) {
            continue;
        }
        if (mode < 0) {
            GlbRecBFA8 *info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];
            u8 kind = info->unkE;

            if (kind == 3) {
                newInfo = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo].unk20];
                if (newInfo->unkE == kind) {
                    continue;
                }
            }
        }
        ret = SBMF_GlbQueryEqu_SobiJokenSPC(flags, ms->unk22[i].part, ms->unk22[i].type, ms->unk22[i].part, mode);
        if (ret != -1) {
            if (out != 0) {
                out[0] = itemNo;
                out[1] = ms->unk22[i].part;
            }
            break;
        }
    }
    if (ret == -1) {
        for (i = 0; i < 4; i++) {
            list[i] = ms->unk52[i + 6];
        }
        list[4] = ms->unk52[1];
        list[5] = ms->unk52[2];
        list[6] = ms->unk52[3];
        list[7] = ms->unk52[4];
        list[8] = ms->unk52[5];
        list[9] = ms->unk52[0];
        for (i = 0; i < 10; i++) {
            if (list[i] == 0xFFFF) {
                continue;
            }
            if (mode < 0) {
                opt = &GLB_DATA->unkF6A8[GLB_DATA->unk22FC[(s16)list[i]].unk20];
                if (opt->unk0 == 2 || opt->unk0 == 3) {
                    newInfo = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo].unk20];
                    if (newInfo->unkE == 3) {
                        continue;
                    }
                }
            }
            ret = SBMF_GlbQueryEqu_SobiJokenSPC(flags, list[i], 0xFFFF, list[i], mode);
            if (ret != -1) {
                if (out != 0) {
                    out[0] = itemNo;
                    out[1] = list[i];
                }
                break;
            }
        }
        if (ret == -1) {
            for (i = 0; i < 6; i++) {
                GlbRecBFA8 *info;

                if (ms->unk22[i].part == 0xFFFF) {
                    continue;
                }
                info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];
                if (mode < 0) {
                    u8 kind = info->unkE;

                    if (kind == 3) {
                        newInfo = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo].unk20];
                        if (newInfo->unkE == kind) {
                            continue;
                        }
                    }
                }
                ret = SBMF_GlbQueryEqu_SobiJokenSPC(info->unk10, ms->unk22[i].part, ms->unk22[i].type, itemNo, mode);
                if (ret != -1) {
                    if (out != 0) {
                        out[0] = itemNo;
                        out[1] = ms->unk22[i].part;
                    }
                    break;
                }
            }
        }
    }
    return ret;
}
s32 SBMF_GlbQueryEquipment(s32 charaNo, s32 itemNo, u16 *out, s32 *slots)
{
    u16 count[10];
    s16 handCount[2];
    GlbRec1DA8 *ms;
    GlbRecBFA8 *info;
    GlbRecBFA8 *newInfo;
    s32 ret;
    s32 i;
    s32 mode;
    s32 slotType;
    s32 hasFixed;
    s32 hasSpecial;
    s32 num;
    s32 found;

    hasFixed = 0;
    slotType = -1;
    hasSpecial = 0;
    mode = -1;
    ms = &GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[charaNo]].unk0];
    memset(count, 0, sizeof(count));
    handCount[1] = 0;
    handCount[0] = 0;
    for (i = 0; i < 6; i++) {
        if (ms->unk22[i].part != 0xFFFF) {
            info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];
            count[info->unkE]++;
            if (info->unkF == 0) {
                hasFixed = 1;
            }
            if (ms->unk22[i].type == 3) {
                GlbRecBFA8 *part = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];

                if (part->unkE != 5) {
                    handCount[0]++;
                }
            }
            if (ms->unk22[i].type == 4) {
                GlbRecBFA8 *part = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];

                if (part->unkE != 5) {
                    handCount[1]++;
                }
            }
            if (ms->unk22[i].type == 0) {
                GlbRecBFA8 *part = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];

                if (part->unkE == 5) {
                    hasSpecial = 1;
                }
            }
            if (ms->unk22[i].part == 0x264) {
                hasSpecial = 1;
            }
        }
    }
    newInfo = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo].unk20];
    if (out != 0) {
        for (i = 0; i < 3; i++) {
            out[i] = 0xFFFF;
        }
    }
    if (slots != 0) {
        slots[0] = slots[1] = -1;
    }
    if (newInfo->unkE < 2) {
        mode = 0;
    } else if (newInfo->unkE == 4) {
        mode = 1;
    }
    ret = func_00682248(ms, newInfo->unk10, itemNo, out, mode);
    if (ret == -1) {
        for (i = 0; i < 6; i++) {
            if (ms->unk22[i].part != 0xFFFF) {
                if ((ret = func_00682040(newInfo->unk10, newInfo->unkE, ms->unk22[i].part, ms->unk22[i].type, -1)) != -1) {
                    break;
                }
            }
        }
        if (ret == -1) {
            for (i = 0; i < 6; i++) {
                if (ms->unk22[i].part != 0xFFFF) {
                    info = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];
                    ret = func_00682160(newInfo->unkE, info->unk10, info->unkE, ms->unk22[i].type);
                    if (ret != -1) {
                        if (out != 0) {
                            out[1] = ms->unk22[i].part;
                        }
                        break;
                    }
                }
            }
        }
        if (ret != -1) {
            if (out != 0) {
                out[0] = itemNo;
            }
        }
        if (ret == -1) {
            switch (newInfo->unkE) {
            case 0:
                if ((s16)count[0] != 0 && !hasSpecial && !hasFixed) {
                    ret = 2;
                    slotType = 0;
                }
                break;
            case 1:
                if ((s16)count[1] >= 2) {
                    ret = 3;
                    slotType = 1;
                }
                break;
            case 2:
                if ((s16)count[2] > 0) {
                    ret = 4;
                    slotType = 2;
                }
                break;
            case 3:
                if (handCount[0] + handCount[1] >= 2) {
                    ret = 5;
                    slotType = 3;
                }
                break;
            case 4:
                if (handCount[1] != 0 || (s16)count[4] > 0) {
                    ret = 6;
                    slotType = 4;
                }
                break;
            case 5:
                break;
            }
        }
    }
    if (slots != 0 && slotType >= 0) {
        num = 0;
        found = 0;
        for (i = 0; i < 6; i++) {
            if (ms->unk22[i].type == slotType) {
                found = 1;
            } else if (slotType == 3 && ms->unk22[i].type == 4) {
                found = 1;
            }
            if (found) {
                GlbRecBFA8 *part = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20];

                if (part->unkE != 5) {
                    slots[num] = i;
                    num++;
                }
                found = 0;
            }
            if (num >= 2) {
                break;
            }
        }
    }
    return ret;
}
s32 SBMF_GlbAddEquipment(s32 charaNo, s32 itemNo, s32 oldType, s32 oldPart, s32 hand, u16 *outParts, SbmEquipResult *result, s32 *slots, s32 playSound)
{
    SubWinSobiHenko localHenko;
    s16 handCnt[2];
    SubWinSobiHenko *henko;
    GlbRec1DA8 *ms;
    s32 type;
    s32 ret;
    s32 r;
    s32 i;
    s32 slot;
    s32 spare;

    type = -1;
    ms = &GLB_DATA->unk1DA8[GLB_DATA->unkB90[GLB_DATA->unkB89[charaNo]].unk0];
    if (result != NULL) {
        henko = (SubWinSobiHenko *)result;
    } else {
        henko = &localHenko;
    }
    /* count the hand weapons already held in each hand */
    handCnt[1] = 0;
    handCnt[0] = 0;
    for (i = 0; i < 6; i++) {
        if (ms->unk22[i].part != 0xFFFF) {
            if (ms->unk22[i].type == 3 && unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkE != 5) {
                handCnt[0]++;
            }
            if (ms->unk22[i].type == 4 && unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkE != 5) {
                handCnt[1]++;
            }
        }
    }
    if (outParts != NULL) {
        for (i = 2; i >= 0; i--) {
            outParts[i] = 0xFFFF;
        }
    }
    if (slots != NULL) {
        slots[1] = -1;
        slots[0] = -1;
    }
    ret = -1;
    switch (unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unkE) {
    case 0:
        type = 0;
        break;
    case 1:
        type = 1;
        break;
    case 2:
        type = 2;
        break;
    case 3:
        if (hand == 0) {
            type = 3;
            if (handCnt[0] != 0) {
                ret = 5;
            }
        } else if (hand == 1) {
            type = 4;
            if (handCnt[1] != 0) {
                ret = 5;
            }
        }
        break;
    case 4:
        type = 4;
        hand = 1;
        break;
    case 5:
        return -1;
    }
    /* hand weapons: check the new part against every equipped part */
    if (type == 3 || type == 4) {
        r = func_00682248(ms, unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unk10, itemNo, outParts, hand);
        if (r != -1) {
            ret = r;
        }
        for (i = 0; i < 6; i++) {
            if (ms->unk22[i].part != 0xFFFF) {
                r = func_00682040(unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unk10, unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unkE, ms->unk22[i].part, ms->unk22[i].type, hand);
                if (r != -1) {
                    ret = r;
                    break;
                }
            }
        }
    }
    if (ret != -1) {
        if (outParts != NULL) {
            outParts[0] = itemNo;
        }
        /* report up to two occupied slots of the same kind */
        if (slots != NULL) {
            if (type >= 0) {
                s32 found = 0;
                s32 n = 0;

                for (i = 0; i < 6; i++) {
                    if (ms->unk22[i].type != 0xFFFF) {
                        if (ms->unk22[i].type == type) {
                            found = 1;
                        } else if (type == 3 && ms->unk22[i].type == 4) {
                            found = 1;
                        }
                        if (found) {
                            if (unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkE != 5) {
                                slots[n] = i;
                                n++;
                            }
                            found = 0;
                        }
                        if (n >= 2) {
                            break;
                        }
                    }
                }
            }
        }
        if (result == NULL) {
            return ret;
        }
    }
    henko->memberNo = charaNo;
    henko->oldType = oldType;
    henko->part = itemNo;
    henko->oldPart = oldPart;
    henko->type = type;
    if (result != NULL) {
        /* trial equip: choose the slot to replace, then compute the change */
        spare = -1;
        slot = -1;
        for (i = 0; i < 6; i++) {
            if (ms->unk22[i].part == 0xFFFF) {
                if (slot <= -1) {
                    slot = i;
                }
                continue;
            }
            if (ms->unk22[i].type == 3 && type == 3) {
                s32 found = 0;
                s32 j;

                if (unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkE != 5) {
                    for (j = 0; j < 6; j++) {
                        if (ms->unk22[j].type == 4) {
                            if (unkBFA8[GLB_DATA->unk22FC[ms->unk22[j].part].unk20].unkE == 5) {
                                slot = j;
                                found = 1;
                            } else {
                                slot = i;
                                found = 1;
                            }
                            break;
                        }
                    }
                    if (found) {
                        break;
                    }
                    continue;
                }
                slot = i;
                break;
            }
            if (ms->unk22[i].type == 4 && type == 4) {
                if (itemNo < 0x19C || itemNo >= 0x1B3) {
                    if (unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkE != 5) {
                        s32 found = 0;
                        s32 j;

                        for (j = 0; j < 6; j++) {
                            if (ms->unk22[j].type == 3) {
                                slot = j;
                                found = 1;
                                break;
                            }
                        }
                        if (found) {
                            break;
                        }
                    }
                    continue;
                }
                slot = i;
                break;
            }
            if (ms->unk22[i].type == 0 && type == 0) {
                slot = i;
                break;
            }
            if (unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unkF == 0x1C && ms->unk22[i].type == 0 && type == 3) {
                slot = i;
                break;
            }
            if (ms->unk22[i].type == 5) {
                spare = i;
                continue;
            }
            if (unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkF == 0 && type == 0) {
                slot = i;
                break;
            }
        }
        if (slot < 0 && spare >= 0) {
            slot = spare;
        }
        if (henko->slot == 0xFF) {
            henko->slot = slot;
        }
        SubWinNaibu_GetSobiHenkaryo(henko, result->val);
        if (ret != -1) {
            return ret;
        }
    } else {
        /* real equip: empty or built-in slots only */
        spare = -1;
        slot = -1;
        for (i = 0; i < 6; i++) {
            if (ms->unk22[i].part == 0xFFFF) {
                if (slot <= -1) {
                    slot = i;
                }
                continue;
            }
            if (unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkE == 5) {
                if (ms->unk22[i].type == 3 && type == 3) {
                    slot = i;
                    break;
                }
                if (ms->unk22[i].type == 4 && type == 4) {
                    slot = i;
                    break;
                }
                if (ms->unk22[i].type == 0 && type == 0) {
                    slot = i;
                    break;
                }
                if (unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unkF == 0x1C && ms->unk22[i].type == 0 && type == 3) {
                    slot = i;
                    break;
                }
                if (ms->unk22[i].type == 5) {
                    spare = i;
                }
            } else if (unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkF == 0 && type == 0) {
                slot = i;
                break;
            }
        }
        if (slot < 0 && spare >= 0) {
            slot = spare;
        }
        henko->slot = slot;
        SubWinNaibu_SetMsSobi(henko);
        if (playSound != 0) {
            SNDDRV_StartSound(0x100);
        }
    }
    return -1;
}
