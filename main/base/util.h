#ifndef MAIN_UTIL_H
#define MAIN_UTIL_H

/* The number of elements of an array. Not for a pointer: that compiles and
 * gives the wrong answer. */
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))

#endif
