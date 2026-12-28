/* A profile block on its way in from a host: whole, in pieces of any order, or
 * as edits of the mapping in use. The records behind it are stand-ins. */
#include "base/crc.h"
#include "protocol/profile_upload.h"
#include "system/live_records.h"
#include "system/haptic_config.h"
#include "system/stick_config.h"
#include "system/rebound_config.h"

static uint32_t generation;
static bool hcfg_present = true;
static uint32_t profile_generation_value;
uint32_t profile_generation(void)
{
    return profile_generation_value;
}
bool hcfg_available(void)
{
    return hcfg_present;
}
uint32_t hcfg_generation(void)
{
    return generation;
}
static uint32_t dbgeneration;
static bool dbcf_present = true;
bool dbcf_available(void)
{
    return dbcf_present;
}
uint32_t dbcf_generation(void)
{
    return dbgeneration;
}
static uint32_t rbgeneration;
static bool rbcf_present = true;
bool rbcf_available(void)
{
    return rbcf_present;
}
uint32_t rbcf_generation(void)
{
    return rbgeneration;
}
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t current[MAPPING_CAPACITY];
static uint16_t current_size;

static uint8_t applied[MAPPING_CAPACITY];
static uint16_t applied_size;
static CurrentRecord applied_kind;
static unsigned applications;
static bool record_refuses;

uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    assert(kind == CURRENT_MAPPING);
    if (!current_size || current_size > capacity)
        return 0;
    memcpy(out, current, current_size);
    return current_size;
}

bool set_snapshot(CurrentRecord kind, uint8_t *data, uint16_t size, SavePolicy save)
{
    assert(save == SAVE_LATER && size <= sizeof applied);
    if (record_refuses)
        return false;
    memcpy(applied, data, size);
    applied_size = size;
    applied_kind = kind;
    ++applications;
    return true;
}

static BlockDigest digest(const uint8_t *data, uint16_t size)
{
    return (BlockDigest){size, crc32(data, size)};
}

static bool same(BlockDigest a, BlockDigest b)
{
    return a.size == b.size && a.crc == b.crc;
}

static bool idle(void)
{
    return profile_upload()->mode == UPLOAD_IDLE;
}

static void fill(uint8_t *data, unsigned size, unsigned seed)
{
    for (unsigned i = 0; i < size; ++i)
        data[i] = seed + i * 7 + i / 256;
}

/* Commits the transfer and checks that this block reached the record. */
static void expect_applied(CurrentRecord kind, const uint8_t *data, uint16_t size)
{
    unsigned before = applications;
    BlockDigest held;
    assert(profile_upload_commit(digest(data, size), &held));
    assert(same(held, digest(data, size)) && idle());
    assert(applications == before + 1 && applied_kind == kind && applied_size == size);
    assert(!memcmp(applied, data, size));
}

static void check_begin(void)
{
    BlockDigest any = {100, 0};
    for (CurrentRecord kind = CURRENT_LINK; kind <= CURRENT_GYRO; ++kind) {
        bool taken = kind == CURRENT_LIGHTING || kind == CURRENT_MAPPING;
        assert(profile_upload_begin(kind, any) == taken);
        assert(profile_upload()->mode == (taken ? UPLOAD_FULL : UPLOAD_IDLE));
        if (taken)
            assert(profile_upload()->kind == kind && profile_upload()->used == 0);
    }

    static const uint16_t sizes[] = {0, 1, MAPPING_CAPACITY, MAPPING_CAPACITY + 1, UINT16_MAX};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
        /* One that is turned down also drops the transfer before it. */
        assert(profile_upload_begin(CURRENT_MAPPING, any) && !idle());
        bool taken = sizes[i] >= 1 && sizes[i] <= MAPPING_CAPACITY;
        assert(profile_upload_begin(CURRENT_MAPPING, (BlockDigest){sizes[i], 0}) == taken);
        assert(idle() == !taken);
    }

    assert(profile_upload_begin(CURRENT_LIGHTING, any));
    profile_upload_abort();
    assert(idle());
    puts("The start of an upload passed");
}

