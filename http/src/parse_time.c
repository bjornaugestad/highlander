/*
 * Copyright (C) 2001-2022 Bjorn Augestad, bjorn.augestad@gmail.com
 * All Rights Reserved. See COPYING for license details
 */


#include <string.h>
#include <time.h>
#include <assert.h>
#include <ctype.h>

#include "internals.h"

static inline status_t twodigits(const char *s, int *res)
{
    assert(s != NULL);

    if (!isdigit((unsigned char)*s) || !isdigit((unsigned char)*(s + 1)))
        return failure;

    *res = (*s - '0') * 10 + *(s + 1) - '0';
    return success;
}

static inline status_t hour(const char *s, int *res)
{
    assert(s != NULL);
    if (!twodigits(s, res))
        return failure;

    if (*res < 0 || *res > 23)
        return failure;

    return success;
}

static inline status_t minute(const char *s, int *res)
{
    assert(s != NULL);
    if (!twodigits(s, res))
        return failure;

    if (*res < 0 || *res > 60)
        return failure;

    return success;
}

static inline status_t second(const char *s, int *res)
{
    assert(s != NULL);
    if (!twodigits(s, res))
        return failure;

    if (*res < 0 || *res > 60)
        return failure;

    return success;
}

static inline status_t dayofmonth(const char *s, int *res)
{
    assert(s != NULL);
    if (!twodigits(s, res))
        return failure;

    if (*res < 0 || *res > 31)
        return failure;

    return success;
}

// Return -1 on not found, 0..6 on valid day
static inline status_t find_weekday(const char *src, int *res)
{
    static const char *wkday[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };

    /* Get index for the day */
    int size = sizeof wkday / sizeof *wkday;
    for (int i = 0; i < size; i++) {
        if (!memcmp(src, wkday[i], 3)) {
            *res = i;
            return success;
        }
    }

    return failure;
}

static inline status_t find_month(const char *src, int *res)
{
    static const char *month[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };

    int size = sizeof month / sizeof *month;
    for (int i = 0; i < size; i++) {
        if (!memcmp(src, month[i], 3)) {
            *res = i;
            return success;
        }
    }

    /* Not found */
    return failure;
}

static inline status_t find_year(const char *src, int *year)
{
    *year = 0;

    for (int i = 0; i < 4; i++) {
        if (!isdigit((unsigned char)src[i]))
            return failure;
        *year = (*year * 10) + (src[i] - '0');
    }

    // If year has bs value, it's an error
    // TODO (in 2037): update limit :)
    if (*year < 1994 || *year > 2037)
        return failure;

    return success;
}

static inline status_t find_time(const char *src, int *h, int *m, int *s)
{
    if (!hour(src, h) || !minute(src + 3, m) || !second(src + 6, s))
        return failure;

    if (src[2] != ':' || src[5] != ':')
        return failure;

    return success;
}


// Creates a time_t based on the input.
// The input must be in the format described in rfc822, plus
// the changes from rfc1123 (just the 4-digit year requirement).
// Returns -1 on error.
// Sun, 06 Nov 1994 08:49:37 GMT  
// 0123456789-123456789-12345678 (to count offsets correctly)
//
status_t parse_rfc822_date(const char *src, time_t *dest)
{
    int weekday, day, month, year, h, m, sec;
    assert(src != NULL);

    // We are going to read 29 bytes from the pointer, so it
    // must be that many bytes long.
    if (strlen(src) != 29)
        return failure;

    if (!find_weekday(src, &weekday))
        return failure;

    if (!dayofmonth(src + 5, &day))
        return failure;

    if (!find_month(src + 8, &month))
        return failure;

    if (!find_year(src + 12, &year))
        return failure;

    if (!find_time(src + 17, &h, &m, &sec))
        return failure;

    /* Now move to the timezone, which must be GMT */
    if (memcmp(src + 26, "GMT", 3))
        return failure;

    /* That's it, convert it to a time_t */
    struct tm tm;
    tm.tm_sec = sec;
    tm.tm_min = m;
    tm.tm_hour = h;
    tm.tm_mday = day;
    tm.tm_mon = month;
    tm.tm_year = year - 1900;
    tm.tm_wday = 0;
    tm.tm_isdst = 0;
    *dest = timegm(&tm);
    return *dest == (time_t)-1 ? failure : success;
}

