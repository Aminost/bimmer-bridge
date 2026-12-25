# BimmerBridge ESP32 helper

A tiny €5 board that does the **one thing** the Pixel can't: present an **Apple Bluetooth
identity** so the BMW opens its wireless-CarPlay profile ("slot 1"). The phone still does all the
heavy lifting (Wi-Fi + video + Android Auto).

```
ESP32  ──Bluetooth──►  BMW     poses as Apple, runs the iAP2 handshake,
   │                           opens slot 1 (CarPlay), receives the Wi-Fi config
   │
   └──Wi-Fi "BimmerBridge" / http://192.168.4.1 ──►  Pixel
                                                     joins car Wi-Fi + runs video (BimmerBridge app)
```

## Why this can work

- 🔓 The ESP32 runs **our** firmware, so we set its Bluetooth name, class, and iAP2 identification
  to look like an iPhone — the exact field the phone is locked out of.
- 🔑 **No Apple MFi chip needed.** In this handshake *we* verify the car's certificate; the car does
  **not** challenge us (confirmed from the real BMW logs — see `../docs/BMW-DEEP-DIVE.md`).
- 📶 The ESP32 only needs **Bluetooth Classic (RFCOMM)**, which the classic ESP32 has.

## Hardware

- ✅ A **classic ESP32** (e.g. ESP32-WROOM-32, "NodeMCU-32S", "DevKitC").
- ❌ **Not** ESP32-**S3** or ESP32-**C3** — those only have BLE, not Bluetooth Classic.
- USB cable for flashing.

## Build & flash

1. Install ESP-IDF v5.x (one time):
   ```bash
   git clone -b v5.2.2 --recursive https://github.com/espressif/esp-idf.git ~/esp-idf
   ~/esp-idf/install.sh esp32
   . ~/esp-idf/export.sh
   ```
2. Build and flash this folder:
   ```bash
   cd esp32
   idf.py set-target esp32
   idf.py build
   idf.py -p /dev/ttyUSB0 flash monitor      # Windows: -p COM3
   ```
   `monitor` shows the live log. Leave it open for the test below.

## Test plan (one evening) — answers whether the whole idea is viable

1. **Flash**, open `idf.py monitor`. You'll see `our BT MAC / transport id = …` — note it.
2. On the car: **Bluetooth → add device**. The ESP32 shows up as **iPhone**. Pair it.
3. Watch the monitor:
   - `car opened RFCOMM — starting iAP2` → the car is talking to us.
   - `car identification parsed — profile = CARPLAY (slot 1) ✅` → **it worked**: the Apple identity
     opened CarPlay. Continue to step 4.
   - `profile = BMW Apps (slot 0)` → the gate is stricter than name/class. The log still tells us
     exactly what the car offered, which is what we need to go further. Stop here and send me the log.
4. If slot 1 opened, the car hands over Wi-Fi: `GOT Wi-Fi config 🎉 ssid=…`. Also visible on the
   phone at the **BimmerBridge** Wi-Fi → http://192.168.4.1.
5. The BimmerBridge Android app reads `http://192.168.4.1/status`, joins the car Wi-Fi, and advertises
   itself with the ESP32's transport id so the car invites *it* for video.

## Known hard part (be honest)

ESP-IDF's `esp_spp` registers the **standard SPP** service record. The BMW's wireless-iAP service
uses the **128-bit UUID** `00000000-deca-fade-deca-deafdecacafe`. Two possible outcomes:

- The car connects to our SPP channel anyway (some head units probe SPP) → we're in, iterate on the
  handshake bytes.
- The car ignores SPP and only looks for the iAP2 UUID → we must add a **custom SDP record** with
  that UUID (and likely an Apple **Device ID / PnP** record) via the `esp_sdp` API. That's the first
  thing to add if step 2–3 shows the car never opens RFCOMM.

Either way, **the serial log from step 3 is the key result.** It tells us which signal the car reads,
and that decides the rest.

## Files

| file | what it does |
|------|--------------|
| `main/bimmer_esp32.c` | Bluetooth init, Apple identity, SPP/iAP2 wiring |
| `main/iap2.c` / `.h` | iAP2 link + control session (identification, MFi-accept, greeting, Wi-Fi parse) |
| `main/web_status.c` | SoftAP + status page for the phone |
