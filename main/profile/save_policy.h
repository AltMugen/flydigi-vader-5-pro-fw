#ifndef MAIN_PROFILE_SAVE_POLICY_H
#define MAIN_PROFILE_SAVE_POLICY_H

/* When a record that was put into use goes to flash. */
typedef enum {
    SAVE_NOW,   /* on this pass of the device task or the next */
    SAVE_LATER, /* when the record has not changed for a while, so a run of edits costs one write */
    SAVE_NEVER, /* the change is lost with the power; nothing asks for this today */
} SavePolicy;

/* How long SAVE_LATER waits, in passes of the device task. The haptic profile
 * has a wait of its own in system/live_records.c. */
enum { SAVE_DELAY = 10000 };

#endif
