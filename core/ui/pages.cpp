#include "pages.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../config.h"
#include "../portal/portal.h"
#include "../third_party/qrcodegen/qrcodegen.h"
#include "logo.h"

namespace {

constexpr int kRightEdge = 456;

// Grundlinie wie im Browser: (Zeilenhöhe - 1,2 * Größe) / 2 + Größe.
int baseline(int top, int line_height, int size)
{
    return top + static_cast<int>(std::lround((line_height - 1.2f * size) / 2 + size));
}

int width(int weight, int size, const std::string &value)
{
    return text_width(font_get(weight, size), value.c_str());
}

void text(Canvas &c, int x, int top, int line, int weight, int size, const std::string &value,
          Gray color = kBlack)
{
    c.text(x, baseline(top, line, size), font_get(weight, size), value.c_str(), color);
}

void centered(Canvas &c, int cx, int top, int line, int weight, int size, const std::string &value,
              Gray color = kBlack)
{
    text(c, cx - width(weight, size, value) / 2, top, line, weight, size, value, color);
}

void right(Canvas &c, int x1, int top, int line, int weight, int size, const std::string &value,
           Gray color = kBlack)
{
    text(c, x1 - width(weight, size, value), top, line, weight, size, value, color);
}

// Zahl mit kleiner Einheit. Ohne Daten ("--") entfällt die Einheit.
struct Quantity {
    std::string number, unit;
    int size, unit_size;

    Quantity(std::string n, std::string u, int s, int us)
        : number(std::move(n)), unit(std::move(u)), size(s), unit_size(us)
    {
        if (number == "--") unit.clear();
    }
    int total() const
    {
        return width(600, size, number) + (unit.empty() ? 0 : width(600, unit_size, unit));
    }
    void draw(Canvas &c, int x, int top, int line) const
    {
        const int y = baseline(top, line, size);
        const int used = c.text(x, y, font_get(600, size), number.c_str(), kBlack);
        if (!unit.empty()) c.text(x + used, y, font_get(600, unit_size), unit.c_str(), kBlack);
    }
};

std::string percent_text(int percent)
{
    return percent < 0 ? "--" : std::to_string(percent);
}

struct Bottle {
    int width, height;
    int fill_bottom, fill_top;  // Füllstand 0 % bzw. 100 %
    int cap_x, cap_w;
};

constexpr Bottle kSmall{70, 142, 138, 28, 21, 28};
constexpr Bottle kMedium{92, 178, 174, 31, 28, 36};
constexpr Bottle kLarge{116, 226, 222, 34, 35, 46};

Path bottle_path(const Bottle &b, int x, int y, float scale)
{
    Path p(x, y, scale);
    if (&b == &kSmall) {
        p.to(4, 57).quad(4, 36, 27, 28).to(27, 20).to(43, 20).to(43, 28).quad(66, 36, 66, 57)
            .to(66, 124).quad(66, 138, 52, 138).to(18, 138).quad(4, 138, 4, 124);
    } else if (&b == &kMedium) {
        p.to(4, 70).quad(4, 39, 34, 31).to(34, 20).to(58, 20).to(58, 31).quad(88, 39, 88, 70)
            .to(88, 160).quad(88, 174, 74, 174).to(18, 174).quad(4, 174, 4, 160);
    } else {  // kLarge
        p.to(4, 83).quad(4, 42, 41, 34).to(41, 20).to(75, 20).to(75, 34).quad(112, 42, 112, 83)
            .to(112, 208).quad(112, 222, 98, 222).to(18, 222).quad(4, 222, 4, 208);
    }
    return p;
}

// Füllung bis zur Höhe level, auf die Form beschnitten, mit 5 px Oberkante.
void fill_shape(Canvas &c, const Path &shape, int level)
{
    c.polygon(shape.points, kDarkGray, static_cast<float>(level));
    float low = 1e9f, high = -1e9f;
    const float y = level + 0.5f;
    for (size_t i = 0; i < shape.points.size(); ++i) {
        const Point &a = shape.points[i], &b = shape.points[(i + 1) % shape.points.size()];
        if ((a.y <= y) != (b.y <= y)) {
            const float x = a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y);
            low = std::min(low, x);
            high = std::max(high, x);
        }
    }
    if (high > low) {
        c.rect(static_cast<int>(low), level - 2, static_cast<int>(std::lround(high - low)), 5, kBlack);
    }
}

void bottle(Canvas &c, const Bottle &b, int x, int y, int percent, float scale = 1,
            Gray color = kBlack)
{
    const auto px = [scale](int v) { return static_cast<int>(std::lround(v * scale)); };
    const Path shape = bottle_path(b, x, y, scale);
    if (percent > 0) {
        const int level = static_cast<int>(std::lround(
            b.fill_bottom - percent / 100.0f * (b.fill_bottom - b.fill_top)));
        fill_shape(c, shape, y + px(level));
    }
    c.round_rect(x + px(b.cap_x), y + px(3), px(b.cap_w), px(19), px(5), color);
    c.stroke(shape.points, 6 * scale, color, true);
}

Path rounded_path(int x, int y, int w, int h, int r)
{
    Path p(x, y);
    p.to(r, 0).to(w - r, 0).quad(w, 0, w, r).to(w, h - r).quad(w, h, w - r, h)
        .to(r, h).quad(0, h, 0, h - r).to(0, r).quad(0, 0, r, 0);
    return p;
}

// Aufbaubatterie im Maßstab der Vorlage (221 x 88 entspricht scale 1).
void battery(Canvas &c, int x, int y, float fill, float scale, Gray color = kBlack)
{
    const auto px = [scale](int v) { return static_cast<int>(std::lround(v * scale)); };
    c.rect(x + px(18), y + px(4), px(20), px(14), color);
    c.rect(x + px(67), y + px(4), px(20), px(14), color);
    Path shape(x + 4 * scale, y + 18 * scale, scale);
    shape.to(8, 0).to(89, 0).quad(97, 0, 97, 8).to(97, 58).quad(97, 66, 89, 66).to(8, 66)
        .quad(0, 66, 0, 58).to(0, 8).quad(0, 0, 8, 0);
    if (fill > 0) fill_shape(c, shape, y + px(static_cast<int>(std::lround(84 - fill * 66))));
    c.stroke(shape.points, 6 * scale, color, true);
}

void tank_symbol(Canvas &c, int x, int y, float fill, float scale, Gray color = kBlack)
{
    const auto px = [scale](int v) { return static_cast<int>(std::lround(v * scale)); };
    c.round_rect(x + px(186), y + px(2), px(36), px(18), px(4), color);
    const Path inside = rounded_path(x + px(4), y + px(20), px(242), px(100), px(14));
    if (fill > 0) fill_shape(c, inside, y + px(static_cast<int>(std::lround(120 - fill * 100))));
    c.stroke(inside.points, 6 * scale, color, true);
}

void sticky_symbol(Canvas &c, int x, int y)
{
    c.stroke(rounded_path(x + 4, y + 4, 96, 154, 12).points, 6, kBlack, true);
    c.stroke(rounded_path(x + 17, y + 18, 70, 118, 3).points, 4, kBlack, true);
    Path t(x, y);
    t.to(44, 40).quad(44, 32, 52, 32).quad(60, 32, 60, 40).to(60, 88).quad(69, 93, 69, 103)
        .quad(69, 120, 52, 120).quad(35, 120, 35, 103).quad(35, 93, 44, 88);
    c.stroke(t.points, 5, kBlack, true);
    c.circle(x + 52, y + 103, 9, kBlack);
    c.stroke(Path(x, y).to(52, 100).to(52, 62).points, 6, kBlack);
}

// Thermometer allein, 80 x 180.
void thermometer(Canvas &c, int x, int y, Gray color)
{
    Path t(x, y);
    t.to(22, 24).quad(22, 4, 40, 4).quad(58, 4, 58, 24).to(58, 112).quad(76, 122, 76, 142)
        .quad(76, 176, 40, 176).quad(4, 176, 4, 142).quad(4, 122, 22, 112);
    c.stroke(t.points, 6, color, true);
    c.circle(x + 40, y + 142, 18, color);
    c.stroke(Path(x, y).to(40, 138).to(40, 64).points, 10, color);
}

void gear(Canvas &c, int x, int y)
{
    for (int i = 0; i < 8; ++i) {
        const float a = i * 3.14159265f / 4, cs = std::cos(a), sn = std::sin(a);
        const auto corner = [&](float px, float py) {
            return Point{x + 17 + px * cs - py * sn, y + 17 + px * sn + py * cs};
        };
        c.polygon({corner(-3.5f, -16), corner(3.5f, -16), corner(3.5f, -8), corner(-3.5f, -8)}, kBlack);
    }
    c.circle(x + 17, y + 17, 11, kBlack);
    c.circle(x + 17, y + 17, 5, kWhite);
}
void signal(Canvas &c, int x, int y, int bars, Gray color)
{
    for (int i = 0; i < 4; ++i) {
        const int bx = x + 1 + i * 13, by = y + 25 - i * 7, bh = 10 + i * 7;
        c.rect(bx, by, 10, bh, color);
        if (i >= bars) c.rect(bx + 2, by + 2, 6, bh - 4, color == kBlack ? kWhite : kBlack);
    }
}

void button(Canvas &c, int x, int y, int w, int h, const char *label, bool black)
{
    c.box(x, y, w, h, 14, 4, kBlack, black ? kBlack : kWhite);
    centered(c, x + w / 2, y, h, 600, 36, label, black ? kWhite : kBlack);
}

