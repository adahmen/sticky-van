#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "../config.h"
#include "../portal/portal.h"
#include "../ui/version_label.h"

namespace {

std::string number(const Value &v, int decimals)
{
    return v.has ? decimal_text(v.value, decimals) : "--";
}

std::string clock_text(int clock_s)
{
    if (clock_s < 0) return "--:--";
    char out[8];
    std::snprintf(out, sizeof(out), "%02d:%02d", clock_s / 3600 % 24, clock_s / 60 % 60);
    return out;
}

std::string centimeters(float mm) { return std::to_string(std::lround(mm / 10)); }

// Mit Minuszeichen statt Bindestrich.
std::string signed_text(float value, int decimals)
{
    std::string out = decimal_text(value, decimals);
    if (!out.empty() && out[0] == '-') out.replace(0, 1, "−");
    return out;
}

bool is_list(Page page)
{
    return page == Page::List || page == Page::InnenList || page == Page::AussenList ||
           page == Page::ShuntList || page == Page::SvList || page == Page::WaterList;
}

int rounded_percent(float mm, int size) { return static_cast<int>(std::lround(gas_percent(mm, size))); }

std::string rows_signature(const std::vector<ListRow> &rows)
{
    std::string s;
    for (const ListRow &r : rows) {
        s += r.title + (r.black ? "!" : "") + r.note + r.value + std::to_string(r.bars) + '|';
    }
    return s;
}

std::string signature(const OverviewView &v, uint32_t &present)
{
    std::string s = std::to_string(v.configured) + (v.test ? "T|" : "|");
    const std::pair<int, const std::string *> texts[] = {
        {kInnen, &v.innen}, {kAussen, &v.aussen}, {kWasser, &v.wasser},
        {kAufbau, &v.aufbau}, {kStarter, &v.starter}};
    present = 0;
    for (const auto &[field, text] : texts) {
        if (*text != "--") present |= 1u << field;
        s += *text + '|';
    }
    for (int slot = 0; slot < kSlotCount; ++slot) {
        const BottleView &bottle = v.gas[slot];
        if (bottle.percent >= 0) present |= 1u << gas_field(slot);
        s += (bottle.assigned ? std::to_string(bottle.percent) : "leer") + bottle.label + '|';
    }
    return s;
}

}  // namespace

std::string App::time_ago(int clock_s, uint32_t age) const
{
    if (clock_s >= 0 && local_s_ > age) {  // über eine Umstellung hinweg richtig
        return clock_text(static_cast<int>(zone_local(clock.zone, local_s_ - age) % 86400));
    }
    return clock_text(clock_s < 0 ? -1 : static_cast<int>((clock_s + 86400 - age % 86400) % 86400));
}

std::string App::clock_now() const
{
    return local_s_ == 0 ? "" : clock_text(static_cast<int>(zone_local(clock.zone, local_s_) % 86400));
}

ClockView App::clock_view() const
{
    ClockView v;
    v.valid = local_s_ != 0;
    if (!v.valid) return v;
    v.time = clock_now();
    v.date = long_date(local_datetime(zone_local(clock.zone, local_s_)));
    v.zone = zone_name(clock.zone);
    v.automatic = clock.zone.rule == ZoneRule::Eu;
    if (clock.set_year != 0) {
        char date[16];
        std::snprintf(date, sizeof(date), "%02u.%02u.%04u", clock.set_day, clock.set_month, clock.set_year);
        v.set = date;
    }
    return v;
}

bool App::apply_clock(uint32_t base_s, const Zone &zone)
{
    // Die Echtzeituhr kennt nur die Jahre 2000 bis 2099.
    if (local_datetime(base_s).year > kClockYearMax || !zone_valid(zone.offset_min, zone.rule)) return false;
    const DateTime today = local_datetime(zone_local(zone, base_s));
    const ClockInfo info{zone, static_cast<uint16_t>(today.year), static_cast<uint8_t>(today.month),
                         static_cast<uint8_t>(today.day)};
    if (!write_clock || !write_clock(base_s, info)) return false;
    clock = info;
    local_s_ = base_s;
    dirty_ = true;
    return true;
}

OverviewView App::overview(uint32_t now_s, int clock_s) const
{
    OverviewView v;
    const Settings &settings = model.settings;
    Value fields[kFieldCount];
    for (int id = 0; id < kFieldCount; ++id) {
        fields[id] = model.field(static_cast<FieldId>(id), now_s);
        if (id != kGas1 && id != kGas2 && model.configured(static_cast<FieldId>(id))) {
            v.configured |= static_cast<uint8_t>(1u << id);
        }
    }
    v.innen = number(fields[kInnen], 1);
    v.aussen = number(fields[kAussen], 1);
    if (fields[kWasser].has) {
        const float promille = fields[kWasser].value * 10;
        v.wasser = std::to_string(tank::litres(promille, settings.tank_l));
        v.wasser_fill = promille / 1000;
    }
    v.aufbau = number(fields[kAufbau], 0);
    v.starter = number(fields[kStarter], 1);
    if (fields[kAufbau].has) v.aufbau_fill = fields[kAufbau].value / 100.0f;
    v.test = sim();
    for (int slot = 0; slot < kSlotCount; ++slot) {
        const Value &gas = fields[gas_field(slot)];
        BottleView &bottle = v.gas[slot];
        bottle.assigned = settings.used[slot];
        bottle.percent = gas.has ? static_cast<int>(std::lround(gas.value)) : -1;
        bottle.size = settings.size[slot];
        bottle.label = settings.gas_label(slot);
    }
    v.stand = clock_text(clock_s);
    v.external = external_;
    v.battery = battery_;
    return v;
}

SettingsView App::settings_view() const
{
    SettingsView v;
    const Settings &s = model.settings;
    v.version = version_label(version);
    v.interval_min = s.interval_min;
    v.clock = clock_now();
    if (s.innen == InnenSource::Sticky) v.rows[0].label = {"", "Sticky"};
    if (s.innen == InnenSource::Funk) v.rows[0].label = thermo_label(s.innen_type, s.innen_mac);
    if (s.aussen_used) v.rows[1].label = thermo_label(s.aussen_type, s.aussen_mac);
    if (s.water_used) v.rows[2].label = water_label(s.water_name.data(), s.water_mac);
    if (s.shunt_used) {
        v.rows[5].label = shunt_label(s.shunt_mac);
    } else {
        std::string ids;
        for (int slot = 0; slot < kBatteries; ++slot) {
            if (!s.battery_used[slot]) continue;
            const SensorLabel battery = battery_label(s.battery_mac[slot]);
            ids += (ids.empty() ? "" : ", ") + battery.id;
            v.rows[5].label = {battery.type, ids};
        }
    }
    for (int slot = 0; slot < kSlotCount; ++slot) {
        if (!s.used[slot]) continue;
        v.rows[3 + slot] = {mopeka_label(s.mac[slot], s.gas_family[slot], s.gas_model[slot]),
                            " · " + std::to_string(s.size[slot]) + " kg"};
    }
    return v;
}

