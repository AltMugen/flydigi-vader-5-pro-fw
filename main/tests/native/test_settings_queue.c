/* The queue of changes to the settings, between the commands and gestures
 * that ask for them and device_update(), which carries them out: what each
 * request puts in, the order they come out in and what a full queue does. */
#include "system/change_queue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Change take(void)
{
    Change change;
    memset(&change, 0xcc, sizeof change);
    assert(change_queue_take(&change));
    return change;
}

static void expect(ChangeOp operation, uint8_t source, uint8_t value)
{
    Change change = take();
    assert(change.operation == operation && change.source == source && change.value == value);
    /* Only a local edit carries one. */
    assert(change.edit.operation == 0 && change.edit.slot == 0 && change.edit.source == 0 &&
           change.edit.target == 0);
}

static void expect_empty(void)
{
    Change change;
    memset(&change, 0xcc, sizeof change);
    assert(!change_queue_take(&change));
    /* Nothing is written to it. */
    for (unsigned i = 0; i < sizeof change; ++i)
        assert(((const uint8_t *)&change)[i] == 0xcc);
}

static void check_requests(void)
{
    change_queue_init();
    expect_empty();

    request_slot(7, 3);
    assert(request_host_slot(2));
    request_reset(RESET_WITH_CALIBRATION);
    request_mode(CONNECTION_FLASHPLAY);
    request_mode_switch(CONNECTION_BLUETOOTH_ALIAS);
    request_pairing(TRANSPORT_INJECTED, LINK_UNPAIRED);
    LocalEdit edit = {.operation = LOCAL_EDIT_STICK, .slot = 2, .source = 21, .target = 7};
    request_edit(&edit);
    /* The edit is copied: changing it afterwards changes nothing queued. */
    edit.target = 0;

    expect(SELECT_SLOT, 7, 3);
    expect(SELECT_HOST_SLOT, 0, 2);
    expect(RESET_SETTINGS, 0, RESET_WITH_CALIBRATION);
    expect(SET_MODE, 0, CONNECTION_FLASHPLAY);
    expect(SWITCH_MODE, 0, CONNECTION_BLUETOOTH_ALIAS);
    expect(PAIR_RADIO, TRANSPORT_INJECTED, LINK_UNPAIRED);
    Change change = take();
    assert(change.operation == EDIT_MAPPING && change.source == 0 && change.value == 0);
    assert(change.edit.operation == LOCAL_EDIT_STICK && change.edit.slot == 2 &&
           change.edit.source == 21 && change.edit.target == 7);
    expect_empty();

    puts("Change requests passed");
}

/* The values are taken as they come: the queue checks none of them. */
static void check_unchecked(void)
{
    change_queue_init();
    request_slot(255, 255);
    request_reset(0x42);
    request_mode(CONNECTION_NONE);
    expect(SELECT_SLOT, 255, 255);
    expect(RESET_SETTINGS, 0, 0x42);
    expect(SET_MODE, 0, CONNECTION_NONE);
    expect_empty();
    puts("Unchecked change values passed");
}

static void check_full(void)
{
    change_queue_init();
    for (unsigned i = 0; i < CHANGE_CAPACITY; ++i)
        request_slot(i, i + 100);
    /* A request that finds the queue full is dropped. */
    assert(!request_host_slot(2));
    request_reset(RESET_PROFILES);
    LocalEdit edit = {.operation = LOCAL_EDIT_GRIP, .slot = 1, .source = 50};
    request_edit(&edit);
    for (unsigned i = 0; i < CHANGE_CAPACITY; ++i)
        expect(SELECT_SLOT, i, i + 100);
    expect_empty();

    /* Taking one makes room for one, and the order holds across the end of
     * the storage. */
    for (unsigned round = 0; round < 3 * CHANGE_CAPACITY; ++round) {
        request_slot(round, 1);
        request_slot(round, 2);
        expect(SELECT_SLOT, round, 1);
        expect(SELECT_SLOT, round, 2);
    }
    expect_empty();

    for (unsigned i = 0; i < CHANGE_CAPACITY; ++i)
        request_mode(CONNECTION_DONGLE);
    expect(SET_MODE, 0, CONNECTION_DONGLE);
    request_mode(CONNECTION_SWITCH);
    request_mode(CONNECTION_FLASHPLAY);
    for (unsigned i = 1; i < CHANGE_CAPACITY; ++i)
        expect(SET_MODE, 0, CONNECTION_DONGLE);
    expect(SET_MODE, 0, CONNECTION_SWITCH);
    expect_empty();
    puts("A full change queue passed");
}

/* change_queue_init() forgets what was queued. */
static void check_init(void)
{
    change_queue_init();
    request_slot(1, 1);
    request_slot(1, 2);
    change_queue_init();
    expect_empty();
    request_slot(1, 3);
    expect(SELECT_SLOT, 1, 3);
    expect_empty();
    puts("Restarting the change queue passed");
}

int main(void)
{
    check_requests();
    check_unchecked();
    check_full();
    check_init();
    return 0;
}