static void check_full_upload(void)
{
    /* 0xcbf43926 is the published check value of CRC-32. */
    static const uint8_t digits[] = "123456789";
    BlockDigest held, published = {9, 0xcbf43926};
    assert(profile_upload_begin(CURRENT_LIGHTING, published));
    assert(profile_upload_write(0, digits, 9));
    assert(profile_upload_commit(published, &held) && same(held, published));
    assert(applied_kind == CURRENT_LIGHTING && applied_size == 9 && !memcmp(applied, digits, 9));

    /* A block of the largest size in pieces, the last piece first. */
    static uint8_t block[MAPPING_CAPACITY];
    fill(block, sizeof block, 1);
    assert(profile_upload_begin(CURRENT_MAPPING, digest(block, sizeof block)));
    for (int offset = sizeof block - 32; offset >= 0; offset -= 32) {
        assert(profile_upload_write(offset, block + offset, 32));
        assert(profile_upload()->used == sizeof block);
    }
    expect_applied(CURRENT_MAPPING, block, sizeof block);

    /* In order, with a piece sent again: used follows the highest byte. */
    assert(profile_upload_begin(CURRENT_MAPPING, digest(block, 300)));
    assert(profile_upload_write(0, block, 200) && profile_upload()->used == 200);
    assert(profile_upload_write(50, block + 50, 20) && profile_upload()->used == 200);
    assert(profile_upload_write(200, block + 200, 100) && profile_upload()->used == 300);
    assert(profile_upload_write(300, NULL, 0) && profile_upload()->used == 300);
    expect_applied(CURRENT_MAPPING, block, 300);

    /* Bytes that never came are zero, not what the last transfer left. */
    memset(block + 10, 0, 80);
    assert(profile_upload_begin(CURRENT_MAPPING, digest(block, 100)));
    assert(profile_upload_write(0, block, 10) && profile_upload_write(90, block + 90, 10));
    expect_applied(CURRENT_MAPPING, block, 100);
    puts("Whole blocks in pieces passed");
}

static void check_write_bounds(void)
{
    static const struct {
        uint16_t size, offset;
        uint8_t count;
        bool taken;
    } cases[] = {
        {100, 90, 10, true},
        {100, 90, 11, false},
        {100, 99, 1, true},
        {100, 100, 1, false},
        {100, 101, 0, false},
        {MAPPING_CAPACITY, MAPPING_CAPACITY - 255, 255, true},
        {MAPPING_CAPACITY, MAPPING_CAPACITY - 254, 255, false},
        /* This one ends at 10 in 16 bits. */
        {100, UINT16_MAX, 11, false},
    };
    uint8_t piece[255], expected[MAPPING_CAPACITY];
    memset(piece, 0xee, sizeof piece);
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        uint16_t end = cases[i].offset + cases[i].count;
        assert(profile_upload_begin(CURRENT_MAPPING, (BlockDigest){cases[i].size, 0}));
        memcpy(expected, profile_upload()->data, sizeof expected);
        assert(profile_upload_write(cases[i].offset, piece, cases[i].count) == cases[i].taken);
        assert(idle() == !cases[i].taken);
        assert(profile_upload()->used == (cases[i].taken ? end : 0));
        if (cases[i].taken)
            memcpy(expected + cases[i].offset, piece, cases[i].count);
        assert(!memcmp(expected, profile_upload()->data, sizeof expected));
    }
    puts("The bounds of a piece passed");
}

static void check_commit(void)
{
    uint8_t block[64];
    fill(block, sizeof block, 9);
    BlockDigest good = digest(block, sizeof block), held;
    BlockDigest other_size = {good.size - 1, good.crc}, other_crc = {good.size, good.crc ^ 1};
    unsigned before = applications;

    /* The host changes its mind about the size or the CRC. */
    const BlockDigest wrong[] = {other_size, other_crc};
    for (unsigned i = 0; i < 2; ++i) {
        assert(profile_upload_begin(CURRENT_MAPPING, good));
        assert(profile_upload_write(0, block, sizeof block));
        assert(!profile_upload_commit(wrong[i], &held) && idle() && same(held, good));
    }

    /* It repeats its digest, but the bytes are others, or too few. The answer
     * says what did arrive. */
    assert(profile_upload_begin(CURRENT_MAPPING, other_crc));
    assert(profile_upload_write(0, block, sizeof block));
    assert(!profile_upload_commit(other_crc, &held) && idle() && same(held, good));
    assert(profile_upload_begin(CURRENT_MAPPING, good));
    assert(profile_upload_write(0, block, 40));
    assert(!profile_upload_commit(good, &held) && idle() && same(held, digest(block, 40)));

    /* What is announced now did arrive, but is not what the start named. */
    assert(profile_upload_begin(CURRENT_MAPPING, good));
    assert(profile_upload_write(0, block, 40));
    assert(!profile_upload_commit(digest(block, 40), &held) && idle());
    assert(profile_upload_begin(CURRENT_MAPPING, other_crc));
    assert(profile_upload_write(0, block, sizeof block));
    assert(!profile_upload_commit(good, &held) && idle());

    /* The record itself turns the block down. */
    record_refuses = true;
    assert(profile_upload_begin(CURRENT_MAPPING, good));
    assert(profile_upload_write(0, block, sizeof block));
    assert(!profile_upload_commit(good, &held) && idle() && same(held, good));
    record_refuses = false;
    assert(applications == before);

    /* None of it stands in the way of the next transfer. */
    assert(profile_upload_begin(CURRENT_MAPPING, good));
    assert(profile_upload_write(0, block, sizeof block));
    expect_applied(CURRENT_MAPPING, block, sizeof block);
    puts("The commit and what it turns down passed");
}

