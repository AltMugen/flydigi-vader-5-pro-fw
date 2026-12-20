#ifndef MAIN_LOCAL_EDIT_H
#define MAIN_LOCAL_EDIT_H

#include <stdint.h>

/* An edit that a gesture on the controller makes to a slot's mapping. */

typedef enum {
    LOCAL_EDIT_BUTTON = 1, /* binds the source button to the target button */
    LOCAL_EDIT_TURBO,      /* toggles turbo on the source button */
    LOCAL_EDIT_GRIP,       /* sets the grip level, which is in source */
    LOCAL_EDIT_STICK       /* binds the source button to a stick direction */
} LocalEditOp;

typedef struct {
    LocalEditOp operation;
    uint8_t slot, source, target;
} LocalEdit;

void local_edit_init(void);
void edit_mapping(const LocalEdit *edit);

#endif
