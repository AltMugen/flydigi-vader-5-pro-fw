/* What usb/image.c does at the edges of the two slots: which offsets and
 * sizes it takes, which pages it erases, what it writes, and that nothing
 * outside the slot changes. usb_board.c holds the flash. */
#include "usb/image.h"
#include "base/util.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* usb_board.c */
void board_start(void);
uint8_t *flash_at(uint32_t address);
uint8_t *flash_expected(uint32_t address);
void flash_check(const char *calls);
void flash_fail_after(int operations);
void expected_failure(const char *defect, void (*test)(void));
bool sanitized(void);

enum { PAGE = 0x1000 };

typedef struct {
    uint32_t offset, size;
} Span;

static uint32_t start_of(ImageSlot slot)
{
    return image_regions[slot]->start;
}

static uint32_t length_of(ImageSlot slot)
{
    return image_regions[slot]->last + 1 - image_regions[slot]->start;
}

/* The sum of the offset and the size as a host would mean it, without a wrap. */
static void check_contains(void)
{
    for (ImageSlot slot = 0; slot < ARRAY_SIZE(image_regions); ++slot) {
        uint32_t length = length_of(slot);
        const uint32_t edges[] = {
            0,          1,          PAGE,       length - 1,          length,
            length + 1, 0x7fffffff, 0x80000000, UINT32_MAX - length, UINT32_MAX - length + 1,
            UINT32_MAX,
        };
        for (unsigned i = 0; i < ARRAY_SIZE(edges); ++i) {
            for (unsigned j = 0; j < ARRAY_SIZE(edges); ++j) {
                bool fits = (uint64_t)edges[i] + edges[j] <= length;
                assert(image_contains(slot, edges[i], edges[j]) == fits);
            }
        }
    }
    puts("Bounds of the image slots passed");
}

/* Erases and compares the calls and the whole flash. The page that holds the
 * end is erased as well, though never the page after the slot. */
static void erase(ImageSlot slot, Span span)
{
    char calls[2048] = " unlock";
    uint32_t start = start_of(slot);
    for (uint32_t page = span.offset / PAGE * PAGE;
         page <= span.offset + span.size && page < length_of(slot); page += PAGE) {
        size_t used = strlen(calls);
        snprintf(calls + used, sizeof calls - used, " erase:%x", (unsigned)(start + page));
        memset(flash_expected(start + page), 0xff, PAGE);
    }
    strcat(calls, " lock");
    assert(image_erase(slot, span.offset, span.size));
    flash_check(calls);
}

static void check_erase(void)
{
    for (ImageSlot slot = 0; slot < ARRAY_SIZE(image_regions); ++slot) {
        uint32_t length = length_of(slot);
        const Span taken[] = {
            {0, 0},
            {PAGE, 1},
            {2 * PAGE + PAGE - 1, 1},
            {4 * PAGE, PAGE - 1},
            {6 * PAGE, PAGE},
            {8 * PAGE + 2, PAGE},
            {length - 2 * PAGE - 1, 1},
            {length, 0},
            {length - 1, 1},
            {length - PAGE, PAGE},
            {0, length},
        };
        for (unsigned i = 0; i < ARRAY_SIZE(taken); ++i)
            erase(slot, taken[i]);
    }
    puts("Erased pages of the image slots passed");
}

/* A refused span reaches neither the flash controller nor the flash. */
static void check_refused(void)
{
    static const uint8_t data[64];
    for (ImageSlot slot = 0; slot < ARRAY_SIZE(image_regions); ++slot) {
        uint32_t length = length_of(slot);
        uint32_t other = start_of(!slot) - start_of(slot);
        uint32_t record = image_regions[slot]->metadata - start_of(slot);
        const Span refused[] = {
            {0, length + 1},   {1, length},         {length - 1, 2},
            {length, 1},       {length + 1, 0},     {length + 1, 1},
            {0, UINT32_MAX},   {2, UINT32_MAX - 1}, {UINT32_MAX, 1},
            {UINT32_MAX, 2},   {record, 12},        {-PAGE, PAGE},
            {-PAGE, 2 * PAGE}, {other, PAGE},       {length, UINT32_MAX - length + 1},
        };
        for (unsigned i = 0; i < ARRAY_SIZE(refused); ++i) {
            assert(!image_erase(slot, refused[i].offset, refused[i].size));
            assert(!image_write(slot, refused[i].offset, data, refused[i].size));
            flash_check("");
        }
    }
    puts("Spans outside the image slots passed");
}

/* The flash takes halfwords, so an odd size brings the byte after it along. */
static void write(ImageSlot slot, uint32_t offset, uint32_t size)
{
    uint32_t padded = size + (size & 1);
    uint8_t *data = malloc(padded ? padded : 1);
    assert(data);
    for (uint32_t i = 0; i < padded; ++i)
        data[i] = 7 * i + size;
    memcpy(flash_expected(start_of(slot) + offset), data, padded);

    char calls[64];
    if (size)
        snprintf(calls, sizeof calls, " unlock ready program:%u lock", (unsigned)padded / 2);
    else
        strcpy(calls, " unlock ready lock");
    assert(image_write(slot, offset, data, size));
    flash_check(calls);
    free(data);
}

