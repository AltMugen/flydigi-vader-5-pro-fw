/* Newlib hooks. Only the diagnostic output stream is backed by a device. */
#include "driver/serial.h"
#include <errno.h>
#include <stdint.h>
#include <sys/stat.h>

/* The linker script places the heap. */
extern char _heap_start[], _heap_end[];

/* Newlib calls these by name and declares none of them. */
void *_sbrk(int increment);
int _write(int fd, const char *data, int size);
int _read(int fd, char *data, int size);
int _close(int fd);
int _fstat(int fd, struct stat *info);
int _isatty(int fd);
int _lseek(int fd, int offset, int whence);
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

int _write(int fd, const char *data, int size)
{
    for (int i = 0; i < size; i++)
        debug_putc(data[i]);
    return size;
}

int _read(int fd, char *data, int size)
{
    errno = EIO;
    return -1;
}

int _close(int fd)
{
    return -1;
}

int _fstat(int fd, struct stat *info)
{
    info->st_mode = S_IFCHR;
    return 0;
}

int _isatty(int fd)
{
    return 1;
}

int _lseek(int fd, int offset, int whence)
{
    return 0;
}

void _init(void)
{
}

void _fini(void)
{
}
