#include "system/change_queue.h"
#include "system/local_edit.h"
#include <string.h>

static ChangeQueue change_queue;

void change_queue_init(void)
{
    memset(&change_queue, 0, sizeof(change_queue));
}

static bool put(const Change *change)
{
    if (change_queue.count >= CHANGE_CAPACITY)
        return false;
    change_queue.entries[change_queue.write] = *change;
    change_queue.write = (change_queue.write + 1) % CHANGE_CAPACITY;
    change_queue.count++;
    return true;
}

bool change_queue_take(Change *change)
{
    if (!change_queue.count)
        return false;
    *change = change_queue.entries[change_queue.read];
    change_queue.read = (change_queue.read + 1) % CHANGE_CAPACITY;
    change_queue.count--;
    return true;
}

static bool enqueue(ChangeOp operation, uint8_t source, uint8_t value)
{
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = operation;
    change.source = source;
    change.value = value;
    return put(&change);
}

void request_slot(uint8_t source, uint8_t slot)
{
    (void)enqueue(SELECT_SLOT, source, slot);
}

bool request_host_slot(uint8_t slot)
{
    return enqueue(SELECT_HOST_SLOT, 0, slot);
}

void request_reset(ResetMask mask)
{
    enqueue(RESET_SETTINGS, 0, mask);
}

void request_edit(const LocalEdit *edit)
{
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = EDIT_MAPPING;
    change.edit = *edit;
    put(&change);
}

void request_pairing(Transport transport, LinkStatus link)
{
    enqueue(PAIR_RADIO, transport, link);
}

void request_mode(ConnectionMode mode)
{
    enqueue(SET_MODE, 0, mode);
}

void request_mode_switch(ConnectionMode mode)
{
    enqueue(SWITCH_MODE, 0, mode);
}
