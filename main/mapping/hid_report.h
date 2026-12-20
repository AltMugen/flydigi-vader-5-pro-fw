#ifndef MAIN_MAPPING_HID_REPORT_H
#define MAIN_MAPPING_HID_REPORT_H

#include "mapping/engine_io.h"
#include "base/frame.h"

void make_reports(KeyboardMouse *out, const HeldOutputs *result);

#endif
