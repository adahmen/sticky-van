#include "portal.h"

#include <cctype>

#include "../history/history.h"
#include "clock_script.h"
#include "tank_script.h"

namespace portal {
namespace {

int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Ohne Leerraum, auch ohne geschützte Leerzeichen aus der Zwischenablage.
std::string compact(const std::string &text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (static_cast<uint8_t>(text[i]) == 0xC2 && i + 1 < text.size() &&
            static_cast<uint8_t>(text[i + 1]) == 0xA0) {
            ++i;
        } else if (!std::isspace(static_cast<unsigned char>(text[i]))) {
            out += text[i];
        }
    }
    return out;
}

std::string frame(const std::string &body, const char *heading = "Sticky-Van einrichten")
{
    return "<!doctype html><html lang=\"de\"><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
           "<title>Sticky-Van einrichten</title><style>"
           "body{margin:0;padding:48px 24px;background:#fff;color:#000;"
           "font:500 18px/26px system-ui,sans-serif;max-width:420px;margin:auto}"
           "h1{font-size:26px;margin:0 0 24px}label{display:block;font-size:16px;font-weight:600;margin:24px 0 6px}"
           "textarea{box-sizing:border-box;width:100%;border:2px solid #000;border-radius:10px;padding:14px;"
           "font:18px/24px monospace;resize:none}"
           "button{width:100%;height:60px;margin-top:24px;border:0;border-radius:14px;background:#000;color:#fff;"
           "font:600 20px system-ui,sans-serif}"
           "p.note{font-size:16px;line-height:24px;color:#555;margin-top:24px}"
           "p.error{border:3px solid #000;border-radius:10px;padding:12px;font-weight:700}"
           "</style></head><body><h1>" + std::string(heading) + "</h1>" + body + "</body></html>";
}

}  // namespace

KeyError parse_key(const std::string &text, victron::Key &out)
{
    const std::string key = compact(text);
    for (char c : key) {
        if (hex(c) < 0) return KeyError::Characters;
    }
    if (key.size() != 2 * out.size()) return KeyError::Length;
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<uint8_t>(hex(key[2 * i]) << 4 | hex(key[2 * i + 1]));
    }
    return KeyError::None;
}

std::string key_error_text(KeyError error, const std::string &text)
{
    if (error == KeyError::Characters) {
        return "Der Schlüssel besteht nur aus den Ziffern 0–9 und den Buchstaben a–f.";
    }
    if (error == KeyError::Length) {
        return "Der Schlüssel hat " + std::to_string(compact(text).size()) + " statt 32 Zeichen.";
    }
    return "";
}

bool form_value(const std::string &body, const char *name, std::string &out)
{
    const std::string key = std::string(name) + "=";
    size_t at = 0;
    while (at < body.size()) {
        size_t end = body.find('&', at);
        if (end == std::string::npos) end = body.size();
        if (body.compare(at, key.size(), key) == 0) {
            out.clear();
            for (size_t i = at + key.size(); i < end; ++i) {
                if (body[i] == '+') {
                    out += ' ';
                } else if (body[i] == '%' && i + 2 < end && hex(body[i + 1]) >= 0 && hex(body[i + 2]) >= 0) {
                    out += static_cast<char>(hex(body[i + 1]) << 4 | hex(body[i + 2]));
                    i += 2;
                } else {
                    out += body[i];
                }
            }
            return true;
        }
        at = end + 1;
    }
    return false;
}

