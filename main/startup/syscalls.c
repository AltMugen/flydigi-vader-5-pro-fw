/* Newlib hooks. The firmware has no files; the formatter takes its buffers
 * from the heap. */
#include <errno.h>
#include <stdint.h>

/* The linker script places the heap. */
extern char _heap_start[], _heap_end[];

/* Newlib calls these by name and declares none of them. */
void *_sbrk(int increment);
void _init(void);
void _fini(void);

void *_sbrk(int increment)
{
    static char *heap;
    if (!heap)
        heap = _heap_start;
    char *next = heap + increment;
    if (next < _heap_start || next > _heap_end) {
        errno = ENOMEM;
        return (void *)-1;
    }
    char *previous = heap;
    heap = next;
    return previous;
}

void _init(void) {}

void _fini(void) {}
