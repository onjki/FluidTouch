# FluidTouch Configuration Guide

> Detailed configuration options and settings

## Table of Contents

- [Machine Configuration](#machine-configuration)
- [Connection Types](#connection-types)
- [Jog Settings](#jog-settings)
- [Probe Settings](#probe-settings)
- [Preferences Storage](#preferences-storage)

---

## Machine Configuration

### Adding a Machine

**Machine Selection Screen → Edit → Add Machine**

1. **Name:** Descriptive name (e.g., "CNC Router", "Pen Plotter")
   - Up to 32 characters
   - Used for identification in status bar

2. **Connection:** How FluidTouch talks to FluidNC. The editor shows only the fields the selected type uses. See [Connection Types](#connection-types) for each one's settings and FluidNC setup.
   - **WiFi** - over your WiFi network
   - **ESP-NOW** - a direct radio link, no WiFi network needed (FluidNC v4.1.0 or later)
   - **UART** - wired, through the display's UART0 header (Advance only; the Basic has no 5 V UART-IN header)
   - **USB CDC** - wired, through the display's USB-C jack to FluidNC's USB host port

3. **Load this machine at startup:** Skips the machine list at power-on and connects straight to this machine
   - Turning it on and saving turns off the machine selection screen (Settings → General → Machine Selection → Show)
   - On by default for new UART and USB CDC machines, which usually have the display to themselves
   - With the machine selection screen turned off, FluidTouch loads the last machine used

### Editing a Machine

**Machine Selection Screen → Edit**

1. Select machine in list
2. Tap **Edit** button
3. Modify any settings
4. Tap **Save**
5. Click **Done** to return to Machine Selection Screen

### Deleting a Machine

1. Select machine in list
2. Tap **Delete** button
3. Confirm deletion
4. Machine removed from storage

### Reordering Machines

Use **Up/Down** buttons to:
- Move frequently used machines to top
- Organize by usage or location
- Group similar machines together

### Machine Storage

- Maximum: 4 machines
- Stored in ESP32 NVS (non-volatile storage)
- Survives power cycles and firmware updates
- Macros are configurable after connection

---

## Connection Types

### WiFi

FluidTouch joins your WiFi network and connects to FluidNC's WebSocket.

1. **WiFi SSID:** Network name (case sensitive)
2. **Password:** WiFi password
3. **FluidNC URL:** FluidNC network address
   - IP address format: `192.168.1.100`
   - Hostname format: `fluidnc.local` (mDNS)
4. **Port:** WebSocket port number
   - Default: `80`
   - Port 80 is used by FluidNC v4.0+
   - Port 81 is used by WebUI v2 (FluidNC v3.x)
   - Port 82 is used by WebUI v3 (FluidNC v3.x) - only allows one connection at a time but will switch cleanly between connections

### ESP-NOW

A direct radio link between the display and FluidNC, so no WiFi network or router is needed. Requires FluidNC **v4.1.0 or later**. FluidNC's WiFi doesn't need to be set up: if it's off, FluidNC turns the radio on for ESP-NOW by itself.

**Pairing:**
1. Choose **ESP-NOW** as the connection type. The network fields are replaced by a pairing panel.
2. Tap **Pair**. FluidTouch searches for FluidNC on each WiFi channel.
3. Within 60 seconds, run `$espnow/pair` on FluidNC, from its WebUI or another terminal.
4. When the panel shows **Paired with** FluidNC's hostname, tap **Save**.

**Notes:**
- Machine cards show the paired FluidNC hostname, or "Not paired".
- If FluidNC moves to another WiFi channel, FluidTouch finds it again and updates the pairing.
- Pair again if FluidNC was unpaired or switched between AP and STA WiFi mode.
- File upload isn't available over ESP-NOW.

### UART

A wired serial connection through the Advance's **UART0 header** (TX=GPIO43, RX=GPIO44). The header also supplies the display's 5 V power, so one cable can both power the display and carry data.

**FluidTouch settings:**
- **Baud Rate:** Must match the `baud:` of the FluidNC UART it's wired to (default `1000000`)

**Wiring:**
- Display TX → FluidNC RX, and display RX → FluidNC TX (crossed)
- 5 V and GND from the controller to the header
- **Unplug the display's USB-C cable** while connected over UART. The header shares UART0 with the display's USB-C serial chip, and FluidTouch turns off its debug console in this mode.

**FluidNC configuration:** Add a UART for the display and a UART channel that uses it. Use the UART pins of your controller's expansion port (see its documentation). This example is for the Doberman S3:

```yaml
uart2:
  txd_pin: gpio.0    # to the display's RX (GPIO44)
  rxd_pin: gpio.35   # from the display's TX (GPIO43)
  baud: 1000000
  mode: 8N1

uart_channel2:
  uart_num: 2
  report_interval_ms: 75
```

**Notes:**
- FluidNC **v4.1.1 or later** is recommended. With `report_interval_ms` set, it repeats its startup message until the display answers, so FluidTouch re-syncs when FluidNC restarts or both power up together.
- Files on the display's SD card can be uploaded to FluidNC's SD card or flash over XModem. The destination folder must already exist; FluidNC can't create folders over this connection, so create the default `/fluidtouch/uploads/` folder once from FluidNC's WebUI.
- Turning on **Load this machine at startup** is recommended, so the display connects as soon as it's powered.
- If FluidNC stops answering (cable unplugged, FluidNC restarted), FluidTouch shows OFFLINE within about 35 seconds and reconnects by itself when FluidNC answers again. To reconnect at once, tap the machine name in the status bar and choose **Reconnect**.

### UART on the CrowPanel ESP32-P4

The 7" and 10.1" P4 panels use a different connector from the S3 Advance. Debug is the CH340 USB-UART (UART0, 115200), the same port used to flash the board. The FluidNC link is **UART1** on the **HY2.0-4P Crowtail UART** connector (3.3 V). Cross TX and RX. Do not connect the panel's 5 V pin to a 5 V UART. A rev v1.3 board needs `elecrow-crowpanel-101-p4` (10.1") or `elecrow-crowpanel-7-p4` (7"), at 360 MHz. Rev 3 boards use the `-p4-r3` environments. `esptool.py --chip esp32p4 chip_id` prints the revision.

| CrowPanel P4 | MKS TinyBee (FluidNC uart1) |
| --- | --- |
| TX GPIO47 | RX GPIO16 |
| RX GPIO48 | TX GPIO17 |
| GND | GND |

```yaml
uart1:
  txd_pin: gpio.17   # to the panel's RX (GPIO48)
  rxd_pin: gpio.16   # from the panel's TX (GPIO47)
  baud: 1000000
  mode: 8N1

uart_channel1:
  uart_num: 1
  report_interval_ms: 75
```

Pin numbers are from Elecrow's V1.2 Lesson04 `board_config.h` (`UART1_EXTRA_GPIO_TXD` 47, `UART1_EXTRA_GPIO_RXD` 48). The same file is published for the 7" and the 10.1". V2.0 of the board changes the audio codec and RTC; a UART pin table for V2.0 was not in the published examples, so confirm the silkscreen before wiring a V2.0 panel. ESP-NOW is not available: Wi-Fi is the onboard C6 through esp-hosted. The TF card slot's pinout is not in those examples, so SD upload is disabled.

### USB CDC

A wired connection from the display's USB-C jack to FluidNC's USB host port (ESP32-S3 controllers). FluidNC talks to the display's on-board USB serial chip (CH340).

> ⚠️ **Requires a FluidNC release newer than v4.1.1.** FluidNC v4.1.1 and earlier can attach to the display's USB serial chip with the wrong driver, so the connection doesn't work reliably. The fix ([bdring/FluidNC#1875](https://github.com/bdring/FluidNC/pull/1875)) is merged but not yet in a FluidNC release. Until then, USB CDC needs a FluidNC build from its main branch.

**FluidTouch settings:**
- **Baud Rate:** Must match FluidNC's `usb_host: baud:` setting (default `115200`, the same as FluidNC's own default). FluidNC uses it to set the display's USB serial chip, so a mismatch means no communication, even though it's a USB connection.
  - **`500000` is recommended** for faster uploads (about 32 KB/s in testing, versus at most about 11 KB/s at 115200). Set it on both sides.
  - Higher rates such as 1000000 lose data between the display and FluidNC, so uploads slow down or fail.

**FluidNC configuration:**

```yaml
uart3:
  usb_host:
    baud: 500000

uart_channel3:
  uart_num: 3
  report_interval_ms: 0
```

**Notes:**
- `report_interval_ms` can be `0`: FluidTouch turns on status reports itself. A non-zero value also works, and makes FluidNC repeat its startup message until the display answers, which helps FluidTouch re-sync after FluidNC restarts.
- Files on the display's SD card can be uploaded to FluidNC's SD card or flash over XModem. The destination folder must already exist; FluidNC can't create folders over this connection, so create the default `/fluidtouch/uploads/` folder once from FluidNC's WebUI.
- Turning on **Load this machine at startup** is recommended, so the display connects as soon as it's powered.
- If FluidNC stops answering (cable unplugged, FluidNC restarted), FluidTouch shows OFFLINE within about 35 seconds and reconnects by itself when FluidNC answers again. To reconnect at once, tap the machine name in the status bar and choose **Reconnect**.

---

## Jog Settings

**Settings → Jog**

Configure default jogging behavior:

### XY Max Feed Rate

- **Range:** 1-10000 mm/min
- **Default:** 3000 mm/min
- **Usage:**
  - Maximum speed for XY jogging
  - Used by joystick (0-100% scaling)
  - Used by jog buttons with selected step size
  
### Z Max Feed Rate

- **Range:** 1-5000 mm/min
- **Default:** 1000 mm/min
- **Usage:**
  - Maximum speed for Z-axis jogging
  - Used by joystick (0-100% scaling)
  - Used by Z jog buttons

### A Max Feed Rate

- **Range:** 1-10000 mm/min (or deg/min)
- **Default:** 1000 mm/min
- **Usage:**
  - Maximum speed for A-axis jogging
  - Used by joystick Z/A slider in A mode
  - Used by A jog buttons
- **Note:** Only visible when A-axis is enabled for the selected machine (Settings → General)

### XY Steps

- **Format:** Comma-separated values (e.g., `100,50,10,1,0.1`)
- **Default:** `100,50,10,1,0.1`
- **Usage:** Defines the step size buttons shown in the XY jog section

### Z Steps

- **Format:** Comma-separated values (e.g., `50,25,10,1,0.1`)
- **Default:** `50,25,10,1,0.1`
- **Usage:** Defines the step size buttons shown in the Z jog section

### A Steps

- **Format:** Comma-separated values (e.g., `50,25,10,1,0.1`)
- **Default:** `50,25,10,1,0.1`
- **Usage:** Defines the step size buttons shown in the A jog section
- **Note:** Only visible when A-axis is enabled for the selected machine (Settings → General)

---

## Probe Settings

**Settings → Probe**

Default values for touch probe operations:

### Feed Rate

- **Range:** 1-1000 mm/min
- **Default:** 100 mm/min
- **Usage:** Probing speed toward target

### Max Distance

- **Range:** 1-500 mm
- **Default:** 50 mm
- **Usage:** Maximum travel distance while probing

### Retract Distance

- **Range:** 0-50 mm
- **Default:** 2 mm
- **Usage:** Pull-off distance after probe contact

### Probe Thickness

- **Range:** 0-50 mm
- **Default:** 0 mm
- **Usage:** Thickness of probe plate/puck
  
**Usage:**
- Enter actual probe plate thickness
- FluidTouch compensates automatically
- Zero value for direct surface probing

---

## Power Settings

**Settings → Power**

Configure power management and display brightness:

### Power Management

- **Enable/Disable:** Toggle power saving features
- **Dim Timeout:** Time until screen dims (Disabled, 15s, 30s, 45s, 60s, 90s, 120s, 300s)
- **Sleep Timeout:** Time until screen turns off (Disabled, 60s, 120s, 300s, 600s, 900s, 1800s, 3600s)
- **Deep Sleep:** Time until deep sleep mode (Disabled, 5min, 10min, 15min, 30min, 60min, 90min)

### Brightness Control

- **Normal Brightness:** Active display brightness (25%, 50%, 75%, 100%)
- **Dim Brightness:** Dimmed display brightness (5%, 10%, 25%, 50%)

**Notes:**
- Power saving only applies in IDLE and DISCONNECTED states
- During RUN, ALARM, HOLD, or JOG states, display stays at full brightness
- Touch activity resets timers and restores full brightness
- Deep sleep mode requires reset button to wake

---

## Backup & Restore

### Exporting Settings

**Settings → Backup → Export Settings**

Creates a backup file on the Display SD card:

**Export File:**
- Location: `/fluidtouch_settings.json` (root of Display SD card)
- Format: JSON (human-readable, editable)
- Version: 1.0

**Exported Data:**
- Machine configurations (name, connection type, hostname/IP, port, SSID, baud rate, axis configuration)
- Jog settings (XY feed rate, Z feed rate)
- Probe settings (feed rate, max distance, retract distance, thickness)
- Macros (up to 9 per machine)
- Power management settings (enabled, timeouts, brightness levels, deep sleep)
- UI preferences (folders on top)

**Security:**
- WiFi passwords are NOT included in the export
- Empty password fields are exported instead
- You must manually re-enter WiFi passwords after importing
- ESP-NOW pairings are NOT included either, because they hold the key for the link to FluidNC. Imported ESP-NOW machines show "Not paired" until you pair them again.

### Importing Settings

**Automatic Import:**
1. Copy `fluidtouch_settings.json` to Display SD card root
2. Clear all settings (or start with fresh install)
3. Restart device
4. If no machines are configured, settings are automatically imported
5. Device restarts again after successful import

**Manual Import:**
1. Go to **Settings → General**
2. Tap **Clear All Settings**
3. Confirm warning dialog
4. Device restarts and auto-imports if settings file exists
5. Configure WiFi passwords for each machine

### Clearing All Settings

**Settings → General → Clear All Settings**

Permanently deletes all stored data:
- All machine configurations
- All macros
- Power management settings
- UI preferences
- System settings

**Process:**
1. Confirmation dialog warns of permanent deletion
2. Lists all data that will be removed
3. Suggests exporting settings first
4. Two buttons: "Clear & Restart" (left), "Cancel" (right)
5. Clearing triggers immediate device restart
6. Returns to initial setup state

⚠️ **Warning:** This action cannot be undone! Consider exporting settings before clearing.

---

## Web log and update

With Wi-Fi up, the panel serves a live log and a firmware upload page. The About tab lists the URLs. On ESP32-P4 they are `http://<panel-ip>/logs` and `http://<panel-ip>/update`. On ESP32-S3 the screenshot server already uses port 80, so the same paths are on port 8080.

The log password is optional. Empty (the default) means no login. Set it on the log page or with the serial command `webpass <password>` (the reply prints the length, not the password). `webpass clear` removes it. The browser's login user name can be anything.

Wi-Fi for these pages comes up at boot, before a machine is selected. `panelwifi <ssid> <password>` stores the station that is tried first. If that is not set, the firmware uses the first saved machine slot that has an SSID. Auto-reconnect stays on. The join does not select a machine and does not open a FluidNC connection. A later Wi-Fi machine reuses that station when the SSID matches.

`/update` accepts the app image `firmware.bin` and refuses the upload while FluidNC reports Run, Jog, or Hold. The 16 MB boards already have two OTA slots. The 4 MB Basic board does not, and the page says so.

## Preferences Storage

FluidTouch uses ESP32 NVS (Non-Volatile Storage) for persistent data:

### Stored Data

**Machine Configurations:**
- Up to 4 machine profiles
- Name, hostname/IP, port, WiFi SSID/password
- Selected machine index

**Jog Settings:**
- XY max feed rate
- Z max feed rate

**Probe Settings:**
- Feed rate
- Max distance
- Retract distance
- Probe thickness

**Power Settings:**
- Power management enabled/disabled
- Dim timeout, sleep timeout, deep sleep timeout
- Normal brightness (0-100%)
- Dim brightness (0-100%)

**Web log (system namespace `ft_system`):**
- `web_pw` — optional page password. Empty means the log and update pages are open
- `sta_ssid` / `sta_pw` — station used so a UART pendant can reach those pages. Not printed back by the console

**Macros:**
- Up to 9 macros per machine
- Macro names and G-code content

**File Browser:**
- Folders on top setting

### Backup Options

**Export Settings (Recommended):**
- Creates JSON backup file on Display SD card
- See [Backup & Restore](#backup--restore) section above

### Clearing Preferences

**Option 1 - Clear All Settings (Settings Tab):**
1. Go to **Settings → General**
2. Tap **Clear All Settings**
3. Confirm deletion
4. Device restarts with factory defaults

**Option 2 - Flash Erase:**
1. Flash new firmware with "Erase Flash" option
2. Or send erase command via esptool:
   ```bash
   esptool.py --chip esp32s3 erase_flash
   ```
3. Then re-flash firmware

⚠️ **Warning:** This erases all stored configurations!

---

*For usage instructions, see [Usage Guide](./usage.md)*
