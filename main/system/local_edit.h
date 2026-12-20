#ifndef MAIN_LOCAL_EDIT_H
#define MAIN_LOCAL_EDIT_H

#include <stdint.h>

/* An edit that a gesture on the controller makes to a slot's mapping. */

enum { LOCAL_EDIT_BUTTON = 1, LOCAL_EDIT_TURBO, LOCAL_EDIT_GRIP, LOCAL_EDIT_STICK };

typedef struct {
    uint8_t operation; /* LOCAL_EDIT_* */
    uint8_t slot, source, target;
} LocalEdit;

void local_edit_init(void);
void edit_mapping(const LocalEdit *edit);

#endif
