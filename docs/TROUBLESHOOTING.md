# Troubleshooting

Always start with the in-app **Logs** card: it shows which step failed. Save/share the log before retrying.

| Step that fails | Typical cause | Fix |
|---|---|---|
| **Bluetooth** – car doesn't find the phone | Phone not discoverable, or pairing started from the phone | Press **Start** in the app first, then start pairing **from iDrive** as *Apple CarPlay* |
| **Bluetooth** – pairing drops on Samsung/Xiaomi/Huawei/Honor | Battery / background limits | Disable battery optimisation, allow background activity, retry |
| **Car Wi-Fi** – no dialog / timeout | Dialog not confirmed in ~25 s, or Wi-Fi off | Keep Wi-Fi on, tap **Connect** quickly |
| **Start** asks for a Bluetooth address | Android hides the phone's address from apps | Save this phone's actual Bluetooth address in the app; no model-specific or sample fallback is used |
| **Car Wi-Fi joined**, no CarPlay service | Identity, provisioning, advertisement or discovery failure; not necessarily an Apple-vendor gate | Check the address, network/interface and listener/NSD log entries; see [the investigation](CARPLAY-EVIDENCE.md) |
| **CarPlay** – connects, then black screen | iDrive 7 expects a different session detail than iDrive 6 | Save logs → open an issue with the log and your iDrive software version |
| **Playing** but touch doesn't work (Mirror) | Accessibility service not enabled | *Settings → Accessibility → BimmerBridge* → on |
| Android Auto doesn't appear | Head unit server not running, or no valid certificate | Restart the head unit server in Android Auto developer settings; check the certificate card |
| Video stutters | Bluetooth discoverable during drive | The app turns it off once paired; don't re-enable |
| No call audio in car | By design: calls stay on the phone | Pair the phone additionally as Bluetooth hands-free in iDrive |

## Useful info for a bug report
- Phone model + Android version
- iDrive software version (iDrive → Settings → General → Software update)
- App version + git commit (shown in the app)
- The saved log
