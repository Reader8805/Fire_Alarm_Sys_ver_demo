#include "fd_clock.h"
#include <stdio.h>
#include <string.h>
static uint32_t previous, remainder, uptime, epoch;
static bool synced;
static unsigned mdays(unsigned y, unsigned m) {
    static const unsigned d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return d[m - 1] + (m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
}
void Clock_Tick(uint32_t now) {
    uint32_t delta = now - previous;
    previous = now;
    uint32_t seconds = delta / 1000;
    remainder += delta % 1000;
    seconds += remainder / 1000;
    remainder %= 1000;
    uptime += seconds;
    if (synced)
        epoch += seconds;
}
bool Clock_SetNetwork(const char *line) {
    const char *s = strchr(line, '"');
    if (!s)
        return false;
    unsigned y, m, d, hh, mm, ss, tz;
    char sign;
    if (sscanf(s + 1, "%u/%u/%u,%u:%u:%u%c%u", &y, &m, &d, &hh, &mm, &ss, &sign, &tz) != 8 ||
        y < 24 || y > 37 || m < 1 || m > 12 || d < 1 || d > mdays(2000 + y, m) || hh > 23 ||
        mm > 59 || ss > 59 || (sign != '+' && sign != '-') || tz > 56)
        return false;
    y += 2000;
    uint32_t days = 0;
    for (unsigned yr = 1970; yr < y; ++yr)
        days += 365 + (yr % 4 == 0 && (yr % 100 != 0 || yr % 400 == 0));
    for (unsigned mo = 1; mo < m; ++mo)
        days += mdays(y, mo);
    int64_t utc = (int64_t)(days + d - 1) * 86400 + hh * 3600 + mm * 60 + ss;
    utc += (sign == '+' ? -1 : 1) * (int32_t)tz * 900;
    if (utc < 1704067200 || utc >= 2145916800)
        return false;
    epoch = (uint32_t)utc;
    synced = true;
    remainder = 0;
    return true;
}
uint32_t Clock_Stamp(void) {
    return synced ? epoch : (0x80000000u | uptime);
}
bool Clock_Valid(void) {
    return synced;
}
void Clock_Format(uint32_t stamp, char *out, size_t cap) {
    if (stamp & 0x80000000u) {
        (void)snprintf(out, cap, "UP %lus", (unsigned long)(stamp & 0x7FFFFFFFu));
        return;
    }
    uint32_t local = stamp + 7u * 3600u, days = local / 86400u, seconds = local % 86400u;
    unsigned year = 1970, month = 1;
    while (days >= 365u + (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))) {
        days -= 365u + (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
        ++year;
    }
    while (days >= mdays(year, month)) {
        days -= mdays(year, month);
        ++month;
    }
    (void)snprintf(out, cap, "%02u/%02u/%02u %02lu:%02lu:%02lu", (unsigned)(days + 1), month,
                   year % 100, (unsigned long)(seconds / 3600), (unsigned long)(seconds / 60 % 60),
                   (unsigned long)(seconds % 60));
}