/* Starts an edit of a current mapping of the given size. */
static void begin_delta(uint16_t size, BlockDigest expected)
{
    current_size = size;
    fill(current, size, 3);
    BlockDigest held;
    assert(profile_upload_begin_delta(CURRENT_MAPPING, digest(current, size), expected, &held));
    assert(same(held, digest(current, size)));
    const Upload *upload = profile_upload();
    assert(upload->mode == UPLOAD_DELTA && upload->used == size);
    assert(!memcmp(upload->data, current, size));
}

static void check_begin_delta(void)
{
    BlockDigest any = {50, 0}, none = {0}, held;
    begin_delta(200, any);
    BlockDigest base = digest(current, current_size);

    /* Turned down before the mapping is read. */
    for (CurrentRecord kind = CURRENT_LINK; kind <= CURRENT_GYRO; ++kind) {
        if (kind == CURRENT_MAPPING)
            continue;
        begin_delta(200, any);
        held = any;
        assert(!profile_upload_begin_delta(kind, base, any, &held));
        assert(same(held, none) && idle());
    }
    static const uint16_t sizes[] = {0, MAPPING_CAPACITY + 1};
    for (unsigned i = 0; i < 2; ++i) {
        begin_delta(200, any);
        held = any;
        BlockDigest expected = {sizes[i], 0};
        assert(!profile_upload_begin_delta(CURRENT_MAPPING, base, expected, &held));
        assert(same(held, none) && idle());
    }
    begin_delta(200, (BlockDigest){MAPPING_CAPACITY, 0});

    /* The host edited something else: it learns what the controller holds. */
    const BlockDigest wrong[] = {{base.size + 1, base.crc}, {base.size, base.crc ^ 1}};
    for (unsigned i = 0; i < 2; ++i) {
        begin_delta(200, any);
        assert(!profile_upload_begin_delta(CURRENT_MAPPING, wrong[i], any, &held));
        assert(same(held, base) && idle());
    }

    /* Without a mapping there is nothing to edit, even if the host says so. */
    begin_delta(200, any);
    current_size = 0;
    assert(!profile_upload_begin_delta(CURRENT_MAPPING, none, any, &held));
    assert(held.size == 0 && idle());
    puts("The start of an edit passed");
}

/* What a splice has to leave behind, put together from its three parts.
 * Returns the length. */
static uint16_t spliced(uint8_t *out, const uint8_t *in, uint16_t size, uint16_t offset,
                        uint16_t remove, const uint8_t *bytes, uint8_t count)
{
    unsigned length = 0;
    for (unsigned i = 0; i < offset; ++i)
        out[length++] = in[i];
    for (unsigned i = 0; i < count; ++i)
        out[length++] = bytes[i];
    for (unsigned i = offset + remove; i < size; ++i)
        out[length++] = in[i];
    return length;
}

