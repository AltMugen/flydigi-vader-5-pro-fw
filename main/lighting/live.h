#ifndef MAIN_LIGHTING_LIVE_H
#define MAIN_LIGHTING_LIVE_H

#include <stdint.h>

/* The copy of the selected slot's lighting record that the animation is
 * decoded from. */

enum { LIGHTING_CAPACITY = 256 };
const uint8_t *lighting_data(void);
uint16_t lighting_size(void);
/* Takes a record from the host. The common default stands for "whatever
 * this model starts with". */
void set_lighting(const void *record, uint16_t length, uint8_t model);
/* Loading from flash: the caller reads the stored record into the buffer
 * and says how long it was. An empty or default record becomes the model's
 * own. */
uint8_t *lighting_buffer(void);
void lighting_loaded(uint16_t length, uint8_t model);

#endif
