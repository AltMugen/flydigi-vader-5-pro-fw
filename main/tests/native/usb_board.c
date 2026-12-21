/* The hardware under usb/ for the native tests: plain memory at the addresses
 * of the USB controller, its packet memory, the flash controller and the
 * flash, and the peripheral library's flash calls, which work on that memory
 * and write down what they are asked. The registers do nothing by themselves;
 * in particular a STAT bit of an endpoint register does not toggle. */
#include <stm32f10x_flash.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE MAP_FIXED
#endif

/* The tests that link this file declare these functions themselves. */
void board_start(void);
uint8_t *flash_at(uint32_t address);
uint8_t *flash_expected(uint32_t address);
void flash_check(const char *calls);
void flash_fail_after(int operations);
void expected_failure(const char *defect, void (*test)(void));
bool sanitized(void);

enum {
    ERASE_PAGE = 0x1000,
    /* One page more than the chip has, to see what goes past the last slot. */
    FLASH_BYTES = 0x80000 + ERASE_PAGE,
    PERIPHERALS = 0x40000000,
    PERIPHERAL_BYTES = 0x30000,
    UNIQUE_ID = 0x1fff0000,
    UNIQUE_ID_BYTES = 0x10000,
};

static struct {
    /* What the flash must hold, next to what it does hold. */
    uint8_t expected[FLASH_BYTES];
    /* The calls since the last flash_check(), each after a space. A run of
     * programmed halfwords is one entry with their number. */
    char calls[2048];
    unsigned programmed;
    bool unlocked;
    /* Operations that still succeed. The one after them times out. Negative
     * when none is to fail. */
    int succeed;
} flash = {.succeed = -1};

static void map(uint32_t address, size_t size)
{
    void *wanted = (void *)(uintptr_t)address;
    void *got = mmap(wanted, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(got == wanted);
}

/* No byte of the filled flash is 0xff, so an erase always shows. */
void board_start(void)
{
    map(FLASH_BASE, FLASH_BYTES);
    map(PERIPHERALS, PERIPHERAL_BYTES);
    map(UNIQUE_ID, UNIQUE_ID_BYTES);
    for (uint32_t i = 0; i < FLASH_BYTES; ++i)
        flash.expected[i] = (i ^ i >> 8 ^ i >> 16) % 251;
    memcpy(flash_at(FLASH_BASE), flash.expected, FLASH_BYTES);
}

uint8_t *flash_at(uint32_t address)
{
    return (uint8_t *)(uintptr_t)address;
}

uint8_t *flash_expected(uint32_t address)
{
    return &flash.expected[address - FLASH_BASE];
}

static void note(const char *call)
{
    size_t used = strlen(flash.calls);
    size_t room = sizeof flash.calls - used;
    int size;
    if (flash.programmed) {
        size = snprintf(flash.calls + used, room, " program:%u%s", flash.programmed, call);
        flash.programmed = 0;
    } else {
        size = snprintf(flash.calls + used, room, "%s", call);
    }
    assert(size >= 0 && (size_t)size < room);
}

/* These were the calls since the last check, the flash is locked again and all
 * of it holds what is expected. */
void flash_check(const char *calls)
{
    note("");
    if (strcmp(flash.calls, calls) != 0) {
        fprintf(stderr, "flash calls:%s\nexpected:%s\n", flash.calls, calls);
        abort();
    }
    flash.calls[0] = 0;
    assert(!flash.unlocked && !(FLASH->CR & FLASH_CR_PG));
    assert(!memcmp(flash_at(FLASH_BASE), flash.expected, FLASH_BYTES));
}

void flash_fail_after(int operations)
{
    flash.succeed = operations;
}

static FLASH_Status operation(void)
{
    assert(flash.unlocked);
    if (flash.succeed < 0)
        return FLASH_COMPLETE;
    if (flash.succeed > 0) {
        --flash.succeed;
        return FLASH_COMPLETE;
    }
    flash.succeed = -1;
    return FLASH_TIMEOUT;
}

void FLASH_Unlock(void)
{
    note(" unlock");
    flash.unlocked = true;
}

void FLASH_Lock(void)
{
    note(" lock");
    flash.unlocked = false;
}

void FLASH_ClearFlag(uint32_t flags)
{
    assert(flash.unlocked);
}

FLASH_Status FLASH_ErasePage(uint32_t page)
{
    char call[32];
    snprintf(call, sizeof call, " erase:%x", (unsigned)page);
    note(call);
    assert(page % ERASE_PAGE == 0);
    FLASH_Status status = operation();
    if (status == FLASH_COMPLETE)
        memset(flash_at(page), 0xff, ERASE_PAGE);
    return status;
}

/* image.c calls this once before it programs and once after each halfword. */
FLASH_Status FLASH_WaitForLastOperation(uint32_t timeout)
{
    if (FLASH->CR & FLASH_CR_PG)
        ++flash.programmed;
    else
        note(" ready");
    return operation();
}

/* A defect that only a sanitizer sees passes in a build without them. */
bool sanitized(void)
{
#if defined(__SANITIZE_ADDRESS__)
    return true;
#elif defined(__has_feature)
    return __has_feature(address_sanitizer);
#else
    return false;
#endif
}

/* Runs a test of a known defect in a process of its own. The test must fail
 * there, on an assertion, a sanitizer's report or a signal. Once the defect is
 * fixed it passes, and this asks for the mark to go: call it directly then. */
void expected_failure(const char *defect, void (*test)(void))
{
    fflush(NULL);
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        /* USB_DEFECTS=1 shows how each of them fails. */
        if (!getenv("USB_DEFECTS") && !freopen("/dev/null", "w", stderr))
            _exit(0);
        test();
        _exit(0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child);
    if (WIFEXITED(status) && !WEXITSTATUS(status)) {
        fprintf(stderr, "Passes now, so it is no expected failure: %s\n", defect);
        abort();
    }
    printf("Expected failure: %s\n", defect);
}