// Mit subtitle ist die Kopfzeile zweizeilig (Seite "Einstellungen").
void header(Canvas &c, Hits &hits, const std::string &title, const std::string &subtitle = {})
{
    c.box(24, 20, 76, 76, 14, 4, kBlack, kWhite);
    c.stroke(Path(46, 40).to(22, 4).to(8, 18).to(22, 32).points, 6, kBlack);
    if (subtitle.empty()) {
        text(c, 116, 34, 48, 700, 44, title);
    } else {
        text(c, 116, 20, 46, 700, 44, title);
        text(c, 116, 66, 30, 500, 26, subtitle);
    }
    hits.push_back({14, 10, 96, 96, Action::Back, 0, {}});
}

// Sichel: Kreis A ohne Kreis B (Mittelpunkte aus den Bögen des Mockups).
void moon(Canvas &c, int x, int y)
{
    for (int row = 0; row < 28; ++row) {
        for (int column = 0; column < 28; ++column) {
            const float px = column + 0.5f, py = row + 0.5f;
            const float ax = px - 14.19f, ay = py - 13.91f, bx = px - 26.92f, by = py - 7.54f;
            if (ax * ax + ay * ay <= 12.5f * 12.5f && bx * bx + by * by > 10.5f * 10.5f) {
                c.pixel(x + column, y + row, kBlack);
            }
        }
    }
}

// Akku 81 x 36: Umriss, hellgraue Füllung, Zahl darüber.
void battery_badge(Canvas &c, int x, int y, int percent)
{
    c.box(x, y, 74, 36, 7, 3, kBlack, kWhite);
    if (percent > 0) {
        const int fill = (66 * std::min(percent, 100) + 50) / 100;
        c.round_rect(x + 4, y + 4, std::max(fill, 2), 28, 2, kLightGray);
    }
    c.round_rect(x + 75, y + 11, 6, 14, 1, kBlack);

    const std::string number = percent_text(percent);
    const int unit = percent < 0 ? 0 : 3 + width(700, 20, "%");
    const int left = x + 37 - (width(700, 27, number) + unit) / 2;
    const int base = baseline(y, 36, 27);
    const int used = c.text(left, base, font_get(700, 27), number.c_str(), kBlack);
    if (percent >= 0) c.text(left + used + 3, base, font_get(700, 20), "%", kBlack);
}

// "noch nicht konfiguriert" in zwei Zeilen.
void not_configured(Canvas &c, int cx, int top)
{
    centered(c, cx, top, 29, 500, 26, "noch nicht", kDarkGray);
    centered(c, cx, top + 29, 29, 500, 26, "konfiguriert", kDarkGray);
}

void gas_column(Canvas &c, const BottleView &view, int slot)
{
    const bool small = view.size == 5;
    const int gap = view.assigned ? 14 : 10;  // Abstand Flasche - Text
    int x = slot == kSlot1 ? 24 : small ? 260 : 250;
    // "konfiguriert" darf rechts nicht über den Rand laufen.
    if (slot == kSlot2 && !view.assigned) {
        x = std::min(x, kRightEdge - width(500, 26, "konfiguriert") - gap - (small ? 60 : 79));
    }
    if (small) {
        bottle(c, kSmall, x, 389, view.assigned ? view.percent : -1, 122.0f / 142,
               view.assigned ? kBlack : kLightGray);
    } else {
        bottle(c, kMedium, x, 359, view.assigned ? view.percent : -1, 152.0f / 178,
               view.assigned ? kBlack : kLightGray);
    }
    const int text_x = x + (small ? 60 : 79) + gap;
    text(c, text_x, 388, 34, 600, 30, view.label);
    if (!view.assigned) {
        text(c, text_x, 428, 29, 500, 26, "noch nicht", kDarkGray);
        text(c, text_x, 457, 29, 500, 26, "konfiguriert", kDarkGray);
        return;
    }
    Quantity value(percent_text(view.percent), " %", 60, 34);
    for (int size : {52, 44}) {  // "100 %"
        if (text_x + value.total() > kRightEdge + 4) value.size = size;
    }
    value.draw(c, text_x, 426, 64);
}

// Trennlinie zwischen zwei Bereichen.
void rule(Canvas &c, int y) { c.rect(24, y, 432, 4, kBlack); }

// Größte Schrift, die in die Breite passt.
void fitted_centered(Canvas &c, int cx, int top, int line, int max_width, const std::string &value,
                     std::initializer_list<int> sizes)
{
    int size = *sizes.begin();
    for (int candidate : sizes) {
        size = candidate;
        if (width(600, size, value) <= max_width) break;
    }
    centered(c, cx, top, line, 600, size, value);
}

}  // namespace

std::string short_id(const Mac &mac)
{
    char name[8];
    std::snprintf(name, sizeof(name), "%02X%02X", mac[4], mac[5]);
    return name;
}

std::string sensor_name(const Mac &mac, mopeka::Family family, uint8_t model)
{
    const std::string kind = mopeka::model_name(family, model);
    return "Mopeka " + (kind.empty() ? "" : kind + " ") + short_id(mac);
}

std::string sensor_label(const Mac &mac, mopeka::Family family, uint8_t model)
{
    const std::string kind = mopeka::model_name(family, model);
    return (kind.empty() ? std::string("Mopeka") : kind) + " " + short_id(mac);
}
std::string ruuvi_name(const Mac &mac) { return "Ruuvi " + short_id(mac); }
std::string thermo_name(ThermoType type, const Mac &mac)
{
    // Die Marke lässt sich aus dem Funk nicht erkennen.
    return type == ThermoType::SensorBlue ? "SensorBlue " + short_id(mac) : ruuvi_name(mac);
}
std::string shunt_name(const Mac &mac) { return "SmartShunt " + short_id(mac); }
std::string battery_name(const Mac &mac) { return "SX100 …" + short_id(mac); }
std::string supervolt_title(int slot) { return "Supervolt " + std::to_string(slot + 1); }

const char *signal_word(int bars) { return bars >= 3 ? "gut" : bars == 2 ? "mittel" : "schwach"; }

std::string decimal_text(float value, int decimals)
{
    char out[16];
    if (std::fabs(value) < 0.05f) value = 0;  // kein "-0,0"
    std::snprintf(out, sizeof(out), "%.*f", decimals, static_cast<double>(value));
    std::string result = out;
    std::replace(result.begin(), result.end(), '.', ',');
    return result;
}

std::string list_footer(const ListView &view)
{
    const int count = static_cast<int>(view.rows.size());
    const bool device = view.kind == ListKind::Shunt || view.kind == ListKind::Water;
    const bool battery = view.kind == ListKind::Supervolt;
    const bool gas = view.kind == ListKind::Gas;
    const char *none = battery ? "Keine Batterien gefunden" : device ? "Keine Geräte gefunden" : "Keine Sensoren gefunden";
    const char *one = battery ? "1 Batterie gefunden" : device ? "1 Gerät gefunden"
                      : gas ? "1 Mopeka-Sensor gefunden" : "1 Sensor gefunden";
    const char *many = battery ? " Batterien gefunden" : device ? " Geräte gefunden"
                       : gas ? " Mopeka-Sensoren gefunden" : " Sensoren gefunden";
    std::string footer = view.scanning ? "Suche läuft …"
        : count == 0 ? none
        : count == 1 ? one
        : std::to_string(count) + many;
    const int pages = (count + kRowsPerPage - 1) / kRowsPerPage;
    if (pages > 1) {
        footer += " · Seite " + std::to_string(view.page + 1) + "/" + std::to_string(pages);
    }
    return footer;
}

void draw_header_bar(Canvas &c, const OverviewView &v)
{
    draw_logo(c, 24, 12, 76, false);
    text(c, 112, 12, 40, 700, 36, "Sticky-Van");

    const bool low = v.battery >= 0 && v.battery < 20;
    const int badge = low ? 357 : 375;
    battery_badge(c, badge, 14, v.battery);
    if (low) {  // "!"
        c.polygon(Path(448, 15).to(0.5f, 1).to(7.5f, 1).to(6.3f, 22).to(1.7f, 22).points, kBlack);
        c.round_rect(448, 41, 7, 7, 1, kBlack);
    }
    if (v.asleep) {
        moon(c, badge - 38, 18);
    } else if (v.external) {
        c.polygon(Path(badge - 28, 18).to(11, 1).to(1, 16).to(8, 16).to(6, 27).to(17, 11)
                      .to(10, 11).points, kBlack);
    }
}

