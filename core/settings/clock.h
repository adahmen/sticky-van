#pragma once

struct DateTime {
    int year, month, day, hour, minute, second;
};

bool datetime_valid(const DateTime &value);
// "JJJJ-MM-TT" und "hh:mm" oder "hh:mm:ss"
bool datetime_parse(const char *date, const char *time, DateTime &out);
int weekday(const DateTime &value);  // 0 = Sonntag
