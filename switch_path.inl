// SLUS 0x1022D0..0x103A20, native array copies and preset pointers.
s32 func_001022D0(s32 x, s32 y)
{
    if (x <= D_003C9CA0 - 1 && D_003C9B40[y][x] == -1) {
        return 1;
    }
    if (y <= D_003C9CA1 - 1 && D_003C9B80[y][x] == -1) {
        return 1;
    }
    if (x > 0 && D_003C9B40[y][x - 1] == -1) {
        return 1;
    }
    if (y > 0 && D_003C9B80[y - 1][x] == -1) {
        return 1;
    }
    return 0;
}

/* from work/b004/func_001023C8.c */
/* ORs flags into the wall byte on side dir (1..4) of grid cell (x, y). */
void func_001023C8(s32 x, s32 y, s32 dir, s32 flags)
{
    switch (dir) {
    case 1:
        D_003C9B40[y][x] |= flags;
        break;
    case 2:
        D_003C9B80[y][x] |= flags;
        break;
    case 3:
        D_003C9B40[y][x - 1] |= flags;
        break;
    case 4:
        D_003C9B80[y - 1][x] |= flags;
        break;
    }
}

/* from work/b004/func_00102488.c */
/* Steps a grid position (x, y) one cell in direction dir (1:+x, 2:+y, 3:-x, 4:-y). */
void func_00102488(s32 *x, s32 *y, s32 dir)
{
    switch (dir) {
    case 1:
        *x += 1;
        break;
    case 2:
        *y += 1;
        break;
    case 3:
        *x -= 1;
        break;
    case 4:
        *y -= 1;
        break;
    }
}

/* from work/b004/func_00102500.c */
/* Sets the wall byte on side dir (1..4) of grid cell (x, y). */
void func_00102500(s32 x, s32 y, s32 dir, s32 value)
{
    switch (dir) {
    case 1:
        D_003C9B40[y][x] = value;
        break;
    case 2:
        D_003C9B80[y][x] = value;
        break;
    case 3:
        D_003C9B40[y][x - 1] = value;
        break;
    case 4:
        D_003C9B80[y - 1][x] = value;
        break;
    }
}

/* from work/b005/func_001025A0.c */
/* Returns the wall/edge byte next to grid cell (x, y) in direction dir (1-4), -2 off the grid, -3 bad dir. */
s32 func_001025A0(s32 x, s32 y, s32 dir)
{
    switch (dir) {
    case 1:
        if (x <= D_003C9CA0 - 1) {
            return D_003C9B40[y][x];
        } else {
            return -2;
        }
    case 2:
        if (y <= D_003C9CA1 - 1) {
            return D_003C9B80[y][x];
        } else {
            return -2;
        }
    case 3:
        if (x > 0) {
            return D_003C9B40[y][x - 1];
        } else {
            return -2;
        }
    case 4:
        if (y > 0) {
            return D_003C9B80[y - 1][x];
        } else {
            return -2;
        }
    }
    return -3;
}

