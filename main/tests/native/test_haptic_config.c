#include "haptics/triggers.h"
#include "base/trace.h"
#include "haptics/source_policy.h"
#include "haptics/motor_stream.h"
#include "storage/records.h"
#include "system/haptic_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t blobs[4][13];
static uint16_t lengths[4];
static bool refuse, corrupt_readback, unavailable;
static unsigned writes, stops, cancels;

static unsigned key_slot(const char *name)
{
    assert(!strncmp(name, "f5.hcfg.", 8) && name[8] >= '0' && name[8] <= '3' && !name[9]);
    return name[8] - '0';
}

uint16_t read_named(const char *name, void *out, uint16_t capacity)
{
    unsigned slot = key_slot(name);
    uint16_t n = lengths[slot] < capacity ? lengths[slot] : capacity;
    memcpy(out, blobs[slot], n);
    if (corrupt_readback && n)
        ((uint8_t *)out)[7] ^= 1;
    return n;
}

StorageBlobResult read_named_blob(const char *name, void *out, uint16_t size)
{
    unsigned slot = key_slot(name);
    if (unavailable)
        return STORAGE_BLOB_ERROR;
    if (!lengths[slot])
        return STORAGE_BLOB_EMPTY;
    if (lengths[slot] != size)
        return STORAGE_BLOB_ERROR;
    return read_named(name, out, size) == size ? STORAGE_BLOB_OK : STORAGE_BLOB_ERROR;
}

void trace_log(const char *format, ...)
{
    (void)format;
}

bool write_named(const char *name, const void *data, uint16_t size)
{
    if (refuse || unavailable)
        return false;
    unsigned slot = key_slot(name);
    assert(size == 12);
    memcpy(blobs[slot], data, size);
    lengths[slot] = size;
    ++writes;
    return true;
}

void triggers_silence(void)
{
    ++stops;
}
void motor_stream_cancel(void)
{
    ++cancels;
}

static void check_source(void)
{
    static const TriggerSource expected[][2] = {
        {TRIGGER_SOURCE_MIRROR, TRIGGER_SOURCE_DIRECT},
        {TRIGGER_SOURCE_SILENT, TRIGGER_SOURCE_DIRECT},
        {TRIGGER_SOURCE_MIRROR, TRIGGER_SOURCE_MIRROR},
        {TRIGGER_SOURCE_SILENT, TRIGGER_SOURCE_SILENT},
    };
    for (unsigned p = 0; p < 4; ++p)
        for (unsigned v2 = 0; v2 < 2; ++v2)
            assert(trigger_source(p, v2) == expected[p][v2]);
    assert(!haptic_source_set(4));
}

static void check_record(void)
{
    uint8_t cfg[HCFG_SIZE] = {'H', 'C', 'F', 'G', 1, 3, 0, 0}, out[HCFG_SIZE];
    assert(!hcfg_available() && !hcfg_export(out, sizeof out));
    hcfg_load(0);
    uint32_t first = hcfg_generation();
    assert(hcfg_available() && hcfg_export(out, sizeof out) == sizeof out && out[5] == 0);
    assert(!hcfg_commit(1, cfg, sizeof cfg));
    assert(!hcfg_commit(0, cfg, sizeof cfg - 1));
    cfg[7] = 1;
    assert(!hcfg_commit(0, cfg, sizeof cfg));
    cfg[7] = 0;
    cfg[5] = 4;
    assert(!hcfg_commit(0, cfg, sizeof cfg));
    cfg[5] = 3;
    refuse = true;
    assert(!hcfg_commit(0, cfg, sizeof cfg) && !haptic_triggers_off());
    refuse = false;
    assert(hcfg_commit(0, cfg, sizeof cfg) && haptic_triggers_off());
    assert(hcfg_generation() != first && writes == 1 && stops == 1 && cancels == 1);
    assert(hcfg_export(out, sizeof out) == sizeof out && !memcmp(out, cfg, sizeof cfg));
    hcfg_load(1);
    assert(!haptic_triggers_off() && haptic_source_policy() == HAPTIC_SOURCE_AUTO);
    cfg[5] = 2;
    assert(hcfg_commit(1, cfg, sizeof cfg));
    hcfg_load(0);
    assert(haptic_triggers_off());
    hcfg_load(1);
    assert(haptic_source_policy() == HAPTIC_SOURCE_LINKED);
    cfg[5] = 1;
    corrupt_readback = true;
    assert(!hcfg_commit(1, cfg, sizeof cfg) && haptic_source_policy() == HAPTIC_SOURCE_LINKED);
    corrupt_readback = false;
    assert(hcfg_reset(1));
    hcfg_load(1);
    assert(haptic_source_policy() == HAPTIC_SOURCE_AUTO);
    hcfg_load(0);
    assert(haptic_triggers_off());
    blobs[0][8] ^= 1;
    hcfg_load(0);
    assert(haptic_triggers_off());
    /* Present invalid sizes, magic, reserved byte and CRC are all safe OFF. */
    lengths[0] = 13;
    hcfg_load(0);
    assert(haptic_triggers_off());
    lengths[0] = 12;
    blobs[0][0] ^= 1;
    hcfg_load(0);
    assert(haptic_triggers_off());
    blobs[0][0] ^= 1;
    blobs[0][7] = 1;
    hcfg_load(0);
    assert(haptic_triggers_off());
    unavailable = true;
    hcfg_load(3);
    assert(haptic_triggers_off()); /* missing cannot be assumed if storage unavailable */
    assert(!hcfg_commit(3, (uint8_t[]){'H', 'C', 'F', 'G', 1, 0, 0, 0}, HCFG_SIZE));
    unavailable = false;
    lengths[3] = 0;
    hcfg_load(3);
    assert(haptic_source_policy() == HAPTIC_SOURCE_AUTO);
    assert(hcfg_reset(0));
    hcfg_load(0);
    assert(haptic_source_policy() == HAPTIC_SOURCE_AUTO);
    unsigned before = writes;
    assert(hcfg_reset(3) && writes == before);
}

int main(void)
{
    check_source();
    check_record();
    puts("HCFG policy matrix, per-slot durable save/readback, CRC, fault and reset passed");
    return 0;
}
