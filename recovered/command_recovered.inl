void func_00582D40(SntCmdWork *work)
{
    if (work->suspend == 0) {
        if (work->unk7 < 4) {
            work->unk7++;
        }
        work->unk8 = (work->unk8 + 1) % 64;
    } else {
        if (work->unk7 > 0) {
            work->unk7--;
        }
        work->unk8 = 0x20;
    }
    if (work->unk9 > 0) {
        work->unk5 = (work->unk5 + 1) % 14;
    } else if (work->unk9 < 0) {
        work->unk5 = (work->unk5 + 13) % 14;
    }
    if (work->unk5 == 0 || work->unk5 == 7) {
        work->unk9 = 0;
    }
    if (work->state < 3) {
        if (work->unk6 < 8) {
            work->unk6++;
        }
    } else if (work->state == 3) {
        if (--work->unk6 == 0) {
            work->state = 4;
        }
    }
}
void func_00583670(s32 step, s16 *x, s16 *y)
{
    s32 left = 8 - step;
    f32 range = 64.0f;

    *x = (1.0f - (f32)(left * left) / range) * 94.0f + -87.0f;
    *y = 0xB2;
}
void func_005836D0(s32 side, s32 page, s16 *x, s16 *y, s16 *pri, f32 *scale, s32 *alpha)
{
    f32 posTbl[14] = {
        -0.35370716f, 0.087155744f, 0.5107573f, 0.8331972f, 0.99061203f, 0.95182395f, 0.7245154f,
        0.35370764f, -0.087156266f, -0.5107578f, -0.8331975f, -0.9906121f, -0.9518238f, -0.724515f,
    };
    u8 slotTbl[2][14] = {
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 },
        { 7, 8, 9, 10, 11, 12, 13, 0, 1, 2, 3, 4, 5, 6 },
    };
    u8 alphaTbl[14] = { 255, 227, 200, 173, 145, 118, 91, 64, 91, 118, 145, 173, 200, 227 };
    u8 priTbl[14] = { 10, 10, 10, 10, 0, 0, 0, 0, 0, 0, 0, 10, 10, 10 };
    u8 yTbl[14] = { 0, 1, 3, 5, 7, 8, 10, 12, 10, 8, 7, 5, 3, 1 };

    *x = (posTbl[slotTbl[side][page]] - posTbl[0]) * 30.0f;
    *y = yTbl[slotTbl[side][page]];
    *pri = priTbl[slotTbl[side][page]] + 0x80;
    *scale = 1.0f;
    *alpha = alphaTbl[slotTbl[side][page]];
}
void commandPad(SntCmdWork* work, u16 pressed) {
    u16 sys_padRepeat[]{pressed}, sys_padTrig[]{pressed}, pad;
    u8 key;
    s32 cmd;
    s8 keyTbl[]{-1,4,5,6};
    struct Defaults { u8 unk22574{},unk22575{},unk22576{}; } options;
    auto* GLB_DATA = &options;
    auto SNDDRV_StartSound = sound::play;
    // Only the active case of func_00582918. Sound and shortcuts are pending.
        if (sys_padRepeat[0] & 0x1000) {
            if (work->unk3 != 0 || (sys_padTrig[0] & 0x1000)) {
                work->unk3 = (work->unk3 + 3) % 4;
                SNDDRV_StartSound(0xFC);
            }
        } else if (sys_padRepeat[0] & 0x4000) {
            if (work->unk3 != 3 || (sys_padTrig[0] & 0x4000)) {
                work->unk3 = (work->unk3 + 1) % 4;
                SNDDRV_StartSound(0xFC);
            }
        } else {
            pad = sys_padTrig[0];
            if (pad & 0x8000) {
                if (work->unk9 != -1) {
                    work->unk9 = -1;
                    work->unk2 = 1 - work->unk2;
                    SNDDRV_StartSound(0xFC);
                }
            } else if (pad & 0x2000) {
                if (work->unk9 != 1) {
                    work->unk9 = 1;
                    work->unk2 = 1 - work->unk2;
                    SNDDRV_StartSound(0xFC);
                }
            } else if (pad & 0x80) {
                key = GLB_DATA->unk22574;
                if (key != 0) {
                    if (work->cmdOk[keyTbl[key]] == 0) {
                        work->unk4 = keyTbl[key];
                        work->result = 1;
                        work->state = 2;
                        SNDDRV_StartSound(0xFD);
                    } else {
                        SNDDRV_StartSound(0xFF);
                    }
                }
            } else if (pad & 0x4) {
                key = GLB_DATA->unk22575;
                if (key != 0) {
                    if (work->cmdOk[keyTbl[key]] == 0) {
                        work->unk4 = keyTbl[key];
                        work->result = 1;
                        work->state = 2;
                        SNDDRV_StartSound(0xFD);
                    } else {
                        SNDDRV_StartSound(0xFF);
                    }
                }
            } else if (pad & 0x8) {
                key = GLB_DATA->unk22576;
                if (key != 0) {
                    if (work->cmdOk[keyTbl[key]] == 0) {
                        work->unk4 = keyTbl[key];
                        work->result = 1;
                        work->state = 2;
                        SNDDRV_StartSound(0xFD);
                    } else {
                        SNDDRV_StartSound(0xFF);
                    }
                }
            } else if (pad & 0x10) {
                work->result = 3;
                work->state = 2;
                SNDDRV_StartSound(0xFD);
            } else if (pad & 0x20) {
                work->state = work->result = 2;
                SNDDRV_StartSound(0xFE);
            } else if (pad & 0x40) {
                cmd = work->unk2 * 4 + work->unk3;
                if (work->cmdOk[cmd] == 0) {
                    work->unk4 = cmd;
                    work->result = 1;
                    work->state = 2;
                    SNDDRV_StartSound(0xFD);
                } else {
                    SNDDRV_StartSound(0xFF);
                }
            }
        }
    if (work->result == -1) work->unk4 = work->unk2*4 + work->unk3;
}
