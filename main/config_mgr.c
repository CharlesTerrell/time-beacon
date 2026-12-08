#include "config_mgr.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "wear_levelling.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#if __has_include("wifi_credentials.h")
#include "wifi_credentials.h"
#endif

#ifndef WIFI_SSID
#define WIFI_SSID CONFIG_NTP_WIFI_SSID
#endif

#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD CONFIG_NTP_WIFI_PASSWORD
#endif

#ifndef STATIC_IP_ENABLE
#ifdef CONFIG_NTP_USE_STATIC_IP
#define STATIC_IP_ENABLE 1
#else
#define STATIC_IP_ENABLE 0
#endif
#endif

#ifndef STATIC_IP_ADDR
#define STATIC_IP_ADDR CONFIG_NTP_STATIC_IP
#endif

#ifndef STATIC_IP_GATEWAY
#define STATIC_IP_GATEWAY CONFIG_NTP_STATIC_GW
#endif

#ifndef STATIC_IP_NETMASK
#define STATIC_IP_NETMASK CONFIG_NTP_STATIC_NETMASK
#endif

#ifndef STATIC_IP_DNS
#define STATIC_IP_DNS CONFIG_NTP_STATIC_DNS
#endif

#define CONFIG_FILE_PATH "/storage/config.ini"

static const char *TAG = "config_mgr";
static app_config_t s_config = {0};
static wl_handle_t s_wl_handle = WL_INVALID_HANDLE;

static char *trim_whitespace(char *str) {
    while (isspace((unsigned char)*str)) str++;
    if (*str == 0) return str;
    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    end[1] = '\0';
    return str;
}

static bool parse_bool(const char *val, bool default_val) {
    if (strcasecmp(val, "true") == 0 || strcmp(val, "1") == 0 ||
        strcasecmp(val, "yes") == 0 || strcasecmp(val, "on") == 0 ||
        strcasecmp(val, "enable") == 0 || strcasecmp(val, "enabled") == 0) {
        return true;
    }
    if (strcasecmp(val, "false") == 0 || strcmp(val, "0") == 0 ||
        strcasecmp(val, "no") == 0 || strcasecmp(val, "off") == 0 ||
        strcasecmp(val, "disable") == 0 || strcasecmp(val, "disabled") == 0) {
        return false;
    }
    return default_val;
}

static uint32_t get_default_lora_freq_by_country(const char *country) {
    if (!country || country[0] == '\0') {
        return 906875000; // US915 default
    }
    if (strcasecmp(country, "US") == 0 || strcasecmp(country, "CA") == 0 ||
        strcasecmp(country, "MX") == 0) {
        return 906875000; // US915
    }
    if (strcasecmp(country, "EU") == 0 || strcasecmp(country, "GB") == 0 ||
        strcasecmp(country, "UK") == 0 || strcasecmp(country, "DE") == 0 ||
        strcasecmp(country, "FR") == 0 || strcasecmp(country, "IT") == 0 ||
        strcasecmp(country, "ES") == 0 || strcasecmp(country, "NL") == 0 ||
        strcasecmp(country, "PL") == 0 || strcasecmp(country, "SE") == 0 ||
        strcasecmp(country, "CH") == 0 || strcasecmp(country, "AT") == 0 ||
        strcasecmp(country, "BE") == 0 || strcasecmp(country, "DK") == 0 ||
        strcasecmp(country, "FI") == 0 || strcasecmp(country, "NO") == 0 ||
        strcasecmp(country, "CZ") == 0 || strcasecmp(country, "IE") == 0 ||
        strcasecmp(country, "PT") == 0 || strcasecmp(country, "GR") == 0) {
        return 869525000; // EU868
    }
    if (strcasecmp(country, "AU") == 0 || strcasecmp(country, "NZ") == 0) {
        return 916875000; // AU915
    }
    if (strcasecmp(country, "IN") == 0) {
        return 865200000; // IN865
    }
    if (strcasecmp(country, "JP") == 0) {
        return 921875000; // JP920
    }
    if (strcasecmp(country, "KR") == 0) {
        return 921900000; // KR920
    }
    if (strcasecmp(country, "CN") == 0) {
        return 470000000; // CN470
    }
    return 906875000; // Default US915
}

