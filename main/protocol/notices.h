#ifndef MAIN_NOTICES_H
#define MAIN_NOTICES_H

/* The lines of text the host is sent unasked. queue_notice(), which adds one,
 * is declared in base/trace.h for every module. */
void send_notice(void);

#endif
