#ifndef F5_DESKTOP_H
#define F5_DESKTOP_H
#include "platform.h"

enum { MOUSE = 2, KEYBOARD = 4, CONSUMER = 8, SYSTEM = 16 };

typedef struct {
    u8 mouse, mods, key[3], consumer;
    u16 system;
} Desktop;

typedef struct {
    u8 type, groups;
    u16 buttons, extra;
    u8 lt, rt;
    u16 lx, ly, rx, ry;
    u8 mouse;
    s16 dx, dy;
    u8 mods, key[3], consumer;
    u16 system;
} FullInput;

typedef char check_desktop_offsets[__builtin_offsetof(FullInput, system) == 26 ? 1 : -1];
typedef char check_full_input_size[sizeof(FullInput) == 28 ? 1 : -1];
typedef char check_desktop_size[sizeof(Desktop) == 8 ? 1 : -1];

extern u8 desktop_active, next_desktop, desktop_pending;
extern s8 wheel;
extern Desktop held, last_sent;
/* The saved report is word-aligned even though the wire format is packed. */
extern FullInput desktop_data __attribute__((aligned(4)));
extern u32 last_desktop_tick;
extern const u8 masks[4], diff_masks[4];
extern void merge_desktop(u8, const FullInput *, u8, Desktop *);
extern u8 stage_desktop(const Desktop *, const Desktop *, FullInput *, u8 *);
extern int send_other(const u8 *, u8);
extern int send_vendor(const u8 *, u8);
extern int send_desktop(const u8 *, u8);
extern int send_keyboard(u8, const u8 *);
extern int send_mouse(u8, int, int, int);
extern int send_system(u16);
extern int send_consumer(u8);
extern void *memset(void *, int, unsigned);
extern int desktop_empty(const Desktop *);
extern void clear_desktop(Desktop *);
extern void record_desktop(u8, const FullInput *, Desktop *);
#endif
