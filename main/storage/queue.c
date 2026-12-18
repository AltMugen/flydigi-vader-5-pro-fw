#include "changes.h"

SettingsManager manager;

int enqueue_change(const Change *change)
{
    if (manager.count >= CHANGE_CAPACITY)
        return -1;
    manager.queue[manager.write] = *change;
    manager.write = (manager.write + 1) % CHANGE_CAPACITY;
    manager.count++;
    return 0;
}
