#ifndef F5_DESKTOP_H
#define F5_DESKTOP_H
#include "protocol.h"

typedef struct {
    u8 mouse, mods, key[3], consumer;
    u16 system;
} Desktop;

typedef char check_desktop_size[sizeof(Desktop) == 8 ? 1 : -1];

extern u8 desktop_active;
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
extern int desktop_empty(const Desktop *);
extern void clear_desktop(Desktop *);
extern void record_desktop(u8, const FullInput *, Desktop *);
#endif
