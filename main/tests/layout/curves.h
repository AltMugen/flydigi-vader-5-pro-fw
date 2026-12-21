#include "mapping/engine_io.h"

static inline void layout_curves(void)
{
    /* The sample and the frame around the curves. The engine hands them over
     * in memory, so there is no report to read them from. */
    OFFSET(MappingInput, accel);
    OFFSET(MappingInput, gyro);
    OFFSET(MappingInput, left);
    OFFSET(MappingInput, lt);
    OFFSET(MappingInput, sticks);
    SIZE(FrameResult);
    OFFSET(FrameResult, extra.feedback);
    OFFSET(FrameResult, extra.mouse.dx);
    OFFSET(FrameResult, lt);
    OFFSET(FrameResult, sticks);
}