std::string App::sensor_title(const Mac &mac) const
{
    const Sensor *s = model.find(mac);
    if (s != nullptr && s->model != 0) return sensor_name(mac, s->family, s->model);
    // Noch nicht wieder empfangen: die gespeicherte Bauart.
    const int slot = model.settings.slot_of(mac);
    if (slot == kNoSlot) return sensor_name(mac);
    return sensor_name(mac, model.settings.gas_family[slot], model.settings.gas_model[slot]);
}

DetailView App::detail(uint32_t now_s, int clock_s) const
{
    DetailView v;
    const Settings &settings = model.settings;
    v.title = gas_name(slot_);
    v.size = settings.size[slot_];
    v.height_cm = v.sensor = v.battery = v.received = "--";
    if (!settings.used[slot_]) return v;
    const Mac &mac = settings.mac[slot_];
    v.sensor = sensor_title(mac);
    float mm = 0;
    uint32_t at = 0;
    if (model.level(mac, now_s, mm, at)) {
        v.height_cm = centimeters(mm);
        v.percent = rounded_percent(mm, v.size);
    }
    const Sensor *s = model.find(mac);
    if (s != nullptr && now_s - s->seen_s < settings.stale_s()) {
        v.bars = signal_bars(s->rssi);
        v.battery = std::to_string(s->battery_percent) + " %";
        v.received = time_ago(clock_s, now_s - s->seen_s);
    }
    return v;
}

ConfirmView App::confirm(uint32_t now_s) const
{
    ConfirmView v;
    v.mac = chosen_;
    v.sensor = sensor_title(chosen_);
    v.title = gas_name(slot_);
    v.size = chosen_size_;
    float mm = 0;
    uint32_t at = 0;
    if (model.level(chosen_, now_s, mm, at)) {
        v.height_cm = centimeters(mm);
        v.percent = rounded_percent(mm, chosen_size_);
        v.percent5 = rounded_percent(mm, 5);
        v.percent11 = rounded_percent(mm, 11);
    }
    return v;
}

ConfirmView App::removal(uint32_t now_s) const
{
    ConfirmView v;
    v.mac = model.settings.mac[slot_];
    v.sensor = sensor_title(v.mac);
    v.title = gas_name(slot_);
    v.size = model.settings.size[slot_];
    float mm = 0;
    uint32_t at = 0;
    if (model.level(v.mac, now_s, mm, at)) v.percent = rounded_percent(mm, v.size);
    return v;
}

InnenView App::innen(uint32_t now_s, int clock_s) const
{
    InnenView v;
    v.assigned = model.settings.innen == InnenSource::Sticky;
    float value = 0;
    if (model.innen_value(now_s, value)) {
        v.value = decimal_text(value, 1);
        v.time = time_ago(clock_s, now_s - model.innen_s);
    }
    return v;
}

HistoryView App::history_view(uint32_t now_s, int clock_s) const
{
    HistoryView v;
    const Settings &settings = model.settings;
    const bool temperature = field_ == kInnen || field_ == kAussen;
    v.field[0] = field_;
    if (temperature) {
        // Nur die Kurven der zugeordneten Sensoren.
        v.title = "Temperatur";
        const bool inside = settings.innen != InnenSource::None;
        v.field[0] = inside || !settings.aussen_used ? kInnen : kAussen;
        if (inside && settings.aussen_used) {
            v.series = 2;
            v.field[1] = kAussen;
        }
    } else if (field_ == kGas1 || field_ == kGas2) {
        v.title = settings.gas_label(field_ == kGas1 ? kSlot1 : kSlot2);
    } else {
        v.title = field_ == kWasser ? "Wasser" : field_ == kAufbau ? "Aufbaubatterien" : "Starterbatterie";
    }
    const int decimals = temperature || field_ == kStarter ? 1 : 0;
    for (int i = 0; i < v.series; ++i) {
        v.value[i] = number(model.field(static_cast<FieldId>(v.field[i]), now_s), decimals);
    }
    // Wasser: aufgezeichnet in Prozent, gezeigt in Litern.
    const bool water = field_ == kWasser;
    const float liter = settings.tank_l / 100.0f;
    v.tank_l = settings.tank_l;
    if (water) {
        const Value value = model.field(kWasser, now_s);
        if (value.has) v.value[0] = std::to_string(tank::litres(value.value * 10, settings.tank_l));
    }
    v.stand = clock_text(clock_s);
    v.range = range_;
    v.interval_min = settings.interval_min;
    v.now_s = local_s_;
    v.zone = clock.zone;
    if (history_ != nullptr && local_s_ != 0) {
        ChartRequest q;
        q.now_s = local_s_;
        q.span_s = kRangeS[range_];
        q.series = v.series;
        for (int i = 0; i < v.series; ++i) {
            q.field[i] = v.field[i];
            q.generation[i] = settings.generation[v.field[i]];
        }
        v.data = chart_build(*history_, q);
        if (water) {
            ChartSeries &s = v.data.series[0];
            for (ChartColumn &column : s.columns) {
                column.first *= liter;
                column.last *= liter;
                column.low *= liter;
                column.high *= liter;
            }
            s.low *= liter;
            s.high *= liter;
            s.start_value *= liter;
        }
    } else {
        for (ChartSeries &s : v.data.series) s.columns.resize(kChartColumns);
    }
    const ChartSeries &first = v.data.series[0];
    if (!temperature && first.has_start) {
        const char *ago[] = {"vor 24 Std.: ", "vor 7 Tagen: ", "vor 30 Tagen: "};
        const char *unit = field_ == kWasser ? " L" : field_ == kStarter ? " V" : " %";
        v.compare = ago[range_] + decimal_text(first.start_value, decimals) + unit;
    }
    return v;
}

ThermoView App::thermo_view(int field, uint32_t now_s, int clock_s) const
{
    ThermoView v;
    const Settings &settings = model.settings;
    v.title = field == kInnen ? "Innen" : "Außen";
    if (!settings.uses_thermo(field)) return v;
    const Mac &mac = settings.thermo_mac(field);
    v.sensor = thermo_name(settings.thermo_type(field), mac);
    const Value value = model.field(static_cast<FieldId>(field), now_s);
    v.value = number(value, 1);
    const Sensor *s = model.find(mac);
    if (s != nullptr && now_s - s->seen_s < settings.stale_s()) {
        v.bars = signal_bars(s->rssi);
        if (s->has_humidity) v.humidity = std::to_string(std::lround(s->humidity)) + " %";
        if (s->has_volt) v.battery = decimal_text(s->volt, 2) + " V";
        v.received = time_ago(clock_s, now_s - s->seen_s);
    }
    return v;
}

