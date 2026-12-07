    case 6:
        if (sys_padRepeat[0] & 0x1000) {
            old = work->row;
            if (work->col == D_0052EE40[work->tab]) {
                work->row = (old + 4) % 5;
            } else {
                work->row = (old - 1 + D_0052EE48[work->tab]) % D_0052EE48[work->tab];
            }
            if (!(sys_padTrig[0] & 0x1000)) {
                if (old < work->row) {
                    work->row = old;
                }
            }
            if (old != work->row) {
                SNDDRV_StartSound(0xFC);
            }
        } else if (sys_padRepeat[0] & 0x4000) {
            old = work->row;
            if (work->col == D_0052EE40[work->tab]) {
                work->row = (old + 1) % 5;
            } else {
                work->row = (old + 1) % D_0052EE48[work->tab];
            }
            if (!(sys_padTrig[0] & 0x4000)) {
                if (work->row < old) {
                    work->row = old;
                }
            }
            if (old != work->row) {
                SNDDRV_StartSound(0xFC);
            }
        } else if (sys_padRepeat[0] & 0x8000) {
            old = work->col;
            work->col = (old + D_0052EE40[work->tab]) % (D_0052EE40[work->tab] + 1);
            if (!(sys_padTrig[0] & 0x8000)) {
                if (old < work->col) {
                    work->col = old;
                }
            }
            if (old != work->col) {
                SNDDRV_StartSound(0xFC);
            }
            if (work->col != D_0052EE40[work->tab]) {
                if (work->row >= D_0052EE48[work->tab]) {
                    work->row = D_0052EE48[work->tab] - 1;
                }
            } else if (work->row >= 5) {
                work->row = 4;
            }
        } else if (sys_padRepeat[0] & 0x2000) {
            old = work->col;
            work->col = (old + 1) % (D_0052EE40[work->tab] + 1);
            if (!(sys_padTrig[0] & 0x2000)) {
                if (work->col < old) {
                    work->col = old;
                }
            }
            if (old != work->col) {
                SNDDRV_StartSound(0xFC);
            }
            if (work->col != D_0052EE40[work->tab]) {
                if (work->row >= D_0052EE48[work->tab]) {
                    work->row = D_0052EE48[work->tab] - 1;
                }
            } else if (work->row >= 5) {
                work->row = 4;
            }
        } else if (sys_padTrig[0] & 4) {
            if (work->cursor > 0) {
                work->cursor--;
                SNDDRV_StartSound(0xFC);
            }
        } else if (sys_padTrig[0] & 8) {
            if (work->cursor < D_0052EE50[work->mode] - 1) {
                work->cursor++;
                SNDDRV_StartSound(0xFC);
            }
        } else if (sys_padTrig[0] & 2) {
            work->tab = (work->tab + 1) % 3;
            SNDDRV_StartSound(0xFC);
            if (work->col != D_0052EE40[work->tab]) {
                if (work->row >= D_0052EE48[work->tab]) {
                    work->row = D_0052EE48[work->tab] - 1;
                }
            }
        } else if (sys_padTrig[0] & 1) {
            work->tab = (work->tab + 2) % 3;
            SNDDRV_StartSound(0xFC);
            if (work->col != D_0052EE40[work->tab]) {
                if (work->row >= D_0052EE48[work->tab]) {
                    work->row = D_0052EE48[work->tab] - 1;
                }
            }
        } else if (sys_padTrig[0] & 0x800) {
            if (strncmp((char *)work->name, "                  ", D_0052EE50[work->mode]) != 0) {
                work->result = 10;
                work->state = 7;
                SNDDRV_StartSound(0xFD);
            } else {
                SNDDRV_StartSound(0xFF);
            }
        } else if (sys_padTrig[0] & 0x80) {
            found = 0;
            for (i = work->cursor; i < D_0052EE50[work->mode]; i++) {
                if (strncmp((char *)&work->name[i], " ", 1) != 0) {
                    found = 1;
                    break;
                }
            }
            if (found) {
                for (i = work->cursor; i < D_0052EE50[work->mode] - 1; i++) {
                    strncpy((char *)&work->name[i], (char *)&work->name[i + 1], 1);
                }
                strncpy((char *)&work->name[D_0052EE50[work->mode] - 1], " ", 1);
            } else {
                if (work->cursor > 0) {
                    work->cursor--;
                }
                strncpy((char *)&work->name[work->cursor], " ", 1);
            }
            SNDDRV_StartSound(0xFE);
        } else if (sys_padTrig[0] & 0x20) {
            work->result = 2;
            work->state = 7;
            SNDDRV_StartSound(0xFE);
        } else if (sys_padTrig[0] & 0x40) {
            if (work->col == D_0052EE40[work->tab]) {
                if (work->row == 3) {
                    found = 0;
                    for (i = work->cursor; i < D_0052EE50[work->mode]; i++) {
                        if (strncmp((char *)&work->name[i], " ", 1) != 0) {
                            found = 1;
                            break;
                        }
                    }
                    if (found) {
                        for (i = work->cursor; i < D_0052EE50[work->mode] - 1; i++) {
                            strncpy((char *)&work->name[i], (char *)&work->name[i + 1], 1);
                        }
                        strncpy((char *)&work->name[D_0052EE50[work->mode] - 1], " ", 1);
                    } else {
                        if (work->cursor > 0) {
                            work->cursor--;
                        }
                        strncpy((char *)&work->name[work->cursor], " ", 1);
                    }
                    SNDDRV_StartSound(0xFD);
                } else if (work->row == 4) {
                    if (strncmp((char *)work->name, "                  ", D_0052EE50[work->mode]) != 0) {
                        work->result = 10;
                        work->state = 7;
                        SNDDRV_StartSound(0xFD);
                    } else {
                        SNDDRV_StartSound(0xFF);
                    }
                } else {
                    work->tab = work->row;
                    SNDDRV_StartSound(0xFD);
                    if (work->col != D_0052EE40[work->tab]) {
                        if (work->row >= D_0052EE48[work->tab]) {
                            work->row = D_0052EE48[work->tab] - 1;
                        }
                    }
                }
            } else {
                SNDDRV_StartSound(0xFD);
                idx = work->row * D_0052EE40[work->tab] + work->col;
                if (work->tab == 0) {
                    strncpy((char *)&work->name[work->cursor], &D_0052F8D8[idx], 1);
                } else if (work->tab == 1) {
                    strncpy((char *)&work->name[work->cursor], &D_0052F990[idx], 1);
                } else {
                    strncpy((char *)&work->name[work->cursor], &D_0052FA48[idx], 1);
                }
                if (work->cursor < D_0052EE50[work->mode] - 1) {
                    work->cursor++;
                }
            }
        }
        break;
