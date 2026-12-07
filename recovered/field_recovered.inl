f32 func_00521B50(f32 *pos, FmapHitFace *face)
{
    return (-face->plane[0] * pos[0] - face->plane[2] * pos[2] - face->plane[3]) / face->plane[1];
}
s32 func_00521B88(f32 *pos, FmapHitFace *face)
{
    FmapHitTri *tri = (FmapHitTri *)face;
    f32 x = pos[0];
    f32 z = pos[2];
    s16 i;
    s16 next;

    next = 1;
    for (i = 0; i < 3; i++) {
        if (-(tri->vtx[next].z - tri->vtx[i].z) * (x - tri->vtx[i].x)
            + (tri->vtx[next].x - tri->vtx[i].x) * (z - tri->vtx[i].z) > 0.0) {
            return 0;
        }
        if (++next >= 3) {
            next = 0;
        }
    }
    return 1;
}
f32 FMAP_getHoukouKeyVector(s32 unused, f32 out[4], f32 walkSpeed, f32 runSpeed, f32 maxSpeed)
{
    f32 vec[4];
    f32 speed;
    s16 stickX;
    s16 stickY;
    u16 buttons;

    vec[0] = 0.0f;
    vec[1] = 0.0f;
    vec[2] = 0.0f;
    vec[3] = 1.0f;
    stickX = D_003C9890;
    stickY = D_003C9898;
    if (stickX != 0 || stickY != 0) {
        f32 tilt = (sqrt((f32)(stickX * stickX + stickY * stickY)) - 52.3259f) / 75.6741f;

        speed = walkSpeed + (maxSpeed - walkSpeed) * tilt * 1.4285715f;
        if (maxSpeed < speed) {
            speed = runSpeed;
        }
        vec[0] = stickX;
        vec[1] = 0.0f;
        vec[2] = stickY;
        sceVu0Normalize(vec, vec);
    } else {
        buttons = D_003C98A8;
        if (buttons & 0x8000) {
            vec[0] = -1.0f;
        }
        if (buttons & 0x2000) {
            vec[0] += 1.0f;
        }
        if (buttons & 0x1000) {
            vec[2] -= 1.0f;
        }
        if (buttons & 0x4000) {
            vec[2] += 1.0f;
        }
        if (vec[0] == 0.0f && vec[2] == 0.0f) {
            return 0.0f;
        }
        sceVu0Normalize(vec, vec);
        speed = runSpeed;
        if (!(buttons & 0x80)) {
            speed = walkSpeed;
        }
    }
    vec[0] *= speed;
    vec[1] *= speed;
    vec[2] *= speed;
    if (out) {
        sceVu0CopyVector(out, vec);
    }
    return speed;
}
