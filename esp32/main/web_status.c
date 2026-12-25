// web_status.c — tiny Wi-Fi SoftAP + HTTP status page so the phone can read what the ESP32 learned.
//
// SoftAP SSID "BimmerBridge" (open). Page at http://192.168.4.1 shows live handshake status and,
// once the car hands them over, the CarPlay SSID/passphrase + the transport identifier the phone
// must advertise on Wi-Fi. JSON is at http://192.168.4.1/status for the Android app to poll.
#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "iap2.h"

#define AP_SSID "BimmerBridge"

static esp_err_t status_json(httpd_req_t *req) {
    const iap2_result_t *s = iap2_state();
    char buf[640];
    int n = snprintf(buf, sizeof buf,
        "{\"link_up\":%s,\"identified\":%s,\"profile\":\"%s\",\"auth\":%s,"
        "\"got_wifi\":%s,\"ssid\":\"%s\",\"pass\":\"%s\",\"security\":%d,\"channel\":%d,"
        "\"transport_id\":\"%s\",\"car_model\":\"%s\"}",
        s->link_up?"true":"false", s->got_identification?"true":"false",
        s->profile_is_carplay?"carplay":"bmw_apps", s->auth_done?"true":"false",
        s->got_wifi?"true":"false", s->wifi_ssid, s->wifi_pass, s->wifi_security, s->wifi_channel,
        s->transport_id, s->car_model);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(req, buf, n);
    return ESP_OK;
}

static esp_err_t page(httpd_req_t *req) {
    const iap2_result_t *s = iap2_state();
    char buf[1200];
    int n = snprintf(buf, sizeof buf,
        "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
        "<style>body{font-family:system-ui;margin:24px;line-height:1.5}"
        "code{background:#eee;padding:2px 6px;border-radius:4px}.ok{color:#0a0}.no{color:#a00}</style>"
        "<h2>\xf0\x9f\x9a\x97 BimmerBridge ESP32</h2>"
        "<p>Link: <b class=%s>%s</b> &middot; Identified: <b>%s</b> &middot; "
        "Profile: <b class=%s>%s</b> &middot; Auth: <b>%s</b></p>"
        "<h3>Car CarPlay Wi-Fi %s</h3>"
        "<p>SSID: <code>%s</code><br>Pass: <code>%s</code><br>Security: %d &middot; Channel: %d</p>"
        "<p>Car model: <code>%s</code></p>"
        "<p style='color:#888'>The BimmerBridge app reads <code>/status</code> automatically.</p>"
        "<script>setTimeout(()=>location.reload(),2000)</script>",
        s->link_up?"ok":"no", s->link_up?"up":"down",
        s->got_identification?"yes":"no",
        s->profile_is_carplay?"ok":"no", s->profile_is_carplay?"CarPlay (slot 1)":"BMW Apps (slot 0)",
        s->auth_done?"yes":"no",
        s->got_wifi?"\xe2\x9c\x85":"(waiting)",
        s->wifi_ssid, s->wifi_pass, s->wifi_security, s->wifi_channel, s->car_model);
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, buf, n);
    return ESP_OK;
}

void web_status_start(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    wifi_config_t ap = { 0 };
    strcpy((char*)ap.ap.ssid, AP_SSID);
    ap.ap.ssid_len = strlen(AP_SSID);
    ap.ap.max_connection = 2;
    ap.ap.authmode = WIFI_AUTH_OPEN;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());

    httpd_handle_t srv = NULL;
    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    if (httpd_start(&srv, &hc) == ESP_OK) {
        httpd_uri_t u1 = { .uri="/", .method=HTTP_GET, .handler=page };
        httpd_uri_t u2 = { .uri="/status", .method=HTTP_GET, .handler=status_json };
        httpd_register_uri_handler(srv, &u1);
        httpd_register_uri_handler(srv, &u2);
    }
    ESP_LOGI("web", "status page at http://192.168.4.1  (Wi-Fi '%s')", AP_SSID);
}
