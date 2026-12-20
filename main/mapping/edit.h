#ifndef MAIN_MAPPING_EDIT_H
#define MAIN_MAPPING_EDIT_H

#include "mapping/format.h"
#include <stdint.h>

/* What an edit binds a key to. */
typedef enum { EDIT_BUTTON, EDIT_TURBO, EDIT_STICK } EditKind;

/* The directions a key can push a stick in, in the order a stick binding
 * numbers them: up, down, left and right on the left stick, then the same on
 * the right. An edit writes the full deflection given here; a reader takes
 * any deflection of the same sign. */
enum { STICK_DIRECTIONS = 8 };

typedef struct {
    uint8_t type; /* ACTION_LEFT_STICK or ACTION_RIGHT_STICK */
    int8_t x, y;
} StickDirection;

extern const StickDirection stick_directions[STICK_DIRECTIONS];

XmulError edit_binding(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, EditKind kind,
                       uint8_t target, uint8_t flags);
XmulError edit_curves(uint8_t *data, unsigned *size, unsigned limit, CurveTag left_tag,
                      CurveTag right_tag, uint8_t field, uint8_t left, uint8_t right);

#endif
