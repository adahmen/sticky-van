// Zeitzone, Sommerzeit, Stellen per Handy.
#include <cmath>
#include <string>

#include "app/app.h"
#include "check.h"
#include "config.h"
#include "history/recorder.h"
#include "portal/portal.h"

namespace {

uint32_t at(int year, int month, int day, int hour = 0, int minute = 0, int second = 0)
{
    return local_seconds({year, month, day, hour, minute, second});
}

std::string text(uint32_t seconds)
{
    const DateTime t = local_datetime(seconds);
    char out[24];
    std::snprintf(out, sizeof(out), "%04d-%02d-%02d %02d:%02d", t.year, t.month, t.day, t.hour, t.minute);
    return out;
}

constexpr Zone kWest{0, ZoneRule::Eu}, kMiddle{60, ZoneRule::Eu}, kEast{120, ZoneRule::Eu};
constexpr Zone kIndia{330, ZoneRule::Fixed}, kNewYork{-240, ZoneRule::Fixed};

// Grundzeit ist UTC+1.
void test_eu_changes()
{
    for (const Zone &zone : {kWest, kMiddle, kEast}) {
        const int shift = zone.offset_min - 60;
        // 01:00 UTC ist 02:00 Grundzeit.
        for (const auto &[month, day] : {std::pair<int, int>{3, 28}, {10, 31}}) {
            const uint32_t change = at(2027, month, day, 2);
            const uint32_t before = zone_local(zone, change - 60), after = zone_local(zone, change);
            const bool spring = month == 3;
            CHECK(before == change - 60 + (shift + (spring ? 0 : 60)) * 60);
            CHECK(after == change + (shift + (spring ? 60 : 0)) * 60);
        }
    }
    CHECK(text(zone_local(kMiddle, at(2027, 3, 28, 1, 59))) == "2027-03-28 01:59");
    CHECK(text(zone_local(kMiddle, at(2027, 3, 28, 2, 0))) == "2027-03-28 03:00");
    CHECK(text(zone_local(kMiddle, at(2027, 10, 31, 1, 59))) == "2027-10-31 02:59");
    CHECK(text(zone_local(kMiddle, at(2027, 10, 31, 2, 0))) == "2027-10-31 02:00");
    // Doppelte Stunde: Sommerzeit. Fehlende Stunde: als Winterzeit gelesen.
    CHECK(zone_base(kMiddle, at(2027, 10, 31, 2, 30)) == at(2027, 10, 31, 1, 30));
    CHECK(zone_base(kMiddle, at(2027, 3, 28, 2, 30)) == at(2027, 3, 28, 2, 30));
    CHECK(text(zone_local(kMiddle, zone_base(kMiddle, at(2027, 3, 28, 2, 30)))) == "2027-03-28 03:30");
    // Hin und zurück, stündlich über zwei Jahre mit Schaltjahr.
    for (const Zone &zone : {kWest, kMiddle, kEast, kIndia, kNewYork}) {
        int wrong = 0;
        for (uint32_t base = at(2027, 1, 1, 0, 30); base < at(2029, 1, 1); base += 3600) {
            const uint32_t back = zone_base(zone, zone_local(zone, base));
            // Nur die zweite Hälfte der doppelten Stunde ist nicht eindeutig.
            wrong += back != base && !(zone.rule == ZoneRule::Eu && base - back == 3600);
        }
        CHECK(wrong == 0);
    }
    CHECK(text(zone_local(kMiddle, at(2028, 2, 28, 23, 30))) == "2028-02-28 23:30");
    CHECK(text(zone_local(kEast, at(2028, 2, 28, 23, 30))) == "2028-02-29 00:30");
    CHECK(text(zone_local(kEast, at(2026, 12, 31, 23, 30))) == "2027-01-01 00:30");
    CHECK(text(zone_local(kWest, at(2027, 1, 1, 0, 30))) == "2026-12-31 23:30");
    CHECK(text(zone_local(kIndia, at(2027, 7, 1, 12))) == "2027-07-01 16:30");  // keine Sommerzeit
    CHECK(text(zone_local(kNewYork, at(2027, 1, 1, 12))) == "2027-01-01 07:00");
}

void test_zone_names_and_storage()
{
    CHECK(zone_name(kWest) == "Westeuropa" && zone_name(kMiddle) == "Mitteleuropa" && zone_name(kEast) == "Osteuropa");
    CHECK(zone_name(kIndia) == "UTC+5:30" && zone_name(kNewYork) == "UTC−4" && zone_name({0, ZoneRule::Fixed}) == "UTC+0");
    CHECK(zone_name({60, ZoneRule::Fixed}) == "UTC+1");
    CHECK(!zone_valid(180, ZoneRule::Eu) && !zone_valid(-721, ZoneRule::Fixed) && !zone_valid(841, ZoneRule::Fixed));
    CHECK(zone_valid(-720, ZoneRule::Fixed) && zone_valid(840, ZoneRule::Fixed));
    uint8_t blob[kClockInfoBytes];
    clock_info_save({kNewYork, 2027, 7, 4}, blob);
    ClockInfo info;
    CHECK(clock_info_load(blob, sizeof(blob), info) && info.zone.offset_min == -240 &&
          info.zone.rule == ZoneRule::Fixed && info.set_year == 2027 && info.set_month == 7 && info.set_day == 4);
    blob[3] = 2;
    CHECK(!clock_info_load(blob, sizeof(blob), info) && !clock_info_load(blob, 7, info));
    CHECK(ClockInfo{}.zone.offset_min == 60 && ClockInfo{}.zone.rule == ZoneRule::Eu);
}

// Unix-Zeit zu einer UTC-Zeit.
std::string form(const DateTime &utc, int offset, const char *rule)
{
    const long long unix_s = static_cast<long long>(local_seconds(utc)) + 946684800;
    return "zeit=" + std::to_string(unix_s) + "&abstand=" + std::to_string(offset) + "&regel=" + rule;
}

void test_clock_form()
{
    portal::ClockForm out;
    CHECK(portal::parse_clock(form({2027, 7, 1, 10, 0, 0}, 60, "EU"), out).empty());
    CHECK(out.base_s == at(2027, 7, 1, 11) && out.zone.offset_min == 60 && out.zone.rule == ZoneRule::Eu);
    CHECK(text(zone_local(out.zone, out.base_s)) == "2027-07-01 12:00");
    CHECK(portal::parse_clock(form({2027, 1, 1, 0, 0, 0}, -300, "fest"), out).empty());
    CHECK(out.zone.offset_min == -300 && out.zone.rule == ZoneRule::Fixed);
    const portal::ClockForm kept = out;
    for (const std::string &bad :
         {std::string(), std::string("zeit=&abstand=60&regel=EU"), std::string("zeit=abc&abstand=60&regel=EU"),
          std::string("zeit=12345678901&abstand=60&regel=EU"), form({2024, 12, 31, 12, 0, 0}, 60, "EU"),
          form({2099, 12, 31, 23, 30, 0}, 60, "EU"), form({2027, 1, 1, 0, 0, 0}, 180, "EU"),
          form({2027, 1, 1, 0, 0, 0}, 841, "fest"), form({2027, 1, 1, 0, 0, 0}, -721, "fest"),
          form({2027, 1, 1, 0, 0, 0}, 60, "US"), std::string("abstand=60&regel=EU")}) {
        CHECK(!portal::parse_clock(bad, out).empty());
    }
    CHECK(out.base_s == kept.base_s && out.zone.offset_min == kept.zone.offset_min);
    // Grenzen gelten für das Ortsdatum.
    CHECK(portal::parse_clock(form({2024, 12, 31, 23, 30, 0}, 60, "EU"), out).empty());
    CHECK(portal::parse_clock(form({2099, 12, 31, 12, 0, 0}, 840, "fest"), out) != "");
    const std::string page = portal::clock_page();
    CHECK(page.find("Uhrzeit senden") != std::string::npos && page.find("innerHTML") == std::string::npos);
    CHECK(page.find("start();") != std::string::npos);
}

void test_clock_flow()
{
    App app;
    std::vector<uint8_t> buffer(kFrameBytes);
    Canvas canvas{buffer.data(), false};
    int writes = 0;
    bool broken = false;
    uint32_t written = 0;
    app.random = [] { return 7u; };
    app.write_clock = [&](uint32_t base, const ClockInfo &) {
        ++writes;
        written = base;
        return !broken;
    };
    uint32_t now = 100;
    app.begin(now);
    const auto tap = [&](int x, int y) {
        app.tap(x, y, now);
        app.poll(canvas, now, -1);
        return app.page();
    };
    app.home(now);
    app.poll(canvas, now, -1);
    CHECK(tap(340, 760) == Page::Settings && tap(240, 393 + 6 * 60) == Page::Clock);
    CHECK(tap(240, 736) == Page::ClockPortal && app.portal_wanted() && app.busy() && !app.portal_password().empty());
    CHECK(app.portal_page().find("Uhrzeit senden") != std::string::npos);
    const std::string good = form({2027, 7, 1, 10, 0, 0}, 120, "EU");
    // Ungültig oder Schreibfehler: nichts ändern, keine Erfolgsmeldung.
    CHECK(app.handle_post("zeit=1&abstand=60&regel=EU", now).rfind("fehler\n", 0) == 0 && writes == 0);
    broken = true;
    CHECK(app.handle_post(good, now).rfind("fehler\n", 0) == 0 && writes == 1);
    CHECK(app.page() == Page::ClockPortal && app.clock.set_year == 0 && app.clock.zone.offset_min == 60);
    broken = false;
    CHECK(app.handle_post(good, now) == "ok\n13:00\nDonnerstag, 1. Juli 2027\nEU");
    CHECK(app.page() == Page::Clock && !app.portal_wanted() && written == at(2027, 7, 1, 11));
    CHECK(app.clock.zone.offset_min == 120 && app.clock.set_year == 2027 && app.clock.set_month == 7 &&
          app.clock.set_day == 1);
    // Spätes zweites Senden ändert nichts.
    CHECK(app.handle_post(good, now).rfind("fehler\n", 0) == 0 && writes == 2);
    // Zurück, Abbrechen und Ablauf nach fünf Minuten.
    app.poll(canvas, now, -1);
    CHECK(tap(240, 736) == Page::ClockPortal && tap(240, 736) == Page::Clock);
    CHECK(tap(240, 736) == Page::ClockPortal);
    now += config::kSchluesselSeiteS;
    app.poll(canvas, now, -1);
    CHECK(!app.portal_wanted());
}

// Die angezeigte Uhrzeit läuft weiter.
void test_clock_redraw()
{
    App app;
    std::vector<uint8_t> buffer(kFrameBytes);
    Canvas canvas{buffer.data(), false};
    app.begin(100);
    app.home(100);
    app.set_local_time(at(2027, 1, 5, 14, 32));
    app.poll(canvas, 100, 0);
    app.tap(340, 760, 100);
    CHECK(app.poll(canvas, 100, 0) != DrawMode::None && app.page() == Page::Settings);
    CHECK(app.poll(canvas, 101, 0) == DrawMode::None);
    app.set_local_time(at(2027, 1, 5, 14, 33));
    CHECK(app.poll(canvas, 102, 0) != DrawMode::None);
}

// Umstellen verschiebt keinen Satz und erzeugt weder Lücke noch Doppel.
void test_history_across_change()
{
    CHECK(!history_due(nullptr, 0, 1800) == false);
    HistoryRecord last;
    last.time_s = 10000;
    CHECK(!history_due(&last, 10000 - kClockSlackS, 1800));
    CHECK(history_due(&last, 10000 - kClockSlackS - 1, 1800));
    CHECK(!history_due(&last, 10000 + 1739, 1800) && history_due(&last, 10000 + 1740, 1800));
    for (const auto &[month, day] : {std::pair<int, int>{3, 28}, {10, 31}}) {
        for (const Zone &zone : {kWest, kMiddle, kEast, kIndia}) {
            const uint32_t now = at(2027, month, day, 12);
            const std::vector<TimeTick> ticks = time_ticks(now, kRangeS[0], zone);
            int previous = 0;
            for (const TimeTick &t : ticks) {
                const uint32_t tick = now - kRangeS[0] +
                                      static_cast<uint32_t>(static_cast<uint64_t>(t.x - 82) * kRangeS[0] / 364);
                // Volle sechs Stunden in Ortszeit, bis auf die Rundung auf Bildpunkte.
                CHECK((zone_local(zone, tick + 240) % 21600) < 480);
                CHECK(t.x > previous && t.x <= 446);
                previous = t.x;
            }
            CHECK(ticks.size() >= 3);
            const std::vector<TimeTick> week = time_ticks(now, kRangeS[1], zone);
            CHECK(week.size() == 7);
        }
    }
    // Mitternacht nach der Umstellung liegt eine Stunde früher in der Grundzeit.
    CHECK(zone_base(kMiddle, at(2027, 3, 29)) == at(2027, 3, 28, 23));
    CHECK(zone_base(kMiddle, at(2027, 3, 28)) == at(2027, 3, 28, 0));
}

}  // namespace

void test_zone()
{
    test_eu_changes();
    test_zone_names_and_storage();
    test_clock_form();
    test_clock_flow();
    test_clock_redraw();
    test_history_across_change();
}
