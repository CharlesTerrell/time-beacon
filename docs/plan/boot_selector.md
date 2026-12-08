# Boot Selector and Operating Mode Management

## Overview
The Boot Selector subsystem manages device boot-time mode selection, user input prompting, USB configuration flash drive access, and service dispatch without requiring a serial terminal or external flasher.

---

## Boot Sequence & Hardware Guarding

1. **Early Hardware Brownout Guard**:
   - `esp_brownout_disable()` is invoked at the very beginning of `app_main()` to prevent spurious hardware resets during USB connection transients.
   - Display and power manager initialize early.
   - `power_mgr_early_battery_guard()` verifies power rails:
     - If running on battery alone with depleted voltage (≤ 3.25V), displays a low-battery alert and enters deep sleep for 60 seconds (or until USER button press) to protect the lithium cell.
     - If USB power is present or battery connector is unpopulated, boot proceeds unconditionally.

2. **2.5-Second Interactive Prompt**:
   - At power-on or reset, the display renders an interactive 2.5-second countdown prompt (`Press USER btn / for USB Config...`).
   - The ESP32-S3 polls `PIN_USER_BTN` (GPIO 0, active LOW with internal pull-up) every 100 ms.
   - **Button Pressed**: Device diverts into **USB Flash Drive Configuration Mode**.
   - **Timeout (No Press)**: Device proceeds directly to **Stratum-1 Time Server Mode**.

---

## Operating Modes

### 1. Stratum-1 Time Server Mode (Default)
When the countdown expires without button intervention:
- Initializes configuration manager (`config_mgr_init()`) and parses `/storage/config.ini` from the internal FATFS wear-levelled flash partition.
- Applies user display orientation (`cfg->display_flip`).
- Suppresses system logs if raw NMEA streaming is enabled (`cfg->usb_nmea_output`).
- Sets status LED peak pulse brightness (`cfg->led_peak_percent`).
- Launches core time discipline services:
  - GNSS receiver UART driver (`gnss_driver_init()`).
  - Microsecond time synchronization engine (`time_sync_init()`).
  - Dedicated GNSS background parsing task (`gnss_task_start()`).
- Selectively dispatches network and radio services based on `config.ini`:
  - **Wi-Fi Station & UDP NTP Server**: Connects to configured SSID with DHCP or static IP and listens on UDP port 123 (`cfg->enable_wifi`).
  - **BLE CTS Service**: Advertises Current Time Service and battery telemetry (`cfg->enable_ble`).
  - **LoRa Meshtastic Beacons**: Transmits periodic time, nodeinfo, and battery telemetry beacons (`cfg->enable_meshtastic`).

### 2. USB Flash Drive Configuration Mode
Triggered by holding the `USER` button during the 2.5-second boot prompt:
- **Display UI**: Renders `USB CONFIG MODE` with instructions to edit `config.ini` on the host PC and tap `USER` to exit.
- **Mass Storage Device (MSC)**:
  - Mounts the internal wear-levelled FATFS partition (`/storage`) as a USB Mass Storage drive using ESP TinyUSB.
  - If `config.ini` does not exist, automatically creates a default template with documented parameters.
  - The drive mounts natively on Windows, macOS, and Linux without requiring custom drivers.
- **Clean Exit & PHY Handoff**:
  - The loop polls `PIN_USER_BTN` for an exit press.
  - On exit, `usb_msc` deletes the TinyUSB MSC storage handle (`tinyusb_msc_delete_storage`), uninstalls TinyUSB (`tinyusb_driver_uninstall`), and unmounts wear-levelling (`wl_unmount`).
  - Restores USB Serial/JTAG PHY routing (`usb_new_phy`) to prevent bus hang or lost debug output.
  - Executes `esp_restart()` to boot cleanly into Stratum-1 Time Server Mode with updated configuration.

---

## Configuration Parameter Summary (`config.ini`)

The `config.ini` template auto-generated on first boot by `config_mgr_write_default_ini()` uses four subsystem-grouped sections (full-line `#` or `;` comments; commented keys use built-in defaults):

```ini
[device]
# Advertised BLE and Meshtastic node name (max 32 chars):
node_name = TimeBeacon

# Regulatory ISO country code (controls Wi-Fi channels and default LoRa frequency):
# country = US

# Rotate display 180 degrees (true/false):
# display_flip = false

# Status LED breathing peak brightness during display sleep (0 to 100 percent):
# led_peak_percent = 50

# Stream raw NMEA sentences over USB console instead of logs (true/false):
# usb_nmea_output = false

[wifi]
# Enable 2.4 GHz Wi-Fi and Stratum-1 UDP NTP server on port 123 (true/false):
# enabled = true

# Wi-Fi credentials:
ssid = myssid
password = mypassword

# Set dhcp = true for dynamic IP from router, or false to use static IP below:
dhcp = true

# Static IP settings (active only when dhcp = false):
# ip = 192.168.1.200
# gateway = 192.168.1.1
# netmask = 255.255.255.0
# dns = 1.1.1.1

[ble]
# Enable BLE Current Time (CTS 0x1805) and Battery (BAS 0x180F) services (true/false):
# enabled = true

[meshtastic]
# Enable LoRa Meshtastic time, position, and battery telemetry beacons (true/false):
# enabled = false

# LoRa RF transmit power in dBm (0 to 22 dBm):
# tx_power = 22

# Location precision in bits (18 = ~90m fuzzy privacy, 32 = exact GPS):
# position_precision = 18

# Optional LoRa carrier frequency override in Hz (commented = auto from country):
# freq = 906875000
```

---

## Accepted Boolean Formats
All boolean flags parsed by `config_mgr.c` evaluate case-insensitively to:
- **True**: `true`, `1`, `yes`, `on`, `enable`, `enabled`
- **False**: `false`, `0`, `no`, `off`, `disable`, `disabled`

