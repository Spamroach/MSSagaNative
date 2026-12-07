void func_0051F218(f32 m[4][4], f32 q[4])
{
    f32 w;
    f32 x;
    f32 y;
    f32 z;

    w = q[0];
    x = q[1];
    y = q[2];
    z = q[3];
    m[0][0] = w * w + x * x - y * y - z * z;
    m[1][0] = 2.0f * (x * y + w * z);
    m[2][0] = 2.0f * (x * z - w * y);
    m[3][0] = 0.0f;
    m[0][1] = 2.0f * (x * y - w * z);
    m[1][1] = w * w - x * x + y * y - z * z;
    m[2][1] = 2.0f * (y * z + w * x);
    m[3][1] = 0.0f;
    m[0][2] = 2.0f * (x * z + w * y);
    m[1][2] = 2.0f * (y * z - w * x);
    m[2][2] = w * w - x * x - y * y + z * z;
    m[3][2] = 0.0f;
    m[0][3] = 0.0f;
    m[1][3] = 0.0f;
    m[2][3] = 0.0f;
    m[3][3] = 1.0f;
}
void func_0051F2F0(f32 out[4], f32 q[4])
{
    f32 m[4][4];

    func_0051F218(m, q);
    sceVu0ApplyMatrix(out, m, D_0058DB90);
}
void func_00534E18(void)
{
    FmapTaskWork *work;
    FmapMapData *map;
    f32 vec[4];
    f32 rot[4];

    work = (FmapTaskWork *)FMAP_glb_task_info->state;
    map = FMAP_maddress(work->unk68);
    if (map->camRotA[3] == 3.0f) {
        map->camArea = 3;
        return;
    }
    rot[0] = map->camRotA[0];
    rot[1] = map->camRotA[1];
    rot[2] = map->camRotA[2];
    rot[3] = map->camRotA[3];
    func_0051F2F0(vec, rot);
    vec[1] = 0.0f;
    sceVu0Normalize(vec, vec);
    map->camDirA[0] = vec[0];
    map->camDirA[1] = vec[2];
    rot[0] = map->camRotB[0];
    rot[1] = map->camRotB[1];
    rot[2] = map->camRotB[2];
    rot[3] = map->camRotB[3];
    func_0051F2F0(vec, rot);
    vec[1] = 0.0f;
    sceVu0Normalize(vec, vec);
    map->camDirB[0] = vec[0];
    map->camDirB[1] = vec[2];
    vec[0] = map->camDirA[1] - map->camDirB[1];
    vec[1] = 0.0f;
    vec[2] = -map->camDirA[0] + map->camDirB[0];
    vec[3] = 1.0f;
    sceVu0Normalize(vec, vec);
    map->camDirMid[0] = vec[0];
    map->camDirMid[1] = vec[2];
    if (-map->camDirA[1] * map->camDirB[0] + map->camDirA[0] * map->camDirB[1] > 0.0f) {
        map->camArea = 0;
    } else {
        map->camArea = 1;
    }
}
void func_00534F98(f32 out[4], f32 vec[4], f32 axis[4])
{
    f32 dir[4];
    f32 dot;

    sceVu0Normalize(dir, axis);
    dot = sceVu0InnerProduct(vec, dir);
    out[0] = dir[0] * dot;
    out[1] = dir[1] * dot;
    out[2] = dir[2] * dot;
    out[3] = 1.0f;
}
s32 func_00535010(f32 out[4], f32 center[4], f32 pos[4])
{
    FmapTaskWork *work;
    FmapMapData *map;
    f32 axis[4];
    f32 vec[4];
    f32 dx;
    f32 dz;
    s32 side;

    work = (FmapTaskWork *)FMAP_glb_task_info->state;
    map = FMAP_maddress(work->unk68);
    if (map->camArea == 3) {
        out[0] = pos[0];
        out[1] = pos[1];
        out[2] = pos[2];
        out[3] = 1.0f;
        return 0;
    }
    dx = pos[0] - center[0];
    dz = pos[2] - center[2];
    side = 0;
    if (dx * -map->camDirA[1] + dz * map->camDirA[0] < 0.0f) {
        side = 1;
    }
    if (dx * map->camDirB[1] + dz * -map->camDirB[0] < 0.0f) {
        side |= 2;
    }
    if (side == 0) {
        out[0] = pos[0];
        out[1] = pos[1];
        out[2] = pos[2];
        out[3] = 1.0f;
        return 0;
    }
    if (map->camArea == 0) {
        switch (side & 3) {
        case 1:
            axis[0] = map->camDirA[0];
            axis[1] = 0.0f;
            axis[2] = map->camDirA[1];
            axis[3] = 1.0f;
            break;
        case 2:
            axis[0] = map->camDirB[0];
            axis[1] = 0.0f;
            axis[2] = map->camDirB[1];
            axis[3] = 1.0f;
            break;
        case 3:
            if (dx * map->camDirMid[1] + dz * -map->camDirMid[0] < 0.0f) {
                axis[0] = map->camDirA[0];
                axis[1] = 0.0f;
                axis[2] = map->camDirA[1];
                axis[3] = 1.0f;
            } else {
                axis[0] = map->camDirB[0];
                axis[1] = 0.0f;
                axis[2] = map->camDirB[1];
                axis[3] = 1.0f;
            }
            break;
        }
    } else {
        switch (side & 3) {
        case 1:
        case 2:
            out[0] = pos[0];
            out[1] = pos[1];
            out[2] = pos[2];
            out[3] = 1.0f;
            return 0;
        case 3:
            if (dx * map->camDirMid[1] + dz * -map->camDirMid[0] < 0.0f) {
                axis[0] = map->camDirA[0];
                axis[1] = 0.0f;
                axis[2] = map->camDirA[1];
                axis[3] = 1.0f;
            } else {
                axis[0] = map->camDirB[0];
                axis[1] = 0.0f;
                axis[2] = map->camDirB[1];
                axis[3] = 1.0f;
            }
            break;
        }
    }
    vec[0] = dx;
    vec[1] = 0.0f;
    vec[2] = dz;
    vec[3] = 1.0f;
    func_00534F98(vec, vec, axis);
    dx = vec[0];
    dz = vec[2];
    out[0] = dx + center[0];
    out[1] = pos[1];
    out[2] = dz + center[2];
    out[3] = 1.0f;
    return 1;
}
s32 func_00535298(f32 from[4], f32 to[4])
{
    FmapTaskWork *work;
    FmapMapData *map;
    B3dCamera *camera;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist2;
    f32 view;
    f32 zoom;
    f32 base;
    f32 near;

    work = (FmapTaskWork *)FMAP_glb_task_info->state;
    if (work->flags & 8) {
        return 0;
    }
    map = FMAP_maddress(work->unk68);
    camera = (B3dCamera *)B3D_GetCamera(work->camera[0]);
    dx = to[0] - from[0];
    dy = to[1] - from[1];
    dz = to[2] - from[2];
    if (map->unk74 == 0.0) {
        base = tan(map->camFov * 3.1415927f / 180.0f * 0.5f);
        camera->unk3C = base;
        camera->unk40 = base * 0.75f;
        return 0;
    }
    switch (map->type) {
    case 0:
    case 2:
        if (map->unk74 == -1.0f) {
            map->unk74 = 100.0f;
        }
        if (map->unk78 == -1.0f) {
            map->unk78 = 50.0f;
        }
        break;
    case 1:
        if (map->unk74 == -1.0f) {
            map->unk74 = 10.0f;
        }
        if (map->unk78 == -1.0f) {
            map->unk78 = 50.0f;
        }
        break;
    }
    dist2 = dx * dx + dy * dy + dz * dz;
    view = tan(map->camFov * 3.1415927f / 180.0f * 0.5f);
    if (dist2 < map->unk74 * map->unk74) {
        camera->unk3C = view;
        camera->unk40 = view * 0.75f;
        return 0;
    }
    near = (sqrt(dist2) - map->unk74) * (100.0 - map->unk78) / 100.0 + map->unk74;
    zoom = view * map->unk74 / near;
    camera->unk3C = zoom;
    camera->unk40 = zoom * 0.75f;
    return 1;
}
void func_005302E0(void)
{
    FmapTaskWork *work = (FmapTaskWork *)FMAP_glb_task_info->state;
    FmapMapData *map;
    FmapNpc *npc = nullptr;
    B3dCamera *camera;
    B3dV3d *pos;
    B3dV3d at;
    s32 kind = 0;
    f32 dx;
    f32 dz;
    f32 dist;

    if (func_00534038(work->unk68) != 0) {
        return;
    }
    map = FMAP_maddress(work->unk68);
    switch (map->unk11) {
    case 0:
        if (FMAP_glb_camera.target != -1) {
            npc = FMAP_getNpcData(-1, FMAP_glb_camera.target, -1);
            if (npc != NULL) {
                FMAP_glb_camera.unk20[0] = map->camOfs[0] + npc->pos[0];
                FMAP_glb_camera.unk20[1] = map->camOfs[1] + npc->pos[1];
                FMAP_glb_camera.unk20[2] = map->camOfs[2] + npc->pos[2];
                FMAP_glb_camera.unk20[3] = 1.0f;
                FMAP_glb_camera.unk30[0] = npc->pos[0];
                FMAP_glb_camera.unk30[1] = npc->pos[1];
                FMAP_glb_camera.unk30[2] = npc->pos[2];
                FMAP_glb_camera.unk30[3] = 1.0f;
                switch (FMAP_ChkID(FMAP_glb_camera.target)) {
                case 0:
                    FMAP_glb_camera.unk30[1] += 1.5f;
                    break;
                case 1:
                case 10:
                    FMAP_glb_camera.unk30[1] += 7.0f;
                    break;
                }
            }
        } else {
            FMAP_glb_camera.unk20[0] = map->camOfs[0] + FMAP_glb_player.pos[0];
            FMAP_glb_camera.unk20[1] = map->camOfs[1] + FMAP_glb_player.pos[1];
            FMAP_glb_camera.unk20[2] = map->camOfs[2] + FMAP_glb_player.pos[2];
            FMAP_glb_camera.unk20[3] = 1.0f;
            FMAP_glb_camera.unk30[0] = FMAP_glb_player.pos[0];
            FMAP_glb_camera.unk30[1] = FMAP_glb_player.pos[1];
            FMAP_glb_camera.unk30[2] = FMAP_glb_player.pos[2];
            FMAP_glb_camera.unk30[3] = 1.0f;
            npc = FMAP_getNpcData(-1, 0x44C, -1);
            kind = 2;
            if (npc == NULL) {
                npc = FMAP_getNpcData(-1, 1, -1);
                kind = 1;
                if (npc == NULL) {
                    kind = 3;
                }
            }
            switch (kind) {
            case 1:
                FMAP_glb_camera.unk30[1] += 1.5f;
                break;
            case 2:
                FMAP_glb_camera.unk30[1] += 7.0f;
                break;
            case 3:
                FMAP_glb_camera.unk30[1] += 1.5f;
                if (FMAP_glb_camera.unk30[1] < 8.3) {
                    FMAP_glb_camera.unk30[1] = 8.3f;
                }
                break;
            }
            if (FMAP_glb_camera.blend != 0.0) {
                FMAP_glb_camera.unk20[0] = FMAP_glb_camera.unk20[0] * (1.0 - FMAP_glb_camera.blend) + FMAP_glb_camera.unk80[0] * FMAP_glb_camera.blend;
                FMAP_glb_camera.unk20[1] = FMAP_glb_camera.unk20[1] * (1.0 - FMAP_glb_camera.blend) + FMAP_glb_camera.unk80[1] * FMAP_glb_camera.blend;
                FMAP_glb_camera.unk20[2] = FMAP_glb_camera.unk20[2] * (1.0 - FMAP_glb_camera.blend) + FMAP_glb_camera.unk80[2] * FMAP_glb_camera.blend;
                FMAP_glb_camera.unk20[3] = 1.0f;
                FMAP_glb_camera.unk30[0] = FMAP_glb_camera.unk30[0] * (1.0 - FMAP_glb_camera.blend) + FMAP_glb_camera.unk90[0] * FMAP_glb_camera.blend;
                FMAP_glb_camera.unk30[1] = FMAP_glb_camera.unk30[1] * (1.0 - FMAP_glb_camera.blend) + FMAP_glb_camera.unk90[1] * FMAP_glb_camera.blend;
                FMAP_glb_camera.unk30[2] = FMAP_glb_camera.unk30[2] * (1.0 - FMAP_glb_camera.blend) + FMAP_glb_camera.unk90[2] * FMAP_glb_camera.blend;
                FMAP_glb_camera.unk30[3] = 1.0f;
                FMAP_glb_camera.blend -= 0.1f;
                if (FMAP_glb_camera.blend < 0.0) {
                    FMAP_glb_camera.blend = 0.0f;
                }
            }
        }
        FMAP_glb_camera.moved = 1;
        if (work->camera[0] != -1) {
            camera = B3D_GetCamera(work->camera[0]);
            camera->unk34 = map->camNear;
            camera->unk38 = map->camFar;
            if (camera->unk34 > 1.0f) {
                camera->unk34 = 1.0f;
            }
            if (camera->unk54 >= camera->unk38) {
                camera->unk54 = camera->unk38 - 1.0f;
            }
            pos = &camera->matrix->pos;
            pos->x = FMAP_glb_camera.unk20[0];
            pos->y = FMAP_glb_camera.unk20[1];
            pos->z = FMAP_glb_camera.unk20[2];
            at.x = FMAP_glb_camera.unk30[0];
            at.y = FMAP_glb_camera.unk30[1];
            at.z = FMAP_glb_camera.unk30[2];
            B3D_SetMatrixLookAt(camera->matrix, &at, &D_0058DDE0);
        }
        break;
    case 1:
        FMAP_glb_camera.unk20[0] = map->camOfs[0];
        FMAP_glb_camera.unk20[1] = map->camOfs[1];
        FMAP_glb_camera.unk20[2] = map->camOfs[2];
        FMAP_glb_camera.unk20[3] = 1.0f;
        if (FMAP_glb_camera.target != -1) {
            npc = FMAP_getNpcData(-1, FMAP_glb_camera.target, -1);
            if (npc != NULL) {
                FMAP_glb_camera.unk30[0] = npc->pos[0];
                FMAP_glb_camera.unk30[1] = npc->pos[1];
                FMAP_glb_camera.unk30[2] = npc->pos[2];
                FMAP_glb_camera.unk30[3] = 1.0f;
                switch (FMAP_ChkID(FMAP_glb_camera.target)) {
                case 0:
                    FMAP_glb_camera.unk30[1] += 1.5f;
                    break;
                case 1:
                case 10:
                    FMAP_glb_camera.unk30[1] += 7.0f;
                    break;
                }
            }
        } else {
            FMAP_glb_camera.unk30[0] = FMAP_glb_player.pos[0];
            FMAP_glb_camera.unk30[1] = FMAP_glb_player.pos[1];
            FMAP_glb_camera.unk30[2] = FMAP_glb_player.pos[2];
            FMAP_glb_camera.unk30[3] = 1.0f;
            switch (map->type) {
            case 1:
                npc = FMAP_getNpcData(-1, 1, -1);
                kind = 1;
                if (npc == NULL) {
                    npc = FMAP_getNpcData(-1, 0x44C, -1);
                    if (npc != NULL) {
                        kind = 2;
                    }
                }
                break;
            case 2:
                npc = FMAP_getNpcData(-1, 0x44C, -1);
                kind = 2;
                if (npc == NULL) {
                    npc = FMAP_getNpcData(-1, 1, -1);
                    if (npc != NULL) {
                        kind = 1;
                    }
                }
                break;
            }
            if (npc != NULL) {
                switch (kind) {
                case 1:
                    FMAP_glb_camera.unk30[1] += 1.4f;
                    break;
                case 2:
                    FMAP_glb_camera.unk30[1] += 7.0f;
                    break;
                }
            }
        }
        func_00535010(FMAP_glb_camera.unk30, FMAP_glb_camera.unk20, FMAP_glb_camera.unk30);
        func_00535298(FMAP_glb_camera.unk20, FMAP_glb_camera.unk30);
        dx = FMAP_glb_camera.unk20[0] - FMAP_glb_camera.unk30[0];
        dz = FMAP_glb_camera.unk20[2] - FMAP_glb_camera.unk30[2];
        dist = dx * dx + dz * dz;
        switch (kind) {
        case 1:
            if (dist < 1.0f && dist != 0.0) {
                /* close enough: keep the height */
            } else if (dist < 9.0f && dist != 0.0) {
                dist = sqrt(dist);
                FMAP_glb_camera.unk30[1] = FMAP_glb_camera.unk30[1] - (dist - 1.0f) * 0.7 * 0.5;
            } else if (dist < 100.0f && dist != 0.0) {
                FMAP_glb_camera.unk30[1] = FMAP_glb_camera.unk30[1] - 0.7;
            } else if (dist < 225.0f && dist != 0.0) {
                dist = sqrt(dist);
                FMAP_glb_camera.unk30[1] = FMAP_glb_camera.unk30[1] - ((15.0f - dist) * 0.85 / 5.0 - 0.15);
            } else {
                FMAP_glb_camera.unk30[1] = FMAP_glb_camera.unk30[1] + 0.15;
            }
            break;
        case 2:
            if (dist < 25.0f && dist != 0.0) {
                /* close enough: keep the height */
            } else if (dist < 225.0f && dist != 0.0) {
                dist = sqrt(dist);
                FMAP_glb_camera.unk30[1] = FMAP_glb_camera.unk30[1] - (dist - 5.0f) * 4.5 / 10.0;
            } else {
                FMAP_glb_camera.unk30[1] = FMAP_glb_camera.unk30[1] - 4.5;
            }
            break;
        }
        FMAP_glb_camera.moved = 1;
        if (work->camera[0] != -1) {
            camera = B3D_GetCamera(work->camera[0]);
            camera->unk34 = map->camNear;
            camera->unk38 = map->camFar;
            if (camera->unk34 > 1.0f) {
                camera->unk34 = 1.0f;
            }
            if (camera->unk54 >= camera->unk38) {
                camera->unk54 = camera->unk38 - 1.0f;
            }
            pos = &camera->matrix->pos;
            pos->x = FMAP_glb_camera.unk20[0];
            pos->y = FMAP_glb_camera.unk20[1];
            pos->z = FMAP_glb_camera.unk20[2];
            at.x = FMAP_glb_camera.unk30[0];
            at.y = FMAP_glb_camera.unk30[1];
            at.z = FMAP_glb_camera.unk30[2];
            B3D_SetMatrixLookAt(camera->matrix, &at, &D_0058DDE0);
        }
        break;
    }
}