/* from work/b005/func_00102688.c */
/* Sets up the maze grid: copies a preset layout or carves a random maze by random walk with dead-end restarts. */
void func_00102688(MazeSetupInfo *info)
{
    s32 x;
    s32 y;
    s32 dir;
    s32 wall;   /* wall byte, then open-side count, then the second passage side */
    s32 walls;  /* preset index, then closed-side count, then the first passage side */
    s32 firstDir;
    s32 tmp;

    D_003C9CA0 = info->width;
    D_003C9CA1 = info->height;
    D_003C9CA2 = (D_003C9CA0 + 0x1FF) / D_003C9CA0;
    D_003C9CA3 = (D_003C9CA1 + 0x1BF) / D_003C9CA1;
    D_003C9CA4 = D_003C9CA0 * D_003C9CA1;

    if (info->preset != 0) {
        walls = info->preset - 1;
        std::memcpy(D_003C9B40,preset.horiz.cells,63);
        std::memcpy(D_003C9B80,preset.vert.cells,63);
        return;
    }

    for (y = 0; y <= D_003C9CA1; y++) {
        for (x = 0; x <= D_003C9CA0; x++) {
            D_003C9B40[y][x] = -1;
            D_003C9B80[y][x] = -1;
        }
    }
    for (x = 1; x <= D_003C9CA0 - 1; x += 2) {
        D_003C9B40[0][x] = 0;
        if (D_003C9CA1 & 1) {
            D_003C9B40[D_003C9CA1][x] = 0;
        } else {
            D_003C9B40[D_003C9CA1][x - 1] = 0;
        }
    }
    for (y = 0; y <= D_003C9CA1 - 1; y++) {
        if (y & 1) {
            D_003C9B80[y][0] = 0;
        } else {
            D_003C9B80[y][D_003C9CA0] = 0;
        }
    }

    D_003C9BF0 = 0;
    D_003C9BF4 = 0;
    D_003C9BF8 = -1;
    D_003C9BFC = -1;
    firstDir = -1;
    for (;;) {
        if (func_001022D0(D_003C9BF0, D_003C9BF4)) do {
            do {
                dir = (RND_Godo0() >> 30) + 1;
                wall = func_001025A0(D_003C9BF0, D_003C9BF4, dir);
            } while (wall != -1);
            func_00102500(D_003C9BF0, D_003C9BF4, dir, dir);
            D_003C9C04 = dir;
            if (D_003C9BF8 != wall) {
                func_001023C8(D_003C9BF8, D_003C9BFC, D_003C9C00, dir << 4);
            } else if (firstDir == -1) {
                firstDir = dir;
            }
            D_003C9BF8 = D_003C9BF0;
            D_003C9BFC = D_003C9BF4;
            D_003C9C00 = D_003C9C04;
            func_00102488(&D_003C9BF0, &D_003C9BF4, dir);
        } while (func_001022D0(D_003C9BF0, D_003C9BF4));
        func_001023C8(D_003C9BF8, D_003C9BFC, D_003C9C00, firstDir << 4);

        for (y = 1; y <= D_003C9CA1 - 1; y++) {
            for (x = 1; x <= D_003C9CA0 - 1; x++) {
                wall = 0;
                walls = 0;
                for (dir = 1; dir < 5; dir++) {
                    if (func_001025A0(x, y, dir) == -1) {
                        wall++;
                    }
                    if (func_001025A0(x, y, dir) > 0) {
                        walls++;
                    }
                }
                if (walls == 2 && wall == walls) {
                    break;
                }
            }
            if (x <= D_003C9CA0 - 1) {
                break;
            }
        }
        if (y > D_003C9CA1 - 1) {
            break;
        }

        if (func_001025A0(x, y, 1) > 0) {
            walls = 1;
            if (func_001025A0(x, y, 2) > 0) {
                wall = 2;
            } else if (func_001025A0(x, y, 3) > 0) {
                wall = 3;
            } else {
                wall = 4;
            }
        } else if (func_001025A0(x, y, 2) > 0) {
            wall = 4;
            walls = 2;
            if (func_001025A0(x, y, 3) > 0) {
                wall = 3;
            }
        } else {
            walls = 3;
            wall = 4;
        }
        if ((func_001025A0(x, y, walls) & 0xF) != (walls + 1) % 4 + 1) {
            tmp = walls;
            walls = wall;
            wall = tmp;
        }
        firstDir = wall;
        func_00102500(x, y, walls, func_001025A0(x, y, walls) & 0xF);
        D_003C9BF8 = D_003C9BF0 = x;
        D_003C9BFC = D_003C9BF4 = y;
        D_003C9C04 = D_003C9C00 = (walls + 1) % 4 + 1;
        func_00102488(&D_003C9BF8, &D_003C9BFC, walls);
    }
}

