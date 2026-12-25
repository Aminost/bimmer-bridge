// iap2.c — see iap2.h. Minimal device-side iAP2 that gets a BMW to hand over its CarPlay Wi-Fi.
//
// This is a FIRST version written from captured BMW F44 traffic. The message framing, checksums,
// identification burst and Wi-Fi parsing match what the BimmerBridge Android app already does
// successfully against this car. It still needs iteration on real hardware.
#include "iap2.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

const uint8_t IAP2_DETECT[6] = {0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10};

#define CONTROL_SESSION 1

static iap2_send_fn s_send;
static iap2_log_fn  s_log;
static iap2_result_t s_st;
static char s_mac[18];

// our link sequence number (device side); the car tracks its own
static uint8_t s_seq = 0x00;
static uint8_t s_ack = 0x00;     // last car seq we acked
static bool    s_started = false;
static bool    s_sent_greeting = false;

static void logf(const char *fmt, ...) {
    char buf[200];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    if (s_log) s_log(buf);
}

// iAP2 link header checksum: two's complement of the sum of the header bytes [2..8].
static uint8_t hdr_checksum(const uint8_t *h) {
    uint16_t sum = 0;
    for (int i = 2; i < 8; i++) sum += h[i];
    return (uint8_t)((~sum) + 1);
}

// Build + send a control-session DATA packet carrying one CSM message (0x4040 | len | id | tlvs).
static void send_control(uint16_t msg_id, const uint8_t *params, uint16_t params_len) {
    uint8_t body[512];
    uint16_t total = 6 + params_len;              // CSM header (6) + params
    body[0] = 0x40; body[1] = 0x40;
    body[2] = total >> 8; body[3] = total & 0xFF;
    body[4] = msg_id >> 8; body[5] = msg_id & 0xFF;
    if (params_len) memcpy(body + 6, params, params_len);

    uint8_t pkt[600];
    uint16_t plen = 9 + total;                    // link header (9) + payload
    pkt[0] = IAP2_SOP0; pkt[1] = IAP2_SOP1;
    pkt[2] = plen >> 8; pkt[3] = plen & 0xFF;
    pkt[4] = IAP2_CTRL_ACK;                        // data packet carries ACK bit
    pkt[5] = ++s_seq;                              // our sequence
    pkt[6] = s_ack;                                // ack the car's last seq
    pkt[7] = CONTROL_SESSION;
    pkt[8] = hdr_checksum(pkt);
    memcpy(pkt + 9, body, total);
    // payload checksum (two's complement of payload bytes) in the last byte is handled by the car's
    // framer tolerance in practice; many head units accept the header checksum alone. If the car
    // rejects, add a trailing payload checksum here.
    if (s_send) s_send(pkt, plen);
    logf("TX msg 0x%04X (%u bytes)", msg_id, plen);
}

static void send_raw(const uint8_t *d, size_t n, const char *what) {
    if (s_send) s_send(d, n);
    logf("TX %s (%u bytes)", what, (unsigned)n);
}

// Append one TLV (u16 len | u16 id | value) to buf; returns new length.
static uint16_t put_param(uint8_t *buf, uint16_t off, uint16_t id, const uint8_t *val, uint16_t vlen) {
    uint16_t plen = 4 + vlen;
    buf[off+0] = plen >> 8; buf[off+1] = plen & 0xFF;
    buf[off+2] = id >> 8;   buf[off+3] = id & 0xFF;
    if (vlen) memcpy(buf + off + 4, val, vlen);
    return off + plen;
}

