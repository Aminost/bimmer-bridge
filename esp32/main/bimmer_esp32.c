// bimmer_esp32.c — BimmerBridge ESP32 helper, main.
//
// Job: make a BMW Entry Evo head unit open its wireless-CarPlay profile ("slot 1") for us, by
// presenting an Apple Bluetooth identity and running the iAP2 handshake (iap2.c). When the car
// hands over its CarPlay Wi-Fi config, publish it to the phone so the phone runs the video session.
//
// Build target: a CLASSIC ESP32 (ESP32-WROOM). It MUST have Bluetooth Classic (BR/EDR + RFCOMM).
// ESP32-S3 / ESP32-C3 are BLE-only and will NOT work for this.
//
// Two ways the phone gets the result:
//   1) USB serial log (bench testing / debugging).
//   2) A tiny Wi-Fi SoftAP "BimmerBridge" + web page at http://192.168.4.1 that shows the live
//      status and, once known, the car's CarPlay SSID/passphrase and the transport identifier the
//      phone must advertise. The BimmerBridge Android app reads this automatically.
//
// This is a FIRST version. The Bluetooth-identity step (making the car believe we are Apple) is the
// experiment: see README. If the car still shows "BMW Apps", the gate is stricter than the vendor
// identity and the serial log will show the car's profile so we learn exactly what it checks.
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_bt_device.h"
#include "esp_gap_bt_api.h"
#include "esp_spp_api.h"
#include "iap2.h"

static const char *TAG = "bimmer";

// ---- Apple identity knobs (the experiment lives here) ----
// The name the car sees. Real iPhones show up as e.g. "iPhone". Some head units key off the name.
#define APPLE_BT_NAME   "iPhone"
// Class of Device for an Apple phone: Major=Phone(0x02), Minor=Smartphone(0x0C), services incl.
// networking/capturing. 0x5A020C is a typical iPhone CoD. The car may read this.
#define APPLE_COD       0x5A020C

static uint32_t s_spp_handle = 0;
static char s_self_mac[18] = "00:00:00:00:00:00";

// ---- glue: iap2 -> SPP out ----
static void spp_send(const uint8_t *data, size_t len) {
    if (s_spp_handle) esp_spp_write(s_spp_handle, len, (uint8_t *)data);
}
static void iap_log(const char *line) {
    ESP_LOGI("iap2", "%s", line);
    // also mirrored to the web status page via iap2_state()
}

// ---- Bluetooth GAP events ----
static void gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param) {
    switch (event) {
        case ESP_BT_GAP_AUTH_CMPL_EVT:
            if (param->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS)
                ESP_LOGI(TAG, "BT pairing OK with %02x:%02x:%02x:%02x:%02x:%02x",
                    param->auth_cmpl.bda[0],param->auth_cmpl.bda[1],param->auth_cmpl.bda[2],
                    param->auth_cmpl.bda[3],param->auth_cmpl.bda[4],param->auth_cmpl.bda[5]);
            else
                ESP_LOGW(TAG, "BT pairing failed (%d)", param->auth_cmpl.stat);
            break;
        case ESP_BT_GAP_PIN_REQ_EVT: {
            esp_bt_pin_code_t pin = {'0','0','0','0'};
            esp_bt_gap_pin_reply(param->pin_req.bda, true, 4, pin);
            break; }
        case ESP_BT_GAP_CFM_REQ_EVT:
            esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, true);  // accept secure-simple-pairing
            break;
        default: break;
    }
}

// ---- SPP (RFCOMM) events: this is the iAP2 transport ----
static void spp_cb(esp_spp_cb_event_t event, esp_spp_cb_param_t *param) {
    switch (event) {
        case ESP_SPP_INIT_EVT:
            // Advertise an SPP server. NOTE: the car's wireless-iAP service uses the 128-bit UUID
            // 00000000-deca-fade-deca-deafdecacafe, not the 16-bit SPP UUID. ESP-IDF's esp_spp here
            // registers the standard SPP record; for the real car you likely must add a custom SDP
            // record with that UUID via the esp_sdp API (see README "Known hard part"). We start the
            // SPP server so pairing + an RFCOMM channel exist to iterate against.
            esp_spp_start_srv(ESP_SPP_SEC_NONE, ESP_SPP_ROLE_SLAVE, 0, "iAP2");
            esp_bt_gap_set_device_name(APPLE_BT_NAME);
            esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
            ESP_LOGI(TAG, "SPP server up, discoverable as '%s'", APPLE_BT_NAME);
            break;
        case ESP_SPP_SRV_OPEN_EVT:
            s_spp_handle = param->srv_open.handle;
            ESP_LOGI(TAG, "car opened RFCOMM — starting iAP2");
            iap2_init(spp_send, iap_log, s_self_mac);
            break;
        case ESP_SPP_DATA_IND_EVT:
            iap2_on_bytes(param->data_ind.data, param->data_ind.len);
            break;
        case ESP_SPP_CLOSE_EVT:
            s_spp_handle = 0;
            ESP_LOGW(TAG, "RFCOMM closed");
            break;
        default: break;
    }
}

// Declared in web_status.c
void web_status_start(void);

void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());

    // Bring up the Bluetooth Classic controller (BR/EDR, not BLE).
    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_BLE));
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    bt_cfg.mode = ESP_BT_MODE_CLASSIC_BT;
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT));
    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());

    // Read our own BT MAC — this is the DeviceTransportIdentifier the phone must advertise on Wi-Fi.
    const uint8_t *m = esp_bt_dev_get_address();
    if (m) snprintf(s_self_mac, sizeof s_self_mac, "%02X:%02X:%02X:%02X:%02X:%02X",
                    m[0],m[1],m[2],m[3],m[4],m[5]);
    ESP_LOGI(TAG, "our BT MAC / transport id = %s", s_self_mac);

    // Present an Apple identity (the experiment).
    esp_bt_gap_set_device_name(APPLE_BT_NAME);
    esp_bt_cod_t cod = { .major = 0x02, .minor = 0x0C>>2, .service = 0x5A0>>0 };
    (void)cod;                       // CoD via raw value below if the struct mapping differs by IDF ver
    esp_bt_gap_set_cod((esp_bt_cod_t){ .reserved_2=0, .minor=0x0C>>2, .major=0x02, .service=0x2D0 },
                       ESP_BT_SET_COD_ALL);

    // Secure simple pairing, just-works.
    esp_bt_sp_param_t param_type = ESP_BT_SP_IOCAP_MODE;
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    esp_bt_gap_set_security_param(param_type, &iocap, sizeof(uint8_t));

    ESP_ERROR_CHECK(esp_bt_gap_register_callback(gap_cb));
    ESP_ERROR_CHECK(esp_spp_register_callback(spp_cb));
    esp_spp_cfg_t spp_cfg = { .mode = ESP_SPP_MODE_CB, .enable_l2cap_ertm = true, .tx_buffer_size = 0 };
    ESP_ERROR_CHECK(esp_spp_enhanced_init(&spp_cfg));

    // Wi-Fi SoftAP + status page so the phone can read the result.
    web_status_start();

    ESP_LOGI(TAG, "BimmerBridge ESP32 ready. Pair the car with '%s'.", APPLE_BT_NAME);
    // The status page lives at http://192.168.4.1 on the 'BimmerBridge' Wi-Fi.
    while (1) vTaskDelay(pdMS_TO_TICKS(1000));
}
