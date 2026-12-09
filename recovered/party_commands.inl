    if (bukiList == NULL) {
        count = 0;
        for (i = 0; i < 6; i++) {
            if (parts[i].type != 0xFFFF) {
                count++;
            }
        }
        return count;
    }
    count = 0;
    for (i = 0; i < 6 && (buki = parts[i].part) != 0xFFFF; i++) {
        if (buki >= 0x19C && buki < 0x1BE) {
            if (KogekiKanoBukiChk(parts[i].part) != 0) {
                bukiList[count] = buki;
                posList[count] = parts[i].type;
                count++;
            } else if (parts[i].type == 3) {
                if (sobi3 != 0xFFFF) {
                    buki = GLB_DATA->unkF6A8[GLB_DATA->unk22FC[sobi3].unk20].unkE;
                    if (buki != 0xFFFF && ComonNaibu_NaizoKakutoChk(buki) == 0) {
                        bukiList[count] = buki;
                        posList[count] = parts[i].type;
                        count++;
                    }
                }
            } else if (parts[i].type == 4) {
                if (sobi4 != 0xFFFF) {
                    buki = GLB_DATA->unkF6A8[GLB_DATA->unk22FC[sobi4].unk20].unkE;
                    if (buki != 0xFFFF && ComonNaibu_NaizoKakutoChk(buki) == 0) {
                        bukiList[count] = buki;
                        posList[count] = parts[i].type;
                        count++;
                    }
                }
            }
        } else if (ComonNaibu_NaizoKakutoChk(parts[i].part) == 0) {
            bukiList[count] = buki;
            posList[count] = parts[i].type;
            count++;
        } else if (side != 1 || ComonNaibu_NackleSobiChk(&GLB_DATA->unk1DA8[msNo]) >= 0) {
            bukiList[count] = buki;
            posList[count] = parts[i].type;
            count++;
        }
    }

    if (GLB_DATA->unkF6A8[GLB_DATA->unk22FC[sobi0].unk20].unkE != 0xFFFF) {
        buki = GLB_DATA->unkF6A8[GLB_DATA->unk22FC[sobi0].unk20].unkE;
        side = 0; /* reused as the 'already listed' flag */
        for (i = 0; i < 6; i++) {
            if (buki == parts[i].part) {
                side = 1;
                break;
            }
        }
        if (!side) {
            bukiList[count] = buki;
            posList[count] = 5;
            count++;
        }
    }
    if (count < 7) {
        ((s16 *)bukiList)[count] = -1;
    }
    return count;