static void load_defaults(app_config_t *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->node_name, sizeof(cfg->node_name), "%s", "TimeBeacon");
    snprintf(cfg->country_code, sizeof(cfg->country_code), "%s", "US");
    cfg->display_flip = false;
    cfg->led_peak_percent = 50;
    cfg->usb_nmea_output = false;

    cfg->enable_wifi = true;
    snprintf(cfg->wifi_ssid, sizeof(cfg->wifi_ssid), "%s", WIFI_SSID);
    snprintf(cfg->wifi_password, sizeof(cfg->wifi_password), "%s", WIFI_PASSWORD);
    cfg->use_dhcp = !STATIC_IP_ENABLE;
    snprintf(cfg->static_ip, sizeof(cfg->static_ip), "%s", STATIC_IP_ADDR);
    snprintf(cfg->static_gateway, sizeof(cfg->static_gateway), "%s", STATIC_IP_GATEWAY);
    snprintf(cfg->static_netmask, sizeof(cfg->static_netmask), "%s", STATIC_IP_NETMASK);
    snprintf(cfg->static_dns, sizeof(cfg->static_dns), "%s", STATIC_IP_DNS);

    cfg->enable_ble = true;

    cfg->enable_meshtastic = false;
    cfg->lora_freq_hz = get_default_lora_freq_by_country(cfg->country_code);
    cfg->lora_tx_power = 22;
    cfg->position_precision = 18; // Default ~90m fuzzy precision for privacy
}

esp_err_t config_mgr_write_default_ini(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        ESP_LOGE(TAG, "Failed to create %s", path);
        return ESP_FAIL;
    }

    fprintf(f, "# ==============================================================================\n");
    fprintf(f, "# Time Beacon Stratum-1 Server Configuration\n");
    fprintf(f, "# ==============================================================================\n");
    fprintf(f, "# Edit this file, save, eject the drive, and tap USER to reboot.\n");
    fprintf(f, "# Lines starting with '#' or ';' are comments.\n");
    fprintf(f, "# Built-in defaults are used for commented options; uncomment to customize.\n\n");

    fprintf(f, "[device]\n");
    fprintf(f, "# Advertised BLE and Meshtastic node name (max 32 chars):\n");
    fprintf(f, "node_name = %s\n\n", s_config.node_name);
    fprintf(f, "# Regulatory ISO country code (controls Wi-Fi channels and default LoRa frequency):\n");
    fprintf(f, "#   US = 906.875 MHz (US915)      EU = 869.525 MHz (EU868)      AU = 916.875 MHz (AU915)\n");
    fprintf(f, "#   IN = 865.200 MHz (IN865)      JP = 921.875 MHz (JP920)      KR = 921.900 MHz (KR920)\n");
    fprintf(f, "#   CN = 470.000 MHz (CN470)\n");
    fprintf(f, "# country = %s\n\n", s_config.country_code);
    fprintf(f, "# Rotate display 180 degrees (true/false):\n");
    fprintf(f, "# display_flip = %s\n\n", s_config.display_flip ? "true" : "false");
    fprintf(f, "# Status LED breathing peak brightness during display sleep (0 to 100 percent):\n");
    fprintf(f, "# led_peak_percent = %u\n\n", (unsigned int)s_config.led_peak_percent);
    fprintf(f, "# Stream raw NMEA sentences over USB console instead of logs (true/false):\n");
    fprintf(f, "# usb_nmea_output = %s\n\n", s_config.usb_nmea_output ? "true" : "false");

    fprintf(f, "[wifi]\n");
    fprintf(f, "# Enable 2.4 GHz Wi-Fi and Stratum-1 UDP NTP server on port 123 (true/false):\n");
    fprintf(f, "# enabled = %s\n\n", s_config.enable_wifi ? "true" : "false");
    fprintf(f, "# Wi-Fi credentials:\n");
    fprintf(f, "ssid = %s\n", s_config.wifi_ssid);
    fprintf(f, "password = %s\n\n", s_config.wifi_password);
    fprintf(f, "# Set dhcp = true for dynamic IP from router, or false to use static IP below:\n");
    fprintf(f, "dhcp = %s\n\n", s_config.use_dhcp ? "true" : "false");
    fprintf(f, "# Static IP settings (active only when dhcp = false):\n");
    fprintf(f, "# ip = %s\n", s_config.static_ip[0] ? s_config.static_ip : "192.168.1.200");
    fprintf(f, "# gateway = %s\n", s_config.static_gateway[0] ? s_config.static_gateway : "192.168.1.1");
    fprintf(f, "# netmask = %s\n", s_config.static_netmask[0] ? s_config.static_netmask : "255.255.255.0");
    fprintf(f, "# dns = %s\n\n", s_config.static_dns[0] ? s_config.static_dns : "1.1.1.1");

    fprintf(f, "[ble]\n");
    fprintf(f, "# Enable BLE Current Time (CTS 0x1805) and Battery (BAS 0x180F) services (true/false):\n");
    fprintf(f, "# enabled = %s\n\n", s_config.enable_ble ? "true" : "false");

    fprintf(f, "[meshtastic]\n");
    fprintf(f, "# Enable LoRa Meshtastic time, position, and battery telemetry beacons (true/false):\n");
    fprintf(f, "# enabled = %s\n\n", s_config.enable_meshtastic ? "true" : "false");
    fprintf(f, "# LoRa RF transmit power in dBm (0 to 22 dBm):\n");
    fprintf(f, "# tx_power = %d\n\n", (int)s_config.lora_tx_power);
    fprintf(f, "# Location precision in bits (18 = ~90m fuzzy privacy, 32 = exact GPS):\n");
    fprintf(f, "# position_precision = %u\n\n", (unsigned int)s_config.position_precision);
    fprintf(f, "# Optional LoRa carrier frequency override in Hz (commented = auto from country):\n");
    fprintf(f, "# freq = %lu\n", (unsigned long)s_config.lora_freq_hz);

    fclose(f);
    ESP_LOGI(TAG, "Created default template: %s", path);
    return ESP_OK;
}

