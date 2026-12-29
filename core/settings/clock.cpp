#include "clock.h"

#include <cstdio>
#include <cstring>

bool datetime_valid(const DateTime &v)
{
    if (v.year < 2000 || v.year > 2099 || v.month < 1 || v.month > 12 || v.day < 1 ||
        v.hour < 0 || v.hour > 23 || v.minute < 0 || v.minute > 59 ||
        v.second < 0 || v.second > 59) {
        return false;
    }
    static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const int maximum = kDays[v.month - 1] + (v.month == 2 && v.year % 4 == 0 ? 1 : 0);
    return v.day <= maximum;
}

bool datetime_parse(const char *date, const char *time, DateTime &out)
{
    DateTime v{};
    char rest = 0;
    if (std::sscanf(date, "%4d-%2d-%2d%c", &v.year, &v.month, &v.day, &rest) != 3) return false;
    const size_t length = std::strlen(time);
    if (length == 5) {
        if (std::sscanf(time, "%2d:%2d%c", &v.hour, &v.minute, &rest) != 2) return false;
    } else if (length == 8) {
        if (std::sscanf(time, "%2d:%2d:%2d%c", &v.hour, &v.minute, &v.second, &rest) != 3) return false;
    } else {
        return false;
    }
    if (!datetime_valid(v)) return false;
    out = v;
    return true;
}

int weekday(const DateTime &v)
{
    static constexpr int kOffset[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    const int year = v.month < 3 ? v.year - 1 : v.year;
    return (year + year / 4 - year / 100 + year / 400 + kOffset[v.month - 1] + v.day) % 7;
}