static void check_splice(void)
{
    static const struct {
        uint16_t size, offset, remove;
        uint8_t count;
        bool taken;
    } cases[] = {
        /* Insert at the start, inside and at the end. */
        {100, 0, 0, 20, true},
        {100, 40, 0, 20, true},
        {100, 100, 0, 20, true},
        /* Remove there, and everything. */
        {100, 0, 20, 0, true},
        {100, 40, 20, 0, true},
        {100, 80, 20, 0, true},
        {100, 0, 100, 0, true},
        /* Replace by as much, by more, by less, and the whole block. */
        {100, 40, 20, 20, true},
        {100, 40, 10, 30, true},
        {100, 40, 30, 10, true},
        {100, 0, 100, 255, true},
        /* An edit of nothing. */
        {100, 0, 0, 0, true},
        {100, 100, 0, 0, true},
        /* Past the end. */
        {100, 101, 0, 0, false},
        {100, 101, 0, 5, false},
        {100, 100, 1, 5, false},
        {100, 80, 21, 5, false},
        {100, 0, 101, 0, false},
        {100, UINT16_MAX, 0, 5, false},
        /* These cuts end at 9 and 99 in 16 bits. */
        {100, 10, UINT16_MAX, 5, false},
        {100, 100, UINT16_MAX, 5, false},
        /* Up to the capacity and over it. */
        {MAPPING_CAPACITY - 255, 7, 0, 255, true},
        {MAPPING_CAPACITY - 254, 7, 0, 255, false},
        {MAPPING_CAPACITY, 0, 0, 1, false},
        {MAPPING_CAPACITY, MAPPING_CAPACITY, 0, 1, false},
        {MAPPING_CAPACITY, 1000, 10, 10, true},
        {MAPPING_CAPACITY, 1000, 10, 11, false},
        {MAPPING_CAPACITY, 0, MAPPING_CAPACITY, 0, true},
    };
    uint8_t piece[255], expected[MAPPING_CAPACITY];
    for (unsigned i = 0; i < sizeof piece; ++i)
        piece[i] = 0x80 ^ i * 5;
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        uint16_t length = cases[i].size, offset = cases[i].offset, remove = cases[i].remove;
        uint8_t count = cases[i].count;
        begin_delta(length, (BlockDigest){1, 0});
        memcpy(expected, current, length);
        assert(profile_upload_splice(offset, remove, piece, count) == cases[i].taken);
        assert(idle() == !cases[i].taken);
        if (cases[i].taken)
            length = spliced(expected, current, length, offset, remove, piece, count);
        assert(profile_upload()->used == length);
        assert(!memcmp(profile_upload()->data, expected, length));
    }
    puts("Inserting, removing and replacing passed");
}

/* Makes 2000 edits of a mapping of 1500 bytes, the same ones each time, and
 * follows them on a copy. Returns the length of the result. */
static uint16_t edit_at_random(BlockDigest expected, uint8_t *copy)
{
    static uint8_t next[MAPPING_CAPACITY];
    uint8_t piece[255];
    uint32_t random = 1;
    uint16_t size = 1500;
    begin_delta(size, expected);
    memcpy(copy, current, size);
    for (unsigned i = 0; i < 2000; ++i) {
        random = random * 1664525 + 1013904223;
        uint16_t offset = (random >> 8) % (size + 1u);
        unsigned most = size - offset < 255 ? size - offset : 255;
        uint16_t remove = (random >> 4) % (most + 1);
        uint8_t count = random >> 24;
        if (size - remove + count > MAPPING_CAPACITY)
            count = 0;
        fill(piece, count, i);
        size = spliced(next, copy, size, offset, remove, piece, count);
        memcpy(copy, next, size);
        assert(profile_upload_splice(offset, remove, piece, count));
        assert(profile_upload()->used == size);
        assert(!memcmp(profile_upload()->data, copy, size));
    }
    return size;
}

static void check_delta_upload(void)
{
    /* The digest of the result has to be known at the start, so the first run
     * finds it and the second is committed. */
    static uint8_t result[MAPPING_CAPACITY];
    uint16_t size = edit_at_random((BlockDigest){1, 0}, result);
    assert(size);
    assert(edit_at_random(digest(result, size), result) == size);
    expect_applied(CURRENT_MAPPING, result, size);

    /* A removal undoes an insertion. */
    uint8_t original[300];
    fill(original, sizeof original, 3);
    begin_delta(sizeof original, digest(original, sizeof original));
    assert(profile_upload_splice(120, 0, result, 100));
    assert(profile_upload_splice(120, 100, NULL, 0));
    expect_applied(CURRENT_MAPPING, original, sizeof original);
    puts("A run of edits passed");
}

static void check_hcfg(void)
{
    const uint8_t c[8] = {'H', 'C', 'F', 'G', 1, 3, 0, 0};
    BlockDigest d = digest(c, sizeof c), held;
    assert(profile_upload_begin(CURRENT_HAPTIC_CONFIG, d));
    assert(profile_upload_write(4, c + 4, 4));
    assert(!profile_upload_commit(d, &held));
    assert(profile_upload_begin(CURRENT_HAPTIC_CONFIG, d));
    assert(profile_upload_write(0, c, 8));
    ++generation;
    assert(!profile_upload_commit(d, &held));
    assert(profile_upload_begin(CURRENT_HAPTIC_CONFIG, d));
    assert(!profile_upload_splice(0, 0, c, 1));
    assert(profile_upload_begin(CURRENT_HAPTIC_CONFIG, d));
    assert(profile_upload_write(4, c + 4, 4));
    assert(profile_upload_write(0, c, 4));
    expect_applied(CURRENT_HAPTIC_CONFIG, c, sizeof c);
    hcfg_present = false;
    assert(!profile_upload_begin(CURRENT_HAPTIC_CONFIG, d));
    hcfg_present = true;
}

