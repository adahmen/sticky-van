#include "portal.h"

#include <cstring>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "portal/portal.h"

namespace {

constexpr char kTag[] = "portal";

PostHandler s_handler = nullptr;
PageProvider s_page = nullptr;
esp_netif_t *s_netif = nullptr;
httpd_handle_t s_server = nullptr;
SemaphoreHandle_t s_dns_done = nullptr;
volatile bool s_dns_run = false;
bool s_running = false;

bool ok(const char *what, esp_err_t result)
{
    if (result != ESP_OK) ESP_LOGE(kTag, "%s: %s", what, esp_err_to_name(result));
    return result == ESP_OK;
}

// Beantwortet jede Namensfrage mit der eigenen Adresse, damit die Handys die
// Seite von selbst öffnen.
void dns_task(void *)
{
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in local = {};
    local.sin_family = AF_INET;
    local.sin_port = htons(53);
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    timeval timeout = {0, 200000};
    if (sock >= 0 && bind(sock, reinterpret_cast<sockaddr *>(&local), sizeof(local)) == 0) {
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        uint8_t packet[300];
        while (s_dns_run) {
            sockaddr_in from = {};
            socklen_t from_length = sizeof(from);
            const int length = recvfrom(sock, packet, sizeof(packet) - 16, 0,
                                        reinterpret_cast<sockaddr *>(&from), &from_length);
            // Kopf 12 Bytes, genau eine Frage.
            if (length < 17 || (packet[2] & 0x80) || packet[4] != 0 || packet[5] != 1) continue;
            int end = 12;
            while (end < length && packet[end] != 0) end += packet[end] + 1;
            end += 5;  // Nullbyte, Typ, Klasse
            if (end > length) continue;
            const bool address = packet[end - 4] == 0 && packet[end - 3] == 1;
            packet[2] = 0x81;
            packet[3] = 0x80;
            std::memset(packet + 6, 0, 6);
            packet[7] = address ? 1 : 0;
            if (address) {
                static constexpr uint8_t kAnswer[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, 192, 168, 4, 1};
                std::memcpy(packet + end, kAnswer, sizeof(kAnswer));
                end += sizeof(kAnswer);
            }
            sendto(sock, packet, end, 0, reinterpret_cast<sockaddr *>(&from), from_length);
        }
    } else {
        ESP_LOGE(kTag, "DNS nicht gestartet");
    }
    if (sock >= 0) close(sock);
    xSemaphoreGive(s_dns_done);
    vTaskDelete(nullptr);
}

esp_err_t send_page(httpd_req_t *request, const std::string &page)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, page.data(), page.size());
}

// Alles außer "/" wird umgeleitet, auch die Prüfadressen von iOS und Android.
esp_err_t on_get(httpd_req_t *request)
{
    if (std::strcmp(request->uri, "/") == 0) return send_page(request, s_page());
    httpd_resp_set_status(request, "302 Found");
    httpd_resp_set_hdr(request, "Location", "http://192.168.4.1/");
    return httpd_resp_send(request, nullptr, 0);
}

esp_err_t on_post(httpd_req_t *request)
{
    if (request->content_len > portal::kMaxBody) {
        httpd_resp_set_status(request, "413 Payload Too Large");
        httpd_resp_send(request, nullptr, 0);
        return ESP_FAIL;  // Verbindung schließen, Rest nicht lesen
    }
    char body[portal::kMaxBody];
    size_t got = 0;
    while (got < request->content_len) {
        const int n = httpd_req_recv(request, body + got, request->content_len - got);
        if (n <= 0) return ESP_FAIL;
        got += n;
    }
    std::string text(body, got);
    const std::string page = s_handler(text);
    // Den Schlüssel nicht im Speicher stehen lassen.
    std::memset(body, 0, sizeof(body));
    std::memset(text.data(), 0, text.size());
    return send_page(request, page);
}

