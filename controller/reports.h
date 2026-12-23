#ifndef F5_REPORTS_H
#define F5_REPORTS_H
#include "protocol.h"

/* The latest EE and EF reports waiting for a radio frame. */
enum { RF_VERSION_LO = 0x48, RF_VERSION_HI = 0x10 };

typedef struct {
    Report report;
    volatile u8 pending;
} ReportCache;

extern u8 stick_resolution;
extern u16 report_timeout;

void decay(void);
void service_vibration(void);
void stage_dinput(const Report *p);
void stage_ee(const Report *packet);
void clear_pending(void);
void forward_dinput(void);
ReportCache *select_report(const Packet *staged, u8 last_dinput);

#endif