void draw_overview(Canvas &c, const OverviewView &v, Hits &hits)
{
    c.clear();
    draw_header_bar(c, v);
    // Linien und Felder stehen in allen Zuständen an derselben Stelle.
    rule(c, 62);
    const auto has = [&](int field) { return (v.configured & (1u << field)) != 0; };
    const auto touch = [&](int x, int y, int w, int h, int field, bool configured) {
        hits.push_back({x, y, w, h, configured ? Action::OpenHistory : Action::OpenSensor, field, {}});
    };

    const auto temperature = [&](int cx, const char *label, const std::string &value, int field) {
        centered(c, cx, 76, 34, 600, 30, label);
        if (!has(field)) {
            not_configured(c, cx, 123);
        } else {
            fitted_centered(c, cx, 110, 84, 216, value == "--" ? value : value + "°", {80, 72, 60});
        }
    };
    temperature(132, "Innen", v.innen, kInnen);
    temperature(348, "Außen", v.aussen, kAussen);
    touch(24, 66, 216, 138, kInnen, has(kInnen));
    touch(240, 66, 216, 138, kAussen, has(kAussen));
    rule(c, 204);

    centered(c, 131, 218, 34, 600, 30, "Wasser");
    if (!has(kWasser)) {
        not_configured(c, 131, 262);
    } else {
        const Quantity water(v.wasser, " L", 68, 40);
        water.draw(c, 131 - water.total() / 2, 252, 72);
    }
    tank_symbol(c, 254, 227, has(kWasser) ? v.wasser_fill : -1, 202.0f / 250, has(kWasser) ? kBlack : kLightGray);
    touch(24, 208, 432, 137, kWasser, has(kWasser));
    rule(c, 345);

    gas_column(c, v.gas[kSlot1], kSlot1);
    gas_column(c, v.gas[kSlot2], kSlot2);
    touch(24, 349, 226, 172, kGas1, v.gas[kSlot1].assigned);
    touch(250, 349, 206, 172, kGas2, v.gas[kSlot2].assigned);
    rule(c, 521);

    const auto supply = [&](int cx, const char *label, const std::string &value, const char *unit,
                            int field) {
        centered(c, cx, 535, 34, 600, 30, label);
        if (!has(field)) {
            not_configured(c, cx, 571);
        } else {
            const Quantity q(value, unit, 58, 34);
            q.draw(c, cx - q.total() / 2, 569, 62);
        }
    };
    supply(134, "Aufbaubatterien", v.aufbau, " %", kAufbau);
    supply(363, "Starterbatterie", v.starter, " V", kStarter);
    constexpr float kScale = 76.0f / 88;
    const Gray house = has(kAufbau) ? kBlack : kLightGray;
    battery(c, 39, 631, has(kAufbau) ? v.aufbau_fill : -1, kScale, house);
    battery(c, 39 + 100, 631, has(kAufbau) ? v.aufbau_fill : -1, kScale, house);
    const Gray starter = has(kStarter) ? kBlack : kLightGray;
    battery(c, 318, 631, -1, kScale, starter);
    Path marks(318, 631, kScale);
    c.stroke(Path(marks).to(20, 40).to(36, 40).points, 5 * kScale, starter);
    c.stroke(Path(marks).to(28, 32).to(28, 48).points, 5 * kScale, starter);
    c.stroke(Path(marks).to(69, 40).to(85, 40).points, 5 * kScale, starter);
    touch(24, 525, 221, 195, kAufbau, has(kAufbau));
    touch(250, 525, 206, 195, kStarter, has(kStarter));
    rule(c, 720);

    text(c, 24, 744, 34, 500, 30, v.test ? std::string("Testmodus") : "Stand " + v.stand);
    c.box(222, 734, 234, 54, 14, 4, kBlack, kWhite);
    gear(c, 242, 744);
    text(c, 286, 734, 54, 600, 28, "Einstellungen");
    hits.push_back({214, 724, 266, 76, Action::OpenSettings, 0, {}});
}

void draw_settings(Canvas &c, const SettingsView &v, Hits &hits)
{
    c.antialias = false;  // reine Schwarz/Weiß-Seite für den Teil-Refresh
    c.clear();
    header(c, hits, "Einstellungen", v.version);
    rule(c, 109);
    centered(c, 240, 126, 34, 600, 30, "Aktualisierung alle");
    const auto step = [&](int x, const char *label, Action action) {
        c.box(x, 170, 112, 88, 14, 4, kBlack, kWhite);
        centered(c, x + 56, 170, 88, 600, 44, label);
        hits.push_back({x, 170, 112, 88, action, 0, {}});
    };
    step(24, "−5", Action::Less);
    step(344, "+5", Action::More);
    const std::string number = std::to_string(v.interval_min);
    const int total = width(600, 76, number) + width(600, 40, " min");
    const int y = baseline(174, 80, 76);
    const int used = c.text(240 - total / 2, y, font_get(600, 76), number.c_str(), kBlack);
    c.text(240 - total / 2 + used, y, font_get(600, 40), " min", kBlack);
    centered(c, 240, 270, 30, 500, 26, "Kürzer: Der Akku leert sich schneller.");
    rule(c, 312);

    text(c, 24, 329, 34, 700, 30, "Sensoren und Uhr");
    const char *labels[] = {"Innen", "Außen", "Wasser", "Gas 1", "Gas 2", "Batterien", "Uhr"};
    const int fields[] = {kInnen, kAussen, kWasser, kGas1, kGas2, kAufbau};
    for (int i = 0; i < 7; ++i) {
        const int top = 363 + i * 60;
        text(c, 24, top + 11, 36, 600, 30, labels[i]);
        const bool clock = i == 6;
        const std::string &value = clock ? v.clock : v.rows[i];
        const bool set = !value.empty();
        right(c, 426, top + 11, 36, set ? 600 : 500, 30,
              set ? value : clock ? "nicht gestellt" : "nicht konfiguriert");
        c.stroke(Path(440, top + 15).to(2, 3).to(13, 14).to(2, 25).points, 5, kBlack);
        if (i < 6) c.rect(24, top + 58, 432, 2, kBlack);
        hits.push_back({24, top, 432, 60, clock ? Action::OpenClock : Action::OpenSensor, clock ? 0 : fields[i], {}});
    }
}

namespace {

void value_row(Canvas &c, int top, const char *label, const std::string &value)
{
    text(c, 24, top + 10, 36, 500, 30, label);
    right(c, 456, top + 10, 36, 700, 30, value);
    c.rect(24, top + 56, 432, 2, kLightGray);
}

void change_buttons(Canvas &c, Hits &hits, const char *change)
{
    button(c, 24, 590, 432, 88, change, true);
    button(c, 24, 692, 432, 88, "Zuordnung löschen", false);
    hits.push_back({24, 590, 432, 88, Action::ChooseSensor, 0, {}});
    hits.push_back({24, 692, 432, 88, Action::AskDelete, 0, {}});
}

// Seite ohne Sensor: Symbol darüber zeichnet der Aufrufer.
void unconfigured(Canvas &c, const char *first, const char *second)
{
    centered(c, 240, 467, 48, 600, 44, "Noch nicht konfiguriert");
    centered(c, 240, 527, 38, 500, 30, first);
    centered(c, 240, 565, 38, 500, 30, second);
}

void delete_footer(Canvas &c, Hits &hits, const char *const (&lines)[3])
{
    c.stroke(Path(222, 239).to(8, 8).to(48, 48).points, 7, kBlack);
    c.stroke(Path(222, 239).to(48, 8).to(8, 48).points, 7, kBlack);
    c.rect(24, 405, 432, 2, kLightGray);
    for (int i = 0; i < 3; ++i) centered(c, 240, 436 + i * 42, 42, 500, 32, lines[i]);
    button(c, 24, 590, 432, 88, "Löschen", true);
    button(c, 24, 692, 432, 88, "Abbrechen", false);
    hits.push_back({24, 590, 432, 88, Action::Delete, 0, {}});
    hits.push_back({24, 692, 432, 88, Action::Cancel, 0, {}});
}

// Flasche in Originalgröße der Vorlage, unten bündig mit der 11-kg-Flasche bei top.
void sized_bottle(Canvas &c, int size, int cx, int top, int percent)
{
    if (size == 11) bottle(c, kMedium, cx - 46, top, percent);
    else bottle(c, kSmall, cx - 35, top + 36, percent);
}

}  // namespace

void draw_detail(Canvas &c, const DetailView &v, Hits &hits)
{
    c.clear();
    header(c, hits, v.title);
    rule(c, 106);

    if (v.size == 11) bottle(c, kMedium, 93, 119, v.percent, 162.0f / 178);
    else bottle(c, kSmall, 101, 151, v.percent, 130.0f / 142);
    const Quantity percent(percent_text(v.percent), " %", 88, 50);
    percent.draw(c, 302 - percent.total() / 2, 137, 92);
    centered(c, 302, 237, 34, 500, 30,
             v.height_cm == "--" ? "Füllhöhe --" : "Füllhöhe " + v.height_cm + " cm");

    value_row(c, 291, "Flasche", std::to_string(v.size) + " kg");
    value_row(c, 349, "Sensor", v.sensor);
    value_row(c, 407, "Signal", v.bars > 0 ? "" : "--");
    if (v.bars > 0) {
        signal(c, 402, 415, v.bars, kBlack);
        right(c, 390, 417, 36, 700, 30, signal_word(v.bars));
    }
    value_row(c, 465, "Sensorbatterie", v.battery);
    value_row(c, 523, "Empfangen", v.received);
    change_buttons(c, hits, "Sensor oder Größe ändern");
}

void draw_empty(Canvas &c, int slot, Hits &hits)
{
    c.clear();
    header(c, hits, gas_name(slot));
    rule(c, 116);
    bottle(c, kLarge, 182, 209, -1, 1, kLightGray);
    unconfigured(c, "Lege den Sticky neben den", "Mopeka-Sensor der Flasche.");
    button(c, 24, 692, 432, 88, "Sensor zuordnen", true);
    hits.push_back({24, 692, 432, 88, Action::ChooseSensor, 0, {}});
}

void draw_innen_empty(Canvas &c, Hits &hits)
{
    c.clear();
    header(c, hits, "Innen");
    rule(c, 116);
    thermometer(c, 200, 230, kLightGray);
    unconfigured(c, "Wähle, welcher Sensor die", "Innentemperatur misst.");
    button(c, 24, 692, 432, 88, "Sensor zuordnen", true);
    hits.push_back({24, 692, 432, 88, Action::ChooseSensor, 0, {}});
}