static void parse_ini_file(FILE *f, app_config_t *cfg) {
    char line[128];
    char current_section[32] = {0};
    bool explicit_freq = false;

    while (fgets(line, sizeof(line), f)) {
        char *p = trim_whitespace(line);
        if (*p == '\0' || *p == '#' || *p == ';') {
            continue;
        }

        if (*p == '[' && p[strlen(p) - 1] == ']') {
            p[strlen(p) - 1] = '\0';
            strncpy(current_section, p + 1, sizeof(current_section) - 1);
            current_section[sizeof(current_section) - 1] = '\0';
            continue;
        }

        char *eq = strchr(p, '=');
        if (!eq) continue;

        *eq = '\0';
        char *key = trim_whitespace(p);
        char *val = trim_whitespace(eq + 1);

        if (strcmp(current_section, "device") == 0) {
            if (strcasecmp(key, "node_name") == 0) {
                snprintf(cfg->node_name, sizeof(cfg->node_name), "%s", val);
            } else if (strcasecmp(key, "country") == 0) {
                snprintf(cfg->country_code, sizeof(cfg->country_code), "%s", val);
                for (int i = 0; cfg->country_code[i]; i++) {
                    cfg->country_code[i] = (char)toupper((unsigned char)cfg->country_code[i]);
                }
                if (!explicit_freq) {
                    cfg->lora_freq_hz = get_default_lora_freq_by_country(cfg->country_code);
                }
            } else if (strcasecmp(key, "display_flip") == 0) {
                cfg->display_flip = parse_bool(val, cfg->display_flip);
            } else if (strcasecmp(key, "led_peak_percent") == 0) {
                int pct = atoi(val);
                if (pct < 0) pct = 0;
                if (pct > 100) pct = 100;
                cfg->led_peak_percent = (uint8_t)pct;
            } else if (strcasecmp(key, "usb_nmea_output") == 0) {
                cfg->usb_nmea_output = parse_bool(val, cfg->usb_nmea_output);
            }
        } else if (strcmp(current_section, "wifi") == 0) {
            if (strcasecmp(key, "enabled") == 0) {
                cfg->enable_wifi = parse_bool(val, cfg->enable_wifi);
            } else if (strcasecmp(key, "ssid") == 0) {
                snprintf(cfg->wifi_ssid, sizeof(cfg->wifi_ssid), "%s", val);
            } else if (strcasecmp(key, "password") == 0) {
                snprintf(cfg->wifi_password, sizeof(cfg->wifi_password), "%s", val);
            } else if (strcasecmp(key, "dhcp") == 0) {
                cfg->use_dhcp = parse_bool(val, cfg->use_dhcp);
            } else if (strcasecmp(key, "ip") == 0) {
                snprintf(cfg->static_ip, sizeof(cfg->static_ip), "%s", val);
            } else if (strcasecmp(key, "gateway") == 0) {
                snprintf(cfg->static_gateway, sizeof(cfg->static_gateway), "%s", val);
            } else if (strcasecmp(key, "netmask") == 0) {
                snprintf(cfg->static_netmask, sizeof(cfg->static_netmask), "%s", val);
            } else if (strcasecmp(key, "dns") == 0) {
                snprintf(cfg->static_dns, sizeof(cfg->static_dns), "%s", val);
            }
        } else if (strcmp(current_section, "ble") == 0) {
            if (strcasecmp(key, "enabled") == 0) {
                cfg->enable_ble = parse_bool(val, cfg->enable_ble);
            }
        } else if (strcmp(current_section, "meshtastic") == 0) {
            if (strcasecmp(key, "enabled") == 0) {
                cfg->enable_meshtastic = parse_bool(val, cfg->enable_meshtastic);
            } else if (strcasecmp(key, "tx_power") == 0) {
                int p_val = atoi(val);
                if (p_val >= 0 && p_val <= 22) cfg->lora_tx_power = (int8_t)p_val;
            } else if (strcasecmp(key, "position_precision") == 0) {
                int prec = atoi(val);
                if (prec >= 0 && prec <= 32) cfg->position_precision = (uint8_t)prec;
            } else if (strcasecmp(key, "freq") == 0) {
                uint32_t f_val = (uint32_t)strtoul(val, NULL, 10);
                if (f_val > 100000000 && f_val < 1000000000) {
                    cfg->lora_freq_hz = f_val;
                    explicit_freq = true;
                }
            }
        }
    }
}