/* from work/b006/func_00102D78.c */
/* Clears the maze marks, places the start (preset or random edge cell) and walks the route ahead, then sets the screen points. */
void func_00102D78(MazeSetupInfo *info)
{
    s32 col;        /* column index, then the start direction */
    s32 row;        /* row index, then the start cell bits */
    s32 startBits;
    s32 stepBits;
    s32 step;
    s32 endBits;
    s8 *points;

    for (row = 0; row <= D_003C9CA1 - 1; row++) {
        for (col = 0; col <= D_003C9CA0 - 1; col++) {
            D_003C9BC0[row][col] = 0;
        }
    }

    if (info->preset != 0) {
        points = preset.points;
        D_003C9BF0 = points[0];
        D_003C9BF4 = points[1];
        D_003C9C00 = points[2];
        D_003C9C04 = points[3];
        D_003C9BF8 = D_003C9BF0;
        D_003C9BFC = D_003C9BF4;
        startBits = func_001025A0(D_003C9BF0, D_003C9BF4, D_003C9C04) & 0xF0;
        func_00102500(D_003C9BF0, D_003C9BF4, D_003C9C04, startBits);
        func_00102488(&D_003C9BF0, &D_003C9BF4, D_003C9C04);
        D_003C9C04 = startBits >> 4;
        D_003C9C88 = points[4];
        D_003C9C8C = points[5];
        D_003C9C98 = points[6];
        D_003C9C9C = points[7];
        D_003C9C90 = D_003C9C88;
        D_003C9C94 = D_003C9C8C;
        endBits = func_001025A0(D_003C9C88, D_003C9C8C, D_003C9C9C) & 0xF0;
        func_00102500(D_003C9C88, D_003C9C8C, D_003C9C9C, endBits);
        func_00102488(&D_003C9C88, &D_003C9C8C, D_003C9C9C);
        D_003C9C9C = endBits >> 4;
    } else {
        if ((s32)RND_Godo0() < 0) {
            D_003C9BF0 = (RND_Godo0() >> 16) * (D_003C9CA0 + 1) >> 16;
            D_003C9BF4 = (RND_Godo0() >> 31) * D_003C9CA1;
        } else {
            D_003C9BF0 = (RND_Godo0() >> 31) * D_003C9CA0;
            D_003C9BF4 = ((RND_Godo0() >> 16) * (D_003C9CA1 - 1) >> 16) + 1;
        }
        if ((D_003C9CA1 & 1) && D_003C9BF0 == D_003C9CA0 && (D_003C9BF4 == 0 || D_003C9BF4 == D_003C9CA1)) {
            D_003C9BF0 = (RND_Godo0() >> 16) * D_003C9CA0 >> 16;
        } else if (!(D_003C9CA1 & 1) && D_003C9BF0 == 0 && D_003C9BF4 == D_003C9CA1) {
            D_003C9BF0 = ((RND_Godo0() >> 16) * D_003C9CA0 >> 16) + 1;
        } else if (!(D_003C9CA1 & 1) && D_003C9BF0 == D_003C9CA0 && D_003C9BF4 == 0) {
            D_003C9BF0 = (RND_Godo0() >> 16) * D_003C9CA0 >> 16;
        }
        D_003C9BF8 = D_003C9BF0;
        D_003C9BFC = D_003C9BF4;
        do {
            col = (RND_Godo0() >> 30) + 1;
            row = func_001025A0(D_003C9BF0, D_003C9BF4, col);
        } while ((row & 0xF) != col);
        func_00102500(D_003C9BF0, D_003C9BF4, col, row & 0xF0);
        func_00102488(&D_003C9BF0, &D_003C9BF4, col);
        D_003C9C00 = col;
        row = (row & 0xF0) >> 4;
        D_003C9C04 = row;
        D_003C9C88 = D_003C9BF0;
        D_003C9C8C = D_003C9BF4;
        std::memcpy(&D_003C9C08,&D_003C9B40,sizeof(MazeWallGrid));
        D_003C9C9C = row;
        std::memcpy(&D_003C9C48,&D_003C9B80,sizeof(MazeWallGrid));
        for (step = 0; step < D_003C9CA4; step++) {
            D_003C9C90 = D_003C9C88;
            D_003C9C94 = D_003C9C8C;
            D_003C9C98 = D_003C9C9C;
            stepBits = func_001025A0(D_003C9C88, D_003C9C8C, D_003C9C9C) & 0xF0;
            func_00102500(D_003C9C88, D_003C9C8C, D_003C9C9C, stepBits);
            func_00102488(&D_003C9C88, &D_003C9C8C, D_003C9C9C);
            D_003C9C9C = stepBits >> 4;
        }
        std::memcpy(&D_003C9B40,&D_003C9C08,sizeof(MazeWallGrid));
        std::memcpy(&D_003C9B80,&D_003C9C48,sizeof(MazeWallGrid));
    }

    D_003C9CA8[0][0] = D_003C9BF8 * D_003C9CA2;
    D_003C9CA8[1][0] = D_003C9BFC * D_003C9CA3;
    D_003C9CA8[0][1] = D_003C9BF0 * D_003C9CA2;
    D_003C9CA8[1][1] = D_003C9BF4 * D_003C9CA3;
    D_003C9CA8[0][2] = D_003C9C90 * D_003C9CA2;
    D_003C9CA8[1][2] = D_003C9C94 * D_003C9CA3;
    D_003C9CA8[0][3] = D_003C9C88 * D_003C9CA2;
    D_003C9CA8[1][3] = D_003C9C8C * D_003C9CA3;
    D_003C9CA8[2][0] = 65535.0f;
    D_003C9CA8[2][1] = 65535.0f;
    D_003C9CA8[2][2] = 65535.0f;
    D_003C9CA8[2][3] = 65535.0f;
    D_00285870 = 2;
}

