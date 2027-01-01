#include "storage.h"

#include <cstring>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace {
constexpr char kTag[] = "storage";
constexpr char kNamespace[] = "stickyvan";
// Einstellungen ab v0.9. Die älteren Schlüssel werden nur gelesen und bleiben
// unverändert, damit der Weg zurück möglich ist.
constexpr char kKey[] = "einstellungen5";
constexpr char kV4Key[] = "einstellungen4";  // v0.6.0 bis v0.8.0
constexpr char kV3Key[] = "einstellungen3";  // v0.5.0
constexpr char kV2Key[] = "einstellungen";  // v0.4.0
constexpr char kOldKey[] = "zuordnung";     // bis v0.3.1
// SmartShunt: MAC und Schlüssel. Nie ausgeben.
constexpr char kShuntKey[] = "shunt";
constexpr size_t kShuntBytes = 6 + 16;
constexpr char kLogKey[] = "protokoll";
constexpr char kClockKey[] = "uhr";
}

void storage_init(Settings &out, bool &has_key, victron::Key &key)
{
    has_key = false;
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // Nur die NVS-Partition, z. B. beim ersten Flashen über die Werksfirmware.
        ESP_LOGW(kTag, "NVS wird neu angelegt: %s", esp_err_to_name(result));
        ESP_ERROR_CHECK(nvs_flash_erase());
        result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(result);

    nvs_handle_t handle;
    if (nvs_open(kNamespace, NVS_READONLY, &handle) != ESP_OK) return;  // noch nichts gespeichert
    uint8_t blob[kSettingsBytes];
    size_t length = 0;
    esp_err_t found = ESP_ERR_NVS_NOT_FOUND;
    for (const char *name : {kKey, kV4Key, kV3Key, kV2Key, kOldKey}) {
        length = sizeof(blob);
        found = nvs_get_blob(handle, name, blob, &length);
        if (found != ESP_ERR_NVS_NOT_FOUND) break;
    }
    if (found == ESP_OK && !settings_load(blob, length, out)) {
        ESP_LOGW(kTag, "Gespeicherte Einstellungen nicht lesbar");
    }
    uint8_t shunt[kShuntBytes];
    length = sizeof(shunt);
    if (out.shunt_used && nvs_get_blob(handle, kShuntKey, shunt, &length) == ESP_OK &&
        length == sizeof(shunt) && std::memcmp(shunt, out.shunt_mac.data(), 6) == 0) {
        std::memcpy(key.data(), shunt + 6, key.size());
        has_key = true;
    }
    std::memset(shunt, 0, sizeof(shunt));
    nvs_close(handle);
}

void storage_save(const Settings &settings, bool has_key, const victron::Key &key)
{
    uint8_t blob[kSettingsBytes];
    settings_save(settings, blob);
    nvs_handle_t handle;
    esp_err_t result = nvs_open(kNamespace, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        // Zuerst der Schlüssel: Einstellungen verweisen nie auf einen fehlenden.
        if (settings.shunt_used && has_key) {
            uint8_t shunt[kShuntBytes];
            std::memcpy(shunt, settings.shunt_mac.data(), 6);
            std::memcpy(shunt + 6, key.data(), key.size());
            result = nvs_set_blob(handle, kShuntKey, shunt, sizeof(shunt));
            std::memset(shunt, 0, sizeof(shunt));
        } else if (!settings.shunt_used) {
            result = nvs_erase_key(handle, kShuntKey);
            if (result == ESP_ERR_NVS_NOT_FOUND) result = ESP_OK;
        }
        if (result == ESP_OK) result = nvs_set_blob(handle, kKey, blob, sizeof(blob));
        if (result == ESP_OK) result = nvs_commit(handle);
        nvs_close(handle);
    }
    if (result != ESP_OK) ESP_LOGE(kTag, "Speichern fehlgeschlagen: %s", esp_err_to_name(result));
}

void storage_load_clock(ClockInfo &out)
{
    nvs_handle_t handle;
    if (nvs_open(kNamespace, NVS_READONLY, &handle) != ESP_OK) return;
    uint8_t blob[kClockInfoBytes];
    size_t length = sizeof(blob);
    if (nvs_get_blob(handle, kClockKey, blob, &length) == ESP_OK && !clock_info_load(blob, length, out)) {
        ESP_LOGW(kTag, "Gespeicherte Zeitzone nicht lesbar");
    }
    nvs_close(handle);
}

bool storage_save_clock(const ClockInfo &info)
{
    uint8_t blob[kClockInfoBytes];
    clock_info_save(info, blob);
    nvs_handle_t handle;
    esp_err_t result = nvs_open(kNamespace, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        result = nvs_set_blob(handle, kClockKey, blob, sizeof(blob));
        if (result == ESP_OK) result = nvs_commit(handle);
        nvs_close(handle);
    }
    if (result != ESP_OK) ESP_LOGE(kTag, "Zeitzone nicht gespeichert: %s", esp_err_to_name(result));
    return result == ESP_OK;
}

void storage_save_log(const CycleLog &log)
{
    nvs_handle_t handle;
    esp_err_t result = nvs_open(kNamespace, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        result = nvs_set_blob(handle, kLogKey, &log, sizeof(log));
        if (result == ESP_OK) result = nvs_commit(handle);
        nvs_close(handle);
    }
    if (result != ESP_OK) ESP_LOGE(kTag, "Protokoll nicht gesichert: %s", esp_err_to_name(result));
    else ESP_LOGI(kTag, "Protokoll gesichert (%u Zyklen)", log.count);
}

bool storage_load_log(CycleLog &log)
{
    nvs_handle_t handle;
    if (nvs_open(kNamespace, NVS_READONLY, &handle) != ESP_OK) return false;
    size_t length = sizeof(log);
    const bool ok = nvs_get_blob(handle, kLogKey, &log, &length) == ESP_OK && length == sizeof(log) &&
                    log.count <= kCycles && log.head < kCycles;
    nvs_close(handle);
    return ok;
}
