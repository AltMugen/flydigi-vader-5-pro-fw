#ifndef MAIN_COMPILER_H
#define MAIN_COMPILER_H

/* These weights reproduce block order and register allocation with GCC 12.
 * They were inferred from the 7.2.2.8 image. */
#define likely(condition)   __builtin_expect(!!(condition), 1)
#define unlikely(condition) __builtin_expect(!!(condition), 0)
#define EXPECT(condition, p) __builtin_expect_with_probability(!!(condition), 1, (p))
#define EXPECT_VALUE(expr, value, p) __builtin_expect_with_probability((expr), (value), (p))

#endif