void draw_innen(Canvas &c, const InnenView &v, Hits &hits)
{
    c.clear();
    header(c, hits, "Innen");
    rule(c, 123);
    sticky_symbol(c, 79, 154);
    fitted_centered(c, 312, 185, 100, 220, v.value == "--" ? v.value : v.value + "°", {96, 84, 72});
    value_row(c, 342, "Sensor", "Sticky (eingebaut)");
    value_row(c, 400, "Gemessen", v.time);
    text(c, 24, 486, 38, 500, 28, "Am Ladekabel und in der Sonne misst");
    text(c, 24, 524, 38, 500, 28, "der Sticky einige Grad zu warm.");
    change_buttons(c, hits, "Anderen Sensor zuordnen");
}

void draw_innen_delete(Canvas &c, Hits &hits)
{
    c.clear();
    header(c, hits, "Löschen?");
    rule(c, 124);
    sticky_symbol(c, 57, 157);
    centered(c, 109, 343, 34, 600, 30, "Sticky");
    thermometer(c, 341, 157, kBlack);
    centered(c, 381, 343, 34, 600, 30, "Innen");
    delete_footer(c, hits, {"Innen zeigt danach keine", "Temperatur mehr. Der bisherige",
                            "Verlauf wird mitgelöscht."});
}

void draw_list(Canvas &c, const ListView &v, Hits &hits)
{
    c.antialias = false;  // reine Schwarz/Weiß-Seite für den Teil-Refresh
    c.clear();
    const bool shunt = v.kind == ListKind::Shunt;
    const bool water = v.kind == ListKind::Water, supervolt = v.kind == ListKind::Supervolt;
    header(c, hits, shunt || water ? "Gerät wählen" : supervolt ? "Batterie wählen" : "Sensor wählen");
    // Vorlage: Gas und Innen verteilt, die übrigen mit festem Abstand.
    const bool spaced = v.kind == ListKind::Aussen || shunt || water || supervolt;
    const int line = spaced ? 114 : 111, question = spaced ? 136 : 130, first = spaced ? 230 : 220;
    rule(c, line);
    const std::string lead = v.kind == ListKind::Gas ? "Drücke jetzt den Knopf am Sensor"
        : shunt ? "Welches Gerät gehört zu den" : water ? "Welches Gerät misst den"
        : supervolt ? "Welche Batterie ist" : "Welcher Sensor misst die";
    text(c, 24, question, 38, 500, 30, lead);
    const int y = baseline(question + 38, 38, 30);
    int x = 24;
    if (v.kind == ListKind::Gas) x += c.text(x, y, font_get(500, 30), "unter der Flasche für ", kBlack);
    const std::string subject = v.kind == ListKind::Gas ? gas_name(v.slot)
        : v.kind == ListKind::Innen ? "Innentemperatur"
        : v.kind == ListKind::Aussen ? "Außentemperatur" : water ? "Wassertank"
        : supervolt ? supervolt_title(v.slot) : "Aufbaubatterien";
    x += c.text(x, y, font_get(700, 30), subject.c_str(), kBlack);
    c.text(x, y, font_get(500, 30), v.kind == ListKind::Gas ? "." : "?", kBlack);

    for (int i = 0; i < kRowsPerPage; ++i) {
        const size_t index = static_cast<size_t>(v.page * kRowsPerPage + i);
        if (index >= v.rows.size()) break;
        const ListRow &row = v.rows[index];
        const int top = first + i * 142;
        const Gray fg = row.black ? kWhite : kBlack;
        c.box(24, top, 432, 128, 14, 4, kBlack, row.black ? kBlack : kWhite);
        text(c, 48, top + 29, 40, 600, 36, row.title, fg);
        text(c, 48, top + 69, 30, 500, 26, row.note, fg);
        if (row.bars > 0) {
            right(c, 432, top + 22, 40, 600, 36, row.value, fg);
            signal(c, 378, top + 70, row.bars, fg);
        } else {
            right(c, 432, top + 44, 40, 600, 36, row.value, fg);
        }
        hits.push_back({24, top, 432, 128, row.sticky ? Action::PickSticky : Action::Select,
                        static_cast<int>(row.type), row.mac});
    }
    centered(c, 240, spaced ? 644 : 647, 30, 500, 26, list_footer(v));
    button(c, 24, 692, 432, 88, "Erneut suchen", false);
    hits.push_back({24, 692, 432, 88, Action::Rescan, 0, {}});
}

void draw_size(Canvas &c, const ConfirmView &v, Hits &hits)
{
    c.clear();
    header(c, hits, v.title);
    rule(c, 122);
    centered(c, 240, 151, 38, 600, 34, "Wie groß ist die Flasche?");
    for (int size : {5, 11}) {
        const int x = size == 5 ? 24 : 248;
        const bool chosen = v.size == size;
        c.box(x, 215, 208, 290, 14, 4, kBlack, kWhite);
        if (chosen) {
            c.round_rect(x, 421, 208, 84, 14, kBlack);
            c.rect(x, 421, 208, 20, kBlack);
        } else {
            c.rect(x, 421, 208, 4, kBlack);
        }
        if (size == 11) bottle(c, kMedium, 306, 229, v.percent11);
        else bottle(c, kSmall, 93, 262, v.percent5, 146.0f / 142);
        centered(c, x + 104, 425, 76, 700, 40, size == 5 ? "5 kg" : "11 kg", chosen ? kWhite : kBlack);
        hits.push_back({x, 215, 208, 290, Action::Size, size, {}});
    }
    const std::string height = (v.height_cm == "--" ? "--" : v.height_cm + " cm") + " = ";
    const std::string result = v.percent < 0 ? "--" : std::to_string(v.percent) + " %";
    std::string lead = v.sensor + " · " + height;
    int top = 530;
    if (width(500, 30, lead) + width(700, 30, result) > 432) {  // lange Bauart: zwei Zeilen
        centered(c, 240, 515, 34, 500, 30, v.sensor);
        lead = height;
        top = 549;
    }
    const int x = 240 - (width(500, 30, lead) + width(700, 30, result)) / 2;
    text(c, x, top, 34, 500, 30, lead);
    text(c, x + width(500, 30, lead), top, 34, 700, 30, result);
    button(c, 24, 590, 432, 88, "Zuordnen", true);
    button(c, 24, 692, 432, 88, "Abbrechen", false);
    hits.push_back({24, 590, 432, 88, Action::Assign, 0, v.mac});
    hits.push_back({24, 692, 432, 88, Action::Cancel, 0, {}});
}

void draw_delete(Canvas &c, const ConfirmView &v, Hits &hits)
{
    c.clear();
    header(c, hits, "Löschen?");
    rule(c, 124);
    // Sensor → Flasche
    c.stroke(rounded_path(53, 232, 112, 40, 12).points, 6, kBlack, true);
    c.round_rect(89, 216, 40, 16, 5, kBlack);
    c.circle(109, 252, 8, kBlack);
    // Lange Namen in zwei Zeilen, aber nie in den Rand.
    const size_t split = v.sensor.rfind(' ');
    const bool two = width(600, 30, v.sensor) > 200 && split != std::string::npos;
    const std::string upper = two ? v.sensor.substr(0, split) : v.sensor;
    const int middle = std::max(109, 24 + width(600, 30, upper) / 2);
    centered(c, middle, 289, 34, 600, 30, upper);
    if (two) centered(c, middle, 323, 34, 600, 30, v.sensor.substr(split + 1));
    sized_bottle(c, v.size, 381, 157, v.percent);
    centered(c, 381, 343, 34, 600, 30, v.title);
    const std::string first = v.title + " zeigt danach keinen";
    delete_footer(c, hits, {first.c_str(), "Füllstand mehr. Der bisherige", "Verlauf wird mitgelöscht."});
}

namespace {

// Thermometer im Kreis, 120 x 120.
void radio_symbol(Canvas &c, int x, int y)
{
    c.circle(x + 60, y + 60, 57, kBlack);
    c.circle(x + 60, y + 60, 51, kWhite);
    Path t(x, y);
    t.to(52, 34).quad(52, 26, 60, 26).quad(68, 26, 68, 34).to(68, 66).quad(75, 70, 75, 79)
        .quad(75, 94, 60, 94).quad(45, 94, 45, 79).quad(45, 70, 52, 66);
    c.stroke(t.points, 5, kBlack, true);
    c.circle(x + 60, y + 78, 8, kBlack);
    c.stroke(Path(x, y).to(60, 76).to(60, 50).points, 5, kBlack);
}

void warning_symbol(Canvas &c, int x, int y)
{
    c.circle(x + 60, y + 60, 58, kBlack);
    c.circle(x + 60, y + 60, 51, kWhite);
    c.polygon(Path(x, y).to(53, 28).to(67, 28).to(64, 70).to(56, 70).points, kBlack);
    c.circle(x + 60, y + 86, 8, kBlack);
}

// SmartShunt als Messwiderstand mit zwei Bolzen.
void shunt_symbol(Canvas &c, int x, int y)
{
    c.stroke(rounded_path(x, y + 16, 112, 40, 8).points, 6, kBlack, true);
    c.circle(x + 26, y + 36, 9, kBlack);
    c.circle(x + 86, y + 36, 9, kBlack);
}

void two_buttons(Canvas &c, Hits &hits, const char *first, Action first_action, const char *second,
                 Action second_action)
{
    button(c, 24, 590, 432, 88, first, true);
    button(c, 24, 692, 432, 88, second, false);
    hits.push_back({24, 590, 432, 88, first_action, 0, {}});
    hits.push_back({24, 692, 432, 88, second_action, 0, {}});
}

// Warnzeichen, Überschrift und drei Zeilen.
void problem(Canvas &c, Hits &hits, const char *title, const char *const (&lines)[3])
{
    c.clear();
    header(c, hits, "SmartShunt");
    rule(c, 116);
    warning_symbol(c, 180, 192);
    centered(c, 240, 344, 48, 600, 44, title);
    for (int i = 0; i < 3; ++i) centered(c, 240, 404 + i * 38, 38, 500, 30, lines[i]);
}

void qr_code(Canvas &c, int x, int y, const std::string &value)
{
    constexpr int kVersion = 3, kModule = 7;
    uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(kVersion)];
    uint8_t scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(kVersion)];
    if (!qrcodegen_encodeText(value.c_str(), scratch, code, qrcodegen_Ecc_LOW, kVersion, kVersion,
                              qrcodegen_Mask_AUTO, false)) {
        return;
    }
    const int size = qrcodegen_getSize(code);
    for (int row = 0; row < size; ++row) {
        for (int column = 0; column < size; ++column) {
            if (qrcodegen_getModule(code, column, row)) {
                c.rect(x + column * kModule, y + row * kModule, kModule, kModule, kBlack);
            }
        }
    }
}