ShuntView App::shunt_view(uint32_t now_s, int clock_s) const
{
    ShuntView v;
    const ShuntState &shunt = model.shunt;
    v.aufbau = number(model.field(kAufbau, now_s), 0);
    v.starter = number(model.field(kStarter, now_s), 1);
    v.starter_connected = model.configured(kStarter);
    if (!shunt.valid || now_s - shunt.time_s >= model.settings.stale_s()) return v;
    if (shunt.has_voltage && now_s - shunt.voltage_s < model.settings.stale_s()) {
        v.voltage = decimal_text(shunt.voltage, 2) + " V";
    }
    // Strom und Restlaufzeit: immer der jüngste Stand, auch "ungültig".
    if (shunt.last.has_current) v.current = signed_text(shunt.last.current_a, 1) + " A";
    if (shunt.last.has_ttg) {
        const int minutes = shunt.last.ttg_min;
        v.remaining = minutes >= 60 ? std::to_string(minutes / 60) + " Std." : std::to_string(minutes) + " Min.";
    }
    v.bars = signal_bars(shunt.rssi);
    v.received = time_ago(clock_s, now_s - shunt.time_s);
    return v;
}

ListView App::list() const
{
    ListView v;
    v.slot = slot_;
    v.rows = rows_;
    v.page = list_page_;
    v.scanning = model.scanning;
    if (page_ == Page::SvList) v.slot = battery_slot_;
    v.kind = page_ == Page::InnenList ? ListKind::Innen
        : page_ == Page::WaterList ? ListKind::Water : page_ == Page::SvList ? ListKind::Supervolt
        : page_ == Page::AussenList ? ListKind::Aussen
        : page_ == Page::ShuntList ? ListKind::Shunt : ListKind::Gas;
    return v;
}

void App::collect_rows(uint32_t now_s)
{
    const Kind kind = model.scan_kind;
    std::vector<const Sensor *> found;
    for (const Sensor &s : model.sensors) {
        if (s.used && s.found && s.kind == kind) found.push_back(&s);
    }
    const Settings &settings = model.settings;
    const int field = page_ == Page::InnenList ? kInnen : kAussen;
    std::stable_sort(found.begin(), found.end(), [&](const Sensor *a, const Sensor *b) {
        // Gedrückter Knopf zuerst, dann nach Signalstärke.
        if (kind == Kind::Mopeka) {
            if (a->button_latched != b->button_latched) return a->button_latched;
            return a->rssi > b->rssi;
        }
        // Freie vor anderswo zugeordneten; Balken statt dBm, damit die Zeilen ruhig bleiben.
        const auto elsewhere = [&](const Sensor *s) {
            const int owner = settings.thermo_field(s->mac);
            return owner != -1 && owner != field;
        };
        if (elsewhere(a) != elsewhere(b)) return elsewhere(b);
        if (signal_bars(a->rssi) != signal_bars(b->rssi)) return a->rssi > b->rssi;
        return a->mac < b->mac;
    });
    rows_.clear();
    if (page_ == Page::InnenList) {
        float celsius = 0;
        rows_.push_back({Mac{}, settings.innen == InnenSource::Sticky, "Sticky", "Eingebauter Sensor",
                         model.innen_value(now_s, celsius) ? decimal_text(celsius, 1) + "°" : "--", 0, true});
    }
    for (const Sensor *s : found) {
        const int bars = signal_bars(s->rssi);
        if (kind == Kind::Mopeka) {
            float mm = 0;
            uint32_t at = 0;
            const int owner = settings.slot_of(s->mac);
            rows_.push_back({s->mac, s->button_latched, sensor_label(s->mac, s->family, s->model),
                             s->button_latched ? "Knopf gedrückt"
                                 : owner == kNoSlot ? "Nicht zugeordnet" : "Gehört zu " + gas_name(owner),
                             model.level(s->mac, now_s, mm, at) ? centimeters(mm) + " cm" : "--", bars});
        } else if (kind == Kind::Thermo) {
            float celsius = 0;
            uint32_t at = 0;
            const int owner = settings.thermo_field(s->mac);
            rows_.push_back({s->mac, owner == field, thermo_name(s->type, s->mac),
                             owner == -1 ? "Nicht zugeordnet" : owner == kInnen ? "Gehört zu Innen" : "Gehört zu Außen",
                             model.temperature(s->mac, now_s, celsius, at) ? decimal_text(celsius, 1) + "°" : "--",
                             bars, false, s->type});
        } else if (kind == Kind::Water) {
            const bool own = settings.water_used && settings.water_mac == s->mac;
            rows_.push_back({s->mac, own, water_sensor_name(s->name.data(), s->mac),
                             own ? "Zugeordnet" : "Nicht zugeordnet", signal_word(bars), bars});
        } else if (kind == Kind::Battery) {
            const int owner = settings.battery_slot(s->mac);
            rows_.push_back({s->mac, owner == battery_slot_, battery_name(s->mac),
                             owner == -1 ? "Nicht zugeordnet" : supervolt_title(owner), signal_word(bars), bars});
        } else {
            const bool own = settings.shunt_used && settings.shunt_mac == s->mac;
            rows_.push_back({s->mac, own, shunt_name(s->mac), own ? "Gehört zu Batterien" : "Nicht zugeordnet",
                             signal_word(bars), bars});
        }
    }
    const int pages = std::max(1, (static_cast<int>(rows_.size()) + kRowsPerPage - 1) / kRowsPerPage);
    list_page_ = std::min(list_page_, pages - 1);
}

void App::forget_key()
{
    pending_key_.fill(0);
    has_pending_ = false;
}

victron::Verdict App::verify_key(const victron::Key &key, uint32_t since_s, bool single)
{
    const Sensor *s = model.find(chosen_);
    Advert packets[victron::kCheckPackets];
    int count = 0;
    for (int i = 0; s != nullptr && i < victron::kCheckPackets; ++i) {
        if (s->raw_length[i] == 0 || s->raw_s[i] + config::kPaketFrischS < since_s) continue;
        packets[count].company = victron::kCompanyId;
        packets[count].payload = s->raw[i];
        packets[count].length = s->raw_length[i];
        ++count;
    }
    victron::Reading reading{};
    const victron::Verdict verdict = victron::judge(packets, count, key, reading, key_first_, single);
    if (verdict == victron::Verdict::Ok) {
        const int rssi = s->rssi;
        const uint32_t time_s = s->raw_s[0];
        model.assign_shunt(chosen_, key);
        model.apply_shunt(reading, rssi, time_s);
        assigned({kAufbau, kStarter});
        open(Page::Shunt);
    } else if (verdict != victron::Verdict::NeedMore && verdict != victron::Verdict::NoPacket) {
        rejection_ = verdict;
    }
    return verdict;
}

void App::check_pending(bool single)
{
    const victron::Key key = pending_key_;
    const victron::Verdict verdict = verify_key(key, check_since_s_, single);
    if (verdict != victron::Verdict::Ok && verdict != victron::Verdict::NeedMore &&
        verdict != victron::Verdict::NoPacket) {
        open(Page::ShuntWrong);
    }
}

