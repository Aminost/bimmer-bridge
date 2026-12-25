# ESP32 bridge — architecture

## The problem, in one line

On a BMW F44 (Entry Evo), the head unit decides **before any app-level messages** whether a paired
device gets the **CarPlay profile ("slot 1")** or the plain **"BMW Apps" profile ("slot 0")**, and
it makes that decision from the device's **Bluetooth identity**. The Pixel 9 can do everything else
in the wireless-CarPlay handshake — iAP2 link, MFi-accept, the iPhone greeting, joining the car's
Wi-Fi — but it can't present an **Apple** Bluetooth identity, so it always lands on slot 0.

(Evidence: the iPhone sysdiagnose shows the car offering CarPlay + a Wi-Fi config to the iPhone; the
Pixel always receives the 14-message BMW-Apps profile with no Wi-Fi. See `BMW-DEEP-DIVE.md`.)

## The split

Give the one locked job to a €5 board that runs our own firmware.

```
┌────────────┐   Bluetooth (iAP2 over RFCOMM)        ┌─────────────┐
│   ESP32    │ ───────────────────────────────────► │   BMW F44   │
│ "iPhone"   │   • poses as Apple → opens slot 1     │  Entry Evo  │
│            │   • verifies car's MFi cert (we don't │             │
│            │     need an Apple chip)               │             │
│            │ ◄─────────────────────────────────────            │
│            │   • receives 0x5703 Wi-Fi config       └─────────────┘
│            │   • knows its own BT MAC = transport id
└─────┬──────┘
      │ Wi-Fi SoftAP "BimmerBridge" + http://192.168.4.1/status
      ▼
┌────────────┐   joins car Wi-Fi, advertises _carplay-ctrl        ┌─────────────┐
│  Pixel 9   │   with the ESP32's transport id                    │   BMW F44   │
│ BimmerBridge│ ─────────────────────────────────────────────────►│  (CarPlay   │
│    app     │   • AirPlay pair-setup / pair-verify               │   invites,  │
│            │   • H.264 screen → car; touch back                 │   shows     │
│            │   = Android Auto / phone mirror on the car screen  │   video)    │
└────────────┘                                                     └─────────────┘
```

## Why each piece is where it is

| Job | Who | Why |
|-----|-----|-----|
| Present Apple BT identity | ESP32 | Only a device running our firmware can set this; the phone can't without root |
| iAP2 handshake + MFi-accept | ESP32 | Light, framed bytes — no video, well within an ESP32 |
| Receive Wi-Fi config (0x5703) | ESP32 | It's the device the car did the BT handshake with |
| Join car Wi-Fi, AirPlay video | Pixel | Needs a real screen, H.264 encoder, Android Auto renderer |
| Advertise as the right identity | Pixel | Sets `_carplay-ctrl` `id` = **ESP32's** BT MAC, so the car invites the phone |

## The identity hand-off (the subtle part)

The car binds the Wi-Fi/AirPlay session to the **transport identifier** (BT MAC) of whatever did the
Bluetooth handshake — here, the **ESP32**. So the phone must advertise its CarPlay control service
(`_carplay-ctrl._tcp`) with the **ESP32's** MAC as the Bonjour `id`, not its own. In the app:

- `ProbeService.resolveDeviceId()` returns the ESP32 transport id whenever ESP32 mode is on.
- That value feeds both the AirPlay receiver `deviceID` and the Bonjour `id`, so the car matches the
  Wi-Fi device to the Bluetooth-authenticated one.

Fresh AirPlay pairing keys are generated per session, so the phone doing pair-setup/verify is fine —
only the **identifier** has to match, and it does.

## Using it

1. Flash the ESP32 (`esp32/README.md`). Pair the car with it (shows up as "iPhone").
2. On the ESP32's serial log / status page, confirm **profile = CarPlay (slot 1)** and read the
   Wi-Fi config + transport id.
3. In the BimmerBridge app → **ESP32 bridge**: tap **Read from ESP32** (while on its Wi-Fi), or paste
   the ESP32's BT MAC. Then rejoin the car's Wi-Fi and tap **Start ESP32 bridge**.

## The honest unknown

Whether step 2 shows slot 1 at all is **the** open question — it depends on exactly which Bluetooth
signal the car reads (name, Class of Device, a Device-ID/PnP SDP record, or the iAP2 UUID). The ESP32
firmware sets name + class now; if the car never even opens RFCOMM, the next step is a custom SDP
record with the iAP2 UUID + an Apple PnP record (noted in `esp32/README.md`). The serial log from the
first pairing tells us which. This is why the firmware's first job is to **log what the car offers** —
so one evening's test decides the whole path before building anything bigger.
