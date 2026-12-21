# Pixel / BMW CarPlay investigation

## Status and evidence boundary

This is an experimental Android CarPlay sender, not a confirmed solution for this
specific BMW. The supplied conversation is a record of previous claims, not a
packet capture. The Google Drive link was inaccessible, but the user subsequently
provided `session-20261221-181934.log` and `session-20261221-182640.log` locally.
Both were inspected without uploading them. The company iPhone sysdiagnose was
not downloaded or analysed. The Android identification payload confirms an
`Entry Evo` / `ALPINE Electronics,Inc.` endpoint; its alleged Apple-vendor gate
and the claimed comparison against an iPhone remain unverified.

The local source inspected was BimmerBridge 0.3.9. This investigation corrects
concrete app defects before proposing extra hardware. A successful build does
not demonstrate that the car accepts the phone.

## What the supplied Android logs actually show

The recorded run is **0.3.8**, not a test of 0.3.9 or this patch.

| Local log / time | Observation |
|---|---|
| `181934`, 18:20:13 | User saved a Bluetooth address. |
| `182640`, 18:27:24 | Identification payload names Entry Evo / ALPINE, includes the `com.bmw.carplay` external-accessory protocol, but does not list the Wi-Fi configuration messages. "BMW profile A" is the app's interpretation, not a transmitted slot number. |
| `182640`, 18:27:26 and 18:27:39 | The Bluetooth transport notification and Bonjour TXT `id` use the same saved address. **The fabricated-MAC fallback was not used in this recorded attempt.** These logs alone cannot verify that the saved value is the physical adapter's address. |
| `182640`, 18:27:38 | Wi-Fi joined; process binding returned true. The app starts NSD registration and browsing. |
| `182640`, 18:27:39 | Android confirms registration of the phone's service on port 49431. This does not demonstrate that the car received it or that a socket was listening there. |
| `182640`, 18:28:14 | A Bluetooth reconnection tears down the first discovery attempt. The existing 0.3.9 reconnect change addresses this part. |
| `182640`, 18:28:21-22 | Second Wi-Fi join and service registration succeed. No car-service-found/resolved or native connection/listener messages follow in this log. |

The most direct source-backed defect for this trace is the closed control port:
the code waits for AirPlay discovery before creating the native engine that opens
the advertised listener. This is a plausible bootstrap deadlock, **not yet proof
that it is this car's only blocker**. Network scoping remains worth correcting.
Identity hardening and use of the resolved port prevent other failures, but must
not be presented as demonstrated causes of this particular trace.

## What the earlier conversation does and does not establish

| Claim | Assessment |
|---|---|
| Pixel joined the car's WLAN | Confirmed by the supplied Android log's network callback, including successful process binding. WLAN association is not a CarPlay session. |
| No `_airplay._tcp` result proves the car rejected Google's manufacturer ID | Not established. Discovery, advertised identity, interface selection and control-listener readiness must also be checked. A DNS-SD service is not itself a targeted invitation. |
| Changing one Bluetooth field guarantees CarPlay | Unproven. Controller manufacturer, SDP Device ID/PnP vendor, Bluetooth address, service UUID and iAP2 identification are different fields. |
| BMW chooses "slot 0" or "slot 1" based solely on vendor ID | No verified BMW implementation or controlled capture was supplied. Do not treat this as a fact or as disproved merely because public documentation is absent. |
| A Pi/ESP32 can do Bluetooth and hand only the password to the Pixel | A proposed experiment, not a demonstrated split-transport implementation. Identity, session state, subsequent control traffic and transport continuity must be tested. |
| Authentication is complete because the app sends success | The existing iAP2 engine accepts the accessory challenge response without verifying it. This is not evidence of verified authentication or completed CarPlay pairing. |
| A certificate alone turns Android into a CarPlay source | Incorrect. The Android Auto head-unit certificate is for the separate Android Auto mode; it does not solve BMW CarPlay discovery or negotiation. |

