#ifndef MAIN_XMUL_H
#define MAIN_XMUL_H

#include <stdint.h>

typedef uint32_t Binding;

enum {
    BINDING_NONE, BINDING_BUTTON, BINDING_TURBO, BINDING_OTHER, BINDING_STICK
};

int xmul_binding(const uint8_t *data, unsigned size, uint8_t source,
                 Binding *binding, uint8_t *target);
int xmul_set_button(uint8_t *data, unsigned *size, unsigned limit,
                    uint8_t source, uint8_t target, uint8_t flags);
int xmul_set_turbo(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t target);
int xmul_set_grip(uint8_t *data, unsigned *size, unsigned limit, uint8_t level);
int xmul_set_stick(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t axis);

#endif