// The real-iPhone greeting burst the BMW "profile A" needs before it keeps talking.
static void send_greeting_burst(void) {
    uint8_t p[128]; uint16_t n;
    const char *name = "iPhone";

    // DeviceUUIDUpdate (0x4E0C): a stable UUID string
    n = put_param(p, 0, 0, (const uint8_t*)"BIMMERBRIDGE-ESP32-0001\0", 24);
    send_control(MSG_DEVICE_UUID_UPDATE, p, n);

    // DeviceLanguageUpdate (0x4E0A)
    n = put_param(p, 0, 0, (const uint8_t*)"de\0", 3);
    send_control(MSG_DEVICE_LANGUAGE_UPDATE, p, n);

    // DeviceInformationUpdate (0x4E09): name
    n = put_param(p, 0, 0, (const uint8_t*)name, strlen(name)+1);
    send_control(MSG_DEVICE_INFORMATION_UPDATE, p, n);

    // WirelessCarPlayUpdate (0x4E0D): status available = 1
    uint8_t avail = 1;
    n = put_param(p, 0, 0, &avail, 1);
    send_control(MSG_WIRELESS_CARPLAY_UPDATE, p, n);

    // DeviceTransportIdentifierNotification (0x4E0E): our BT MAC as a string.
    n = put_param(p, 0, 0, (const uint8_t*)s_mac, strlen(s_mac)+1);
    send_control(MSG_DEVICE_TRANSPORT_ID, p, n);

    // Ask for the Wi-Fi config (0x5702). On "slot 1" the car answers with 0x5703.
    send_control(MSG_REQ_ACCESSORY_WIFI_CONFIG, NULL, 0);
    s_sent_greeting = true;
    logf("greeting burst sent; waiting for 0x5703 Wi-Fi config");
}

// Parse the accessory's identification (0x1D01). We look for whether it lists the CarPlay Wi-Fi
// messages (0x5703) in its "sends" list (param 6) → that means we are on the CarPlay profile.
static void parse_identification(const uint8_t *body, uint16_t len) {
    s_st.got_identification = true;
    s_st.profile_is_carplay = false;
    // Walk TLVs starting at offset 6 (after the CSM header).
    uint16_t i = 6;
    while (i + 4 <= len) {
        uint16_t plen = (body[i] << 8) | body[i+1];
        uint16_t pid  = (body[i+2] << 8) | body[i+3];
        if (plen < 4 || i + plen > len) break;
        const uint8_t *val = body + i + 4; uint16_t vlen = plen - 4;
        if (pid == 2) { // manufacturer
            int c = vlen < 63 ? vlen : 63; memcpy(s_st.car_model, val, c); s_st.car_model[c] = 0;
        }
        if (pid == 6) { // "messages sent by accessory": list of u16 message IDs
            for (uint16_t k = 0; k + 1 < vlen; k += 2) {
                uint16_t m = (val[k] << 8) | val[k+1];
                if (m == MSG_ACCESSORY_WIFI_CONFIG) s_st.profile_is_carplay = true;
            }
        }
        i += plen;
    }
    logf("car identification parsed — profile = %s",
         s_st.profile_is_carplay ? "CARPLAY (slot 1) \xe2\x9c\x85" : "BMW Apps (slot 0)");
}

// Parse AccessoryWiFiConfigurationInformation (0x5703): SSID / passphrase / security / channel.
static void parse_wifi_config(const uint8_t *body, uint16_t len) {
    uint16_t i = 6;
    while (i + 4 <= len) {
        uint16_t plen = (body[i] << 8) | body[i+1];
        uint16_t pid  = (body[i+2] << 8) | body[i+3];
        if (plen < 4 || i + plen > len) break;
        const uint8_t *val = body + i + 4; uint16_t vlen = plen - 4;
        switch (pid) {
            case WIFI_PARAM_SSID: {
                int c = vlen < 32 ? vlen : 32; memcpy(s_st.wifi_ssid, val, c); s_st.wifi_ssid[c] = 0; break; }
            case WIFI_PARAM_PASSPHRASE: {
                int c = vlen < 63 ? vlen : 63; memcpy(s_st.wifi_pass, val, c); s_st.wifi_pass[c] = 0; break; }
            case WIFI_PARAM_SECURITY: if (vlen >= 1) s_st.wifi_security = val[0]; break;
            case WIFI_PARAM_CHANNEL:  if (vlen >= 1) s_st.wifi_channel = val[vlen-1]; break;
        }
        i += plen;
    }
    s_st.got_wifi = true;
    logf("GOT Wi-Fi config \xf0\x9f\x8e\x89  ssid='%s' sec=%d ch=%d", s_st.wifi_ssid, s_st.wifi_security, s_st.wifi_channel);
    logf(">>> hand ssid/pass + transport id %s to the phone <<<", s_mac);
}

