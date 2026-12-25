#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include <time.h>
#include "clack_rt.h"

int64_t clk_dt_now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
/* The system's zone, with the rules of the year in question. */
static bool local_at(int64_t secs, int64_t *offset, wchar_t name[32]) {
    uint64_t ticks = (uint64_t)(secs + INT64_C(11644473600)) * 10000000;
    FILETIME utc = {(DWORD)ticks, (DWORD)(ticks >> 32)}, there;
    SYSTEMTIME u, l;
    TIME_ZONE_INFORMATION zone;
    if (!FileTimeToSystemTime(&utc, &u) || !GetTimeZoneInformationForYear(u.wYear, NULL, &zone) || !SystemTimeToTzSpecificLocalTime(NULL, &u, &l) || !SystemTimeToFileTime(&l, &there)) return false;
    *offset = (int64_t)(((uint64_t)there.dwHighDateTime << 32 | there.dwLowDateTime) / 10000000) - (int64_t)(ticks / 10000000);
    memcpy(name, *offset == -60 * (int64_t)(zone.Bias + zone.StandardBias) ? zone.StandardName : zone.DaylightName, 32 * sizeof *name);
    return true;
}
int64_t clk_dt_offset(int64_t secs) {
    int64_t offset; wchar_t name[32];
    return local_at(secs, &offset, name) ? offset : 0;
}
ClackString clk_dt_zone(int64_t secs) {
    int64_t offset; wchar_t name[33] = {0}; char text[128];
    if (!local_at(secs, &offset, name) || !WideCharToMultiByte(CP_UTF8, 0, name, -1, text, sizeof text, NULL, NULL)) return clack_str_new();
    return clack_str_from_cstr(text);
}
#else
/* Seconds east of UTC in the local zone (TZ) at that instant. */
int64_t clk_dt_offset(int64_t secs) {
    time_t t = (time_t)secs;
    struct tm tm;
    tzset();
    return localtime_r(&t, &tm) ? (int64_t)tm.tm_gmtoff : 0;
}

ClackString clk_dt_zone(int64_t secs) {
    time_t t = (time_t)secs;
    struct tm tm;
    tzset();
    if (!localtime_r(&t, &tm) || !tm.tm_zone) return clack_str_new();
    return clack_str_from_cstr(tm.tm_zone);
}
#endif
