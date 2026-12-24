/* Native source-only adaptation of the SI six-slot analog lane report.
 * No USB/HID transmission; writes are to the RAM report/state ABI only.
 */
#include <stdint.h>
extern uint8_t stock_game[];
extern uint8_t stock_config[];

enum {
    LANE_COUNT = 6, LANE_STRIDE = 36, LANE_BASE = 0xe34,
    LANE_STATE = 0, LANE_FLAG = 1, LANE_TYPE = 3,
    LANE_X = 4, LANE_Y = 6, CONFIG_ORIENTATION = 0xe4,
    STATE_CACHE = 0x23c, RECORD_CACHE = 0xbf9, DIRTY_COUNTER = 0xc17,
    RECORD_BYTES = 5, RECORDS_PER_REPORT = 3, REPORT_COUNT = 15,
    REPORT_RESERVED = 16, AXIS_CENTER_MIRROR = 4095, AXIS_MAX = 8191
};

static inline uint16_t axis_saturate(int value) {
    if (value <= 0) return 0;
    if (value >= AXIS_MAX) return AXIS_MAX;
    return (uint16_t)value;
}

static inline void update_record_byte(volatile uint8_t *record,
                                      volatile uint8_t *dirty,
                                      unsigned field, uint8_t value) {
    if (record[field] != value) {
        *dirty = 3;
        record[field] = value;
    }
}

uint8_t lane_report_native(volatile uint8_t *report, unsigned filter) {
    report[REPORT_RESERVED] = 0;
    unsigned orientation = *(volatile uint8_t *)(stock_config + CONFIG_ORIENTATION);

    /* Each active slot contributes signed coordinates, saturated after native
     * orientation transform. The record's first byte is slot*4 plus 3 when
     * active. For disabled/excluded slots only identity is updated. */
    for (unsigned slot = 0; slot < LANE_COUNT; ++slot) {
        volatile uint8_t *lane = stock_game + LANE_BASE + slot * LANE_STRIDE;
        volatile uint8_t *record = stock_game + RECORD_CACHE + slot * RECORD_BYTES;
        volatile uint8_t *dirty = stock_game + DIRTY_COUNTER + slot;
        lane[LANE_FLAG] = 0;
        uint8_t identity = (uint8_t)(slot * 4);
        if (filter == 1 && (lane[LANE_TYPE] | 4u) != 0x24u) {
            update_record_byte(record, dirty, 0, identity);
            continue;
        }
        unsigned active = lane[LANE_STATE];
        *(volatile uint8_t *)(stock_game + STATE_CACHE + slot) = (uint8_t)active;
        if (active != 1) {
            if (lane[LANE_TYPE] == 30) *dirty = 3;
            update_record_byte(record, dirty, 0, identity);
            continue;
        }
        int x = *(volatile int16_t *)(lane + LANE_X) / 2;
        int y = *(volatile int16_t *)(lane + LANE_Y) / 2;
        int first, second;
        switch (orientation) {
        case 0: first = AXIS_CENTER_MIRROR - y; second = x; break;
        case 2: first = y; second = AXIS_CENTER_MIRROR - x; break;
        case 3: first = AXIS_CENTER_MIRROR - x; second = AXIS_CENTER_MIRROR - y; break;
        default: first = x; second = y; break;
        }
        uint16_t a = axis_saturate(first), b = axis_saturate(second);
        if (lane[LANE_TYPE] == 30) *dirty = 3;
        update_record_byte(record, dirty, 0, (uint8_t)(identity + 3));
        update_record_byte(record, dirty, 1, (uint8_t)a);
        update_record_byte(record, dirty, 2, (uint8_t)(a >> 8));
        update_record_byte(record, dirty, 3, (uint8_t)b);
        update_record_byte(record, dirty, 4, (uint8_t)(b >> 8));
    }

    /* Send at most three records: dirty countdown is decremented only for
     * records actually selected in this report. Untouched output bytes stay. */
    unsigned count = 0;
    for (unsigned slot = 0; slot < LANE_COUNT && count < RECORDS_PER_REPORT; ++slot) {
        volatile uint8_t *dirty = stock_game + DIRTY_COUNTER + slot;
        unsigned remaining = *dirty;
        if (!remaining) continue;
        *dirty = (uint8_t)(remaining - 1);
        volatile uint8_t *record = stock_game + RECORD_CACHE + slot * RECORD_BYTES;
        volatile uint8_t *destination = report + count * RECORD_BYTES;
        destination[0] = record[0];
        destination[1] = record[1];
        destination[2] = record[2];
        destination[3] = record[3];
        destination[4] = record[4];
        ++count;
    }
    report[REPORT_COUNT] = (uint8_t)count;
    return (uint8_t)count;
}