static void check_write(void)
{
    for (ImageSlot slot = 0; slot < ARRAY_SIZE(image_regions); ++slot) {
        uint32_t length = length_of(slot);
        const Span taken[] = {
            {0, 0},
            {0, 1},
            {4, 2},
            {8, 3},
            {PAGE - 2, 60},
            {length, 0},
            {length - 60, 60},
            {length - 60, 59},
            {length - 2, 1},
            {length - 2, 2},
            {0, length},
        };
        for (unsigned i = 0; i < ARRAY_SIZE(taken); ++i)
            write(slot, taken[i].offset, taken[i].size);
    }
    puts("Writes to the image slots passed");
}

/* An activation record goes to its own page and leaves both slots alone. */
static void check_metadata(void)
{
    static const uint16_t record[6] = {0xa5a5, 0xa5a5, 0x1234, 0x5678, 0x9abc, 1};
    for (ImageSlot slot = 0; slot < ARRAY_SIZE(image_regions); ++slot) {
        uint32_t address = image_regions[slot]->metadata;
        char calls[64];
        memset(flash_expected(address), 0xff, PAGE);
        memcpy(flash_expected(address), record, sizeof record);
        assert(image_metadata(slot, (const uint8_t *)record, sizeof record));
        snprintf(calls, sizeof calls, " unlock erase:%x program:6 lock", (unsigned)address);
        flash_check(calls);
    }
    puts("Activation records passed");
}

/* A timeout ends the operation where it stands, with the flash locked. */
static void check_timeouts(void)
{
    static const uint16_t data[4] = {0x1111, 0x2222, 0x3333, 0x4444};
    const uint8_t *source = (const uint8_t *)data;
    uint32_t start = start_of(IMAGE_SPARE);
    uint32_t record = image_regions[IMAGE_SPARE]->metadata;

    flash_fail_after(0);
    assert(!image_erase(IMAGE_SPARE, 0, 2 * PAGE));
    flash_check(" unlock erase:8040000 lock");
    flash_fail_after(1);
    assert(!image_erase(IMAGE_SPARE, 0, 2 * PAGE));
    memset(flash_expected(start), 0xff, PAGE);
    flash_check(" unlock erase:8040000 erase:8041000 lock");

    flash_fail_after(0);
    assert(!image_write(IMAGE_SPARE, 0, source, sizeof data));
    flash_check(" unlock ready lock");
    /* The halfword that timed out has already reached the bus. */
    flash_fail_after(2);
    assert(!image_write(IMAGE_SPARE, 0, source, sizeof data));
    memcpy(flash_expected(start), data, 4);
    flash_check(" unlock ready program:2 lock");

    flash_fail_after(0);
    assert(!image_metadata(IMAGE_SPARE, source, sizeof data));
    flash_check(" unlock erase:8004000 lock");
    flash_fail_after(1);
    assert(!image_metadata(IMAGE_SPARE, source, sizeof data));
    memset(flash_expected(record), 0xff, PAGE);
    memcpy(flash_expected(record), data, 2);
    flash_check(" unlock erase:8004000 program:1 lock");
    puts("Flash timeouts passed");
}

/* The bytes of a report start at an odd address. The Cortex-M3 reads a
 * halfword from there, but C does not promise it. */
static void odd_source(void)
{
    static const _Alignas(2) uint8_t data[5] = {0, 1, 2, 3, 4};
    assert(image_write(IMAGE_SPARE, 0, data + 1, 4));
}

/* The flash cannot program a halfword at an odd address. At the last byte of
 * the slot that halfword would also reach past the slot. */
static void check_odd_offset(void)
{
    static const uint8_t data[64];
    for (ImageSlot slot = 0; slot < ARRAY_SIZE(image_regions); ++slot) {
        uint32_t length = length_of(slot);
        const uint32_t odd[] = {1, 3, PAGE - 1, PAGE + 1, length - 61, length - 3, length - 1};
        for (unsigned i = 0; i < ARRAY_SIZE(odd); ++i) {
            for (uint32_t size = 0; size <= 60; ++size)
                assert(!image_write(slot, odd[i], data, size));
        }
    }
    flash_check("");
    puts("Writes to odd offsets passed");
}

int main(void)
{
    board_start();
    check_contains();
    check_refused();
    check_metadata();
    check_write();
    check_odd_offset();
    check_erase();
    check_timeouts();
    /* Without the sanitizers the host reads the halfword as the chip does. */
    if (sanitized())
        expected_failure("image_write() reads halfwords from an odd address", odd_source);
    return 0;
}