esp_err_t config_mgr_init(void) {
    load_defaults(&s_config);

    esp_vfs_fat_mount_config_t mount_cfg = {
        .format_if_mount_failed = true,
        .max_files = 4,
        .allocation_unit_size = CONFIG_WL_SECTOR_SIZE
    };

    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl("/storage", "storage", &mount_cfg, &s_wl_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to mount FATFS storage (%s), using compiled defaults", esp_err_to_name(err));
        return err;
    }

    FILE *f = fopen(CONFIG_FILE_PATH, "r");
    if (!f) {
        ESP_LOGI(TAG, "Config file not found. Creating default: %s", CONFIG_FILE_PATH);
        config_mgr_write_default_ini(CONFIG_FILE_PATH);
    } else {
        parse_ini_file(f, &s_config);
        fclose(f);
        ESP_LOGI(TAG, "Device: NodeName='%s', Country='%s', LEDPeak=%u%%",
                 s_config.node_name, s_config.country_code, (unsigned int)s_config.led_peak_percent);
        ESP_LOGI(TAG, "Services: WiFi/NTP=%d (DHCP=%d) BLE=%d Meshtastic=%d (LoRa %luHz, %ddBm)",
                 s_config.enable_wifi, s_config.use_dhcp, s_config.enable_ble,
                 s_config.enable_meshtastic,
                 (unsigned long)s_config.lora_freq_hz, (int)s_config.lora_tx_power);
    }

    esp_vfs_fat_spiflash_unmount_rw_wl("/storage", s_wl_handle);
    s_wl_handle = WL_INVALID_HANDLE;
    return ESP_OK;
}

const app_config_t *config_mgr_get(void) {
    return &s_config;
}

esp_err_t config_mgr_set_display_flip(bool flip) {
    s_config.display_flip = flip;
    return ESP_OK;
}
