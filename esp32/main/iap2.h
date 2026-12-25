// iap2.h — minimal iAP2 (iPod Accessory Protocol 2) link + control session for the
// BimmerBridge ESP32 helper. We play the Apple DEVICE (iPhone) side; the BMW is the ACCESSORY.
//
// Goal of this firmware: get a BMW Entry Evo head unit to open its "CarPlay" profile (slot 1)
// — which it only does for a device whose Bluetooth identity looks like Apple — complete the
// Bluetooth handshake far enough that the car hands over its CarPlay Wi-Fi credentials
// (AccessoryWiFiConfigurationInformation, 0x5703), and report those + the transport identifier
// to the phone so the phone can run the actual CarPlay/AirPlay video session over Wi-Fi.
//
// All byte formats here were reverse-engineered from real BMW F44 (Entry Evo, Alpine) logs
// captured with the BimmerBridge Android app. See ../README.md and docs/BMW-DEEP-DIVE.md.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---- iAP2 link-layer constants ----
// Detect sequence the two sides exchange before link sync: FF 55 02 00 EE 10
extern const uint8_t IAP2_DETECT[6];

// Link packet: FF 5A | u16 len | ctrl | u16 seq? ... — we use the same framing the car uses.
#define IAP2_SOP0 0xFF
#define IAP2_SOP1 0x5A
#define IAP2_CTRL_SYN 0x80
#define IAP2_CTRL_ACK 0x40
#define IAP2_CTRL_SYNACK 0xC0   // SYN|ACK

// ---- Control-session message IDs (big-endian on the wire) ----
#define MSG_START_IDPS                 0x1D00
#define MSG_IDENTIFICATION_INFO        0x1D01  // accessory -> device (the car's identification)
#define MSG_IDENTIFICATION_ACCEPTED    0x1D02
#define MSG_REQ_AUTH_CERT              0xAA00
#define MSG_AUTH_CERT                  0xAA01  // accessory -> device
#define MSG_REQ_AUTH_CHALLENGE         0xAA02
#define MSG_AUTH_CHALLENGE_RESPONSE    0xAA03  // accessory -> device
#define MSG_AUTH_SUCCEEDED             0xAA05
#define MSG_DEVICE_UUID_UPDATE         0x4E0C
#define MSG_DEVICE_LANGUAGE_UPDATE     0x4E0A
#define MSG_DEVICE_INFORMATION_UPDATE  0x4E09
#define MSG_WIRELESS_CARPLAY_UPDATE    0x4E0D
#define MSG_DEVICE_TRANSPORT_ID        0x4E0E
#define MSG_REQ_ACCESSORY_WIFI_CONFIG  0x5702
#define MSG_ACCESSORY_WIFI_CONFIG      0x5703  // accessory -> device (SSID, pass, security, channel)
#define MSG_START_NOW_PLAYING          0x5000
#define MSG_NOW_PLAYING_UPDATE         0x5001

// Parameter IDs inside AccessoryWiFiConfigurationInformation (0x5703)
#define WIFI_PARAM_SSID        1
#define WIFI_PARAM_PASSPHRASE  2
#define WIFI_PARAM_SECURITY    3
#define WIFI_PARAM_CHANNEL     4

// Result of the handshake, filled in as the car talks to us.
typedef struct {
    bool  link_up;
    bool  got_identification;
    bool  profile_is_carplay;   // true if the car's identification lists CarPlay Wi-Fi (0x5703) — "slot 1"
    bool  auth_done;
    bool  got_wifi;             // true once we parsed 0x5703
    char  wifi_ssid[33];
    char  wifi_pass[64];
    int   wifi_security;        // 2 = WPA2
    int   wifi_channel;
    char  car_name[64];
    char  car_model[64];
    char  transport_id[18];     // our own BT MAC — the id the phone must advertise on Wi-Fi
} iap2_result_t;

// The firmware implements these; iap2.c calls them to push bytes to the car and to log.
typedef void (*iap2_send_fn)(const uint8_t *data, size_t len);
typedef void (*iap2_log_fn)(const char *line);

// Set up the engine. phone_bt_mac is the ESP32's own BT MAC as a string "AA:BB:CC:DD:EE:FF";
// it is sent as the DeviceTransportIdentifier and is what the phone must advertise on Wi-Fi.
void iap2_init(iap2_send_fn send, iap2_log_fn log, const char *phone_bt_mac);

// Feed every byte that arrives from the car (over the RFCOMM/SPP link) here.
void iap2_on_bytes(const uint8_t *data, size_t len);

// Snapshot of what we have learned so far.
const iap2_result_t *iap2_state(void);

#ifdef __cplusplus
}
#endif
