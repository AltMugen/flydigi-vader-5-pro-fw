#ifndef F5_ROUTE_H
#define F5_ROUTE_H
#include "diagnostics.h"

extern u8 channel_samples;
extern DiagnosticReport channel_stats_report;
extern u32 channel_report_tick;

void route_input(u8 *p, u8 n);

#endif