/* from work/b007/func_001035E8.c */
/* Advances both route heads one step, marks newly enclosed grid cells and appends the step to the path buffers. */
s32 func_001035E8(void)
{
    s32 bits;
    s32 bits2;
    s32 row;
    s32 col;
    s32 ret;

    D_003C9BF8 = D_003C9BF0;
    D_003C9BFC = D_003C9BF4;
    D_003C9C00 = D_003C9C04;
    bits = func_001025A0(D_003C9BF0, D_003C9BF4, D_003C9C04) & 0xF0;
    func_00102500(D_003C9BF0, D_003C9BF4, D_003C9C04, bits);
    func_00102488(&D_003C9BF0, &D_003C9BF4, D_003C9C04);
    D_003C9C90 = D_003C9C88;
    D_003C9C94 = D_003C9C8C;
    D_003C9C04 = bits >> 4;
    D_003C9C98 = D_003C9C9C;
    bits2 = func_001025A0(D_003C9C88, D_003C9C8C, D_003C9C9C) & 0xF0;
    func_00102500(D_003C9C88, D_003C9C8C, D_003C9C9C, bits2);
    func_00102488(&D_003C9C88, &D_003C9C8C, D_003C9C9C);
    D_003C9C9C = bits2 >> 4;
    for (row = 0; row <= D_003C9CA1 - 1; row++) {
        for (col = 0; col <= D_003C9CA0 - 1; col++) {
            if (D_003C9BC0[row][col] == 0
                && !(D_003C9B40[row][col] & 0xF)
                && !(D_003C9B40[row + 1][col] & 0xF)
                && !(D_003C9B80[row][col] & 0xF)
                && !(D_003C9B80[row][col + 1] & 0xF)) {
                D_003CA6F8[D_00285888] = row * D_003C9CA0 + col;
                D_003C9BC0[row][col] = 1;
                D_00285888++;
            }
            if (D_003C9BC0[row][col] > 0 && D_003C9BC0[row][col] < 9) {
                D_003C9BC0[row][col]++;
            }
        }
    }
    if (D_00285870 < D_003C9CA4 * 2) {
        D_003C9CA8[0][D_00285870 * 2] = D_003C9BF8 * D_003C9CA2;
        D_003C9CA8[1][D_00285870 * 2] = D_003C9BFC * D_003C9CA3;
        D_003C9CA8[2][D_00285870 * 2] = 65535.0f;
        D_003C9CA8[0][D_00285870 * 2 + 1] = D_003C9BF0 * D_003C9CA2;
        D_003C9CA8[1][D_00285870 * 2 + 1] = D_003C9BF4 * D_003C9CA3;
        D_003C9CA8[2][D_00285870 * 2 + 1] = 65535.0f;
        D_003C9CA8[0][(D_00285870 + 1) * 2] = D_003C9C90 * D_003C9CA2;
        D_003C9CA8[1][(D_00285870 + 1) * 2] = D_003C9C94 * D_003C9CA3;
        D_003C9CA8[2][(D_00285870 + 1) * 2] = 65535.0f;
        D_003C9CA8[0][(D_00285870 + 1) * 2 + 1] = D_003C9C88 * D_003C9CA2;
        D_003C9CA8[1][(D_00285870 + 1) * 2 + 1] = D_003C9C8C * D_003C9CA3;
        D_003C9CA8[2][(D_00285870 + 1) * 2 + 1] = 65535.0f;
        D_00285870 += 2;
        ret = 0;
    } else {
        ret = 1;
    }
    return ret;
}