KeyResult App::submit_key(const victron::Key &key, uint32_t now_s)
{
    if (page_ != Page::ShuntKey) return KeyResult::Closed;
    last_input_s_ = now_s;
    // Während des WLANs ruht Bluetooth: die zuvor gemerkten Pakete zählen.
    switch (verify_key(key, key_open_s_, false)) {
    case victron::Verdict::Ok: return KeyResult::Accepted;
    case victron::Verdict::NeedMore:
    case victron::Verdict::NoPacket: break;
    default: return KeyResult::Rejected;
    }
    pending_key_ = key;
    has_pending_ = true;
    check_start_s_ = now_s;
    check_since_s_ = key_open_s_;  // das Paket von vor dem WLAN zählt weiter
    open(Page::ShuntCheck);
    return KeyResult::Pending;
}

std::string App::handle_key_post(const std::string &body, uint32_t now_s)
{
    const std::string ssid = ssid_;
    std::string text;
    if (!portal::form_value(body, "key", text)) return portal::key_page("Bitte den Schlüssel einfügen.", ssid);
    victron::Key key{};
    const portal::KeyError error = portal::parse_key(text, key);
    const std::string message = portal::key_error_text(error, text);
    std::fill(text.begin(), text.end(), '\0');
    if (error != portal::KeyError::None) return portal::key_page(message, ssid);
    const KeyResult result = submit_key(key, now_s);
    key.fill(0);
    switch (result) {
    case KeyResult::Accepted:
        return portal::result_page("Schlüssel passt.", "Der Sticky schaltet das WLAN jetzt aus.");
    case KeyResult::Rejected:
        return portal::key_page(portal::rejected_text(rejection_, key_first_), ssid);
    case KeyResult::Pending:
        return portal::result_page("Schlüssel empfangen.", "Der Sticky prüft ihn jetzt, das kann bis zu 30 Sekunden dauern. Schau auf das Display.");
    case KeyResult::Closed:
        break;
    }
    return portal::result_page("Zu spät.", "Öffne die Schlüsselseite am Sticky noch einmal.");
}

BatteriesView App::batteries_view(uint32_t now_s) const
{
    BatteriesView v;
    const Settings &s = model.settings;
    const Value house = model.field(kAufbau, now_s);
    v.configured = model.configured(kAufbau);
    v.value = number(house, 0);
    if (house.has) v.fill = house.value / 100.0f;
    if (s.shunt_used) {
        const Value soc = model.field(kAufbau, now_s);
        v.rows[0] = {"Aufbau und Starter", soc.has ? decimal_text(soc.value, 0) + " %" : "--"};
    }
    for (int slot = 0; slot < kBatteries; ++slot) {
        if (!s.battery_used[slot]) continue;
        const jbd::Reading *reading = model.battery_value(slot, now_s);
        v.rows[1 + slot] = {"SX100", reading ? std::to_string(reading->soc) + " %" : "--"};
    }
    return v;
}

BatteryDetailView App::battery_view(uint32_t now_s, int clock_s) const
{
    BatteryDetailView v;
    v.slot = battery_slot_;
    if (!model.settings.battery_used[battery_slot_]) return v;
    v.name = battery_name(model.settings.battery_mac[battery_slot_]);
    const jbd::Reading *r = model.battery_value(battery_slot_, now_s);
    if (r == nullptr) return v;
    v.percent = std::to_string(r->soc);
    v.fill = r->soc / 100.0f;
    v.voltage = decimal_text(r->voltage, 2) + " V";
    v.current = signed_text(r->current_a, 1) + " A";
    if (r->temps > 0) v.temperature = signed_text(r->temp_c, 0) + "°";
    v.queried = time_ago(clock_s, now_s - model.link.battery[battery_slot_].time_s);
    return v;
}

WaterView App::water_view(uint32_t now_s, int clock_s) const
{
    WaterView v;
    const Settings &s = model.settings;
    v.tank_l = s.tank_l;
    if (!s.water_used) return v;
    v.sensor = water_sensor_name(s.water_name.data(), s.water_mac);
    uint16_t raw = 0;
    if (model.water_raw(now_s, raw)) {
        const float promille = tank::promille(s.calibration, raw);
        v.litres = std::to_string(tank::litres(promille, s.tank_l));
        v.fill = promille / 1000;
        v.raw = std::to_string(raw);
        v.read_only = model.link.water.stored;
        v.received = time_ago(clock_s, now_s - model.link.water.time_s);
    }
    return v;
}

CalibView App::calibration_view() const
{
    CalibView v;
    v.tank_l = model.settings.tank_l;
    v.amount = amount_;
    v.message = calib_message_;
    v.calibration = model.settings.calibration;
    return v;
}

void App::connect_chosen(uint32_t now_s)
{
    const bool water = page_ == Page::WaterList || page_ == Page::WaterFail || page_ == Page::WaterConnect;
    linker.request_user(water ? conn::kWater : conn::battery_target(battery_slot_), chosen_, chosen_type_);
    last_input_s_ = now_s;
    open(water ? Page::WaterConnect : Page::SvConnect);
}

// Ergebnis einer Abfrage übernehmen.
void App::apply(const conn::Finished &done, uint32_t now_s)
{
    const conn::Result &r = done.result;
    const bool ok = r.outcome == conn::Outcome::Ok;
    const bool water = done.target == conn::kWater;
    const int slot = done.target - 1;
    const Settings &s = model.settings;

    if (done.user && ((water && page_ == Page::WaterConnect) || (!water && page_ == Page::SvConnect))) {
        last_input_s_ = now_s;  // die Ergebnisseite bekommt ihre 60 s
        if (!ok) {
            no_value_ = r.outcome == conn::Outcome::NoValue || r.outcome == conn::Outcome::Invalid;
            open(water ? Page::WaterFail : Page::SvFail);
            return;
        }
        if (water) {
            model.assign_water(done.mac, done.addr_type, chosen_name_.data());
            model.apply_water(r.level.value[0], now_s, !r.notified);
            assigned({kWasser});
            open(Page::Water);
        } else {
            model.assign_battery(slot, done.mac, done.addr_type);
            model.apply_battery(slot, r.battery, now_s);
            if (!s.shunt_used) assigned({kAufbau});
            save_ = true;
            open(Page::Sv);
        }
        return;
    }

    // Nur Werte des Geräts, das jetzt noch zugeordnet ist.
    const bool current = water ? s.water_used && s.water_mac == done.mac
                               : s.battery_used[slot] && s.battery_mac[slot] == done.mac;
    if (ok && current) {
        if (water) model.apply_water(r.level.value[0], now_s, !r.notified);
        else model.apply_battery(slot, r.battery, now_s);
        link_dirty_ = true;
    }
    if (done.user && water && calib_waiting_) {  // "Menge merken"
        calib_waiting_ = false;
        last_input_s_ = now_s;
        dirty_ = true;
        if (!ok) {
            calib_message_ = r.outcome == conn::Outcome::NoValue || r.outcome == conn::Outcome::Invalid
                ? "Kein Messwert" : "Keine Verbindung";
        } else if (!r.notified) {  // der gelesene Wert kann alt sein
            calib_message_ = "Keine neue Messung";
        } else if (tank::remember(model.settings.calibration, amount_, s.tank_l, r.level.value[0])) {
            save_ = true;
            open(Page::Water);
        } else {
            calib_message_ = "Passt nicht zu den anderen Werten";
        }
    }
    // Sensorseiten sofort nachführen; die Übersicht prüft selbst auf Änderungen.
    if (page_ == Page::Water || page_ == Page::Sv || page_ == Page::Batteries) dirty_ = true;
}

