#include "console.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "esp_console.h"
#include "events.h"
#include "sim/link_sim.h"

namespace {

std::string (*s_report)() = nullptr;
std::string (*s_history)() = nullptr;
bool (*s_set_time)(const DateTime &) = nullptr;
std::string (*s_time)() = nullptr;

// Ganze Zahl im Bereich, sonst -1.
int number(const char *text, int low, int high)
{
    char *end = nullptr;
    const long value = std::strtol(text, &end, 10);
    return *text && !*end && value >= low && value <= high ? static_cast<int>(value) : -1;
}

int command_sleep(int argc, char **argv)
{
    if (argc == 1) {
        std::fputs(s_report().c_str(), stdout);
        return 0;
    }
    if (argc == 3 && std::strcmp(argv[1], "jetzt") == 0) {
        const int seconds = number(argv[2], 1, 86400);
        if (seconds > 0) {
            post_event(EventType::SleepCommand, seconds, 0);
            return 0;
        }
    }
    const bool ai = argc == 5 && std::strcmp(argv[4], "ai") == 0;
    if ((argc == 4 || ai) && std::strcmp(argv[1], "test") == 0) {
        const int seconds = number(argv[2], 1, 86400), cycles = number(argv[3], 1, 1000);
        if (seconds > 0 && cycles > 0) {
            post_event(EventType::SleepCommand, seconds, 2 * cycles + (ai ? 1 : 0));
            return 0;
        }
    }
    std::printf("Aufruf: schlaf | schlaf jetzt <s> | schlaf test <s> <zyklen> [ai]\n");
    return 1;
}

int command_history(int, char **)
{
    std::fputs(s_history().c_str(), stdout);
    return 0;
}

int command_sim(int argc, char **argv)
{
    const bool on = argc >= 2 && std::strcmp(argv[1], "an") == 0;
    const bool fixed = on && argc == 3 && std::strcmp(argv[2], "fest") == 0;
    if ((on && argc == 2) || fixed || (argc == 2 && std::strcmp(argv[1], "aus") == 0)) {
        post_event(EventType::Sim, fixed ? 2 : on ? 1 : 0);
        return 0;
    }
    // Verhalten der vorgespielten Geräte, in der Reihenfolge von sim::Fault.
    static constexpr const char *kFaults[] = {"ok", "zweitwert", "fehler", "keine-daten", "ungueltig",
                                              "langsam", "abbruch", "zweiter",
                                              "nur-gelesen", "vorher", "abgelehnt"};
    const bool supersense = argc == 3 && std::strcmp(argv[1], "ss") == 0;
    if (argc == 3 && (supersense || std::strcmp(argv[1], "sx") == 0)) {
        constexpr int kSecond = static_cast<int>(sim::Fault::Second);
        const int count = supersense ? static_cast<int>(sizeof(kFaults) / sizeof(kFaults[0])) : kSecond + 1;
        for (int i = 0; i < count; ++i) {
            // "zweiter" nur für die Supervolt, alles danach nur für den SuperSense.
            if ((supersense && i == kSecond) || std::strcmp(argv[2], kFaults[i]) != 0) continue;
            post_event(EventType::SimFault, supersense ? 0 : 1, i);
            return 0;
        }
    }
    std::printf("Aufruf: sim an [fest] | sim aus | sim ss|sx ok|zweitwert|fehler|keine-daten|ungueltig|"
                "langsam|abbruch, sim sx zweiter, sim ss nur-gelesen|vorher|abgelehnt\n");
    return 1;
}

int command_selftest(int, char **)
{
    post_event(EventType::Selftest);
    return 0;
}

int command_time(int argc, char **argv)
{
    DateTime value{};
    if (argc == 3) {
        if (!datetime_parse(argv[1], argv[2], value)) {
            std::printf("Ungültig. Beispiel: zeit 2026-12-25 14:32\n");
            return 1;
        }
        if (!s_set_time(value)) {
            std::printf("Uhr stellen fehlgeschlagen\n");
            return 1;
        }
    } else if (argc != 1) {
        std::printf("Aufruf: zeit [JJJJ-MM-TT hh:mm[:ss]]\n");
        return 1;
    }
    std::fputs(s_time().c_str(), stdout);
    return 0;
}

}  // namespace

esp_err_t console_start(std::string (*report)(), std::string (*history)(), std::string (*time)(),
                        bool (*set_time)(const DateTime &))
{
    s_report = report;
    s_history = history;
    s_time = time;
    s_set_time = set_time;
    esp_console_repl_t *repl = nullptr;
    esp_console_repl_config_t config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    config.prompt = "van>";
    config.task_stack_size = 8192;
    esp_console_dev_uart_config_t uart = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    esp_err_t result = esp_console_new_repl_uart(&uart, &config, &repl);
    if (result != ESP_OK) return result;
    esp_console_cmd_t command = {};
    command.command = "zeit";
    command.help = "Uhr anzeigen oder stellen: zeit JJJJ-MM-TT hh:mm[:ss]";
    command.func = command_time;
    result = esp_console_cmd_register(&command);
    if (result != ESP_OK) return result;
    command.command = "sim";
    command.help = "Testmodus mit vorgespielten Sensoren, nur am Kabel: sim an [fest] | sim aus | sim ss|sx <verhalten>";
    command.func = command_sim;
    result = esp_console_cmd_register(&command);
    if (result != ESP_OK) return result;
    command.command = "selbsttest";
    command.help = "Entschlüsselung prüfen, auch bei laufendem WLAN; nur am Kabel";
    command.func = command_selftest;
    result = esp_console_cmd_register(&command);
    if (result != ESP_OK) return result;
    command.command = "schlaf";
    command.help = "Zyklen zeigen; schlaf jetzt <s>; schlaf test <s> <zyklen> [ai]";
    command.func = command_sleep;
    result = esp_console_cmd_register(&command);
    if (result != ESP_OK) return result;
    command.command = "verlauf";
    command.help = "Gespeicherte Sätze: Anzahl, Zeitraum, die letzten 20";
    command.func = command_history;
    result = esp_console_cmd_register(&command);
    return result == ESP_OK ? esp_console_start_repl(repl) : result;
}