Apple describes Bluetooth/iAP2 provisioning, Wi-Fi and Bonjour discovery as
separate parts of wireless CarPlay:
[WWDC 2016, Developing CarPlay Systems, Part 1](https://developer.apple.com/videos/play/wwdc2016/722/),
[WWDC 2017, Developing Wireless CarPlay Systems](https://developer.apple.com/videos/play/wwdc2017/717/).
These presentations do not prove a particular BMW's undocumented admission policy.

## Concrete defects addressed

Paths below are under `app/src/main`.

1. **Fabricated or inconsistent phone identity.** `ProbeService.kt` previously
   substituted a sample Samsung Bluetooth address, another specimen's
   model-specific address, or a Wi-Fi address when the phone's Bluetooth address
   was hidden. Its Bluetooth greeting used only the manually entered address,
   while Bonjour resolved identity differently. The app now requires a real
   detected/user-entered address and snapshots the same value for both paths.
   This does not change or spoof the phone's Bluetooth controller address.
2. **Unscoped discovery.** `WifiJoin.kt` supplied a `Network`, but the caller
   discarded it. `CpEngineSession.kt` now uses network-scoped NSD discovery on
   Android 13+, and service registration receives that network. Binding native
   sockets with `bindProcessToNetwork` is not a substitute for explicitly
   identifying the NSD network. Android 12 keeps its legacy discovery path with
   an explicit diagnostic.
3. **Advertising a closed port.** The app advertised `_carplay-ctrl._tcp:49431`
   before opening its listener. Previously the native listener started only
   after discovering the car's AirPlay endpoint and starting an outbound
   connection. The listener now starts before advertisement and discovery.
   It reads complete request headers and answers using the request's HTTP/RTSP
   version, rather than sending an RTSP response to every HTTP request.
   This removes an ordering defect; it does not prove what this BMW requires.
4. **Discarded service port.** The resolver logged the car's advertised port
   but connected using the default 7000. It now passes the resolved port.
5. **Connection failure handling.** Failed process-network binding no longer
   starts the engine. Stale discovery results cannot revive a stopped session.
   Network loss releases discovery/native state. The Wi-Fi-unavailable callback
   explicitly invokes the owning class's callback rather than itself.

Android references:
[NsdManager](https://developer.android.com/reference/android/net/nsd/NsdManager),
[API 33 NSD additions](https://developer.android.com/sdk/api_diff/33/changes/android.net.nsd.NsdManager),
[NsdServiceInfo](https://developer.android.com/reference/android/net/nsd/NsdServiceInfo),
[ConnectivityManager.bindProcessToNetwork](https://developer.android.com/reference/android/net/ConnectivityManager#bindProcessToNetwork(android.net.Network)).

Android 13's actual
[NsdService implementation](https://android.googlesource.com/platform/packages/modules/Connectivity/+/refs/heads/android13-release/service-t/src/com/android/server/NsdService.java)
uses `NsdServiceInfo.getNetwork()` to find the registration interface and passes
that interface index to mDNS. Network-scoped registration is therefore not
limited to the newer API 36 `AdvertisingRequest` overload.

## Hardware: the boards actually listed

**NodeMCU Lua Amica V2 / ESP8266 ESP-12E has no Bluetooth radio.** Firmware cannot
add Bluetooth Classic/RFCOMM to it. The "Bluetooth coexistence" feature in its
datasheet refers to coexistence with external hardware, not built-in Bluetooth.

| Chip | Bluetooth Classic / RFCOMM hardware |
|---|---|
| ESP8266 / ESP-12E | No |
| Original ESP32, e.g. ESP32-WROOM-32 | Yes |
| ESP32-S3 / ESP32-C3 | No; Bluetooth LE only |

Sources:
[Espressif ESP8266EX datasheet](https://documentation.espressif.com/0a-esp8266ex_datasheet_en.pdf),
[ESP32-WROOM-32 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-wroom-32_datasheet_en.pdf),
[ESP32-S3 Bluetooth documentation](https://docs.espressif.com/projects/esp-idf/en/v5.3/esp32s3/api-guides/bluetooth.html),
[ESP32-C3 Bluetooth documentation](https://docs.espressif.com/projects/esp-idf/en/v5.3/esp32c3/api-guides/bluetooth.html).

No ESP8266 Bluetooth firmware is provided: such firmware would misrepresent the
hardware. An original ESP32 is a possible research platform, not a confirmed
fix or a recommendation to purchase hardware before testing the app corrections.

## Other implementations: useful references, not compatibility guarantees

[CarDeck](https://github.com/shaonialife/cardeck) and its
[protocol notes](https://github.com/shaonialife/cardeck/blob/38a3f2f438d7e48272d3cf42fcecda725f98c5bf/docs/PROTOCOL-NOTES.md)
describe an Android sender and vehicle-specific negotiation. Success on another
head unit does not establish compatibility with this BMW.

[carplay-carwith-plugin](https://github.com/is-hp-is-mad/carplay-carwith-plugin)
is another sender-side reference. A CarPlay receiver project, an aftermarket
head unit or an OEM-integrated Xiaomi feature is not automatically equivalent
to an ordinary, unprivileged Pixel app. Likewise, an adapter requiring wired
USB CarPlay is not automatically compatible with a wireless-only BMW.

## Next real-car run

Only test while parked.

1. Install the locally built experimental APK. If Android reports a signing-key
   mismatch, do not assume an update was installed: back up your settings before
   deciding to uninstall. Uninstalling clears saved settings.
2. With Bluetooth enabled, find the Pixel's **Bluetooth address** in Android
   Settings (search Settings if the menu differs). Enter it in the app's
   **Phone's Bluetooth address** card and save. Do not copy a sample, car,
   iPhone, or Wi-Fi address.
3. Keep any manually configured car Wi-Fi credentials private. They still go
   in the existing DebugActivity fields; they are not embedded in this build.
4. Turn off the competing iPhone connection, start Mirror mode, approve screen
   capture and pair from the car's Apple CarPlay menu. Approve the Wi-Fi request.
5. Save the new app log after at least 30 seconds. Expected progression:
   `identity` -> Wi-Fi joined/bound + interface ->
   `ctrl listener up` -> NSD registration/browse ->
   resolved host **and port** -> native pairing -> session.
6. Record the last completed stage and the actual car screen, plus Android
   version and the head unit's software/version screen. Do not publish a VIN,
   Wi-Fi password or a company-phone sysdiagnose.

If no car service is resolved, a local Bluetooth HCI capture and car-network
discovery evidence are needed to distinguish provisioning policy, identity
mismatch and discovery failure. If resolution succeeds, inspect the native
handshake error instead. Neither outcome, by itself, proves that root or an
Apple vendor ID is necessary.

## Build result

Experimental version **0.3.10** was built locally with the Android SDK/NDK.
`testBoxwDebugUnitTest` and `assembleBoxwDebug` completed successfully; all
38 JVM tests passed, including new identity and connection-status cases.
The native library compiled, but its listener and Android NSD behavior have
not been exercised on a physical phone/car in this investigation.

The APK is `app/build/outputs/apk/boxw/debug/app-boxw-debug.apk`.
This build uses a local debug signing key, so it may not update an APK signed
by the earlier build environment. Tagged GitHub builds can publish an experimental
prerelease using the workflow described in [BUILD.md](BUILD.md).