// Zahl mit Einheit mittig, "--" ohne Einheit.
void large_value(Canvas &c, int cx, const std::string &number, const char *unit)
{
    const Quantity q(number, unit, 72, 40);
    q.draw(c, cx - q.total() / 2, 178, 76);
}

}  // namespace

void draw_aussen_empty(Canvas &c, Hits &hits)
{
    c.clear();
    header(c, hits, "Außen");
    rule(c, 116);
    thermometer(c, 200, 230, kLightGray);
    unconfigured(c, "Wähle, welcher Sensor die", "Außentemperatur misst.");
    button(c, 24, 692, 432, 88, "Sensor zuordnen", true);
    hits.push_back({24, 692, 432, 88, Action::ChooseSensor, 0, {}});
}

void draw_thermo(Canvas &c, const ThermoView &v, Hits &hits)
{
    c.clear();
    header(c, hits, v.title);
    rule(c, 116);
    const std::string value = v.value == "--" ? v.value : v.value + "°";
    int size = 96;
    for (int candidate : {96, 84, 72}) {
        size = candidate;
        if (width(600, size, value) <= 260) break;
    }
    const int left = 240 - (120 + 40 + width(600, size, value)) / 2;
    radio_symbol(c, left, 140);
    text(c, left + 160, 150, 100, 600, size, value);
    value_row(c, 280, "Sensor", v.sensor);
    value_row(c, 338, "Luftfeuchte", v.humidity);
    value_row(c, 396, "Signal", v.bars > 0 ? "" : "--");
    if (v.bars > 0) {
        signal(c, 402, 404, v.bars, kBlack);
        right(c, 390, 406, 36, 700, 30, signal_word(v.bars));
    }
    value_row(c, 454, "Sensorbatterie", v.battery);
    value_row(c, 512, "Empfangen", v.received);
    change_buttons(c, hits, "Anderen Sensor zuordnen");
}

void draw_thermo_delete(Canvas &c, int field, const std::string &sensor, Hits &hits)
{
    const std::string name = field == kInnen ? "Innen" : "Außen";
    c.clear();
    header(c, hits, "Löschen?");
    rule(c, 124);
    radio_symbol(c, 49, 185);
    // Unter dem Symbol; ein langer Name rückt nach rechts bis zum Rand.
    centered(c, std::max(109, 24 + width(600, 30, sensor) / 2), 343, 34, 600, 30, sensor);
    thermometer(c, 341, 157, kBlack);
    centered(c, 381, 343, 34, 600, 30, name);
    const std::string first = name + " zeigt danach keine";
    delete_footer(c, hits, {first.c_str(), "Temperatur mehr. Der bisherige", "Verlauf wird mitgelöscht."});
}

void draw_shunt_empty(Canvas &c, Hits &hits)
{
    c.clear();
    header(c, hits, "Batterien");
    rule(c, 116);
    battery(c, 130, 259, -1, 1, kLightGray);
    battery(c, 246, 259, -1, 1, kLightGray);
    centered(c, 240, 379, 48, 600, 44, "Noch nicht konfiguriert");
    const char *lines[] = {"Ein Victron SmartShunt liefert", "den Ladestand und die Spannung",
                           "der Starterbatterie."};
    for (int i = 0; i < 3; ++i) centered(c, 240, 439 + i * 38, 38, 500, 30, lines[i]);
    button(c, 24, 692, 432, 88, "SmartShunt suchen", true);
    hits.push_back({24, 692, 432, 88, Action::ChooseSensor, 0, {}});
}

void draw_shunt(Canvas &c, const ShuntView &v, Hits &hits)
{
    c.clear();
    header(c, hits, "Batterien");
    rule(c, 117);
    centered(c, 129, 141, 32, 600, 28, "Aufbau");
    centered(c, 351, 141, 32, 600, 28, "Starter");
    large_value(c, 129, v.aufbau, " %");
    if (v.starter_connected) {
        large_value(c, 351, v.starter, " V");
    } else {
        centered(c, 351, 192, 38, 500, 24, "nicht angeschlossen", kDarkGray);
    }
    value_row(c, 277, "Spannung Aufbau", v.voltage);
    value_row(c, 335, "Strom", v.current);
    value_row(c, 393, "Restlaufzeit", v.remaining);
    value_row(c, 451, "Signal", v.bars > 0 ? "" : "--");
    if (v.bars > 0) {
        signal(c, 402, 459, v.bars, kBlack);
        right(c, 390, 461, 36, 700, 30, signal_word(v.bars));
    }
    value_row(c, 509, "Empfangen", v.received);
    button(c, 24, 590, 432, 88, "Schlüssel neu eingeben", true);
    button(c, 24, 692, 432, 88, "Zuordnung löschen", false);
    hits.push_back({24, 590, 432, 88, Action::EnterKey, 0, {}});
    hits.push_back({24, 692, 432, 88, Action::AskDelete, 0, {}});
}

namespace {

void battery_pair(Canvas &c, int x, int y, float fill, float scale, Gray color)
{
    battery(c, x, y, fill, scale, color);
    battery(c, x + static_cast<int>(std::lround(116 * scale)), y, fill, scale, color);
}

// Große Zahl mit Einheit, links bei x.
void big_value(Canvas &c, int x, int top, const std::string &number, const char *unit)
{
    Quantity(number, unit, 88, 50).draw(c, x, top, 92);
}

int big_width(const std::string &number, const char *unit) { return Quantity(number, unit, 88, 50).total(); }

// Seite mit Symbol, Überschrift und drei Zeilen (Verbindung läuft bzw. ohne Erfolg).
void message_lines(Canvas &c, const std::string &heading, const std::string (&lines)[3])
{
    centered(c, 240, 385, 48, 600, 44, heading);
    for (int i = 0; i < 3; ++i) centered(c, 240, 445 + i * 38, 38, 500, 30, lines[i]);
}

void cancel_button(Canvas &c, Hits &hits)
{
    button(c, 24, 692, 432, 88, "Abbrechen", false);
    hits.push_back({24, 692, 432, 88, Action::Cancel, 0, {}});
}

void fail_page(Canvas &c, Hits &hits, bool no_value)
{
    if (no_value) message_lines(c, "Kein Messwert", {"Der Sensor liefert gerade", "keinen Wert.", ""});
    else message_lines(c, "Keine Verbindung", {"Ist die 12-V-Versorgung an", "und die App dazu", "geschlossen?"});
    two_buttons(c, hits, "Erneut versuchen", Action::Retry, "Abbrechen", Action::Cancel);
}

void connect_page(Canvas &c, Hits &hits, const std::string &name, bool hint)
{
    message_lines(c, "Verbindung läuft", {"Warte auf " + name + " …", hint ? "Das kann bis zu 70 Sekunden" : "",
                                          hint ? "dauern." : ""});
    cancel_button(c, hits);
}

void water_symbol(Canvas &c) { tank_symbol(c, 139, 253, -1, 202.0f / 250, kLightGray); }

void batteries_symbol(Canvas &c, Gray color) { battery(c, 130, 259, -1, 1, color); battery(c, 246, 259, -1, 1, color); }

}  // namespace

namespace {

// Nummer eines Schritts im schwarzen Kreis.
void step_number(Canvas &c, int cy, const char *number)
{
    c.circle(46, cy, 22, kBlack);
    centered(c, 46, cy - 22, 44, 600, 28, number, kWhite);
}

// QR-Code, WLAN-Daten und "Abbrechen".
void wifi_block(Canvas &c, Hits &hits, int qr_top, int text_top, const std::string &ssid,
                const std::string &password)
{
    qr_code(c, 139, qr_top, portal::wifi_qr_text(ssid, password));
    const auto line = [&](int top, const std::string &label, const std::string &value) {
        const int x = 240 - (width(500, 28, label) + width(700, 28, value)) / 2;
        text(c, x, top, 32, 500, 28, label);
        text(c, x + width(500, 28, label), top, 32, 700, 28, value);
    };
    line(text_top, "WLAN: ", ssid);
    line(text_top + 32, "Passwort: ", password);
    line(text_top + 64, "Seite: ", portal::kAddress);
    cancel_button(c, hits);
}

// Drei Schritte, QR-Code und WLAN-Daten (Schlüssel bzw. Tankwerte vom Handy).
void phone_page(Canvas &c, Hits &hits, const std::string &ssid, const std::string &password)
{
    step_number(c, 178, "1");
    step_number(c, 248, "2");
    text(c, 82, 231, 34, 500, 28, "QR-Code mit dem Handy scannen");
    step_number(c, 306, "3");
    wifi_block(c, hits, 350, 575, ssid, password);
}


}  // namespace

