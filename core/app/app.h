// Ablauf: Seiten, Eingaben, Suche und Neuzeichnen. Ohne Hardware testbar.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "../history/history.h"
#include "../link/linker.h"
#include "../model/model.h"
#include "../sim/link_sim.h"
#include "../ui/pages.h"
#include "../ui/redraw.h"

// Gas und Innen zeigen ohne Zuordnung die Seite "ohne Sensor".
// Shunt: "ohne SmartShunt" bzw. Geräteseite.
enum class Page {
    Overview, Settings, Gas, List, Size, Delete, Innen, InnenList, InnenDelete, History,
    Aussen, AussenList, AussenDelete, Shunt, ShuntList, ShuntKey, ShuntCheck, ShuntWrong,
    ShuntNoReception, ShuntDelete, Batteries, Sv, SvList, SvConnect, SvFail, SvDelete, Water, WaterList,
    WaterConnect, WaterFail, WaterDelete, Calib, TankPortal, Clock, ClockPortal,
};
enum class DrawMode { None, Gray, Mono, Partial };
// Ergebnis einer Schlüsseleingabe. Pending: noch kein Paket zum Prüfen.
enum class KeyResult { Accepted, Rejected, Pending, Closed };

class App {
public:
    Model model;
    conn::Linker linker;
    // Testmodus: die vorgespielten Verbindungen.
    sim::LinkSim sim_link;
    // Die echte Verbindung (main/hw/gatt); ohne sie wird nichts abgefragt.
    void set_transport(conn::Transport *transport) { transport_ = transport; }
    // Planer weiterschalten. Liefert eine fertige Abfrage (für das Log);
    // ihre Werte sind dann schon übernommen.
    std::optional<conn::Finished> service_link(uint32_t now_ms, uint32_t now_s, bool timer, bool adverts_done);
    // AI: sofort zur Übersicht, Werte nachträglich.
    void ai_pressed(uint32_t now_s);
    void request_values() { linker.request(conn::Linker::scheduled(model)); }

    // Nach dem Start: Zeitbasis läuft auch über den Schlaf weiter.
    void begin(uint32_t now_s) { start_s_ = last_input_s_ = now_s; }
    uint32_t last_input_s() const { return last_input_s_; }
    // Zeigt die Übersicht sofort, clock_s ist die Uhrzeit für "Stand".
    DrawMode show_overview(Canvas &canvas, uint32_t now_s, int clock_s, bool asleep);
    // Die Übersicht ist offen und hätte jetzt andere Werte oder einen anderen "Stand".
    bool overview_changed(uint32_t now_s, int clock_s) const;
    // Solange gesetzt, zeichnet poll() die Übersicht nicht von selbst neu.
    void hold_auto_redraw(bool hold) { hold_ = hold; }
    // Für die Verlaufsseite: Verlauf und Ortszeit (0: Uhr ungültig).
    void set_history(const History *history) { history_ = history; }
    // Grundzeit der Echtzeituhr (UTC+1), 0: ungültig.
    void set_local_time(uint32_t base_s) { local_s_ = base_s; }
    // Zeitzone und Datum des letzten Stellens.
    ClockInfo clock;
    // Version der laufenden Firmware, wie sie in ihrer App-Beschreibung steht.
    std::string version;
    // Schreibt Echtzeituhr und NVS; false: nichts geändert.
    std::function<bool(uint32_t base_s, const ClockInfo &)> write_clock;
    // Stellt die Uhr auf base_s in der Zone zone; das Datum ergibt sich daraus.
    bool apply_clock(uint32_t base_s, const Zone &zone);

    void tap(int x, int y, uint32_t now_s);
    void up(uint32_t now_s) { turn(-1, now_s); }
    void down(uint32_t now_s) { turn(1, now_s); }
    void home(uint32_t now_s);  // Taste AI kurz: von jeder Seite zur Übersicht
    void invalidate() { dirty_ = true; }  // neu zeichnen, Seite bleibt
    // Kabel und Akkustand (-1: nicht lesbar) für die Kopfzeile.
    void set_power(bool external, int battery) { external_ = external; battery_ = battery; }

    // Zeichnet bei Bedarf in den Puffer. clock_s: Sekunden seit Mitternacht, -1 ungültig.
    DrawMode poll(Canvas &canvas, uint32_t now_s, int clock_s);

    Page page() const { return page_; }
    bool scanning() const { return model.scanning; }
    // Die Suche blieb passiv ohne Treffer: aktiv scannen.
    bool scan_active() const { return model.scanning && active_; }
    // Nur solange eine Handy-Seite offen ist, läuft das eigene WLAN.
    bool portal_wanted() const { return page_ == Page::ShuntKey || page_ == Page::TankPortal || page_ == Page::ClockPortal; }
    // Suche, Einrichtung oder Testmodus: nicht schlafen.
    bool busy() const
    {
        return model.scanning || portal_wanted() || page_ == Page::ShuntCheck || sim();
    }

    // Zufallszahlen für das WLAN-Passwort.
    std::function<uint32_t()> random;
    // Startseite des eigenen WLANs und Antwort auf die gesendete Form.
    std::string portal_page() const;
    std::string handle_post(const std::string &body, uint32_t now_s);
    const std::string &portal_password() const { return password_; }
    const std::string &portal_ssid() const { return ssid_; }
    // Passt der Schlüssel nicht, bleiben Schlüsselseite und WLAN offen.
    KeyResult submit_key(const victron::Key &key, uint32_t now_s);
    // Inhalt der gesendeten Handy-Form; liefert die Antwortseite.
    std::string handle_key_post(const std::string &body, uint32_t now_s);
    std::string handle_tank_post(const std::string &body);
    std::string handle_clock_post(const std::string &body);
    // Ein eingegebener, noch ungeprüfter Schlüssel (nur im Arbeitsspeicher).
    bool has_pending_key() const { return has_pending_; }
    // Grund der letzten Ablehnung, genau einmal; Verdict::Ok ohne.
    victron::Verdict take_rejection() { return std::exchange(rejection_, victron::Verdict::Ok); }
    void forget_key();

