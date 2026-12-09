# esp32-tci-server

**A pocket TCI server for your transceiver.** A LILYGO T-Display-S3 plugs into the USB port of an
**Icom IC-7300** and publishes it on Wi-Fi as a [TCI](spec/) server (Expert Electronics protocol,
WebSocket on port `40001`). Any TCI client can then follow and tune the radio — for example the
[Nest VFO](https://github.com/fredzo/nest-vfo), a rooted Google Nest thermostat turned into a VFO knob.

[![Video: Nest VFO and ESP32 TCI server](https://img.youtube.com/vi/DkWFR3A6V00/hqdefault.jpg)](https://youtu.be/DkWFR3A6V00)

IC-7300 ──USB (CI-V)──► T-Display-S3 ──Wi-Fi / TCI──►
[Nest VFO](https://github.com/fredzo/nest-vfo), logging software, SDR apps...

No radio on hand? The firmware falls back to a built-in **simulator** (3.632 MHz LSB, live S-meter),
so the whole chain can be developed and demonstrated on a desk.

## Features

- **TCI 2.1 server**: frequency (read/write), mode, RX/TX state and `rx_sensors` S-meter streaming.
  Extensions for the [Nest VFO](https://github.com/fredzo/nest-vfo), sent on
  change: `device`, `rig_vfo`, `rig_filter`, `rig_tuner`,
  `rig_squelch`, `drive`, `split_enable`; and `rig_tx_meters` (Po, SWR, ALC, COMP, Id) while
  transmitting, once a client sends `tx_sensors_enable:true,<ms>;`.
- **IC-7300 Mk1 over USB CI-V** (factory settings: address `94h`, transceive ON), auto-detected
  when plugged in:
  model ID, VFO frequency, mode, filter width, RX/TX, tuner, S-meter, squelch, RF power, split,
  Po, SWR, ALC, compression and drain current.
  Everything is **read-only except the frequency** — the firmware never keys the transmitter.
- **Anti-aliased display** (Roboto Mono) with the same look as the
  [Nest VFO](https://github.com/fredzo/nest-vfo): big frequency,
  waterfall-colored S-meter with LED-style fall-back and a 5 s violet peak hold.
- **Status header** with icons: USB (PC / radio), Wi-Fi strength, battery level and external power.
- **Four pages**, cycled with a short press on the **BOOT** button. On MAIN, the display switches
  to TX METERS while transmitting and back to MAIN afterwards (other pages are left alone).
- **Simulator TX**: in simulator mode, hold **BOOT** (≥ 0.6 s) to simulate transmission with live
  TX meters until release. With a real radio, a long press only changes page.

| Page          | Content                                                                  |
|---------------|--------------------------------------------------------------------------|
| **MAIN**      | Mode, filter, band, RX/TX, frequency, S-meter + peak, TCI status and IP   |
| **RIG**       | Model, CI-V ID, VFO, frequency, mode, filter, RX/TX, tuner, squelch, RF power, split, link |
| **TX METERS** | Po, SWR, ALC, compression and drain current bars (live while transmitting)|
| **SYSTEM**    | Wi-Fi SSID/RSSI, IP, TCI clients, USB mode + VID:PID, app state, battery, firmware, uptime, heap |

| MAIN | RIG |
|------|-----|
| ![MAIN page](docs/screenshots/main.png) | ![RIG page](docs/screenshots/rig.png) |
| **TX METERS** | **SYSTEM** |
| ![TX METERS page](docs/screenshots/tx-meters.png) | ![SYSTEM page](docs/screenshots/system.png) |

*Captured in simulator mode with the screenshot endpoint (TX METERS while holding BOOT).*

- **Screenshot endpoint**: `GET http://<ip>:40001/screenshot` returns the current screen as a
  320×170 BMP; add `?page=0..3` (MAIN, RIG, TX METERS, SYSTEM) to switch page first, e.g.
  `curl -o main.bmp "http://192.168.0.77:40001/screenshot?page=0"`.

## Hardware

- [LILYGO T-Display-S3](https://github.com/Xinyuan-LilyGO/T-Display-S3) (ESP32-S3, 1.9" 320×170 ST7789).
- Optional 1-cell LiPo on the board's battery connector.
- To connect the radio: a **USB-C OTG adapter with power injection**. The T-Display-S3 does not
  supply VBUS in host mode.
- Icom IC-7300 (Mk1) with its USB-B port (built-in CP2102 bridge).

## Build and flash

Requires [PlatformIO](https://platformio.org/) (ESP-IDF 5.5 framework, installed automatically).

```powershell
# Wi-Fi for development (git-ignored file)
@'
#pragma once
namespace ets::dev_wifi {
inline constexpr const char* kSsid = "my-network";
inline constexpr const char* kPassword = "my-password";
}
'@ | Set-Content src/config/DevWifiSecrets.hpp

pio run -e lilygo-t-display-s3                                # build
pio run -e lilygo-t-display-s3 -t upload --upload-port COM5   # flash
pio device monitor -p COM5                                    # logs
pio test -e native                                            # host unit tests
```

Project options (TCI port, TX safety limits, simulator, network log) live in `menuconfig` under
**esp32-tci-server** (`pio run -t menuconfig`).

The fonts and icons are pre-rendered into `src/display/AssetData.cpp`. To regenerate them
(needs Pillow): `python tools/gen_assets.py`.

## How the USB port is shared

At boot the firmware looks at the USB-C port:

| Plugged into a **PC**                     | Plugged into the **radio** (or nothing)               |
|-------------------------------------------|-------------------------------------------------------|
| USB device mode: serial console + flashing | USB host mode: waits for the IC-7300's CP210x bridge |
| Simulator drives TCI                      | IC-7300 drives TCI; simulator when unplugged          |
| Header shows a cyan **PC** icon           | **USB** icon: grey idle, amber device, green radio    |

In host mode the console is off, so **to reflash, hold BOOT and press RST** (download mode),
then upload as usual.

## Testing strategy

The PC and the radio cannot share the single USB port, so testing is split in layers:

1. **Host unit tests** (`pio test -e native`): CI-V codec (BCD, frame parser, meter calibration)
   and the full IC-7300 driver against a fake radio (probe, polling, transceive frames, TX meters,
   link loss, read-only guarantee). No hardware needed.
2. **Desk test with a PC** — board on USB: the simulator runs and the console stays available.
   Check the pages, the [Nest VFO](https://github.com/fredzo/nest-vfo)
   (frequency both ways, S-meter) and the logs.
3. **Radio test on battery** — charge the LiPo, unplug the PC, then connect the radio through the
   powered OTG adapter. Without a console, diagnose on the device:
   - header **USB** icon turns green and the title shows `IC-7300`;
   - **SYSTEM** page: `USB HOST 10C4:EA60`, state `radio connected`;
   - turn the IC-7300 dial: the frequency follows on the display and on the Nest; turn the Nest:
     the radio follows;
   - key the radio manually (into a dummy load): **TX METERS** shows Po/SWR/ALC/COMP/Id.
   Unplugging the radio falls back to the simulator.
   For a full log without a console, enable the **network log** (disabled by default): set
   `CONFIG_ETS_NETLOG=y` in `menuconfig` (*Broadcast the log over Wi-Fi*) or in
   `sdkconfig.defaults`, rebuild and flash. Every log line, plus a hex trace of the first CI-V
   exchanges after each probe, is then broadcast on UDP port 40002: run `python tools/netlog.py`
   on a PC of the same network (allow inbound UDP 40002 in its firewall). An unanswered probe is
   retried every 3 s.
4. **Optional CI-V bench without the radio**: a CP2102 USB-serial adapter on the OTG port, looped
   to a PC running a small CI-V responder script, exercises the real USB host path.

IC-7300 menu tips (SET > Connectors > CI-V): **CI-V Address = 94h**, **CI-V USB Baud Rate = Auto**
or **115200**, **CI-V USB Port = Unlink from [REMOTE]**, **CI-V Transceive = ON**,
and leave **USB SEND / USB Keying** set to **OFF** (the firmware forces DTR/RTS low anyway).

## Known limitations

- The IC-7300 Mk1 does not report which VFO (A/B) is active over CI-V; the VFO field shows `-`.
- Mode, PTT and other settings are read-only by design; only the frequency can be set over TCI.
- USB hubs are not supported: connect the radio directly.

## Project layout

```
src/app/        state machine, rig worker, shared state store, controller
src/rig/        driver interface, registry, simulator, IC-7300 CI-V driver
src/usb/        USB host manager, CP210x transport
src/tci/        TCI WebSocket server and protocol
src/display/    ST7789 panel, canvas, fonts/icons, pages
src/network/    Wi-Fi station
src/power/      battery monitor
test/           host unit tests (Unity)
spec/           TCI protocol specification
```

See [CONTEXT.md](CONTEXT.md) for the requirements and architecture, and
[THIRD_PARTY_NOTICES](THIRD_PARTY_NOTICES) for licenses (Roboto Mono is under the SIL OFL 1.1).