std::optional<conn::Finished> App::service_link(uint32_t now_ms, uint32_t now_s, bool timer, bool adverts_done)
{
    conn::Transport *transport = sim() ? &sim_link : transport_;
    if (transport == nullptr) return std::nullopt;
    const bool blocked = model.scanning || portal_wanted() || page_ == Page::ShuntCheck;
    conn::Finished done;
    if (!linker.service(model, *transport, {now_ms, now_s, timer, adverts_done, blocked}, done)) {
        return std::nullopt;
    }
    apply(done, now_s);
    return done;
}

void App::ai_pressed(uint32_t now_s)
{
    home(now_s);
    request_values();
}

std::string App::portal_page() const
{
    if (page_ == Page::TankPortal) return portal::tank_page("", model.settings.water_name.data());
    if (page_ == Page::ClockPortal) return portal::clock_page();
    return portal::key_page("", ssid_);
}

std::string App::handle_post(const std::string &body, uint32_t now_s)
{
    if (page_ == Page::TankPortal) {
        last_input_s_ = now_s;
        return handle_tank_post(body);
    }
    // Die Uhr-Seite fragt auch nach Ablauf noch: dann nichts ändern.
    if (page_ == Page::ClockPortal || body.rfind("zeit=", 0) == 0) {
        last_input_s_ = now_s;
        return handle_clock_post(body);
    }
    return handle_key_post(body, now_s);
}

std::string App::handle_clock_post(const std::string &body)
{
    if (page_ != Page::ClockPortal) return portal::clock_error("Zu spät. Öffne die Uhr-Seite am Sticky noch einmal.");
    portal::ClockForm form;
    const std::string error = portal::parse_clock(body, form);
    if (!error.empty()) return portal::clock_error(error);
    if (!apply_clock(form.base_s, form.zone)) {
        return portal::clock_error("Die Uhr ließ sich nicht stellen. Versuche es noch einmal.");
    }
    const DateTime t = local_datetime(zone_local(clock.zone, local_s_));
    open(Page::Clock);
    return portal::clock_done(clock_text(t.hour * 3600 + t.minute * 60), long_date(t), form.zone.rule == ZoneRule::Eu);
}

// Der Sticky prüft alles noch einmal selbst.
std::string App::handle_tank_post(const std::string &body)
{
    portal::TankForm form;
    std::string error = portal::parse_tank(body, form);
    if (!error.empty()) return portal::tank_page(error, model.settings.water_name.data());
    model.settings.tank_l = static_cast<uint16_t>(form.tank_l);
    if (form.has_calibration) model.settings.calibration = form.calibration;
    save_ = true;
    open(Page::Water);
    return portal::result_page("Gespeichert.", "Der Sticky schaltet das WLAN jetzt aus.");
}

void App::sim_start()
{
    if (sim()) return;
    open(Page::Overview);
    linker.abort();
    saved_link_ = linker.memory;
    linker.memory = conn::Memory{};
    sim_link = sim::LinkSim{};
    saved_ = std::make_unique<Model>(model);
    saved_save_ = save_;
    save_ = false;
}

void App::sim_stop()
{
    if (!sim()) return;
    open(Page::Overview);
    // Der eingebaute Sensor ist echt und behält seinen Wert.
    const bool has_innen = model.has_innen;
    const float innen_c = model.innen_c;
    const uint32_t innen_s = model.innen_s;
    linker.abort();
    linker.memory = saved_link_;
    model = *saved_;
    saved_.reset();
    model.has_innen = has_innen;
    model.innen_c = innen_c;
    model.innen_s = innen_s;
    model.scanning = false;
    save_ = saved_save_;
    policy_ = RedrawPolicy{};
    shown_.clear();
}

void App::open(Page page)
{
    if (!is_list(page)) model.scanning = false;
    // Wer die Warteseite verlässt, bricht die Verbindung ab.
    if ((page_ == Page::WaterConnect || page_ == Page::SvConnect) && page != page_) linker.cancel_user();
    if (page_ == Page::Calib && page != Page::Calib && calib_waiting_) {
        calib_waiting_ = false;
        linker.cancel_user();
    }
    // Die Tankgröße wird erst beim Verlassen der Wasserseite gespeichert.
    if (page_ == Page::Water && page != Page::Water && model.settings.tank_l != entry_tank_) save_ = true;
    if (page == Page::Water && page_ != Page::Water) entry_tank_ = model.settings.tank_l;
    // Beim Öffnen abfragen: Wasser bzw. die Supervolt.
    if (page == Page::Water && page_ != Page::Water && model.settings.water_used) linker.request(1 << conn::kWater);
    if (page == Page::Batteries && page_ != Page::Batteries) {
        linker.request((1 << conn::battery_target(0)) | (1 << conn::battery_target(1)));
    }
    if (page == Page::Sv && page_ != Page::Sv) {
        linker.request(static_cast<uint8_t>(1 << conn::battery_target(battery_slot_)));
    }
    // Ein ungeprüfter Schlüssel lebt nur auf diesen beiden Seiten.
    if (page != Page::ShuntCheck && page != Page::ShuntNoReception) forget_key();
    const bool portal = page == Page::ShuntKey || page == Page::TankPortal || page == Page::ClockPortal;
    if (portal && page_ != page) {
        linker.abort();  // Bluetooth ruht während des WLANs
        key_open_s_ = last_input_s_;
        uint32_t count = 0;
        const std::function<uint32_t()> source = random ? random : [&count] { return count++; };
        ssid_ = portal::make_ssid(source);  // neu, damit kein Handy ein altes Passwort versucht
        password_ = portal::make_password(source);
    } else if (!portal) {
        password_.clear();
        ssid_.clear();
    }
    // Das Intervall wird erst beim Verlassen der Einstellungen gespeichert.
    if (page_ == Page::Settings && page != Page::Settings &&
        model.settings.interval_min != entry_interval_) {
        save_ = true;
    }
    if (page == Page::Settings && page_ != Page::Settings) entry_interval_ = model.settings.interval_min;
    // Die Knöpfe der alten Seite gelten nicht mehr, auch nicht für schon
    // wartende Berührungen.
    hits_.clear();
    page_ = page;
    dirty_ = true;
}

