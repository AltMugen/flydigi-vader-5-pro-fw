#ifndef MAIN_RECORD_TRANSFER_H
#define MAIN_RECORD_TRANSFER_H

#include "protocol/diagnostic_commands.h"

/* The settings group of LEGACY_DIAGNOSTIC: reads a record into the transfer
 * buffer, see transfer.h, and follows the host's answers to the transfer. */
Diagnostic read_settings;

#endif
