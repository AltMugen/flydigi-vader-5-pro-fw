#include <stdint.h>

typedef struct {
    uint16_t start, end, reserved, opposite_start, opposite_end;
    uint16_t wraps;
} AngleRange;

const AngleRange direction_ranges[12] = {
    {45, 135, 0, 225, 315, 0}, {135, 225, 0, 315, 45, 1},
    {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0},
    {67, 112, 0, 247, 292, 0}, {157, 202, 0, 337, 22, 1},
    {112, 157, 0, 22, 67, 0}, {202, 247, 0, 292, 337, 0},
    {22, 157, 0, 202, 337, 0}, {112, 247, 0, 292, 67, 1},
    {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0},
};
