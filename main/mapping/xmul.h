#ifndef MAIN_MAPPING_XMUL_H
#define MAIN_MAPPING_XMUL_H

#include "mapping/format.h"
#include <stdint.h>

typedef uint32_t Binding;

enum { BINDING_NONE, BINDING_BUTTON, BINDING_TURBO, BINDING_OTHER, BINDING_STICK };

XmulError xmul_binding(const uint8_t *data, unsigned size, uint8_t source, Binding *binding,
                       uint8_t *target);
XmulError xmul_set_button(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                          uint8_t target, uint8_t flags);
XmulError xmul_set_turbo(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                         uint8_t target);
XmulError xmul_set_grip(uint8_t *data, unsigned *size, unsigned limit, uint8_t level);
XmulError xmul_set_stick(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                         uint8_t axis);

#endif