bool start_wifi(const std::string &ssid, const std::string &password)
{
    static bool s_prepared = false;
    if (!s_prepared) {
        if (!ok("Netzwerk", esp_netif_init())) return false;
        if (!ok("Ereignisse", esp_event_loop_create_default())) return false;
        s_prepared = true;
    }
    s_netif = esp_netif_create_default_wifi_ap();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = 0;  // Name und Passwort nie ins NVS
    if (!ok("WLAN", esp_wifi_init(&init))) return false;
    wifi_config_t config = {};
    std::strncpy(reinterpret_cast<char *>(config.ap.ssid), ssid.c_str(), sizeof(config.ap.ssid) - 1);
    std::strncpy(reinterpret_cast<char *>(config.ap.password), password.c_str(), sizeof(config.ap.password) - 1);
    config.ap.ssid_len = ssid.size();
    config.ap.channel = 1;
    config.ap.max_connection = 2;
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    if (!ok("WLAN-Ablage", esp_wifi_set_storage(WIFI_STORAGE_RAM)) ||
        !ok("WLAN-Modus", esp_wifi_set_mode(WIFI_MODE_AP)) ||
        !ok("WLAN-Einstellung", esp_wifi_set_config(WIFI_IF_AP, &config)) ||
        !ok("WLAN-Start", esp_wifi_start())) {
        return false;
    }
    // Per DHCP sich selbst als DNS-Server nennen.
    esp_netif_ip_info_t ip = {};
    esp_netif_get_ip_info(s_netif, &ip);
    esp_netif_dns_info_t dns = {};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = ip.ip.addr;
    uint8_t offer = 2;  // OFFER_DNS
    esp_netif_dhcps_stop(s_netif);
    ok("DHCP", esp_netif_dhcps_option(s_netif, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer)));
    ok("DNS-Adresse", esp_netif_set_dns_info(s_netif, ESP_NETIF_DNS_MAIN, &dns));
    ok("DHCP-Start", esp_netif_dhcps_start(s_netif));
    return true;
}

bool start_server()
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_open_sockets = 4;
    config.lru_purge_enable = true;
    config.uri_match_fn = httpd_uri_match_wildcard;
    if (!ok("Webserver", httpd_start(&s_server, &config))) return false;
    httpd_uri_t get = {};
    get.uri = "/*";
    get.method = HTTP_GET;
    get.handler = on_get;
    httpd_uri_t post = {};
    post.uri = "/";
    post.method = HTTP_POST;
    post.handler = on_post;
    return ok("GET", httpd_register_uri_handler(s_server, &get)) &&
           ok("POST", httpd_register_uri_handler(s_server, &post));
}

}  // namespace

bool portal_start(const std::string &ssid, const std::string &password, PageProvider page, PostHandler handler)
{
    if (s_running) return true;
    s_running = true;
    s_handler = handler;
    s_page = page;
    if (s_dns_done == nullptr) s_dns_done = xSemaphoreCreateBinary();
    if (!start_wifi(ssid, password) || !start_server()) {
        portal_stop();
        return false;
    }
    s_dns_run = true;
    if (xTaskCreate(dns_task, "dns", 4096, nullptr, 5, nullptr) != pdPASS) s_dns_run = false;
    ESP_LOGI(kTag, "WLAN an");
    return true;
}

void portal_stop()
{
    if (!s_running) return;
    vTaskDelay(pdMS_TO_TICKS(500));  // letzte Antwort noch ausliefern
    if (s_server != nullptr) httpd_stop(s_server);
    s_server = nullptr;
    if (s_dns_run) {
        s_dns_run = false;
        xSemaphoreTake(s_dns_done, pdMS_TO_TICKS(2000));
    }
    esp_wifi_stop();
    esp_wifi_deinit();
    if (s_netif != nullptr) esp_netif_destroy_default_wifi(s_netif);
    s_netif = nullptr;
    s_running = false;
    ESP_LOGI(kTag, "WLAN aus");
}

bool portal_running() { return s_running; }

bool portal_run(void (*work)(void *), void *arg)
{
    struct Job {
        void (*work)(void *);
        void *arg;
        SemaphoreHandle_t done;
    };
    static Job s_job;
    if (s_server == nullptr) return false;
    s_job = {work, arg, xSemaphoreCreateBinary()};
    const auto run = [](void *) {
        s_job.work(s_job.arg);
        xSemaphoreGive(s_job.done);
    };
    const bool ran = httpd_queue_work(s_server, run, nullptr) == ESP_OK &&
                     xSemaphoreTake(s_job.done, pdMS_TO_TICKS(30000)) == pdTRUE;
    if (ran) vSemaphoreDelete(s_job.done);
    return ran;
}