    // Testmodus: Stand sichern bzw. vollständig wiederherstellen.
    void sim_start();
    void sim_stop();
    bool sim() const { return saved_ != nullptr; }
    // true genau einmal, wenn die Einstellungen gespeichert werden müssen.
    bool take_save_request();

    OverviewView overview(uint32_t now_s, int clock_s) const;
    SettingsView settings_view() const;
    HistoryView history_view(uint32_t now_s, int clock_s) const;
    ThermoView thermo_view(int field, uint32_t now_s, int clock_s) const;
    ShuntView shunt_view(uint32_t now_s, int clock_s) const;
    ListView list() const;
    BatteriesView batteries_view(uint32_t now_s) const;
    BatteryDetailView battery_view(uint32_t now_s, int clock_s) const;
    WaterView water_view(uint32_t now_s, int clock_s) const;
    CalibView calibration_view() const;
    std::string sensor_title(const Mac &mac) const;  // "Mopeka Pro 8F21"
    ClockView clock_view() const;

private:
    void turn(int step, uint32_t now_s);
    void open(Page page);
    void start_scan(Page list, uint32_t now_s);
    // Prüft gegen die Pakete, die höchstens kPaketFrischS vor since_s kamen;
    // bei Ok wird zugeordnet. single: ein Paket genügt.
    victron::Verdict verify_key(const victron::Key &key, uint32_t since_s, bool single);
    // Ergebnis einer Prüfung ohne WLAN: bei Ablehnung die Seite dazu.
    void check_pending(bool single);
    void assigned(std::initializer_list<int> fields);
    // Wartet auf eine Verbindung: Zuordnung oder "Menge merken".
    bool waiting() const { return page_ == Page::WaterConnect || page_ == Page::SvConnect || calib_waiting_; }
    void connect_chosen(uint32_t now_s);
    void apply(const conn::Finished &done, uint32_t now_s);
    void collect_rows(uint32_t now_s);
    void open_sensor(int field);
    // Ortszeit "14:32" eines Ereignisses, das age Sekunden zurückliegt. Ohne
    // Grundzeit aus der Uhrzeit clock_s.
    std::string time_ago(int clock_s, uint32_t age) const;
    // "14:32" jetzt, leer ohne gültige Uhr.
    std::string clock_now() const;
    DetailView detail(uint32_t now_s, int clock_s) const;
    ConfirmView confirm(uint32_t now_s) const;
    ConfirmView removal(uint32_t now_s) const;
    InnenView innen(uint32_t now_s, int clock_s) const;
    uint8_t urgent() const;

    Page page_ = Page::Overview;
    int slot_ = kSlot1;         // Gasplatz der Sensorseiten
    int field_ = kInnen;        // Feld für den Verlauf
    int battery_slot_ = 0;      // Supervolt-Platz der Seiten
    uint8_t chosen_type_ = 0;   // Adresstyp und Name zu chosen_
    DeviceName chosen_name_{};
    bool no_value_ = false;     // Grund der Fehlerseite
    int amount_ = 0;            // Liter auf der Abgleichseite
    std::string calib_message_;
    bool calib_waiting_ = false;
    int entry_tank_ = 0;        // Tankgröße beim Öffnen der Wasserseite
    bool link_dirty_ = false;   // neue Werte aus einer Verbindung
    std::string shown_values_;  // Werte der gezeichneten Übersicht (ohne "Stand")
    conn::Transport *transport_ = nullptr;
    conn::Memory saved_link_{};
    int chosen_size_ = 11;      // Flaschengröße vor "Zuordnen"
    int range_ = 0;             // Zeitraum des Verlaufs
    int entry_interval_ = 0;    // Intervall beim Öffnen der Einstellungen
    Mac chosen_{};
    bool active_ = false;       // Suche ist auf aktiv umgestellt
    std::string password_;
    std::string ssid_;
    uint32_t key_open_s_ = 0;   // Schlüsselseite geöffnet
    uint32_t check_start_s_ = 0;
    uint32_t check_since_s_ = 0;  // ab hier zählen Pakete (Frist kPaketFrischS)
    victron::Key pending_key_{};
    bool has_pending_ = false;
    victron::Verdict rejection_ = victron::Verdict::Ok;
    uint8_t key_first_ = 0;      // erstes Byte laut Paket
    std::unique_ptr<Model> saved_;  // Stand vor dem Testmodus
    bool saved_save_ = false;
    std::vector<ListRow> rows_;
    int list_page_ = 0;
    uint32_t scan_start_s_ = 0;
    uint32_t last_input_s_ = 0;
    uint32_t last_draw_s_ = 0;
    uint32_t start_s_ = 0;
    uint32_t local_s_ = 0;
    std::string shown_clock_;  // Uhrzeit auf "Uhr" bzw. in den Einstellungen
    const History *history_ = nullptr;
    bool hold_ = false;
    std::string shown_;  // Werte und "Stand" der gezeichneten Übersicht
    bool external_ = false;
    int battery_ = -1;
    bool dirty_ = false;
    bool save_ = false;
    bool mono_on_panel_ = false;
    Page mono_page_ = Page::Overview;
    std::string list_signature_;
    Hits hits_;
    RedrawPolicy policy_;
};
