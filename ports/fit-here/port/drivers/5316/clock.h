/* Telink clock API on the PHY62xx. clock_time() counts microseconds in steps of 625 us
 * (hal_systick() slots, which keep running through sleep) and wraps every 71 minutes: fine
 * for the differences MorseOS takes, all far shorter. */
#ifndef PORT_CLOCK_H
#define PORT_CLOCK_H

#include "tl_common.h"

#define sys_tick_per_us 1

u32 clock_time(void);
int clock_time_exceed(u32 ref, u32 us);
void sleep_us(u32 us);   /* busy wait, no watchdog feed: keep it short */

#endif
