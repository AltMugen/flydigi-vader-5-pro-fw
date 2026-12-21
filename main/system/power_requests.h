#ifndef MAIN_POWER_REQUESTS_H
#define MAIN_POWER_REQUESTS_H

/* Carries out what reboot.h was asked for: restarts the controller once its
 * delay is over and no setting is left to write, switches it off once the
 * replies have left, and starts the idle timer again. */
void process_power_requests(void);

#endif
