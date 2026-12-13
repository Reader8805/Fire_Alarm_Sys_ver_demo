#ifndef FD_CLOCK_H
#define FD_CLOCK_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
/** [in] uptime. [out] advance software clock, safe across tick rollover. */
void Clock_Tick(uint32_t now);
/** [in] SIMCOM +CCLK line yy/MM/dd,hh:mm:ss+zz (zz = quarter hours).
 * @return true if calendar and timezone validated; sets UTC clock. */
bool Clock_SetNetwork(const char *line);
/** @return UTC epoch, or bit31|uptime_seconds if unsynchronized. */
uint32_t Clock_Stamp(void);
/** [in] stamp. [out] GMT+7 date/time, or explicit uptime when unsynchronized. */
void Clock_Format(uint32_t stamp, char *out, size_t capacity);
bool Clock_Valid(void);
#endif