static void check_dbcf(void)
{
    const uint8_t c[8] = {'D', 'B', 'C', 'F', 1, 0, 0, 0};
    BlockDigest d = digest(c, sizeof c), held;
    assert(profile_upload_begin(CURRENT_STICK_CONFIG, d));
    /* Zero-filled reserved bytes are still required, not implied. */
    assert(profile_upload_write(0, c, 6));
    assert(!profile_upload_commit(d, &held));
    assert(profile_upload_begin(CURRENT_STICK_CONFIG, d));
    assert(profile_upload_write(0, c, 8));
    ++dbgeneration;
    assert(!profile_upload_commit(d, &held));
    assert(profile_upload_begin(CURRENT_STICK_CONFIG, d));
    assert(!profile_upload_splice(0, 0, c, 1));
    assert(profile_upload_begin(CURRENT_STICK_CONFIG, d));
    assert(profile_upload_write(4, c + 4, 4));
    assert(profile_upload_write(0, c, 4));
    expect_applied(CURRENT_STICK_CONFIG, c, sizeof c);
    dbcf_present = false;
    assert(!profile_upload_begin(CURRENT_STICK_CONFIG, d));
    dbcf_present = true;
}

static void check_rbcf(void)
{
    const uint8_t c[8] = {'R', 'B', 'C', 'F', 1, 0, 0, 0};
    BlockDigest d = digest(c, sizeof c), held;
    assert(profile_upload_begin(CURRENT_REBOUND_CONFIG, d));
    /* Zero-filled reserved bytes are still required, not implied. */
    assert(profile_upload_write(0, c, 6));
    assert(!profile_upload_commit(d, &held));
    assert(profile_upload_begin(CURRENT_REBOUND_CONFIG, d));
    assert(profile_upload_write(0, c, 8));
    ++rbgeneration;
    assert(!profile_upload_commit(d, &held));
    assert(profile_upload_begin(CURRENT_REBOUND_CONFIG, d));
    assert(!profile_upload_splice(0, 0, c, 1));
    assert(profile_upload_begin(CURRENT_REBOUND_CONFIG, d));
    assert(profile_upload_write(4, c + 4, 4));
    assert(profile_upload_write(0, c, 4));
    expect_applied(CURRENT_REBOUND_CONFIG, c, sizeof c);
    rbcf_present = false;
    assert(!profile_upload_begin(CURRENT_REBOUND_CONFIG, d));
    rbcf_present = true;
}

static void check_profile_generation(void)
{
    const uint8_t bytes[3] = {1, 2, 3};
    BlockDigest expected = digest(bytes, sizeof bytes), held;
    unsigned before = applications;
    assert(profile_upload_begin(CURRENT_LIGHTING, expected));
    assert(profile_upload_write(0, bytes, sizeof bytes));
    ++profile_generation_value;
    assert(!profile_upload_commit(expected, &held));
    assert(!held.size && !held.crc && idle() && applications == before);
    assert(profile_upload_begin(CURRENT_LIGHTING, expected));
    assert(profile_upload_write(0, bytes, sizeof bytes));
    expect_applied(CURRENT_LIGHTING, bytes, sizeof bytes);
    const CurrentRecord kinds[] = {CURRENT_HAPTIC_CONFIG, CURRENT_STICK_CONFIG,
                                   CURRENT_REBOUND_CONFIG};
    const uint8_t configs[][8] = {{'H', 'C', 'F', 'G', 1, 0, 0, 0},
                                  {'D', 'B', 'C', 'F', 1, 0, 0, 0},
                                  {'R', 'B', 'C', 'F', 1, 0, 0, 0}};
    for (unsigned i = 0; i < 3; ++i) {
        BlockDigest expected = digest(configs[i], sizeof configs[i]);
        before = applications;
        assert(profile_upload_begin(kinds[i], expected));
        assert(profile_upload_write(0, configs[i], sizeof configs[i]));
        ++profile_generation_value;
        assert(!profile_upload_commit(expected, &held));
        assert(!held.size && !held.crc && idle() && applications == before);
        assert(profile_upload_begin(kinds[i], expected));
        assert(profile_upload_write(0, configs[i], sizeof configs[i]));
        expect_applied(kinds[i], configs[i], sizeof configs[i]);
    }
    puts("A reloaded profile refuses a stale full or private upload without a matching digest");
}

int main(void)
{
    check_hcfg();
    check_dbcf();
    check_rbcf();
    check_profile_generation();
    check_begin();
    check_full_upload();
    check_write_bounds();
    check_commit();
    check_begin_delta();
    check_splice();
    check_delta_upload();
    return 0;
}