void App::start_scan(Page list, uint32_t now_s)
{
    scan_start_s_ = now_s;
    linker.abort();
    model.start_scan(list == Page::List ? Kind::Mopeka
                     : list == Page::ShuntList ? Kind::Shunt
                     : list == Page::WaterList ? Kind::Water
                     : list == Page::SvList ? Kind::Battery : Kind::Thermo);
    rows_.clear();
    list_page_ = 0;
    // Der Name steht oft nur in der Scan-Antwort.
    // Gas: Standard-Sensoren können den Dienst in der Scan-Antwort senden.
    active_ = list == Page::List || list == Page::WaterList || list == Page::SvList;
    open(list);
    collect_rows(now_s);
}

void App::assigned(std::initializer_list<int> fields)
{
    for (int field : fields) policy_.reset_field(field);
    save_ = true;
}

void App::turn(int step, uint32_t now_s)
{
    last_input_s_ = now_s;
    if (!is_list(page_)) return;
    const int pages = std::max(1, (static_cast<int>(rows_.size()) + kRowsPerPage - 1) / kRowsPerPage);
    const int next = std::clamp(list_page_ + step, 0, pages - 1);
    if (next != list_page_) {
        list_page_ = next;
        dirty_ = true;
    }
}

void App::home(uint32_t now_s)
{
    last_input_s_ = now_s;
    open(Page::Overview);
}

void App::open_sensor(int field)
{
    field_ = field;
    if (field == kInnen) {
        open(Page::Innen);
    } else if (field == kAussen) {
        open(Page::Aussen);
    } else if (field == kAufbau || field == kStarter) {
        open(Page::Batteries);
    } else if (field == kGas1 || field == kGas2) {
        slot_ = field == kGas1 ? kSlot1 : kSlot2;
        open(Page::Gas);
    } else {
        open(Page::Water);
    }
}

void App::tap(int x, int y, uint32_t now_s)
{
    last_input_s_ = now_s;
    Settings &settings = model.settings;
    for (const Hit &candidate : hits_) {
        const Hit hit = candidate;  // open() leert hits_
        if (x < hit.x || y < hit.y || x >= hit.x + hit.w || y >= hit.y + hit.h) continue;
        switch (hit.action) {
        case Action::Back:
            switch (page_) {
            case Page::Gas:
            case Page::Innen:
            case Page::Aussen:
            case Page::Batteries:
            case Page::Water: open(Page::Settings); break;
            case Page::Shunt:
            case Page::Sv: open(Page::Batteries); break;
            case Page::SvList:
            case Page::SvConnect:
            case Page::SvFail:
            case Page::SvDelete: open(Page::Sv); break;
            case Page::WaterList:
            case Page::WaterConnect:
            case Page::WaterFail:
            case Page::WaterDelete:
            case Page::Calib: open(Page::Water); break;
            case Page::TankPortal: open(Page::Calib); break;
            case Page::Clock: open(Page::Settings); break;
            case Page::ClockPortal: open(Page::Clock); break;
            case Page::List:
            case Page::Delete: open(Page::Gas); break;
            case Page::Size: open(Page::List); break;
            case Page::InnenList:
            case Page::InnenDelete: open(Page::Innen); break;
            case Page::AussenList:
            case Page::AussenDelete: open(Page::Aussen); break;
            case Page::ShuntList:
            case Page::ShuntKey:
            case Page::ShuntCheck:
            case Page::ShuntWrong:
            case Page::ShuntNoReception:
            case Page::ShuntDelete: open(Page::Shunt); break;
            default: open(Page::Overview); break;
            }
            break;
        case Action::OpenSettings:
            open(Page::Settings);
            break;
        case Action::OpenSensor:
            open_sensor(hit.arg);
            break;
        case Action::OpenHistory:
            field_ = hit.arg;
            range_ = 0;
            open(Page::History);
            break;
        case Action::Less:
        case Action::More:
            // An den Grenzen passiert nichts.
            if (!settings.change_interval(hit.action == Action::Less ? -1 : 1)) return;
            dirty_ = true;
            break;
        case Action::Range:
            if (hit.arg == range_) return;
            range_ = hit.arg;
            dirty_ = true;
            break;
        case Action::ChooseSensor:
            start_scan(page_ == Page::Innen ? Page::InnenList
                       : page_ == Page::Aussen ? Page::AussenList
                       : page_ == Page::Shunt ? Page::ShuntList
                       : page_ == Page::Water ? Page::WaterList
                       : page_ == Page::Sv ? Page::SvList : Page::List,
                       now_s);
            break;
        case Action::Rescan:
            start_scan(page_, now_s);
            break;
        case Action::Select:
            if (page_ == Page::InnenList || page_ == Page::AussenList) {
                const int field = page_ == Page::InnenList ? kInnen : kAussen;
                settings.assign_thermo(field, hit.mac, static_cast<ThermoType>(hit.arg));
                assigned({kInnen, kAussen});
                open(field == kInnen ? Page::Innen : Page::Aussen);
            } else if (page_ == Page::WaterList || page_ == Page::SvList) {
                chosen_ = hit.mac;
                const Sensor *s = model.find(hit.mac);
                chosen_type_ = s ? s->addr_type : 0;
                chosen_name_ = s ? s->name : DeviceName{};
                connect_chosen(now_s);
            } else if (page_ == Page::ShuntList) {
                chosen_ = hit.mac;
                open(Page::ShuntKey);
            } else {
                chosen_ = hit.mac;
                chosen_size_ = settings.size[slot_];
                open(Page::Size);
            }
            break;
        case Action::Size:
            if (hit.arg == chosen_size_) return;
            chosen_size_ = hit.arg;
            dirty_ = true;
            break;
        case Action::Assign: {
            const int old = settings.slot_of(chosen_);
            settings.assign(slot_, chosen_, chosen_size_);
            if (const Sensor *s = model.find(chosen_); s != nullptr && s->model != 0) {
                settings.set_gas_model(slot_, s->family, s->model);
            }
            assigned({gas_field(slot_)});
            if (old != kNoSlot) assigned({gas_field(old)});
            open(Page::Gas);
            break;
        }
        case Action::PickSticky:
            settings.set_innen(InnenSource::Sticky);
            assigned({kInnen});
            open(Page::Innen);
            break;
        case Action::EnterKey:
            if (page_ == Page::Shunt) chosen_ = settings.shunt_mac;
            open(Page::ShuntKey);
            break;
        case Action::OpenBatteryRow:
            if (hit.arg == 0) {
                open(Page::Shunt);
            } else {
                battery_slot_ = hit.arg - 1;
                open(Page::Sv);
            }
            break;
        case Action::Calibrate: {
            const Value value = model.field(kWasser, now_s);
            const int litres = value.has ? tank::litres(value.value * 10, settings.tank_l) : 0;
            amount_ = std::min<int>((litres + 2) / 5 * 5, settings.tank_l);
            calib_message_.clear();
            open(Page::Calib);
            break;
        }
        case Action::TankLess:
        case Action::TankMore: {
            const int next = tank::step(settings.tank_l, hit.action == Action::TankLess ? -1 : 1,
                                        tank::kSizeMin, tank::kSizeMax);
            if (next == settings.tank_l) return;
            settings.tank_l = static_cast<uint16_t>(next);
            dirty_ = true;
            break;
        }
        case Action::AmountLess:
        case Action::AmountMore:
        case Action::AmountEmpty:
        case Action::AmountFull: {
            if (calib_waiting_) return;
            const int next = hit.action == Action::AmountEmpty ? 0
                : hit.action == Action::AmountFull ? settings.tank_l
                : tank::step(amount_, hit.action == Action::AmountLess ? -1 : 1, 0, settings.tank_l);
            if (next == amount_ && calib_message_.empty()) return;
            amount_ = next;
            calib_message_.clear();
            dirty_ = true;
            break;
        }
        case Action::RememberAmount:  // braucht einen frischen Rohwert
            if (calib_waiting_ || !settings.water_used) return;
            calib_waiting_ = true;
            calib_message_ = "Frage den Sensor ab …";
            linker.request_user(conn::kWater, settings.water_mac, settings.water_type);
            dirty_ = true;
            break;
        case Action::OpenClock:
            open(Page::Clock);
            break;
        case Action::SetClock:
            open(Page::ClockPortal);
            break;
        case Action::PhoneLoad:
            open(Page::TankPortal);
            break;
        case Action::Retry:
            if (page_ == Page::WaterFail || page_ == Page::SvFail) {
                connect_chosen(now_s);
                break;
            }
            check_start_s_ = check_since_s_ = now_s;
            open(Page::ShuntCheck);
            check_pending(false);
            break;
        case Action::Cancel:
            open(page_ == Page::ClockPortal ? Page::Clock
                 : page_ == Page::Delete ? Page::Gas
                 : page_ == Page::InnenDelete ? Page::Innen
                 : page_ == Page::AussenDelete ? Page::Aussen
                 : page_ == Page::Size ? Page::List
                 : page_ == Page::WaterDelete || page_ == Page::WaterConnect || page_ == Page::WaterFail ? Page::Water
                 : page_ == Page::SvDelete || page_ == Page::SvConnect || page_ == Page::SvFail ? Page::Sv
                 : page_ == Page::TankPortal ? Page::Calib : Page::Shunt);
            break;
        case Action::AskDelete:
            open(page_ == Page::Innen ? Page::InnenDelete
                 : page_ == Page::Aussen ? Page::AussenDelete
                 : page_ == Page::Shunt ? Page::ShuntDelete
                 : page_ == Page::Water ? Page::WaterDelete
                 : page_ == Page::Sv ? Page::SvDelete : Page::Delete);
            break;
        case Action::Delete:
            if (page_ == Page::InnenDelete) {
                settings.remove_thermo(kInnen);
                assigned({kInnen});
                open(Page::Innen);
            } else if (page_ == Page::AussenDelete) {
                settings.remove_thermo(kAussen);
                assigned({kAussen});
                open(Page::Aussen);
            } else if (page_ == Page::ShuntDelete) {
                model.remove_shunt();
                assigned({kAufbau, kStarter});
                open(Page::Shunt);
            } else if (page_ == Page::WaterDelete) {
                model.remove_water();
                assigned({kWasser});
                open(Page::Water);
            } else if (page_ == Page::SvDelete) {
                model.remove_battery(battery_slot_);
                if (!settings.shunt_used) assigned({kAufbau});
                save_ = true;
                open(Page::Sv);
            } else {
                settings.remove(slot_);
                assigned({gas_field(slot_)});
                open(Page::Gas);
            }
            break;
        }
        hits_.clear();  // bis zum nächsten Bild keine weiteren Treffer
        return;
    }
}

