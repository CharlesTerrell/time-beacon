# Time Beacon: Multi-Protocol ESP32 Time Server

[![CI](https://github.com/CharlesTerrell/time-beacon/actions/workflows/ci.yml/badge.svg)](https://github.com/CharlesTerrell/time-beacon/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

## What Is This?

Time Beacon is firmware that turns an inexpensive Heltec Wireless Tracker (or similarly equipped ESP32 board) into a pocket-sized GPS-backed time sync workhorse.

It tracks the time to within a few milliseconds from GPS/GNSS satellites overhead. Then it offers that time to nearby devices as:

- NTP over WiFi
- Bluetooth LE CTS
- Meshtastic telemetry, alternating between Long-Fast and Medium-Fast
- NMEA over USB (like other GPS units)
- Eyeballing the time on its wee little display

It runs at full power from USB, but intelligently manages power draw when running from a battery.

---

## Why?

In the early 2000s I worked at a corporate data center. My team installed lots of network security devices, giving each a connection to a segregated LAN for control and telemetry. The LAN also had servers for administration and monitoring, and a remote access terminal wired in near my desk. Pretty cool, right?

Soon we ran into a big problem: The things on this LAN all had different rates of clock drift. Surprisingly quickly they would get so far out of sync, logins from my terminal would fail due to handshake timing. Log data got noticeably out of alignment. Eventually we had to poke a hole in a firewall so a Windows 2000 server could reach NTP upstream. It then ran its own NTP server for the rest of the LAN. Embarrassing and a little scary - this was back when new Windows worms rampaged across corporate America every few weeks.

In the years since then I've occasionally thought it would be nice to have accurate time without reliable internet access. But now we can do it! A cheap ESP32 board (currently $30-$40), some firmware, and a reasonably unobstructed sky (it works indoors for me) can provide time service more than accurate enough for system logs and authentication.

The primary use case for this firmware is NTP over WiFi in a homelab or low-security workplace. BLE and Meshtastic are available for IoT devices that lack battery-backed clocks; Meshtastic is disabled by default to prevent unintentional radio traffic. For more secure environments (like my former employer) you'll have to disable all radio transmission services, enable NMEA over USB, and plug it into a computer with a data-capable USB cable and compatible NTP server software.

IMPORTANT: This firmware and the devices it runs on have NOT been certified for use in safety-critical environments! It especially has not been certified for aviation, nuclear power, hospitals, armed forces, etc. Obtaining such certification would probably require a full rewrite with a much higher budget, and most likely would target a different circuit board too. This is a hobbyist project intended to bring accurate time sync to the masses.

---

## What It Does (Technical Details)

Time Beacon firmware operates as a **Stratum-1 Reference Clock**. Disciplined by GNSS/GPS and a Pulse-Per-Second (PPS) interrupt, it provides precision time using these protocols:

1. **Wi-Fi NTP Server**: RFC 5905 NTPv4 / RFC 4330 SNTP server on UDP port 123 (DHCP or static IP, modem sleep, dynamic TX power scaling).
2. **Bluetooth Low Energy (BLE)**: SIG Current Time Service (CTS `0x1805` / `0x2A2B`, 1/256s precision), Battery Service (BAS `0x180F`), Device Information Service (DIS `0x180A`), and 4-byte power telemetry (`0xFFE0`).
3. **Meshtastic LoRa Beacons**: Alternating 2-phase time sync (60-second cycles alternating LongFast at 906.875 MHz and MediumFast at 913.125 MHz on US915). Broadcasts a 3-packet suite (`POSITION_APP` with privacy fuzzing, `NODEINFO_APP`, and `TELEMETRY_APP`), letting off-grid nodes sync clocks without GPS or internet.
4. **NMEA over USB**: Outputs raw NMEA data through a virtual console.

Configuration is done via text file using USB mass storage (flash drive) emulation.

---

## Supported Hardware

- **Heltec Wireless Tracker v1.1**: ESP32-S3FN8, UC6580 GNSS, SX1262 LoRa, ST7735 0.96" SPI TFT (80x160), active 1PPS GPIO 36 interrupt discipline.
- **Heltec Wireless Tracker v2**: Adds RF Front-End Module (FEM PA, up to 28 dBm), upgraded GNSS LNA, solar input, and CN3165 charging IC.
- **Heltec WiFi LoRa 32 V4** *(Planned / In Progress)*: ESP32-S3R2, SSD1315 (SSD1306-compatible) 0.96" I2C OLED (128x64), SX1262 LoRa with FEM PA, external GNSS header with 1PPS interrupt (board pinout defined; I2C OLED driver not yet implemented).
- **Other ESP32 Boards** if equipped with similar hardware; some amount of porting could be necessary.

NOTE: This has been tested on real hardware only with Tracker v1.1 so far. I intend to acquire a v2 board in the near future. If you have another kind of board that you would like to use, please be prepared to help with pinouts, specs, and testing.

---

## Installation & Quick Start

### Using Web Flasher (no developer tools)
Install Time Beacon directly from your browser using Web Serial (requires **Google Chrome**, **Microsoft Edge**, or Opera on desktop):

👉 **[Launch Time Beacon Web Installer](https://charlesterrell.github.io/time-beacon/)**

1. Connect ESP32 board to your PC with a USB-C data cable.
2. Select your board version from the dropdown (**Tracker v1.1** or **Tracker v2**).
3. Click **Connect & Install** and choose the serial port.

---

### Installing Pre-Compiled Binaries (single-file flash)
Pre-merged firmware binaries are published for tagged releases and nightly builds under **[GitHub Releases](https://github.com/CharlesTerrell/time-beacon/releases)**:

- **`time-beacon-heltec-wireless-tracker-<version>.<build_id>.factory.bin`**: Heltec Wireless Tracker v1.1
- **`time-beacon-heltec-wireless-tracker-v2-<version>.<build_id>.factory.bin`**: Heltec Wireless Tracker v2
- Unmerged application binaries (`.bin`) are also attached for standalone OTA flashing.

Each `.factory.bin` file contains the complete image (bootloader, partition table, and application merged together). Flash it to offset `0x0`:

- **Using [Espressif Online Flasher](https://espressif.github.io/esptool-js/)**: Connect in Chrome, add the `.factory.bin` at address `0x0`, and click **Program**.
- **Via `esptool` CLI**:
  ```bash
  esptool.py --chip esp32s3 -p /dev/ttyACM0 -b 460800 write_flash 0x0 time-beacon-heltec-wireless-tracker-*.factory.bin
  ```

---

### Building From Source (for developers)

NOTE: Building from source should work in most unix-like environments, but it was developed and tested on Linux - specifically the latest Ubuntu. Please report success/failure if you try it with a different OS or toolchain.

#### 1. Prerequisites
- Linux (or similar) development environment
- ESP-IDF **v5.x** or **v6.x**
- Standard tools: Python 3, `git`, `cmake`, `ninja`

#### 2. Activate Build Environment
Source the helper script to activate ESP-IDF:
```bash
source tools/idf_env.sh
```

#### 3. Build Firmware
Build both board targets or a single target:
```bash
./build.sh all
# or individual target:
./build.sh v1.1
./build.sh v2
```
This produces both the component binaries and the ready-to-flash merged factory binaries (`build_v1/time-beacon-heltec-wireless-tracker-*.factory.bin` and `build_v2/time-beacon-heltec-wireless-tracker-v2-*.factory.bin`).

#### 4. Run Host Unit Tests
Run native host tests (NMEA parsing, time discipline, INI parsing, Wi-Fi power scaling, packet encoders):
```bash
./build.sh test
# or directly:
./tests/run_tests.sh
```

#### 5. Memory & Footprint Audit
Audit flash, DRAM, and IRAM usage:
```bash
./build.sh size v1.1
./build.sh size v2
# With component breakdown:
./build.sh size v1.1 components
```

#### 6. Flash to Device
Flash over USB-C:
```bash
./build.sh flash v1.1
```
Monitor serial output:
```bash
tio -b 115200 /dev/ttyACM0
# or
idf.py -B build_v1 monitor
```

---

## Configuration (`config.ini`)

Press **USER** button during the 2.5-second boot prompt to mount the device as a USB drive. Edit `config.ini`, then eject and press USER again to reboot with updated settings:

```ini
[device]
node_name = TimeBeacon        ; Advertised BLE and Meshtastic name (max 32 chars)
country = US                  ; Regulatory ISO country code (WiFi channels & default LoRa freq)
led_peak_percent = 50         ; Peak brightness of status LED breathing pulse (0-100%)
enable_pps = true             ; Hardware 1PPS discipline (true = < 1us accuracy, false = NMEA)
nmea_offset_ms = 60           ; Software NMEA delay offset in ms when 1PPS absent/disabled
usb_nmea_output = false       ; Stream raw NMEA sentences over USB console instead of logs

[services]
wifi = true                   ; Enable Wi-Fi network connection
ntp = true                    ; Enable NTP server on port 123
bluetooth = true              ; Enable BLE Current Time Service (CTS 0x1805)
meshtastic = false            ; Enable LoRa Meshtastic POSITION & TELEMETRY broadcasts
position_precision = 18       ; Meshtastic position precision (18 = ~90m fuzzy privacy, 32 = exact)
ble_battery = true            ; Standard BLE Battery Service (BAS 0x180F) telemetry
lora_power = true             ; LoRa power telemetry broadcast (battery % & voltage)

[lora]
lora_freq = 906875000         ; LoRa carrier frequency in Hz (default: regional plan for country)
tx_power = 22                 ; LoRa RF transmit power in dBm (0 to 22 dBm)

[display]
flip = false                  ; Invert display 180 degrees

[wifi]
ssid = MyNetwork              ; 2.4 GHz Wi-Fi network SSID
password = SecretKey          ; Wi-Fi WPA2/WPA3 passphrase

[network]
dhcp = false                  ; true = dynamic IP from router; false = static IP below (default)
ip = 192.168.1.200            ; Static IP address (active when dhcp = false)
gateway = 192.168.1.1         ; Static gateway
netmask = 255.255.255.0       ; Static subnet mask
dns = 1.1.1.1                 ; Static DNS server
```

For alternative section and key aliases accepted by the parser, see [Boot Selector & Operating Modes](docs/plan/boot_selector.md).

### Runtime **USER** Button
- **Short Press (Screen Sleeping)**: Wakes backlight.
- **Short Press (Screen Awake)**: Toggles display orientation 180° for the current session (to persist across reboots, set `flip = true` under `[display]` in `config.ini`).

---

## Architecture & Hardware Safeguards

### Power Management & Brownout Protection
- **Brownout Safeguards**: Hardware brownout reset disabled in Kconfig (`# CONFIG_ESP_BROWNOUT_DET is not set`) and early runtime (`esp_brownout_disable()`) to prevent boot loops on weak 500 mA USB ports and charging transients. Wi-Fi PHY calibration cached in NVS.
- **Dynamic Wi-Fi TX Scaling**:
  - Depleted battery (< 3.65V): Throttled to **13 dBm** (~20 mW) to preserve battery charger current (TP4054 on v1.1 / CN3165 on v2).
  - Actively charging on USB (< 4.10V) or mid-low battery (3.65V–3.75V): Capped at **15 dBm** (~31 mW) to avoid 5V rail sag on 500 mA ports.
  - Pure USB, charged USB (≥ 4.10V), or healthy battery (≥ 3.75V): Full **18 dBm** (~63 mW) for maximum range.
- **Gated Battery Divider**: Active-high `PIN_VBAT_CTRL` gate eliminates parasitic drain; 8-sample variance filter detects open battery ports.
- **Multi-Tier Sleep Protection**:
  - Early boot: 60s deep sleep if battery ≤ 3.25V without USB power.
  - Runtime: 30s shutdown countdown at ≤ 3.35V, with 3.50V recovery hysteresis.
  - Plugging in USB cancels countdown; unplugging re-arms it.
- **Status LED PWM**: Breathing pulse during display sleep (0–100% configurable peak duty); 100 ms flash on critical battery.

### Resource Footprint (ESP32-S3)
- **Flash Storage**: **1.16 MiB** (~1,185 KiB) in 3.0 MiB app partition (**38.6% used**).
- **Static RAM**: **~185 KiB** total (~68 KiB DRAM + ~117 KiB IRAM).
- **Remaining Internal SRAM (Link-Time)**: **~165 KiB** (`DIRAM`) remaining before runtime task stacks, Wi-Fi/BLE, and lwIP buffers are allocated (of ~350 KiB linkable SRAM after cache/ROM reservations).
- **Runtime Memory Discipline**: Zero `malloc` calls in application loops, packet engines, or ISRs (FreeRTOS tasks/drivers allocate at startup; underlying Wi-Fi/lwIP/NimBLE stacks manage their own internal pools).

---

## Subsystem Architecture Documentation

Design specifications and wire formats in [`docs/plan/`](docs/plan/):
- [Power Management & Battery Telemetry](docs/plan/power_management.md)
- [Boot Selector & Operating Modes](docs/plan/boot_selector.md)
- [Meshtastic LoRa Beacons](docs/plan/meshtastic_beacons.md)
- [Wi-Fi Station & NTP Server](docs/plan/wifi_ntp.md)
- [GNSS Time & Position Subsystem](docs/plan/gps_time_position.md)
- [Display & UI Management](docs/plan/display_management.md)
- [BLE Current Time Service (CTS)](docs/plan/ble_cts.md)
- [MeshCore Architecture Specification](docs/plan/meshcore_integration_spec.md)
- [Multi-Architecture Porting Roadmaps](docs/plan/porting/README.md)

---

## License

[MIT License](LICENSE)

---

## Radio and Network Regulations

This firmware is intended to be legal for use without any special radio licenses on supported hardware in most parts of the United States of America. The developer is not a lawyer, but is familiar with radio licensing in general. Legal status might be different in certain highly regulated places, in other countries, and on different hardware. Please check your local regulations and adjust config settings before enabling any radio transmission features. Make sure the circuit board you intend to use operates on bands approved for your region. Try to avoid disrupting other radio spectrum users. Ask permission from your local network's admin staff before enabling Wi-Fi.

Meshtastic telemetry does not currently support amateur radio mode. Future amateur radio mode support is possible if there's enough interest, but would include call sign and no-encryption requirements.

---

## AI Disclosure

This project is also a personal experiment in AI-assisted software development. Project design was a collaboration between a human software developer and Google Gemini. Qwen 2.5 Coder running on a local server generated C code from a generated task list. Then Gemini and the human worked closely together for hardware testing and adding new features. Most of the detailed technical docs were summarized by Gemini. The human edited for clarity and wrote narrative/prose sections.

Contributions are welcome; however, automated spam is not. Any submissions must have a responsible human who is accountable for quality and 3rd party license compliance.
