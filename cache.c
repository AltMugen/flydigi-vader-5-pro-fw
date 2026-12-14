/* The caches in the controller's RF firmware. Field names describe observed offsets. */
#include "platform.h"
#include "protocol.h"

extern void *memcpy(void *, const void *, unsigned);
extern int send_other(const u8 *, u8);

typedef struct {
    u8 type, flags;
    u16 mask, buttons;
    u8 lt, rt;
    u16 lx, ly, rx, ry;
    u8 extra;
    u16 extra_x, extra_y;
    u8 values[4], other;
    u16 ext;
} Fields;

typedef struct {
    u8 header[3];
    Fields data;
    u8 checksum;
} Report;

typedef char check_layout[sizeof(Report) == 32 ? 1 : -1];
extern u8 data20[20], data7[7], pending20, pending7;
extern u8 ee_pending, ee_flags, ef_pending, ef_cache[32];
extern u8 ee_cache[32];

FN(stage20)
void stage20(const u8 *p)
{
    memcpy(data20, p, 20);
    pending20 = 1;
}

FN(stage7)
void stage7(const u8 *p)
{
    memcpy(data7, p, 7);
    pending7 = 1;
}

FN(clear_extra)
void clear_extra(Fields *p, u8 *last)
{
    u8 *v = (u8 *)p;
    v[16] = 0;
    v[17] = 0;
    v[18] = 0;
    v[19] = 0;
    v[20] = 0;
    v[21] = 0;
    v[22] = 0;
    v[23] = 0;
    v[24] = 0;
    v[25] = 0;
    v[26] = 0;
    v[27] = 0;
    if (last)
        *last = 0;
}

FN(stage_ee)
void stage_ee(const u8 *src)
{
    const Fields *in = (const Fields *)(src + 3);
    Fields *out = (Fields *)(ee_cache + 3);
    u8 flags = in->flags;
    u8 extra = flags & GROUP_DESKTOP;
    ee_cache[0] = src[0];
    ee_cache[1] = src[1];
    ee_cache[2] = src[2];
    out->type = INPUT_FULL;
    if (flags & 1) {
        out->mask = in->mask;
        out->buttons = in->buttons;
        out->lt = in->lt;
        out->rt = in->rt;
        out->lx = in->lx;
        out->ly = in->ly;
        out->rx = in->rx;
        out->ry = in->ry;
    }
    if (extra) {
        ee_flags = extra;
        if (flags & 2) {
            out->extra = in->extra;
            out->extra_x = in->extra_x;
            out->extra_y = in->extra_y;
            out->buttons = (out->buttons & 255) | (in->buttons & 0xff00);
        }
        if (flags & 4) {
            out->values[0] = in->values[0];
            out->values[1] = in->values[1];
            out->values[2] = in->values[2];
            out->values[3] = in->values[3];
        }
        if (flags & 8)
            out->other = in->other;
        if (flags & 16) {
            out->ext = in->ext;
            ee_cache[30] = src[30];
        }
    } else {
        ee_flags = 0;
        clear_extra(out, (u8 *)((u32)ee_cache + 30));
        out->buttons &= 255;
    }
    ee_pending = 1;
}

FN(forward_ef)
void forward_ef(void)
{
    send_other(ef_cache, REPORT_SIZE);
    ef_pending = 0;
}
