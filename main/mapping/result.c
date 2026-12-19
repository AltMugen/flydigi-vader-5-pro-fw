#include "runtime.h"

void clear_result(MappingResult *result)
{
    if (!result)
        return;
    result->has_keyboard = 0;
    result->has_mouse = 0;
    result->has_media = 0;
    result->has_analog = 0;
    result->has_feedback = 0;
    result->force_left = 0;
    result->force_right = 0;
    result->force_lt = 0;
    result->force_rt = 0;
    result->keyboard.count = 0;
    result->keyboard.modifiers = 0;
    memset(result->keyboard.keys, 0, sizeof result->keyboard.keys);
    memset(result->mouse.buttons, 0, sizeof result->mouse.buttons);
    result->mouse.dx = 0;
    result->mouse.dy = 0;
    result->mouse.wheel = 0;
    result->media.code = UINT8_MAX;
    result->analog.move_x = 0;
    result->analog.move_y = 0;
    result->analog.scroll = 0;
    result->analog.left_stick[0] = 0;
    result->analog.left_stick[1] = 0;
    result->analog.right_stick[0] = 0;
    result->analog.right_stick[1] = 0;
    result->analog.left_trigger = 0;
    result->analog.right_trigger = 0;
    result->analog.motion[0] = 0;
    result->analog.motion[1] = 0;
    result->feedback.left = 0;
    result->feedback.right = 0;
    result->feedback.local_left = 0;
    result->feedback.local_right = 0;
}
