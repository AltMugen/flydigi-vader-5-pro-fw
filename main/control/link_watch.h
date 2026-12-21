#ifndef MAIN_LINK_WATCH_H
#define MAIN_LINK_WATCH_H

/* Notices that the link has come up or gone, once per pass of the scheduler,
 * and does what follows from it: tells the sleep timers, stops the motors
 * when the host is gone, and plays the pulse that greets a new connection. */
void link_watch_update(void);

#endif