void draw_shunt_key(Canvas &c, const std::string &ssid, const std::string &password, Hits &hits)
{
    c.clear();
    header(c, hits, "SmartShunt");
    rule(c, 118);
    text(c, 82, 144, 34, 500, 28, "In VictronConnect den ");
    text(c, 82 + width(500, 28, "In VictronConnect den "), 144, 34, 700, 28, "Schlüssel");
    text(c, 82, 178, 34, 500, 28, "des SmartShunt kopieren");
    text(c, 82, 289, 34, 500, 28, "Schlüssel einfügen und senden");
    phone_page(c, hits, ssid, password);
}

void draw_tank_portal(Canvas &c, const std::string &ssid, const std::string &password, Hits &hits)
{
    c.clear();
    header(c, hits, "Werte laden");
    rule(c, 118);
    text(c, 82, 144, 34, 500, 28, "In der SuperSense-App die");
    text(c, 82, 178, 34, 700, 28, "Einstellungen");
    text(c, 82 + width(700, 28, "Einstellungen"), 178, 34, 500, 28, " als Datei sichern");
    text(c, 82, 289, 34, 500, 28, "Datei wählen oder eintippen");
    phone_page(c, hits, ssid, password);
}

void draw_shunt_check(Canvas &c, Hits &hits)
{
    c.clear();
    header(c, hits, "SmartShunt");
    rule(c, 116);
    battery(c, 130, 259, -1, 1, kBlack);
    battery(c, 246, 259, -1, 1, kBlack);
    centered(c, 240, 379, 48, 600, 44, "Schlüssel wird geprüft");
    centered(c, 240, 439, 38, 500, 30, "Warte auf den SmartShunt …");
    centered(c, 240, 477, 38, 500, 28, "Das kann bis zu 30 Sekunden dauern.");
    button(c, 24, 692, 432, 88, "Abbrechen", false);
    hits.push_back({24, 692, 432, 88, Action::Cancel, 0, {}});
}

void draw_shunt_wrong(Canvas &c, Hits &hits)
{
    problem(c, hits, "Schlüssel passt nicht",
            {"Kopiere ihn in VictronConnect", "noch einmal, und zwar beim", "richtigen Gerät."});
    two_buttons(c, hits, "Noch einmal eingeben", Action::EnterKey, "Abbrechen", Action::Cancel);
}

void draw_shunt_no_reception(Canvas &c, Hits &hits)
{
    problem(c, hits, "Kein Empfang",
            {"Vom SmartShunt kommt gerade", "nichts an. Geh näher heran", "und versuche es noch einmal."});
    two_buttons(c, hits, "Noch einmal versuchen", Action::Retry, "Abbrechen", Action::Cancel);
}

void draw_shunt_delete(Canvas &c, const Mac &mac, bool with_batteries, Hits &hits)
{
    c.clear();
    header(c, hits, "Löschen?");
    rule(c, 124);
    shunt_symbol(c, 53, 216);
    centered(c, 109, 343, 34, 600, 30, short_id(mac));
    battery(c, 331, 216, -1, 1, kBlack);
    centered(c, 381, 343, 34, 600, 30, "Batterien");
    if (with_batteries) {
        delete_footer(c, hits, {"Die Übersicht nutzt danach die", "Supervolt. Schlüssel und Verlauf",
                                "werden mitgelöscht."});
    } else {
        delete_footer(c, hits, {"Die Batterien zeigen danach", "keine Werte mehr. Schlüssel und",
                                "Verlauf werden mitgelöscht."});
    }
}

void draw_batteries(Canvas &c, const BatteriesView &v, Hits &hits)
{
    c.clear();
    header(c, hits, "Batterien");
    rule(c, 121);
    constexpr float kScale = 0.864f;
    constexpr int kArt = 191, kGap = 40;
    const Quantity value(v.value, " %", 80, 44);
    const int left = 240 - (kArt + kGap + value.total()) / 2;
    battery_pair(c, left, 163, v.configured ? v.fill : -1, kScale, v.configured ? kBlack : kLightGray);
    value.draw(c, left + kArt + kGap, 159, 84);
    const char *titles[] = {"SmartShunt", "Supervolt 1", "Supervolt 2"};
    for (int i = 0; i < 3; ++i) {
        const int top = 272 + i * 106;
        text(c, 24, top + 19, 40, 600, 32, titles[i]);
        text(c, 24, top + 57, 30, 500, 26, v.rows[i].note);
        if (!v.rows[i].value.empty()) right(c, 426, top + 30, 44, 700, 36, v.rows[i].value);
        c.stroke(Path(440, top + 37).to(2, 3).to(13, 14).to(2, 25).points, 5, kBlack);
        if (i < 2) c.rect(24, top + 104, 432, 2, kLightGray);
        hits.push_back({24, top, 432, 106, Action::OpenBatteryRow, i, {}});
    }
    rule(c, 612);
    text(c, 24, 643, 38, 500, 28, "Die Übersicht zeigt den Wert des");
    text(c, 24, 681, 38, 500, 28, "SmartShunt. Ohne ihn gilt der");
    text(c, 24, 719, 38, 500, 28, "Mittelwert der Supervolt.");
}

void draw_supervolt_empty(Canvas &c, int slot, Hits &hits)
{
    c.clear();
    header(c, hits, supervolt_title(slot));
    rule(c, 116);
    batteries_symbol(c, kLightGray);
    centered(c, 240, 379, 48, 600, 44, "Noch nicht konfiguriert");
    centered(c, 240, 439, 38, 500, 30, "Schließe vorher die");
    centered(c, 240, 477, 38, 500, 30, "Supervolt-App.");
    button(c, 24, 692, 432, 88, "Supervolt suchen", true);
    hits.push_back({24, 692, 432, 88, Action::ChooseSensor, 0, {}});
}

void draw_supervolt(Canvas &c, const BatteryDetailView &v, Hits &hits)
{
    c.clear();
    header(c, hits, supervolt_title(v.slot));
    rule(c, 120);
    const int left = 240 - (126 + 40 + big_width(v.percent, " %")) / 2;
    battery(c, left, 147, v.fill, 1.2f, kBlack);
    big_value(c, left + 166, 154, v.percent, " %");
    value_row(c, 277, "Batterie", v.name);
    value_row(c, 335, "Spannung", v.voltage);
    value_row(c, 393, "Strom", v.current);
    value_row(c, 451, "Temperatur", v.temperature);
    value_row(c, 509, "Abgefragt", v.queried);
    change_buttons(c, hits, "Andere Batterie zuordnen");
}

void draw_supervolt_connect(Canvas &c, int slot, const std::string &name, Hits &hits)
{
    c.clear();
    header(c, hits, supervolt_title(slot));
    rule(c, 116);
    batteries_symbol(c, kBlack);
    connect_page(c, hits, name, false);
}

void draw_supervolt_fail(Canvas &c, int slot, bool no_value, Hits &hits)
{
    c.clear();
    header(c, hits, supervolt_title(slot));
    rule(c, 116);
    batteries_symbol(c, kLightGray);
    fail_page(c, hits, no_value);
}

void draw_supervolt_delete(Canvas &c, int slot, const Mac &mac, bool with_shunt, Hits &hits)
{
    c.clear();
    header(c, hits, "Löschen?");
    rule(c, 124);
    battery(c, 59, 216, -1, 1, kBlack);
    centered(c, 109, 343, 34, 600, 30, battery_name(mac));
    battery(c, 331, 216, -1, 1, kBlack);
    centered(c, 381, 343, 34, 600, 30, supervolt_title(slot));
    const std::string first = supervolt_title(slot) + " zeigt danach keine";
    if (with_shunt) {
        delete_footer(c, hits, {first.c_str(), "Werte mehr. Die Übersicht", "nutzt weiter den SmartShunt."});
    } else {
        delete_footer(c, hits, {first.c_str(), "Werte mehr. Der bisherige", "Verlauf wird mitgelöscht."});
    }
}

void draw_water_empty(Canvas &c, Hits &hits)
{
    c.clear();
    header(c, hits, "Wasser");
    rule(c, 116);
    water_symbol(c);
    message_lines(c, "Noch nicht konfiguriert",
                  {"Ein SuperSense liefert den", "Füllstand des Wassertanks.", "Schließe vorher die App dazu."});
    button(c, 24, 692, 432, 88, "SuperSense suchen", true);
    hits.push_back({24, 692, 432, 88, Action::ChooseSensor, 0, {}});
}

void draw_water(Canvas &c, const WaterView &v, Hits &hits)
{
    c.clear();
    header(c, hits, "Wasser");
    rule(c, 116);
    const int left = 240 - (202 + 30 + big_width(v.litres, " L")) / 2;
    tank_symbol(c, left, 137, v.fill, 202.0f / 250);
    big_value(c, left + 232, 140, v.litres, " L");

    centered(c, 240, 254, 34, 600, 28, "Tankgröße");
    const auto step = [&](int x, const char *label, Action action) {
        c.box(x, 292, 112, 88, 14, 4, kBlack, kWhite);
        centered(c, x + 56, 292, 88, 600, 44, label);
        hits.push_back({x, 292, 112, 88, action, 0, {}});
    };
    step(24, "−5", Action::TankLess);
    step(344, "+5", Action::TankMore);
    const Quantity size(std::to_string(v.tank_l), " L", 64, 36);
    size.draw(c, 240 - size.total() / 2, 302, 68);

    value_row(c, 398, "Sensor", v.sensor);
    value_row(c, 456, "Rohwert", v.raw);
    value_row(c, 514, v.read_only ? "Gelesen" : "Empfangen", v.received);
    button(c, 24, 590, 432, 88, "Tank abgleichen", true);
    button(c, 24, 692, 432, 88, "Zuordnung löschen", false);
    hits.push_back({24, 590, 432, 88, Action::Calibrate, 0, {}});
    hits.push_back({24, 692, 432, 88, Action::AskDelete, 0, {}});
}

