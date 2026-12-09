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
s32 ComonNaibu_NackleSobiChk(GlbRec1DA8 *unit)
{
    s32 found = 0;
    s32 i;
    u16 arm;

    for (i = 0; i < 6; i++) {
        if (unit->unk22[i].type == 3) {
            if (unit->unk22[i].part == 0x1BD) {
                return 0x26A;
            }
            if (GLB_DATA->unkBFA8[GLB_DATA->unk22FC[unit->unk22[i].part].unk20].unk10 & 1) {
                found = 1;
                break;
            }
        }
    }
    arm = unit->unk52[3];
    if (arm != 0xFFFF) {
        if (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[arm].unk20].unk10 & 0x40000000) {
            found = 1;
        }
    }
    if (!found) {
        return ComonNaibu_GetNackle(arm);
    }
    return -1;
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
s32 func_0051BBF8(GlbRec1DA8 *ms)
{
    s32 i;

    for (i = 0; i < 6; i++) {
        if (ms->unk22[i].type == 0xFFFF) {
            return i;
        }
    }
    return -1;
}
s32 func_0051BC30(s16 kind)
{
    if (kind >= 0x25) {
        return -1;
    }
    if ((kind >= 1 && kind <= 4) || kind == 0x23) {
        return 0;
    }
    if ((kind >= 5 && kind <= 0x1A) || (kind >= 0x1F && kind <= 0x22) || kind == 0x24) {
        return 1;
    }
    return 2;
}
s32 func_0051BC98(u16 itemNo)
{
    return GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unkE == 5;
}
void func_0051BCD8(GlbRec1DA8 **ms, s32 idx)
{
    for (; idx < 5; idx++) {
        (*ms)->unk22[idx].type = (*ms)->unk22[idx + 1].type;
        (*ms)->unk22[idx].part = (*ms)->unk22[idx + 1].part;
        (*ms)->unk3A[idx].type = (*ms)->unk3A[idx + 1].type;
        (*ms)->unk3A[idx].part = (*ms)->unk3A[idx + 1].part;
    }
    (*ms)->unk22[idx].type = 0xFFFF;
    (*ms)->unk22[idx].part = 0xFFFF;
    (*ms)->unk3A[idx].type = 0xFFFF;
    (*ms)->unk3A[idx].part = 0xFFFF;
}
void ComonNaibu_PutOnNaizoParts(s16 no, s32 pos)
{
    GlbRecBFA8 *info[3];
    u16 part[3];
    s8 slot[3];
    s32 have[2];
    GlbRec1DA8 *ms;
    s32 state;
    s32 i;
    s32 kind;
    s32 ret; /* result of the last check: fist weapon number, or weapon class */
    s32 empty;
    u16 type;

    ms = &GLB_DATA->unk1DA8[no];
    part[0] = GLB_DATA->unkF6A8[GLB_DATA->unk22FC[ms->unk52[0]].unk20].unkE;
    if (part[0] != 0xFFFF) {
        info[0] = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[part[0]].unk20];
    }
    if (ms->unk52[3] != 0xFFFF) {
        part[1] = GLB_DATA->unkF6A8[GLB_DATA->unk22FC[ms->unk52[3]].unk20].unkE;
    } else {
        part[1] = 0xFFFF;
    }
    if (part[1] != 0xFFFF) {
        info[1] = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[part[1]].unk20];
    }
    if (ms->unk52[4] != 0xFFFF) {
        part[2] = GLB_DATA->unkF6A8[GLB_DATA->unk22FC[ms->unk52[4]].unk20].unkE;
    } else {
        part[2] = 0xFFFF;
    }
    if (part[2] != 0xFFFF) {
        info[2] = &GLB_DATA->unkBFA8[GLB_DATA->unk22FC[part[2]].unk20];
    }
    have[0] = 0;
    state = 0;
    have[1] = 0;
    for (i = 0; i < 3; i++) {
        slot[i] = -1;
    }
    for (i = 0; i < 6; i++) {
        if (ms->unk22[i].part == 0xFFFF) {
            break;
        }
        if (ms->unk22[i].type == 0) {
            state = ComonNaibu_NaizoKakutoChk(ms->unk22[i].part) ? 1 : 2;
        } else if (ms->unk22[i].type == 3 || ms->unk22[i].type == 4) {
            kind = (ms->unk22[i].type == 3) ? 1 : 2;
            if (func_0051BC98(ms->unk22[i].part)) {
                if (ms->unk22[i].part == part[kind]) {
                    slot[kind] = i;
                    have[kind - 1] = 1;
                }
            } else {
                have[kind - 1] = 1;
            }
        } else if (ms->unk22[i].type == 5) {
            func_0051BCD8(&ms, i);
            i--;
        }
    }
    if (pos >= 0) {
        type = ms->unk22[pos].type;
        if (type == 0) {
            ret = ComonNaibu_NackleSobiChk(ms);
            if (part[1] != 0xFFFF && slot[1] < 0) {
                if (func_0051BC30(info[1]->unkF) == 0) {
                    state = 2;
                    ms->unk22[pos].part = part[1];
                    slot[1] = pos;
                } else {
                    ret = ComonNaibu_NackleSobiChk(ms);
                    if (ret >= 0) {
                        ms->unk22[pos].type = 0;
                        ms->unk22[pos].part = ret;
                    } else {
                        ms->unk22[pos].type = 0;
                        ms->unk22[pos].part = 0x261;
                    }
                    state = 2;
                }
            } else if (ret >= 0) {
                state = 2;
                ms->unk22[pos].type = 0;
                ms->unk22[pos].part = ret;
            } else {
                state = 2;
                ms->unk22[pos].type = 0;
                ms->unk22[pos].part = 0x261;
            }
        } else if (type == 3) {
            if (part[1] != 0xFFFF && slot[1] < 0) {
                if (func_0051BC30(info[1]->unkF) == 1) {
                    ms->unk22[pos].part = part[1];
                    slot[1] = pos;
                } else {
                    func_0051BCD8(&ms, pos);
                    have[0] = 0;
                }
            } else {
                func_0051BCD8(&ms, pos);
                have[0] = 0;
            }
        } else if (type == 4) {
            if (part[2] != 0xFFFF && slot[2] < 0) {
                if (func_0051BC30(info[2]->unkF) == 1) {
                    ms->unk22[pos].part = part[2];
                    slot[2] = pos;
                } else {
                    func_0051BCD8(&ms, pos);
                    have[1] = 0;
                }
            } else {
                func_0051BCD8(&ms, pos);
                have[1] = 0;
            }
        } else {
            func_0051BCD8(&ms, pos);
        }
    }
    if (state == 0) {
        ret = ComonNaibu_NackleSobiChk(ms);
        empty = func_0051BBF8(ms);
        if (ret >= 0) {
            ms->unk22[empty].type = 0;
            ms->unk22[empty].part = ret;
        } else {
            ms->unk22[empty].type = 0;
            ms->unk22[empty].part = 0x261;
        }
        state = 1;
    } else if (state == 1) {
        for (i = 0; i < 6; i++) {
            if (ms->unk22[i].type == 0) {
                ret = ComonNaibu_NackleSobiChk(ms);
                if (ret >= 0) {
                    if (ComonNaibu_NaizoKakutoChk(ms->unk22[i].part)) {
                        ms->unk22[i].type = 0;
                        ms->unk22[i].part = ret;
                    } else {
                        ms->unk22[i].type = 0;
                        ms->unk22[i].part = 0x261;
                    }
                } else {
                    ms->unk22[i].type = 0;
                    ms->unk22[i].part = 0x261;
                }
                break;
            }
        }
    }
    if (part[1] != 0xFFFF && slot[1] < 0) {
        ret = func_0051BC30(info[1]->unkF);
        if (ret == 0) {
            if (state == 0) {
                empty = func_0051BBF8(ms);
                if (empty >= 0) {
                    state = 1;
                    ms->unk22[empty].type = 0;
                    ms->unk22[empty].part = part[1];
                }
            } else if (state == 1) {
                for (i = 0; i < 6; i++) {
                    if (ms->unk22[i].type != 0xFFFF) {
                        if (func_0051BC30(GLB_DATA->unkBFA8[GLB_DATA->unk22FC[ms->unk22[i].part].unk20].unkF) == 0) {
                            ms->unk22[i].part = part[1];
                        }
                    }
                }
            }
        } else if (ret == 1) {
            if (have[0] == 0) {
                empty = func_0051BBF8(ms);
                if (empty >= 0) {
                    ms->unk22[empty].type = 3;
                    ms->unk22[empty].part = part[1];
                }
            }
        }
    }
    if (part[2] != 0xFFFF && slot[2] < 0) {
        ret = func_0051BC30(info[2]->unkF);
        if (ret == 0) {
            if (state == 0) {
                empty = func_0051BBF8(ms);
                if (empty >= 0) {
                    ms->unk22[empty].type = 0;
                    ms->unk22[empty].part = part[2];
                }
            }
        } else if (ret == 1) {
            if (have[1] == 0) {
                empty = func_0051BBF8(ms);
                if (empty >= 0) {
                    ms->unk22[empty].type = 4;
                    ms->unk22[empty].part = part[2];
                }
            }
        }
    }
    if (part[0] != 0xFFFF) {
        empty = func_0051BBF8(ms);
        if (empty >= 0) {
            ms->unk22[empty].type = 5;
            ms->unk22[empty].part = part[0];
        }
    }
}
s32 KogekiKanoBukiChk(u16 itemNo)
{
    if (itemNo - 0x19C < 0x22U) {
        return GLB_DATA->unkBFA8[GLB_DATA->unk22FC[itemNo].unk20].unk4 != 0;
    }
    return 1;
}