uint8_t App::urgent() const
{
    return static_cast<uint8_t>((external_ ? 1 : 0) | (battery_ >= 0 && battery_ < 20 ? 2 : 0));
}

DrawMode App::show_overview(Canvas &canvas, uint32_t now_s, int clock_s, bool asleep)
{
    open(Page::Overview);
    OverviewView view = overview(now_s, clock_s);
    view.asleep = asleep;
    uint32_t present = 0;
    const std::string values = signature(view, present);
    canvas.antialias = true;
    draw_overview(canvas, view, hits_);
    policy_.drawn(now_s, present, urgent());
    shown_ = values + view.stand;
    shown_values_ = values;
    link_dirty_ = false;
    mono_on_panel_ = false;
    last_draw_s_ = now_s;
    dirty_ = false;
    return DrawMode::Gray;
}

bool App::overview_changed(uint32_t now_s, int clock_s) const
{
    if (page_ != Page::Overview) return false;
    const OverviewView view = overview(now_s, clock_s);
    uint32_t present = 0;
    return signature(view, present) + view.stand != shown_;
}

bool App::take_save_request()
{
    const bool result = (save_ || model.learned) && !sim();  // im Testmodus wird nichts gespeichert
    save_ = false;
    model.learned = false;
    return result;
}

DrawMode App::poll(Canvas &canvas, uint32_t now_s, int clock_s)
{
    if (portal_wanted()) {
        // Eigene Frist: WLAN höchstens so lange, auch bei Berührungen.
        if (now_s - key_open_s_ >= config::kSchluesselSeiteS) open(Page::Overview);
    } else if (page_ == Page::ShuntCheck) {
        // Nach der Frist genügt ein Paket; "Kein Empfang" nur ganz ohne.
        const bool last = now_s - check_start_s_ >= config::kSchluesselWartenS;
        check_pending(last);
        if (page_ == Page::ShuntCheck && last) {
            last_input_s_ = now_s;
            open(Page::ShuntNoReception);
        }
    } else if (waiting()) {
        // Die Abfrage hat ihre eigene Zeitgrenze. Ging sie verloren: zurück.
        if (!linker.user_pending()) open(page_ == Page::SvConnect ? Page::Sv : Page::Water);
    } else if (page_ != Page::Overview && now_s - last_input_s_ >= config::kOhneEingabeS) {
        open(Page::Overview);
    }
    if (model.scanning && !active_ && now_s - scan_start_s_ >= config::kAktivNachS) {
        bool any = false;
        for (const Sensor &s : model.sensors) any |= s.used && s.found && s.kind == model.scan_kind;
        active_ = !any;
    }
    if (model.scanning && now_s - scan_start_s_ >= config::kSucheS) {
        collect_rows(now_s);
        model.scanning = false;
        if (is_list(page_)) dirty_ = true;
    }

    OverviewView overview_view;
    std::string overview_signature;
    uint32_t present = 0;
    if (page_ == Page::Overview) {
        overview_view = overview(now_s, clock_s);
        overview_signature = signature(overview_view, present);
        // Beim Start kurz auf die zugeordneten Sensoren warten.
        bool missing = false;
        for (FieldId id : {kInnen, kAussen, kGas1, kGas2, kAufbau, kStarter}) {
            if (id == kInnen && model.settings.innen != InnenSource::Funk) continue;
            if (id == kAufbau && model.house_from_batteries()) continue;  // wird abgefragt
            missing |= model.configured(id) && !model.field(id, now_s).has;
        }
        const bool waiting = now_s - start_s_ < config::kStartWartenS && missing;
        if ((waiting || hold_) && !dirty_) return DrawMode::None;
        // Neue Werte aus einer Verbindung erscheinen nachträglich.
        const bool changed = link_dirty_ && overview_signature != shown_values_;
        if (!dirty_ && !changed && !policy_.due(now_s, model.settings.interval_s(), present, urgent())) {
            return DrawMode::None;
        }
    } else if (is_list(page_)) {
        const bool live = model.scanning && now_s - last_draw_s_ >= config::kListeAbstandS;
        if (model.scanning && (dirty_ || live)) collect_rows(now_s);
        if (!dirty_) {
            if (!live) return DrawMode::None;
            if (rows_signature(rows_) == list_signature_) return DrawMode::None;
        }
    } else if (!dirty_ && !((page_ == Page::Settings || page_ == Page::Clock) && clock_now() != shown_clock_)) {
        return DrawMode::None;
    }
    // Die angezeigte Uhrzeit läuft weiter.
    if (page_ == Page::Settings || page_ == Page::Clock) shown_clock_ = clock_now();

    hits_.clear();
    canvas.antialias = true;
    switch (page_) {
    case Page::Overview:
        draw_overview(canvas, overview_view, hits_);
        shown_ = overview_signature + overview_view.stand;
        shown_values_ = overview_signature;
        link_dirty_ = false;
        policy_.drawn(now_s, present, urgent());
        break;
    case Page::Settings:
        draw_settings(canvas, settings_view(), hits_);
        break;
    case Page::Gas:
        if (model.settings.used[slot_]) draw_detail(canvas, detail(now_s, clock_s), hits_);
        else draw_empty(canvas, slot_, hits_);
        break;
    case Page::List:
    case Page::InnenList:
    case Page::AussenList:
    case Page::ShuntList:
    case Page::SvList:
    case Page::WaterList:
        draw_list(canvas, list(), hits_);
        list_signature_ = rows_signature(rows_);
        break;
    case Page::Size:
        draw_size(canvas, confirm(now_s), hits_);
        break;
    case Page::Delete:
        draw_delete(canvas, removal(now_s), hits_);
        break;
    case Page::Innen:
        if (model.settings.innen == InnenSource::Sticky) draw_innen(canvas, innen(now_s, clock_s), hits_);
        else if (model.settings.innen == InnenSource::Funk) draw_thermo(canvas, thermo_view(kInnen, now_s, clock_s), hits_);
        else draw_innen_empty(canvas, hits_);
        break;
    case Page::InnenDelete:
        if (model.settings.innen == InnenSource::Funk) draw_thermo_delete(canvas, kInnen, thermo_name(model.settings.innen_type, model.settings.innen_mac), hits_);
        else draw_innen_delete(canvas, hits_);
        break;
    case Page::Aussen:
        if (model.settings.aussen_used) draw_thermo(canvas, thermo_view(kAussen, now_s, clock_s), hits_);
        else draw_aussen_empty(canvas, hits_);
        break;
    case Page::AussenDelete:
        draw_thermo_delete(canvas, kAussen, thermo_name(model.settings.aussen_type, model.settings.aussen_mac), hits_);
        break;
    case Page::Shunt:
        if (model.settings.shunt_used) draw_shunt(canvas, shunt_view(now_s, clock_s), hits_);
        else draw_shunt_empty(canvas, hits_);
        break;
    case Page::ShuntKey:
        draw_shunt_key(canvas, ssid_, password_, hits_);
        break;
    case Page::ShuntCheck:
        draw_shunt_check(canvas, hits_);
        break;
    case Page::ShuntWrong:
        draw_shunt_wrong(canvas, hits_);
        break;
    case Page::ShuntNoReception:
        draw_shunt_no_reception(canvas, hits_);
        break;
    case Page::ShuntDelete:
        draw_shunt_delete(canvas, model.settings.shunt_mac, model.settings.battery_count() > 0, hits_);
        break;
    case Page::Batteries:
        draw_batteries(canvas, batteries_view(now_s), hits_);
        break;
    case Page::Sv:
        if (model.settings.battery_used[battery_slot_]) draw_supervolt(canvas, battery_view(now_s, clock_s), hits_);
        else draw_supervolt_empty(canvas, battery_slot_, hits_);
        break;
    case Page::SvConnect:
        draw_supervolt_connect(canvas, battery_slot_, battery_name(chosen_), hits_);
        break;
    case Page::SvFail:
        draw_supervolt_fail(canvas, battery_slot_, no_value_, hits_);
        break;
    case Page::SvDelete:
        draw_supervolt_delete(canvas, battery_slot_, model.settings.battery_mac[battery_slot_],
                              model.settings.shunt_used, hits_);
        break;
    case Page::Water:
        if (model.settings.water_used) draw_water(canvas, water_view(now_s, clock_s), hits_);
        else draw_water_empty(canvas, hits_);
        break;
    case Page::WaterConnect:
        draw_water_connect(canvas, water_sensor_name(chosen_name_.data(), chosen_), hits_);
        break;
    case Page::WaterFail:
        draw_water_fail(canvas, no_value_, hits_);
        break;
    case Page::WaterDelete:
        draw_water_delete(canvas, water_sensor_name(model.settings.water_name.data(), model.settings.water_mac),
                          hits_);
        break;
    case Page::Calib:
        draw_calibration(canvas, calibration_view(), hits_);
        break;
    case Page::TankPortal:
        draw_tank_portal(canvas, ssid_, password_, hits_);
        break;
    case Page::Clock:
        draw_clock(canvas, clock_view(), hits_);
        break;
    case Page::ClockPortal:
        draw_clock_portal(canvas, ssid_, password_, hits_);
        break;
    case Page::History:
        draw_history(canvas, history_view(now_s, clock_s), hits_);
        break;
    }
    // Schwarz/Weiß-Seiten: Teil-Refresh nur, wenn dieselbe Seite schon steht.
    DrawMode mode = DrawMode::Gray;
    const bool mono = is_list(page_) || page_ == Page::Settings;
    if (mono) mode = mono_on_panel_ && mono_page_ == page_ ? DrawMode::Partial : DrawMode::Mono;
    mono_on_panel_ = mono;
    mono_page_ = page_;
    last_draw_s_ = now_s;
    dirty_ = false;
    return mode;
}