void draw_water_connect(Canvas &c, const std::string &name, Hits &hits)
{
    c.clear();
    header(c, hits, "Wasser");
    rule(c, 116);
    tank_symbol(c, 139, 253, -1, 202.0f / 250);
    connect_page(c, hits, name, true);
}

void draw_water_fail(Canvas &c, bool no_value, Hits &hits)
{
    c.clear();
    header(c, hits, "Wasser");
    rule(c, 116);
    water_symbol(c);
    fail_page(c, hits, no_value);
}

void draw_water_delete(Canvas &c, const std::string &name, Hits &hits)
{
    c.clear();
    header(c, hits, "Löschen?");
    rule(c, 124);
    // Sensor → Tank
    c.stroke(rounded_path(53, 232, 112, 40, 12).points, 6, kBlack, true);
    c.circle(109, 252, 8, kBlack);
    centered(c, 109, 343, 34, 600, 30, name);
    tank_symbol(c, 306, 222, -1, 150.0f / 250);
    centered(c, 381, 343, 34, 600, 30, "Wasser");
    delete_footer(c, hits, {"Wasser zeigt danach keinen", "Füllstand mehr. Der bisherige",
                            "Verlauf wird mitgelöscht."});
}

void draw_calibration(Canvas &c, const CalibView &v, Hits &hits)
{
    c.clear();
    header(c, hits, "Tank abgleichen");
    rule(c, 114);
    const std::string question = v.message.empty() ? "Wie viel ist jetzt im Tank?" : v.message;
    int size = 32;
    while (size > 28 && width(700, size, question) > 432) size -= 2;
    centered(c, 240, 138, 40, 700, size, question);
    const auto step = [&](int x, const char *label, Action action) {
        c.box(x, 194, 112, 88, 14, 4, kBlack, kWhite);
        centered(c, x + 56, 194, 88, 600, 44, label);
        hits.push_back({x, 194, 112, 88, action, 0, {}});
    };
    step(24, "−5", Action::AmountLess);
    step(344, "+5", Action::AmountMore);
    const Quantity amount(std::to_string(v.amount), " L", 76, 40);
    amount.draw(c, 240 - amount.total() / 2, 198, 80);
    const auto preset = [&](int x, const char *label, bool chosen, Action action) {
        c.box(x, 302, 209, 72, 14, 4, kBlack, chosen ? kBlack : kWhite);
        centered(c, x + 104, 302, 72, 600, 30, label, chosen ? kWhite : kBlack);
        hits.push_back({x, 302, 209, 72, action, 0, {}});
    };
    preset(24, "Leer", v.amount == 0, Action::AmountEmpty);
    preset(247, "Voll", v.amount == v.tank_l, Action::AmountFull);
    button(c, 24, 394, 432, 80, "Menge merken", true);
    hits.push_back({24, 394, 432, 80, Action::RememberAmount, 0, {}});
    rule(c, 493);
    text(c, 24, 517, 34, 700, 30, "Gespeicherte Werte");
    right(c, 456, 519, 30, 500, 26, "Liter · Rohwert");
    const int count = std::min<int>(v.calibration.count, tank::kPointsMax), rows = (count + 1) / 2;
    for (int i = 0; i < count; ++i) {  // spaltenweise wie in der Vorlage
        const int x = i < rows ? 24 : 258, top = 551 + (i % rows) * 44;
        const tank::Point &point = v.calibration.point[i];
        text(c, x, top + 4, 34, 700, 28, std::to_string(tank::litres(point.promille, v.tank_l)) + " L");
        right(c, x + 198, top + 4, 34, 500, 28, std::to_string(point.raw));
        c.rect(x, top + 42, 198, 2, kLightGray);
    }
    button(c, 24, 702, 432, 80, "Mit dem Handy laden", false);
    hits.push_back({24, 702, 432, 80, Action::PhoneLoad, 0, {}});
}

namespace {

struct Axis {
    float low, high, step;
};

// Runde Schritte mit Mindestspanne, damit kleine Schwankungen klein bleiben.
Axis nice_axis(float low, float high, float min_span, std::initializer_list<float> steps)
{
    float step = 0;
    Axis a{};
    for (float candidate : steps) {
        step = candidate;
        a = {std::floor(low / step) * step, std::ceil(high / step) * step, step};
        while (a.high - a.low < min_span - 0.001f) {
            if (a.high - high <= low - a.low) a.high += step;
            else a.low -= step;
        }
        if ((a.high - a.low) / step <= 6.001f) break;
    }
    return a;
}

Axis axis_for(const HistoryView &v)
{
    const int f = v.field[0];
    if (f == kGas1 || f == kGas2 || f == kAufbau) return {0, 100, 25};
    if (f == kWasser) {
        const int lines = v.tank_l % 4 == 0 ? 4 : v.tank_l % 5 == 0 ? 5 : 2;
        return {0, static_cast<float>(v.tank_l), static_cast<float>(v.tank_l) / lines};
    }
    bool any = false;
    float low = 0, high = 0;
    for (int i = 0; i < v.series; ++i) {
        const ChartSeries &s = v.data.series[i];
        if (s.count == 0) continue;
        low = any ? std::min(low, s.low) : s.low;
        high = any ? std::max(high, s.high) : s.high;
        any = true;
    }
    if (f == kStarter) return nice_axis(low, high, 2, {0.5f, 1, 2, 5});
    return nice_axis(low, high, 10, {5, 10, 20});
}

std::string axis_label(float value, const Axis &a, bool degrees)
{
    return decimal_text(value, a.step != std::floor(a.step) ? 1 : 0) + (degrees ? "°" : "");
}

// Linienzug, bei Bedarf gestrichelt (12 an, 8 aus). phase läuft über Stücke hinweg.
void segment(Canvas &c, Point a, Point b, Gray color, bool dashed, float &phase)
{
    if (!dashed) {
        c.line(a.x, a.y, b.x, b.y, 5, color);
        return;
    }
    const float length = std::hypot(b.x - a.x, b.y - a.y);
    for (float done = 0; done < length;) {
        const bool on = phase < 12;
        const float piece = std::min(length - done, (on ? 12 : 20) - phase);
        if (on) {
            const float from = done / length, to = (done + piece) / length;
            c.line(a.x + (b.x - a.x) * from, a.y + (b.y - a.y) * from,
                   a.x + (b.x - a.x) * to, a.y + (b.y - a.y) * to, 5, color);
        }
        done += piece;
        phase += piece;
        if (phase >= 19.99f) phase = 0;
    }
}

void curve(Canvas &c, const ChartSeries &s, const Axis &a, int top, int bottom, bool fill,
           Gray color, bool dashed)
{
    const auto py = [&](float v) {
        return bottom - (std::clamp(v, a.low, a.high) - a.low) / (a.high - a.low) * (bottom - top);
    };
    const auto px = [](int column) { return 82.0f + column; };
    std::vector<int> used;
    for (int i = 0; i < static_cast<int>(s.columns.size()); ++i) {
        if (s.columns[i].has) used.push_back(i);
    }
    if (fill) {
        for (size_t n = 0; n + 1 < used.size(); ++n) {
            const ChartColumn &from = s.columns[used[n]], &to = s.columns[used[n + 1]];
            if (!from.link) continue;
            c.polygon({{px(used[n]), py(from.last)}, {px(used[n + 1]) + 1, py(to.first)},
                       {px(used[n + 1]) + 1, static_cast<float>(bottom)},
                       {px(used[n]), static_cast<float>(bottom)}}, kLightGray);
        }
    }
    float phase = 0;
    bool linked = false;  // Verbindung von links
    for (size_t n = 0; n < used.size(); ++n) {
        const ChartColumn &col = s.columns[used[n]];
        const float x = px(used[n]);
        if (col.high - col.low > 0.001f) c.line(x, py(col.high), x, py(col.low), 5, color);
        if (col.link && n + 1 < used.size()) {
            segment(c, {x, py(col.last)}, {px(used[n + 1]), py(s.columns[used[n + 1]].first)},
                    color, dashed, phase);
        } else if (!linked) {
            c.circle(static_cast<int>(x), static_cast<int>(std::lround(py(col.last))), 4, color);
        }
        linked = col.link;
    }
    if (!used.empty()) {  // letzter Wert
        c.circle(static_cast<int>(px(used.back())),
                 static_cast<int>(std::lround(py(s.columns[used.back()].last))), 8, color);
    }
}

void time_axis(Canvas &c, const HistoryView &v, int bottom)
{
    for (const TimeTick &tick : time_ticks(v.now_s, kRangeS[v.range], v.zone)) {
        c.rect(tick.x - 1, bottom, 3, 9, kBlack);
        if (tick.label.empty()) continue;
        c.text(tick.x - width(500, 24, tick.label) / 2, bottom + 34, font_get(500, 24), tick.label.c_str(),
               kBlack);
    }
}

}  // namespace

