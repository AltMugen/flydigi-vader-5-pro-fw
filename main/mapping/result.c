#include "runtime.h"

void clear_result(MappingResult *result)
{
    if (!result)
        return;
    result->keyboard = 0;
    result->mouse = 0;
    result->system = 0;
    result->analog = 0;
    result->reserved = 0;
    result->force_left = 0;
    result->force_right = 0;
    result->force_lt = 0;
    result->force_rt = 0;
    result->key_count = 0;
    result->modifiers = 0;
    memset(result->keys, 0, sizeof result->keys);
    memset(result->mouse_buttons, 0, sizeof result->mouse_buttons);
    result->dx = 0;
    result->dy = 0;
    result->wheel = 0;
    result->media = UINT8_MAX;
    result->move_x = 0;
    result->move_y = 0;
    result->scroll = 0;
    result->left_stick[0] = 0;
    result->left_stick[1] = 0;
    result->right_stick[0] = 0;
    result->right_stick[1] = 0;
    result->left_trigger = 0;
    result->right_trigger = 0;
    result->motion[0] = 0;
    result->motion[1] = 0;
    result->left = 0;
    result->right = 0;
    result->local_left = 0;
    result->local_right = 0;
}
