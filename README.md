# FluidTouch

**A touchscreen CNC controller for FluidNC-based machines**

FluidTouch provides an intuitive 800×480 touchscreen interface for controlling CNC machines running FluidNC firmware. Built on the Elecrow CrowPanel 7" ESP32-S3 HMI display with hardware-accelerated graphics and a responsive LVGL-based UI.

![Version](https://img.shields.io/badge/version-1.1.0-blue)
![Platform](https://img.shields.io/badge/platform-ESP32--S3-green)
![License](https://img.shields.io/badge/license-MIT-orange)

![FluidTouch Status](./docs/images/status-tab.png)

## ✨ Key Features

- **Real-time Machine Control** - Monitor position, state, feed/spindle rates with live updates from FluidNC
- **Multi-Machine Support** - Store and switch between up to 4 different CNC configurations
- **Intuitive Jogging** - Button-based and analog joystick interfaces with configurable step sizes
- **Touch Probe Operations** - Automated probing with customizable parameters for precise work coordinate setup
- **Macro Support** - Configure and store up to 9 file-based macros per machine
- **File Management** - Browse and manage files from FluidNC SD, FluidNC Flash, and Display SD card
- **Settings Backup & Restore** - Export settings to JSON, auto-import on fresh install, Clear All Settings option
- **Power Management** - Configurable display dimming, sleep, and deep sleep modes for battery operation
- **Terminal** - Execute custom commands and view FluidNC messages
- **Flexible Connectivity** - WiFi (WebSocket), ESP-NOW (no network needed), or wired UART / USB CDC, with automatic status reporting
- **Reduced-Axis Machines** - Turn off unused axes per machine; X-only machines get a single Main tab with saved positions
- **3D Printed Case and Stand** - Print-ready files for an Advance 7" case with room for a large battery, plus a table stand

---

## 🚀 Quick Start

### Option 1: Web Installer (Recommended)

The easiest way to install FluidTouch is using our web-based installer:

1. **Visit:** [FluidTouch Web Installer](https://jeyeager65.github.io/FluidTouch/)
2. **Click:** "Install FluidTouch" button
3. **Connect:** Your ESP32-S3 device via USB-C
4. **Done!** Firmware flashes automatically in 30-60 seconds

**Requirements:** Chrome, Edge, or Opera browser (Web Serial API support)

### Option 2: Pre-built Binaries

Download the latest firmware from [Releases](https://github.com/jeyeager65/FluidTouch/releases) and flash using:
- [esptool.py](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/index.html): `esptool.py --chip esp32s3 --port COM6 write_flash 0x10000 firmware.bin`

### Option 3: Build from Source

Refer to the **[Development Guide](./docs/development.md)** for additional instructions.

---

## 🖥️ Compatible Hardware

**Elecrow CrowPanel 7" Advance ESP32-S3 HMI Display** ⭐ *Recommended*
- ESP32-S3-WROOM-1-N16R8 (16MB Flash + 8MB PSRAM)
- 800×480 IPS RGB LCD (superior image quality)
- GT911 Capacitive Touch
- I2C Backlight Control (STC8H1K28)
- Internal battery connector (JST PH 2.0mm 2-pin)
- Optional acrylic case with battery compartment (supports ~1200mAh LiPo batteries), or a [3D printed case](./hardware/case/) with room for much larger batteries, plus a matching [table stand](./hardware/stand/)
- ESP32-S3 Advance boards only. The ESP32-P4 Advance panels are a separate build (below)
- **Hardware Versions 1.2 through 1.5 Supported**
  - **All versions:** DIP switches S0 and S1 must both be set to position 1
  - **Version 1.2:** ⚠️ Untested and may no longer be supported in a future release - use v1.2 firmware from web installer
  - **Versions 1.3, 1.4 and 1.5:** Fully tested and recommended. They use the same firmware: v1.4 only changed the boot/reset buttons and v1.5 only changed the silkscreen
  - **Case Note:** When using acrylic case, install 6mm M3 screws in bottom mounting inserts to prevent accidental reset button presses
- [Buy on Elecrow ↗](https://www.awin1.com/cread.php?awinmid=82721&awinaffid=2663106&ued=https%3A%2F%2Fwww.elecrow.com%2Fcrowpanel-advance-7-0-hmi-esp32-ai-display-800x480-artificial-intelligent-ips-touch-screen-support-meshtastic-and-arduino-lvgl-micropython.html) *(affiliate link)*

**Elecrow CrowPanel 7" Basic ESP32-S3 HMI Display**
- ESP32-S3-WROOM-1-N4R8 (4MB Flash + 8MB PSRAM)
- 800×480 TN RGB TFT LCD
- GT911 Capacitive Touch
- PWM Backlight Control
- External battery connector
- [Buy on Elecrow ↗](https://www.awin1.com/cread.php?awinmid=82721&awinaffid=2663106&ued=https%3A%2F%2Fwww.elecrow.com%2Fesp32-display-7-inch-hmi-display-rgb-tft-lcd-touch-screen-support-lvgl.html) *(affiliate link)*

**Elecrow CrowPanel Advance 7" and 10.1" ESP32-P4**
- ESP32-P4 plus an onboard ESP32-C6-MINI-1 for Wi-Fi 6 (the P4 has no radio of its own)
- 1024×600 IPS, EK79007 over MIPI-DSI, GT911 touch, 16 MB flash, 32 MB PSRAM
- Same FluidNC features as the S3 builds (jog, files, macros, probing, A-axis, status). The 800×480 layout is scaled up so Pause and Stop stay large
- Wi-Fi WebSocket (through the C6) and wired UART. ESP-NOW and USB CDC are not offered on these boards
- Build environments: `elecrow-crowpanel-7-p4` and `elecrow-crowpanel-101-p4` for rev v1.x silicon (360 MHz). Rev 3 boards use the `-p4-r3` environments. See [ESP32-P4 boards](#esp32-p4-boards)

---

## 📖 Documentation

Detailed documentation is available in the [`docs/`](./docs/) folder:

- **[User Interface Guide](./docs/ui-guide.md)** - Complete UI walkthrough with screenshots
- **[Usage Instructions](./docs/usage.md)** - Operating instructions and workflows
- **[Configuration](./docs/configuration.md)** - WiFi setup, machine configuration, and settings
- **[Development Guide](./docs/development.md)** - Building, debugging, and contributing
- **[Desktop Simulator](./sim/README.md)** - Run and develop the UI on your PC, connected to a real FluidNC controller
- **[3D Printed Case](./hardware/case/README.md)** and **[Stand](./hardware/stand/README.md)** - Print files, hardware list and assembly for the Advance display

---

## 🔧 First-Time Setup

1. Power on the device
2. On the "Select Machine" screen, click the Edit button.
3. Click the "Add" button to add a new machine:
   - Name
   - Connection: WiFi, ESP-NOW, UART or USB CDC (UART is Advance only). See the [Configuration Guide](./docs/configuration.md#connection-types) for ESP-NOW pairing, wiring and the FluidNC settings each one needs.
   - For WiFi:
     - WiFi SSID and Password (machine-specific)
     - FluidNC IP address or hostname (e.g. 192.168.0.1 or fluidnc.local)
     - WebSocket port (default: 80)
       - Port 80 is used by FluidNC v4.0+
       - Port 81 is used by WebUI v2 (FluidNC v3.x)
       - Port 82 is used by WebUI v3 (FluidNC v3.x) - only allows one connection at a time but will switch cleanly between connections
4. Click the "Save" button.
5. Click the "Done" button.
6. Click on the created machine.

---

## ESP32-P4 boards

The CrowPanel Advance **7" ESP32-P4** and **10.1" ESP32-P4** are 1024×600 EK79007 MIPI-DSI panels with a GT911 touch controller. Wi-Fi is the onboard ESP32-C6, reached over SDIO (esp-hosted). The two sizes share Elecrow's V1.2 pin map and timing; the build environments differ so the firmware can be identified.

A rev v1.3 10.1" board runs `elecrow-crowpanel-101-p4`. Touch coordinates and Wi-Fi (scan, then an association to an access point) are confirmed on that panel. UART1 to FluidNC is still open. The diagnostic console below is on the CH340 port.

### Which chip revision

`esptool.py --chip esp32p4 chip_id` prints the revision, for example `Chip is ESP32-P4 (revision v1.3)`. A rev v1.x image is illegal on a rev 3 chip and the other way around: a rev 3 image boot-loops on v1.3 with `Illegal instruction` at the second-stage bootloader.

| esptool revision | 7" environment | 10.1" environment | CPU |
| --- | --- | --- | --- |
| v1.x (including v1.3) | `elecrow-crowpanel-7-p4` | `elecrow-crowpanel-101-p4` | 360 MHz |
| v3.x | `elecrow-crowpanel-7-p4-r3` | `elecrow-crowpanel-101-p4-r3` | 400 MHz |

Rev v1.x silicon cannot run at 400 MHz. The supported clocks are 360 MHz and 180 MHz. The v1.x environments set `f_cpu` to 360 MHz and use the `esp32-p4-evboard` package (pre-rev3). The `-p4-r3` environments use `esp32-p4_r3-evboard` at 400 MHz.

### Build and flash

Same PlatformIO toolchain as the ESP32-S3 builds (`pioarduino` 55.03.312-1). The P4 environments do not set `custom_sdkconfig`. A framework rebuild replaces esp-hosted and esp_wifi_remote, and those rebuilt libraries fail `esp_wifi_init()` with `ESP_ERR_INVALID_ARG` (hosted stays down, a scan returns `n=-2`). The prebuilt libraries connect: on the rev v1.3 10.1" board that image joined an access point at RSSI -42, and the credentials survived reset.

The prebuilt library still uses the EV-board SDIO pins (D0–D3 on GPIO 14–17, reset on GPIO 54). `setup()` calls `WiFi.setPins(18, 19, 17, 16, 15, 14, 54)` and pulses the C6 enable, GPIO 32, active low. The S3 environments keep `CONFIG_SPIRAM_XIP_FROM_PSRAM` so the RGB panel DMA is not starved by flash fetches.

```bash
# Owner's CrowPanel Advance 10.1" with revision v1.3
pio run -e elecrow-crowpanel-101-p4 -t upload

# 7" rev v1.x
pio run -e elecrow-crowpanel-7-p4 -t upload

# Rev 3 only
pio run -e elecrow-crowpanel-7-p4-r3 -t upload
pio run -e elecrow-crowpanel-101-p4-r3 -t upload
```

Hold BOOT if the ROM download mode does not start. A manual flash uses `esptool.py --chip esp32p4`. Use the offsets PlatformIO prints for the bootloader, partition table and `firmware.bin`. The web installer is still the ESP32-S3 installer and does not flash these boards.

The C6 must already be running Elecrow's esp-hosted slave firmware (the factory image). This project does not flash the C6. If Wi-Fi never starts, the slave image does not match this host.

### Diagnostic console

The CH340 USB-UART is UART0 at 115200. That is the port used to flash the board (COM9 in the bench notes). `Serial` is this UART. The native USB port is not the console.

Every reply line starts with `DIAG: ` so a script can parse it. The console is line-based and non-blocking. It runs beside LVGL and does not send FluidNC commands. `click`, `tap`, `press`, `release` and `swipe` inject pointer events into the LVGL input device, so they press on-screen buttons and nothing else. Motion still follows the safe-Z rule inside the UI: the console never emits a jog or probe command of its own.

On the ESP32-S3 builds the same console is compiled only when `-DENABLE_DIAG_CONSOLE=1` is set. It stays silent if a saved machine uses UART0, because that UART is the FluidNC link on the S3.

At boot the firmware prints a banner and one `DIAG: PASS` or `DIAG: FAIL` line per subsystem, then `DIAG: ready`.

| Command | What it prints or does |
| --- | --- |
| `help` | Command list |
| `info` | Chip model and revision, CPU MHz, flash size, PSRAM size and free, internal heap free, uptime, firmware version, git hash, LVGL resolution |
| `status` | Init result for the DSI panel, backlight, GT911 (product id read over I2C), LVGL, Wi-Fi / esp-hosted (C6 firmware version when the link is up), FluidNC UART1, SD |
| `i2cscan` | Addresses that ACK on the touch bus (SDA 45, SCL 46) |
| `touch` | Raw GT911 point count and coordinates, plus the product id |
| `tap x y` | Short press at that pixel |
| `press x y` | Press and hold until `release` |
| `release` | Release the held pointer |
| `swipe x1 y1 x2 y2 ms` | Drag from one point to the other over `ms` milliseconds |
| `screen` | Current tab name, then each visible clickable widget as `id`, label text and screen coordinates |
| `click <label-or-id>` | Find a visible clickable widget by label (substring) or pointer id and tap its center |
| `bl <0-100>` | Backlight level |
| `perf` | LVGL flush count, last flush size and time, recent frames per second |
| `wifi` | Link status, IP and RSSI, plus the esp-hosted slave version when the C6 has enumerated |
| `machines` | Configured slots. The password is not printed, only its length |
| `wifiset <slot> <ssid> <password>` | Store Wi-Fi credentials in an existing slot. The reply does not include the password |
| `wifiscan` | Hosted SDIO pins, then the number of access points found |
| `wifitest <slot>` | Join using the slot's saved credentials and report IP and RSSI |
| `uart` | Whether UART1 is open, bytes received and sent, last FluidNC status line (`<...>`) |
| `log on` / `log off` | Application and ESP-IDF log lines. `DIAG:` lines keep printing |
| `rot` | Stored display rotation in degrees (`display_rot` × 90) |
| `rot 0` / `rot 180` | Store 0 or 2 in `ft_system`. Takes effect on the next boot |
| `pm` | Power state, dim/off/deep timeouts, idle seconds, backlight |
| `pm test <dim_s> <off_s>` | Temporary timeouts, RAM only. A reboot restores the saved ones |
| `panelwifi` | Saved station SSID, the network currently joined, and the IP. The password is not printed |
| `panelwifi <ssid> <password>` | Save station credentials for the web log and join that network. Does not change a UART machine into a Wi-Fi machine. The reply does not include the password |
| `panelwifi clear` | Forget the saved station override |
| `webpass` | Length of the web login password. 0 means the pages are open |
| `webpass <password>` | Set the web login. The reply does not include the password |
| `webpass clear` | Remove the web login |
| `reboot` | Reply, flush, wait 200 ms, then restart |
| `factoryreset` | Clear machine and system preferences, then restart |

### Web log and firmware update

When the panel is on Wi-Fi it serves two pages. On the ESP32-P4 builds they are on port 80. The ESP32-S3 builds already use port 80 for the screenshot server, so these pages are on port 8080 there. The About tab shows both URLs and a QR code for the log.

| Page | What it does |
| --- | --- |
| `http://<ip>/logs` | Live debug log. A new browser gets the last 24 KB kept in PSRAM. Auto-scroll and Clear. The same bytes still go out the debug UART |
| `http://<ip>/update` | Upload `firmware.bin` (not `firmware.factory.bin`) into the other OTA slot, then reboot |

The log is whatever the firmware writes to the debug serial (`LOG_*`, `Serial`, and ESP-IDF `ESP_LOGx`), plus each line and the rx/tx counters while a UART machine is still connecting. The mirror is a ring buffer. A slow or absent browser does not stall LVGL, touch, or FluidNC. The HTTP task runs on the other core.

The log page can send diagnostic-console commands. `tap`, `click`, `press`, `release`, `swipe`, `factoryreset`, `wifiset` and `wifitest` are refused there. Nothing on the page writes to FluidNC.

The panel joins Wi-Fi at boot, including while it is sitting on Select Machine. It uses the station saved with `panelwifi`, or else the first saved slot that has an SSID, and it keeps auto-reconnect on. That join does not select a machine and does not open a FluidNC connection. Opening a Wi-Fi machine later reuses the station when the SSID is the same. With no SSID stored anywhere, set one over the console (`panelwifi ShopAP secret`) before the panel leaves the bench. The password is not echoed.

Each boot writes `reset reason=` into the serial log and the `/logs` ring. `info` includes `last_reset` and `uptime_ms`. A panic, watchdog, or brownout is also stored in RTC memory and NVS, and `info` reports it as `last_panic` after the next reboot.

The web password lives in the `ft_system` namespace (`web_pw`). It is empty by default, which means the pages are open. Set it from the log page or with `webpass`. The browser asks for a login; the user name can be anything and the password is the saved one. `webpass clear`, or an empty password on the page, opens the pages again.

The P4 and 16 MB S3 environments already use `default_16MB.csv`, which has `ota_0` and `ota_1` (6.25 MB each). The app is about 2.2 MB, so it fits. The 4 MB Basic environment has a single app slot, and its update page says so. No partition table change is required. A normal USB upload writes the bootloader, partition table, otadata and the app. It does not erase NVS at `0x9000`, so saved machines and the web password survive. Later updates from `/update` only write the inactive app slot. Upload `firmware.bin` while the machine is not in Run, Jog, or Hold. The page shows upload percent and the panel's success or failure text, then reboots.

### Wired UART (preferred)

FluidNC uses **UART1** on the **HY2.0-4P Crowtail UART** connector. Logic is **3.3 V**. Cross TX and RX. Do not tie the connector's power pin to 5 V. Debug stays on the CH340 UART0 port at 115200 and is not muted when UART1 is connected.

| CrowPanel P4 | MKS TinyBee |
| --- | --- |
| TX GPIO47 | RX GPIO16 |
| RX GPIO48 | TX GPIO17 |
| GND | GND |

FluidTouch's UART baud default is 1000000. On the TinyBee, FluidNC v4.1.1:

```yaml
uart1:
  txd_pin: gpio.17   # to the panel RX (GPIO48)
  rxd_pin: gpio.16   # from the panel TX (GPIO47)
  baud: 1000000
  mode: 8N1

uart_channel1:
  uart_num: 1
  report_interval_ms: 75
```

Pins are `UART1_EXTRA_GPIO_TXD` 47 and `UART1_EXTRA_GPIO_RXD` 48 from Elecrow's V1.2 Lesson04 `board_config.h`, which is the same file in the 7" and 10.1" example repos. V2.0 of the panel changes the audio codec and RTC; a UART pin table for V2.0 was not in the published examples. Check the silkscreen on a V2.0 board before wiring it.

### Display, touch and backlight

From Elecrow Lesson07 `board_config.h` (identical hash in the 7" and 10.1" V1.2 trees):

| Signal | GPIO |
| --- | --- |
| LCD reset | 41 |
| Backlight PWM, 30 kHz, active high | 31 |
| Touch SDA / SCL | 45 / 46 |
| Touch reset / INT | 40 / 42 |
| GT911 address | 0x5D (INT held low during reset) |

DPI timing is Elecrow's: 51 MHz, hsync 70/160/160, vsync 10/23/21. MIPI data and clock are dedicated package pins, not GPIO-matrix pins. The MIPI PHY LDO is channel 3 at 2.5 V, which is what Espressif's P4 DSI examples use.

The 800×480 screens are scaled into the 1024×600 content area (`ui_x` / `ui_y`). On the S3 builds those helpers are identity, so the existing layout does not move. Pause and Stop scale with the rest of the controls.

### What these builds do not do

- **ESP-NOW** is hidden. esp-hosted does not expose the ESP-NOW API on the C6.
- **USB CDC** is hidden. On the P4 the CH340 UART0 port is the debug console. The S3 "USB CDC" mode talks to that board's USB serial chip, which is a different connection.
- **SD / TF upload** is disabled. The slot is on the board, but the published V1.2 lessons do not give a pin map, and guessed pins are not driven.
- **Screenshots** are disabled. There is no LovyanGFX framebuffer read on the DPI panel.
- **Display rotation** is 0° or 180°. The MIPI timing is unchanged. The flush mirrors pixels, and the GT911 points are mirrored to match. A change is stored in `ft_system` / `display_rot` and applied on the next boot.
- The S3 XIP-from-PSRAM option is not set. PSRAM on these boards is HEX.

### Check on the bench

1. Backlight comes up and the UI fills 1024×600 without a clipped Pause or Stop.
2. Touch lines up in all four corners, including the tab bar.
3. Wi-Fi joins and the WebSocket status stream moves.
4. UART1 at 1000000 baud shows status from FluidNC. `uart` on the CH340 console reports bytes and the last `<...>` line. The same console still answers `info` and `status`.

---

## 🤝 Contributing

Contributions are welcome! Please read our [Development Guide](./docs/development.md) for:
- Code architecture and design patterns
- Building and testing
- Submitting pull requests

---

## 💙 Support Development

This project is provided free and open-source. Product links use affiliate codes that help offset development costs at no extra cost to you. Your support is appreciated but never required.

---

## 📝 License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.

---

## 🙏 Acknowledgments

- **[FluidNC](https://github.com/bdring/FluidNC)** - CNC control firmware
- **[LVGL](https://lvgl.io/)** - Embedded graphics library
- **[LovyanGFX](https://github.com/lovyan03/LovyanGFX)** - Hardware-accelerated display driver

---

## 📧 Support

- **Issues:** [GitHub Issues](https://github.com/jeyeager65/FluidTouch/issues)
