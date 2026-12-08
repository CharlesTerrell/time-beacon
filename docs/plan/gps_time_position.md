# GNSS Time and Position Subsystem

## Overview
The GNSS subsystem provides Stratum-1 time synchronization and precision geographic coordinates using an onboard multi-constellation GNSS receiver (Unicore UC6580 or equivalent). It disciplines the ESP32-S3 internal system clock with sub-millisecond precision to support NTP, BLE CTS, and LoRa time beacon services.

---

## Hardware Interface & Board BSP Differences

### 1. Pin Assignments & UART Configuration
- **UART Port**: UART1 (`GNSS_UART_NUM`) at 115200 baud, 8N1.
- **Serial Pins**:
  - Tracker v1.1 / v2: RX on GPIO 33, TX on GPIO 34, Reset on GPIO 35.
  - WiFi LoRa 32 V4: RX on GPIO 39, TX on GPIO 38, Reset on GPIO 42, Wakeup on GPIO 40.
- **Power Rail Control (`PIN_VEXT_CTRL`)**: Active HIGH GPIO (GPIO 3 on Tracker v1.1/v2, GPIO 36 on WiFi LoRa 32 V4) gates external power to the GNSS module. Cut during deep sleep to eliminate quiescent draw.

### 2. PPS Hardware Routing
- **Heltec Wireless Tracker v1.1 and v2 (`BOARD_HAS_GNSS_PPS 1`)**:
  - Active hardware 1PPS trace routed to GPIO 36 from the UC6580 GNSS module.
  - Configured as a GPIO positive-edge interrupt (`gpio_isr_handler_add()`) capturing `esp_timer_get_time()` with sub-microsecond precision (< 1 μs) at the top of every second.
- **WiFi LoRa 32 V4 (`BOARD_HAS_GNSS_PPS 1`)**:
  - Active hardware 1PPS trace routed to GPIO 41 on the SH1.25-8P GNSS connector.
- **Dynamic Fallback**:
  - If no 1PPS pulse is present or the last pulse is stale (> 1.5s old), the time discipline engine automatically falls back to software NMEA delay compensation (60 ms offset).

---

## Subsystem Architecture & Modular Components

The GNSS subsystem is partitioned into modular, decoupled layers:

### 1. NMEA Protocol Parser (`nmea_parser.c`)
- Stream-based parser validating NMEA-0183 checksums.
- Evaluates `$GNRMC`, `$GPRMC`, `$GNZDA`, `$GPZDA`, `$GNGGA`, and `$GPGGA` sentences.
- Extracts UTC timestamp (year, month, day, hour, minute, second), satellite count, 3D fix quality, altitude, and geographic coordinates (degrees × 10⁷).

### 2. Low-Level Serial Driver (`gnss_driver.c`)
- Manages the ESP-IDF UART ring buffer, `Vext` power-on, and hardware reset sequencing.

### 3. Dedicated Background Task (`gnss_task.c`)
- Runs as an independent FreeRTOS task pinned to Core 1.
- Continuously ingests UART stream bytes, feeds the NMEA parser, and notifies the time synchronization engine when a complete sentence arrives.
- Handles optional raw NMEA USB pass-through: when `[device] usb_nmea_output = true` in `config.ini`, system logs are muted in `main.c` (`esp_log_level_set("*", ESP_LOG_NONE)`) and incoming NMEA sentences are streamed directly to `stdout` (`usb_serial_jtag`) for diagnostic software (e.g. GPSD, Chrony, u-center).

### 4. Precision Time Synchronization Engine (`time_sync.c`)
- Configures the 1PPS GPIO ISR and combines NMEA time with hardware 1PPS interrupts (or automatic 60 ms NMEA fallback).
- Disciplines system time (`settimeofday()`) with top-of-second epoch timestamps.
- Tracks lock state in `gnss_status_t`:
  - `fix_valid`: Valid UTC time received from GNSS constellation.
  - `pps_synced`: Actively disciplined to hardware 1PPS rising edge.
  - `has_pos`: Valid 2D/3D fix with geographic coordinates.

---

## Public APIs

- `gnss_driver_init(void)`: Configures UART1, `PIN_VEXT_CTRL`, and UC6580 reset sequence.
- `gnss_task_start(void)`: Launches background GNSS parsing task.
- `time_sync_init(void)`: Initializes synchronization mutex and hardware 1PPS GPIO ISR.
- `time_sync_get_status(gnss_status_t *out_status)`: Retrieves current fix status, satellite count, coordinates, and lock condition (returns `true` when locked within the last 5s).
- `time_sync_is_synchronized(void)` / `time_sync_is_pps_locked(void)`: Convenience lock-state queries; system time is read via standard `gettimeofday()`.