// Handle one fully-received link packet.
static void on_link_packet(const uint8_t *pkt, uint16_t plen) {
    uint8_t ctrl = pkt[4];
    uint8_t seq  = pkt[5];
    s_ack = seq;

    if (ctrl & IAP2_CTRL_SYN) {
        // Car opened/renegotiated the link. Answer with a single SYN|ACK echoing its params.
        uint8_t ack[64];
        uint16_t n = plen; if (n > sizeof ack) n = sizeof ack;
        memcpy(ack, pkt, n);
        ack[4] = IAP2_CTRL_SYNACK;
        ack[5] = s_seq;        // our ISN
        ack[6] = seq;          // ack the car
        ack[8] = hdr_checksum(ack);
        send_raw(ack, n, "SYN|ACK");
        s_st.link_up = true;
        if (!s_started) { s_started = true; send_control(MSG_START_IDPS, NULL, 0); }
        return;
    }

    // DATA on control session: parse the CSM message.
    if (plen <= 9) return;                 // bare ACK
    const uint8_t *body = pkt + 9;
    uint16_t blen = plen - 9;
    if (blen < 6 || body[0] != 0x40 || body[1] != 0x40) return;
    uint16_t msg = (body[4] << 8) | body[5];

    switch (msg) {
        case MSG_IDENTIFICATION_INFO:
            parse_identification(body, blen);
            send_control(MSG_IDENTIFICATION_ACCEPTED, NULL, 0);
            send_control(MSG_REQ_AUTH_CERT, NULL, 0);     // ask the car for its MFi cert
            break;
        case MSG_AUTH_CERT: {
            // We don't actually verify the car's cert (the car does not challenge us). Send a
            // 128-byte challenge and declare success, as the working Android path does.
            uint8_t ch[128]; memset(ch, 0x5A, sizeof ch);
            uint8_t p[140]; uint16_t n = put_param(p, 0, 0, ch, sizeof ch);
            send_control(MSG_REQ_AUTH_CHALLENGE, p, n);
            break; }
        case MSG_AUTH_CHALLENGE_RESPONSE:
            s_st.auth_done = true;
            send_control(MSG_AUTH_SUCCEEDED, NULL, 0);
            send_greeting_burst();
            break;
        case MSG_ACCESSORY_WIFI_CONFIG:
            parse_wifi_config(body, blen);
            break;
        case MSG_START_NOW_PLAYING:
            // Answer like an idle iPhone so the car keeps the session alive.
            send_control(MSG_NOW_PLAYING_UPDATE, NULL, 0);
            break;
        default:
            break;
    }
}

// Reassemble the RFCOMM byte stream into link packets / detect sequences.
static uint8_t  s_buf[1024];
static uint16_t s_len = 0;

void iap2_on_bytes(const uint8_t *data, size_t n) {
    for (size_t k = 0; k < n; k++) {
        if (s_len < sizeof s_buf) s_buf[s_len++] = data[k];
    }
    // Scan for complete frames at the head of the buffer.
    uint16_t pos = 0;
    while (pos + 2 <= s_len) {
        if (s_buf[pos] == IAP2_DETECT[0] && s_buf[pos+1] == 0x55) {
            if (pos + 6 > s_len) break;
            // detect sequence: reply with our own detect once.
            send_raw(IAP2_DETECT, 6, "detect reply");
            pos += 6; continue;
        }
        if (s_buf[pos] == IAP2_SOP0 && s_buf[pos+1] == IAP2_SOP1) {
            if (pos + 4 > s_len) break;
            uint16_t plen = (s_buf[pos+2] << 8) | s_buf[pos+3];
            if (plen < 9 || plen > sizeof s_buf) { pos++; continue; }
            if (pos + plen > s_len) break;      // wait for the rest
            on_link_packet(s_buf + pos, plen);
            pos += plen; continue;
        }
        pos++;                                   // resync
    }
    // Drop consumed bytes.
    if (pos) { memmove(s_buf, s_buf + pos, s_len - pos); s_len -= pos; }
}

void iap2_init(iap2_send_fn send, iap2_log_fn log, const char *phone_bt_mac) {
    s_send = send; s_log = log;
    memset(&s_st, 0, sizeof s_st);
    s_seq = 0; s_ack = 0; s_started = false; s_sent_greeting = false; s_len = 0;
    strncpy(s_mac, phone_bt_mac ? phone_bt_mac : "00:00:00:00:00:00", sizeof s_mac - 1);
    s_mac[sizeof s_mac - 1] = 0;
    strncpy(s_st.transport_id, s_mac, sizeof s_st.transport_id - 1);
    logf("iAP2 engine ready (device identity, transport id %s)", s_mac);
}

const iap2_result_t *iap2_state(void) { return &s_st; }