namespace {

std::string random_code(const std::function<uint32_t()> &random, size_t length)
{
    static constexpr char kAlphabet[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
    constexpr uint32_t kCount = sizeof(kAlphabet) - 1;
    std::string out;
    while (out.size() < length) {
        const uint32_t value = random();
        if (value >= UINT32_MAX - UINT32_MAX % kCount) continue;  // gleich verteilt
        out += kAlphabet[value % kCount];
    }
    return out;
}

}  // namespace

std::string make_password(const std::function<uint32_t()> &random)
{
    return random_code(random, kPasswordLength);
}

std::string make_ssid(const std::function<uint32_t()> &random)
{
    return std::string(kSsid) + "-" + random_code(random, kSuffixLength);
}

std::string wifi_qr_text(const std::string &ssid, const std::string &password)
{
    return "WIFI:T:WPA;S:" + ssid + ";P:" + password + ";;";
}

std::string rejected_text(victron::Verdict verdict, uint8_t key_first)
{
    if (verdict == victron::Verdict::WrongKey) {
        static constexpr char kDigits[] = "0123456789abcdef";
        return std::string("Der Schlüssel für dieses Gerät beginnt mit „") + kDigits[key_first >> 4] +
               kDigits[key_first & 15] + "“.";
    }
    if (verdict == victron::Verdict::Implausible) {
        return "Der Anfang stimmt, aber ein anderes Zeichen ist falsch. Kopiere den Schlüssel am besten noch "
               "einmal.";
    }
    return "Der Schlüssel ließ sich nicht prüfen. Versuche es noch einmal.";
}

std::string key_page(const std::string &message, const std::string &ssid)
{
    return frame(
        "<div>Füge hier den Schlüssel deines <b>SmartShunt</b> ein. Du findest ihn in VictronConnect "
        "in den Produktinformationen unter „Instant Readout“.</div>" +
        (message.empty() ? std::string() : "<p class=\"error\">" + message + "</p>") +
        "<form method=\"post\" action=\"/\"><label for=\"key\">Schlüssel (32 Zeichen)</label>"
        "<textarea id=\"key\" name=\"key\" rows=\"2\" maxlength=\"80\" autocomplete=\"off\" "
        "autocapitalize=\"off\" autocorrect=\"off\" spellcheck=\"false\" required></textarea>"
        "<button type=\"submit\">Speichern</button></form>"
        "<p class=\"note\">Der Schlüssel bleibt auf dem Sticky. Danach schaltet er das WLAN " + ssid + " wieder aus.</p>");
}

namespace {

// Ganze Zahl aus höchstens vier Ziffern; -1: etwas anderes.
int number(const std::string &text)
{
    if (text.empty() || text.size() > 4) return -1;
    int value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return -1;
        value = value * 10 + (c - '0');
    }
    return value;
}

std::string escaped(const std::string &text)
{
    std::string out;
    for (char c : text) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

constexpr int kPercents[] = {0, 20, 40, 60, 80, 100};

}  // namespace

std::string parse_tank(const std::string &body, TankForm &out)
{
    TankForm form;
    std::string text;
    form.tank_l = form_value(body, "t", text) ? number(compact(text)) : -1;
    if (form.tank_l < tank::kSizeMin || form.tank_l > tank::kSizeMax) {
        return "Die Tankgröße muss zwischen 5 und 500 Litern liegen.";
    }
    tank::Calibration &c = form.calibration;
    c.count = 0;
    bool empty_end = false;
    for (int percent : kPercents) {
        const std::string name = "p" + std::to_string(percent);
        if (!form_value(body, name.c_str(), text) || compact(text).empty()) {
            empty_end |= percent == 0 || percent == 100;
            continue;
        }
        const int raw = number(compact(text));
        if (raw < 0 || raw > tank::kRawMax) return tank::error_text(tank::Error::Raw);
        c.point[c.count++] = {static_cast<uint16_t>(percent * 10), static_cast<uint16_t>(raw)};
    }
    if (c.count > 0) {
        if (empty_end) return tank::error_text(tank::Error::Ends);
        const tank::Error error = tank::check(c);
        if (error != tank::Error::None) return tank::error_text(error);
        for (int i = c.count; i < tank::kPointsMax; ++i) c.point[i] = {};
        form.has_calibration = true;
    }
    out = form;
    return "";
}

std::string tank_page(const std::string &message, const std::string &sensor)
{
    std::string body =
        "<style>input,select{box-sizing:border-box;width:100%;height:48px;border:2px solid #000;"
        "border-radius:10px;padding:0 12px;font:18px system-ui,sans-serif;background:#fff}"
        "button.plain{margin-top:0;background:#fff;color:#000;border:2px solid #000}"
        "table{width:100%;border-collapse:collapse}td,th{padding:4px 0;text-align:left}"
        "td:first-child,th:first-child{width:40%}select{display:none;margin-top:12px}</style>"
        "<button type=\"button\" class=\"plain\" id=\"pick\">SuperSense-Datei wählen</button>"
        "<input type=\"file\" id=\"file\" style=\"display:none\">"
        "<select id=\"choice\"></select><p class=\"note\" id=\"status\"></p>"
        "<p class=\"note\">Geht die Dateiauswahl nicht? Öffne " + std::string(kAddress) +
        " in Safari oder Chrome.</p>";
    if (!message.empty()) body += "<p class=\"error\">" + escaped(message) + "</p>";
    body += "<form method=\"post\" action=\"/\" id=\"form\" data-sensor=\"" + escaped(sensor) + "\">"
            "<label for=\"t\">Tankgröße in Litern</label>"
            "<input id=\"t\" name=\"t\" inputmode=\"numeric\" maxlength=\"3\" autocomplete=\"off\" required>"
            "<table><tr><th>Füllstand</th><th>Rohwert</th></tr>";
    for (int percent : kPercents) {
        const std::string id = "p" + std::to_string(percent);
        body += "<tr><td><label for=\"" + id + "\">" + std::to_string(percent) + " %</label></td><td><input id=\"" +
                id + "\" name=\"" + id + "\" inputmode=\"numeric\" maxlength=\"4\" autocomplete=\"off\"></td></tr>";
    }
    body += "</table><button type=\"submit\">Speichern</button></form><script>";
    body += kTankScript;
    body += "</script>";
    return frame(body, "Wassertank einrichten");
}

namespace {

// Ganze Zahl aus höchstens zehn Ziffern, bei Bedarf mit Minus.
bool integer(const std::string &text, int64_t &out)
{
    const bool negative = !text.empty() && text[0] == '-';
    const size_t first = negative ? 1 : 0;
    if (text.size() <= first || text.size() > first + 10) return false;
    int64_t value = 0;
    for (size_t i = first; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
        value = value * 10 + (text[i] - '0');
    }
    out = negative ? -value : value;
    return true;
}

constexpr int64_t kEpoch2000 = 946684800;  // Unix-Zeit am 1.1.2000

}  // namespace

std::string parse_clock(const std::string &body, ClockForm &out)
{
    std::string text;
    int64_t unix_s = 0, offset = 0;
    const std::string broken = "Das Handy hat keine gültige Uhrzeit gesendet.";
    if (!form_value(body, "zeit", text) || !integer(text, unix_s)) return broken;
    if (!form_value(body, "abstand", text) || !integer(text, offset)) return broken;
    if (!form_value(body, "regel", text) || (text != "EU" && text != "fest")) return broken;
    const ZoneRule rule = text == "EU" ? ZoneRule::Eu : ZoneRule::Fixed;
    if (offset < kZoneMin || offset > kZoneMax || !zone_valid(static_cast<int>(offset), rule)) {
        return "Diese Zeitzone kennt der Sticky nicht.";
    }
    const std::string range = "Die Uhrzeit des Handys liegt außerhalb der Jahre 2025 bis 2099.";
    const int64_t base = unix_s - kEpoch2000 + kBaseOffsetMin * 60;
    if (base < 0 || base > 0xffffffffLL - 86400) return range;
    ClockForm form;
    form.base_s = static_cast<uint32_t>(base);
    form.zone = {static_cast<int16_t>(offset), rule};
    const int year = local_datetime(zone_local(form.zone, form.base_s)).year;
    if (year < kClockYearMin || year > kClockYearMax || local_datetime(form.base_s).year > kClockYearMax) {
        return range;
    }
    out = form;
    return "";
}

std::string clock_page()
{
    // Beide Ansichten stehen bereit; das JavaScript blendet um.
    std::string body =
        "<style>.big{text-align:center;padding:20px 0}.big b{display:block;font-size:80px;line-height:84px;"
        "font-weight:600}.big span{font-size:20px;line-height:28px;font-weight:600}[hidden]{display:none}</style>"
        "<div id=\"wait\"><p>Die Uhrzeit wird an den Sticky gesendet …</p></div>"
        "<div id=\"manual\" hidden><p>Die Uhrzeit kam nicht von selbst beim Sticky an. Tippe auf den Knopf, "
        "um sie noch einmal zu senden.</p><p class=\"error\" id=\"error\" hidden></p>"
        "<div class=\"big\"><span style=\"font-size:16px;display:block\">Zeit auf diesem Handy</span>"
        "<b id=\"now\"></b><span id=\"today\"></span></div>"
        "<button type=\"button\" id=\"send\">Uhrzeit senden</button></div>"
        "<div id=\"done\" hidden><div class=\"big\"><b id=\"time\"></b><span id=\"date\"></span></div>"
        "<p id=\"auto\">Sommer- und Winterzeit stellt der Sticky ab jetzt selbst um.</p>"
        "<p class=\"note\">Der Sticky schaltet das WLAN jetzt aus. Du kannst diese Seite schließen.</p></div>"
        "<script>";
    body += kClockScript;
    body += "start();</script>";
    return frame(body, "<span id=\"title\">Uhr stellen</span>");
}

std::string clock_done(const std::string &time, const std::string &date, bool automatic)
{
    return "ok\n" + time + "\n" + date + "\n" + (automatic ? "EU" : "fest");
}

std::string clock_error(const std::string &message) { return "fehler\n" + message; }

std::string result_page(const std::string &title, const std::string &text)
{
    return frame("<p class=\"error\">" + title + "</p><div>" + text + "</div>");
}

}  // namespace portal