std::vector<TimeTick> time_ticks(uint32_t now_s, uint32_t span_s, const Zone &zone)
{
    std::vector<TimeTick> ticks;
    if (now_s == 0 || span_s == 0) return ticks;
    constexpr uint32_t kDay = 86400;
    const bool hours = span_s <= kDay;
    const uint32_t step = hours ? kDay / 4 : span_s <= 7 * kDay ? kDay : 10 * kDay;
    const uint32_t start = now_s >= span_s ? now_s - span_s : 0;
    // Volle Uhrzeiten bzw. Mitternacht in Ortszeit; 30 Tage vom heutigen Tag aus zurück.
    const uint32_t local_now = zone_local(zone, now_s);
    for (uint32_t t = local_now - local_now % std::min(step, kDay);; t -= step) {
        const uint32_t at = zone_base(zone, t);
        if (at < start) break;
        if (at <= now_s) {
            const DateTime d = local_datetime(t);
            std::string label = std::to_string(hours ? d.hour : d.day);
            if (!hours) label += span_s > 7 * kDay ? "." + std::to_string(d.month) + "." : ".";
            const int x = 82 + static_cast<int>(static_cast<uint64_t>(at - start) * (kChartColumns - 1) / span_s);
            ticks.insert(ticks.begin(), {x, label});
        }
        if (t < step) break;
    }

    // Keine Beschriftung am Rand abschneiden oder in die nächste schreiben.
    const auto half = [](const std::string &text) { return (width(500, 24, text) + 1) / 2; };
    const auto fits = [&](size_t i, const std::string &text) {
        const int left = ticks[i].x - half(text), right = ticks[i].x + half(text);
        if (left < 8 || right > 472) return false;
        for (size_t n = 0; n < ticks.size(); ++n) {
            if (n == i || ticks[n].label.empty()) continue;
            const int other = half(ticks[n].label);
            if (left < ticks[n].x + other + 8 && right + 8 > ticks[n].x - other) return false;
        }
        return true;
    };
    for (size_t i = ticks.size(); i-- > 0;) {
        if (!fits(i, ticks[i].label)) ticks[i].label.clear();
    }
    if (hours) {  // "Uhr" an der ersten und der letzten Beschriftung mit Platz
        const auto add_unit = [&](size_t i) {
            if (ticks[i].label.empty() || !fits(i, ticks[i].label + " Uhr")) return false;
            ticks[i].label += " Uhr";
            return true;
        };
        size_t first = 0;
        while (first < ticks.size() && !add_unit(first)) ++first;
        for (size_t i = ticks.size(); i-- > first + 1;) {
            if (add_unit(i)) break;
        }
    }
    return ticks;
}

void draw_history(Canvas &c, const HistoryView &v, Hits &hits)
{
    c.clear();
    header(c, hits, v.title);
    const int f = v.field[0];
    const bool temperature = f == kInnen || f == kAussen;
    const bool percent = f == kGas1 || f == kGas2 || f == kAufbau;
    const char *unit = temperature ? "°" : percent ? " %" : f == kWasser ? " L" : " V";

    int top, bottom, buttons;
    if (temperature) {
        rule(c, 118);
        for (int i = 0; i < v.series; ++i) {
            const int cx = v.series == 1 ? 240 : i == 0 ? 129 : 351;
            centered(c, cx, 143, 32, 600, 28, v.field[i] == kInnen ? "Innen" : "Außen");
            centered(c, cx, 175, 68, 600, 64, v.value[i] == "--" ? v.value[i] : v.value[i] + unit);
        }
        top = 281, bottom = 593, buttons = 656;
    } else {
        rule(c, 112);
        const Quantity now(v.value[0], unit, 80, 44);
        now.draw(c, 24, 139, 84);
        right(c, 456, 149, 32, 600, 28, v.compare);
        right(c, 456, 181, 32, 500, 28, "Stand " + v.stand);
        top = 262, bottom = 604, buttons = 662;
    }

    int total = 0;
    for (int i = 0; i < v.series; ++i) total += v.data.series[i].count;
    if (total < 2) {
        centered(c, 240, (top + bottom) / 2 - 24, 48, 600, 36, "Noch keine Werte");
    } else {
        const Axis a = axis_for(v);
        const int lines = static_cast<int>(std::lround((a.high - a.low) / a.step));
        for (int i = 0; i <= lines; ++i) {
            const int y = bottom - (bottom - top) * i / lines;
            if (i > 0) c.rect(82, y - 1, 365, 2, kLightGray);
            const std::string label = axis_label(a.low + i * a.step, a, temperature);
            c.text(72 - width(500, 24, label), y + 8, font_get(500, 24), label.c_str(), kBlack);
        }
        for (int i = v.series - 1; i >= 0; --i) {
            curve(c, v.data.series[i], a, top, bottom, !temperature && f != kStarter,
                  i == 0 ? kBlack : kDarkGray, i == 1);
        }
        c.rect(82, bottom - 2, 365, 4, kBlack);
        time_axis(c, v, bottom);
        // Beschriftung der Kurven bei zwei Temperaturen.
        for (int i = 0; v.series == 2 && i < 2; ++i) {
            const ChartSeries &s = v.data.series[i];
            for (int column = i == 0 ? 90 : 150; column < kChartColumns; ++column) {
                if (!s.columns[column].has) continue;
                const int y = bottom - static_cast<int>((s.columns[column].high - a.low) /
                                                        (a.high - a.low) * (bottom - top));
                text(c, 82 + column, std::max(y - 40, top), 28, 700, 30,
                     v.field[i] == kInnen ? "Innen" : "Außen", i == 0 ? kBlack : kDarkGray);
                break;
            }
        }
    }

    const char *ranges[] = {"24 Std.", "7 Tage", "30 Tage"};
    for (int i = 0; i < 3; ++i) {
        const int x = 24 + i * 148;
        const bool chosen = i == v.range;
        c.box(x, buttons, 136, 72, 14, 4, kBlack, chosen ? kBlack : kWhite);
        centered(c, x + 68, buttons, 72, 600, 30, ranges[i], chosen ? kWhite : kBlack);
        hits.push_back({x, buttons, 136, 72, Action::Range, i, {}});
    }
    centered(c, 240, 750, 30, 500, 26,
             "Ein Messwert alle " + std::to_string(v.interval_min) + " Minuten");
}

std::string long_date(const DateTime &v)
{
    static const char *const kDays[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag",
                                        "Samstag"};
    static const char *const kMonths[] = {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli",
                                          "August", "September", "Oktober", "November", "Dezember"};
    return std::string(kDays[weekday(v)]) + ", " + std::to_string(v.day) + ". " + kMonths[v.month - 1] + " " +
           std::to_string(v.year);
}

void draw_clock(Canvas &c, const ClockView &v, Hits &hits)
{
    c.clear();
    header(c, hits, "Uhr");
    rule(c, 118);
    if (v.valid) {
        centered(c, 240, 144, 154, 600, 150, v.time);
        fitted_centered(c, 240, 308, 38, 432, v.date, {34, 32, 30});
        const auto row = [&](int top, const char *label, const std::string &value) {
            text(c, 24, top + 11, 36, 500, 30, label);
            right(c, 456, top + 11, 36, 700, 30, value);
            c.rect(24, top + 56, 432, 2, kLightGray);
        };
        row(368, "Zeitzone", v.zone);
        row(426, "Sommerzeit", v.automatic ? "automatisch" : "nicht automatisch");
        row(484, "Gestellt", v.set);
        text(c, 24, 563, 36, 500, 28, "Geht die Uhr falsch oder bist du in");
        text(c, 24, 599, 36, 500, 28, "einer anderen Zeitzone? Stelle sie");
        text(c, 24, 635, 36, 500, 28, "mit dem Handy neu.");
    } else {
        c.circle(240, 303, 72, kLightGray);
        c.circle(240, 303, 63, kWhite);
        c.stroke(Path(240, 303).to(0, -40).to(0, 3).to(27, 20).points, 9, kLightGray);
        centered(c, 240, 412, 48, 600, 44, "Noch nicht gestellt");
        centered(c, 240, 471, 38, 500, 30, "Ohne Uhrzeit zeichnet der Sticky");
        centered(c, 240, 509, 38, 500, 30, "keinen Verlauf auf. Dein Handy");
        centered(c, 240, 547, 38, 500, 30, "stellt sie von selbst ein.");
    }
    button(c, 24, 692, 432, 88, "Mit dem Handy stellen", true);
    hits.push_back({24, 692, 432, 88, Action::SetClock, 0, {}});
}

void draw_clock_portal(Canvas &c, const std::string &ssid, const std::string &password, Hits &hits)
{
    c.clear();
    header(c, hits, "Uhr stellen");
    rule(c, 129);
    step_number(c, 189, "1");
    text(c, 82, 173, 34, 500, 28, "QR-Code mit dem Handy scannen");
    step_number(c, 259, "2");
    text(c, 82, 226, 34, 500, 28, "Die Seite öffnet sich und stellt");
    text(c, 82, 260, 34, 500, 28, "die Uhr von selbst");
    wifi_block(c, hits, 326, 564, ssid, password);
}

void draw_off(Canvas &c)
{
    c.clear();
    draw_logo(c, 80, 201, 320, true);
    centered(c, 240, 385, 68, 700, 64, "Sticky-Van");
    centered(c, 240, 509, 40, 600, 36, "Ausgeschaltet");
    centered(c, 240, 565, 34, 500, 30, "Einschalten: Taste oben rechts");
}
