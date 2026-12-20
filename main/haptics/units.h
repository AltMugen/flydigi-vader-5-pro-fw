#ifndef MAIN_HAPTIC_UNITS_H
#define MAIN_HAPTIC_UNITS_H

enum {
    GAIN_UNITY = 64,        /* a channel gain that leaves the samples as they are */
    SAMPLE_CENTER = 128,    /* the unsigned 8-bit sample that means no motion */
    RELEASE_HYSTERESIS = 10 /* trigger travel below the press point where a program lets go */
};

#endif
