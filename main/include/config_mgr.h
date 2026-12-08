#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    // Device identity
    char node_name[33];
    uint8_t led_peak_percent; // 0 - 100%
    bool usb_nmea_output;     // Stream raw NMEA out USB console instead of logging

    // Services enable/disable
    bool enable_wifi;
    bool enable_ble;
    bool enable_meshtastic;
    uint8_t position_precision; // Meshtastic precision bits: 18 = ~90m fuzzy/privacy, 32 = exact GPS

    // LoRa RF Settings
    uint32_t lora_freq_hz;
    int8_t lora_tx_power;

    // Display Settings
    bool display_flip;        // Invert screen 180 degrees (true = upside-down / flipped)

    // Wi-Fi network settings
    char wifi_ssid[33];
    char wifi_password[65];
    char country_code[3]; // e.g. "US", "EU", "JP", "CN"
    bool use_dhcp;
    char static_ip[16];
    char static_gateway[16];
    char static_netmask[16];
    char static_dns[16];
} app_config_t;

/**
 * Initialize config manager and load configuration.
 * Mounts FATFS partition, reads /storage/config.ini.
 * If file does not exist, formats/creates default template.
 * Leaves configuration accessible via config_mgr_get().
 */
esp_err_t config_mgr_init(void);

/**
 * Get pointer to active loaded configuration.
 */
const app_config_t *config_mgr_get(void);

/**
 * Write default config.ini to the given filesystem path.
 */
esp_err_t config_mgr_write_default_ini(const char *path);

/**
 * Set display orientation flip in memory for the current session (true = 180 deg inverted).
 */
esp_err_t config_mgr_set_display_flip(bool flip);

#ifdef __cplusplus
}
#endif
