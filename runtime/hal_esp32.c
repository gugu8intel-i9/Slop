/* ---- Slop board file: ESP32 family with ESP-IDF 5 (esp32, s2, s3, c3, c6, h2) ----
   print goes to the console (UART0 or USB). Memory: the biggest free block
   (PSRAM when the board has it), keeping some for Wi-Fi. Pins, analog in,
   PWM (LEDC), I2C, SPI, UART, Wi-Fi with sockets, LED strips (RMT), DHT and
   1-Wire sensors are here; slop_hal numbers are listed in runtime/mcu.h. */
#ifndef SLOP_H
#define SLOP_H
#include <stdint.h>
typedef uint64_t u64;
typedef int64_t i64;
u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f);
u64 slop_cycles(void);
u64 slop_cycles_hz(void);
int slop_main(void);
void slop_exit(int code);
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "esp_heap_caps.h"
#include "esp_rom_sys.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_idf_version.h"
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 0)
#include "driver/i2c_master.h"
#else
#include "driver/i2c.h"
#endif
#include "driver/spi_master.h"
#include "driver/uart.h"
#include "driver/rmt_tx.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#if SOC_DAC_SUPPORTED
#include "driver/dac_oneshot.h"
#endif

#ifndef SLOP_HEAP_BYTES
#define SLOP_HEAP_BYTES 0 /* 0: as much as is free */
#endif
#ifndef SLOP_KEEP_FREE
#if SLOP_NO_WIFI
#define SLOP_KEEP_FREE (20 * 1024) /* left for the system */
#else
#define SLOP_KEEP_FREE (56 * 1024) /* left for Wi-Fi and the system */
#endif
#endif

#define PT(p) ((void *)(uintptr_t)(p))
#define CS(p) ((const char *)(uintptr_t)(p))

/* up to three blocks (internal RAM is in pieces), about a third each: for
   top-level code, for functions, and for long-lived values */
static unsigned char *heap_p[3];
static size_t heap_n[3];

static void heap_init(void) {
    size_t total = SLOP_HEAP_BYTES;
#if CONFIG_SPIRAM
    size_t ext = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!total && ext > 256 * 1024) {
        size_t want = ext - 64 * 1024;
        if (want > 4 * 1024 * 1024) want = 4 * 1024 * 1024;
        heap_p[0] = heap_caps_calloc(1, want, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (heap_p[0]) { heap_n[0] = want; return; }
    }
#endif
    size_t free_now = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (!total) total = free_now > SLOP_KEEP_FREE + 24 * 1024 ? free_now - SLOP_KEEP_FREE : free_now / 2;
    size_t left = total;
    for (int k = 0; k < 3; k++) {
        size_t big = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
        size_t want = k == 0 ? left / 3 : k == 1 ? left / 2 : left;
        if (want > big) want = big;
        while (want >= 4096 && !(heap_p[k] = calloc(1, want))) want = want * 3 / 4;
        if (!heap_p[k]) break;
        heap_n[k] = want;
        left -= want;
    }
    if (!heap_p[1] || !heap_p[2]) {
        /* one block only: Slop splits it */
        for (int k = 1; k < 3; k++) { free(heap_p[k]); heap_p[k] = 0; heap_n[k] = 0; }
    }
}

/* ---- time ---- */
u64 slop_cycles(void) { return (u64)esp_timer_get_time(); }
u64 slop_cycles_hz(void) { return 1000000u; }

static void sleep_us(u64 us) {
    if (us >= 2000) {
        vTaskDelay(pdMS_TO_TICKS(us / 1000));
        us %= 1000;
    }
    if (us) esp_rom_delay_us((uint32_t)us);
}

/* ---- console input: waits for bytes, up to a newline ---- */
static long console_read(unsigned char *p, long n) {
    long got = 0;
    while (got < n) {
        int c = fgetc(stdin);
        if (c == EOF) {
            clearerr(stdin);
            if (got) break;
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        p[got++] = (unsigned char)c;
        if (c == '\n') break;
    }
    return got;
}

/* ---- pins ---- */
static void pin_mode(int pin, int mode) {
    gpio_reset_pin((gpio_num_t)pin);
    if (mode == 1) gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT_OUTPUT);
    else if (mode == 4) { gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT_OUTPUT_OD); gpio_set_pull_mode((gpio_num_t)pin, GPIO_PULLUP_ONLY); }
    else {
        gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT);
        gpio_set_pull_mode((gpio_num_t)pin, mode == 2 ? GPIO_PULLUP_ONLY : mode == 3 ? GPIO_PULLDOWN_ONLY : GPIO_FLOATING);
    }
}

/* ---- analog in ---- */
static adc_oneshot_unit_handle_t adc_units[2];
static adc_cali_handle_t adc_cali[2];
static uint64_t adc_ready_pins[2];

static int adc_get(int pin, int *unit_out, adc_channel_t *ch_out) {
    adc_unit_t unit;
    adc_channel_t ch;
    if (adc_oneshot_io_to_channel(pin, &unit, &ch) != ESP_OK) return -1;
    int u = unit == ADC_UNIT_1 ? 0 : 1;
    if (!adc_units[u]) {
        adc_oneshot_unit_init_cfg_t cfg = {.unit_id = unit};
        if (adc_oneshot_new_unit(&cfg, &adc_units[u]) != ESP_OK) return -1;
    }
    if (!(adc_ready_pins[u] & (1ull << pin))) {
        adc_oneshot_chan_cfg_t cc = {.atten = (adc_atten_t)3, .bitwidth = ADC_BITWIDTH_DEFAULT};
        if (adc_oneshot_config_channel(adc_units[u], ch, &cc) != ESP_OK) return -1;
        adc_ready_pins[u] |= 1ull << pin;
    }
    *unit_out = u;
    *ch_out = ch;
    return 0;
}

static i64 analog_read(int pin, int mv) {
    int u, raw = 0;
    adc_channel_t ch;
    if (adc_get(pin, &u, &ch) != 0) return -1;
    if (adc_oneshot_read(adc_units[u], ch, &raw) != ESP_OK) return -1;
    if (!mv) return raw;
    if (!adc_cali[u]) {
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        adc_cali_curve_fitting_config_t cfg = {.unit_id = u ? ADC_UNIT_2 : ADC_UNIT_1, .chan = ch, .atten = (adc_atten_t)3, .bitwidth = ADC_BITWIDTH_DEFAULT};
        adc_cali_create_scheme_curve_fitting(&cfg, &adc_cali[u]);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
        adc_cali_line_fitting_config_t cfg = {.unit_id = u ? ADC_UNIT_2 : ADC_UNIT_1, .atten = (adc_atten_t)3, .bitwidth = ADC_BITWIDTH_DEFAULT};
        adc_cali_create_scheme_line_fitting(&cfg, &adc_cali[u]);
#endif
    }
    int out = raw * 3100 / 4095;
    if (adc_cali[u]) adc_cali_raw_to_voltage(adc_cali[u], raw, &out);
    return out;
}

/* ---- PWM (LEDC): one channel per pin, one timer per frequency ---- */
static int pwm_pin[LEDC_CHANNEL_MAX];
static unsigned pwm_hz[LEDC_TIMER_MAX];
static int pwm_bits[LEDC_TIMER_MAX];
static int pwm_ready;

static int pwm(int pin, unsigned hz, unsigned duty16) {
    if (!pwm_ready) { for (int i = 0; i < LEDC_CHANNEL_MAX; i++) pwm_pin[i] = -1; pwm_ready = 1; }
    int ch = -1;
    for (int i = 0; i < LEDC_CHANNEL_MAX; i++) if (pwm_pin[i] == pin) ch = i;
    if (hz == 0) {
        if (ch >= 0) { ledc_stop(LEDC_LOW_SPEED_MODE, (ledc_channel_t)ch, 0); pwm_pin[ch] = -1; }
        return 0;
    }
    int t = -1;
    for (int i = 0; i < LEDC_TIMER_MAX; i++) if (pwm_hz[i] == hz) t = i;
    if (t < 0) {
        for (int i = 0; i < LEDC_TIMER_MAX && t < 0; i++) if (pwm_hz[i] == 0) t = i;
        if (t < 0) return -1;
        int bits = 1;
        while (bits < 14 && (80000000u / hz) >> (bits + 1)) bits++;
        ledc_timer_config_t tc = {.speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = (ledc_timer_bit_t)bits,
                                  .timer_num = (ledc_timer_t)t, .freq_hz = hz, .clk_cfg = LEDC_AUTO_CLK};
        if (ledc_timer_config(&tc) != ESP_OK) return -1;
        pwm_hz[t] = hz;
        pwm_bits[t] = bits;
    }
    unsigned duty = (unsigned)(((uint64_t)duty16 * ((1u << pwm_bits[t]) - 1)) / 65535u);
    if (ch < 0) {
        for (int i = 0; i < LEDC_CHANNEL_MAX && ch < 0; i++) if (pwm_pin[i] < 0) ch = i;
        if (ch < 0) return -1;
        ledc_channel_config_t cc = {.gpio_num = pin, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = (ledc_channel_t)ch,
                                    .timer_sel = (ledc_timer_t)t, .duty = duty, .hpoint = 0};
        if (ledc_channel_config(&cc) != ESP_OK) return -1;
        pwm_pin[ch] = pin;
        return 0;
    }
    ledc_bind_channel_timer(LEDC_LOW_SPEED_MODE, (ledc_channel_t)ch, (ledc_timer_t)t);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)ch, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)ch);
    return 0;
}

/* ---- I2C: the new driver on ESP-IDF 5.2 and later, else the old one ---- */
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 0)
#define I2C_BUSES 2
#define I2C_DEVS 16
static i2c_master_bus_handle_t i2c_bus[I2C_BUSES];
static unsigned i2c_hz[I2C_BUSES];
static struct { int bus, addr; i2c_master_dev_handle_t h; } i2c_dev[I2C_DEVS];
static int i2c_ndev;

static int i2c_begin(int bus, int sda, int scl, unsigned hz) {
    if (bus < 0 || bus >= I2C_BUSES || bus >= SOC_I2C_NUM) return -1;
    if (i2c_bus[bus]) {
        for (int i = 0; i < i2c_ndev; i++)
            if (i2c_dev[i].bus == bus) { i2c_master_bus_rm_device(i2c_dev[i].h); i2c_dev[i] = i2c_dev[--i2c_ndev]; i--; }
        i2c_del_master_bus(i2c_bus[bus]);
        i2c_bus[bus] = 0;
    }
    i2c_master_bus_config_t bc = {.i2c_port = bus, .sda_io_num = sda, .scl_io_num = scl,
                                  .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7};
    bc.flags.enable_internal_pullup = 1;
    if (i2c_new_master_bus(&bc, &i2c_bus[bus]) != ESP_OK) { i2c_bus[bus] = 0; return -1; }
    i2c_hz[bus] = hz ? hz : 100000;
    return 0;
}

static i2c_master_dev_handle_t i2c_device(int bus, int addr) {
    if (bus < 0 || bus >= I2C_BUSES || !i2c_bus[bus]) return 0;
    for (int i = 0; i < i2c_ndev; i++) if (i2c_dev[i].bus == bus && i2c_dev[i].addr == addr) return i2c_dev[i].h;
    if (i2c_ndev >= I2C_DEVS) return 0;
    i2c_device_config_t dc = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = (uint16_t)addr, .scl_speed_hz = i2c_hz[bus]};
    i2c_master_dev_handle_t h;
    if (i2c_master_bus_add_device(i2c_bus[bus], &dc, &h) != ESP_OK) return 0;
    i2c_dev[i2c_ndev].bus = bus;
    i2c_dev[i2c_ndev].addr = addr;
    i2c_dev[i2c_ndev++].h = h;
    return h;
}

static int i2c_write(int bus, int addr, const unsigned char *p, int n) {
    if (n == 0) return bus >= 0 && bus < I2C_BUSES && i2c_bus[bus] && i2c_master_probe(i2c_bus[bus], (uint16_t)addr, 50) == ESP_OK ? 0 : -1;
    i2c_master_dev_handle_t h = i2c_device(bus, addr);
    return h && i2c_master_transmit(h, p, n, 100) == ESP_OK ? 0 : -1;
}

static int i2c_read(int bus, int addr, unsigned char *p, int n) {
    i2c_master_dev_handle_t h = i2c_device(bus, addr);
    return h && n > 0 && i2c_master_receive(h, p, n, 100) == ESP_OK ? 0 : -1;
}

static int i2c_write_read(int bus, int addr, const unsigned char *w, int wn, unsigned char *r, int rn) {
    i2c_master_dev_handle_t h = i2c_device(bus, addr);
    return h && rn > 0 && i2c_master_transmit_receive(h, w, wn, r, rn, 100) == ESP_OK ? 0 : -1;
}
#else
static int i2c_on[I2C_NUM_MAX];

static int i2c_begin(int bus, int sda, int scl, unsigned hz) {
    if (bus < 0 || bus >= I2C_NUM_MAX) return -1;
    if (i2c_on[bus]) { i2c_driver_delete((i2c_port_t)bus); i2c_on[bus] = 0; }
    i2c_config_t c = {.mode = I2C_MODE_MASTER, .sda_io_num = sda, .scl_io_num = scl,
                      .sda_pullup_en = GPIO_PULLUP_ENABLE, .scl_pullup_en = GPIO_PULLUP_ENABLE};
    c.master.clk_speed = hz ? hz : 100000;
    if (i2c_param_config((i2c_port_t)bus, &c) != ESP_OK) return -1;
    if (i2c_driver_install((i2c_port_t)bus, I2C_MODE_MASTER, 0, 0, 0) != ESP_OK) return -1;
    i2c_on[bus] = 1;
    return 0;
}

static int i2c_write(int bus, int addr, const unsigned char *p, int n) {
    if (bus < 0 || bus >= I2C_NUM_MAX || !i2c_on[bus]) return -1;
    if (n == 0) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (uint8_t)(addr << 1), true);
        i2c_master_stop(cmd);
        esp_err_t r = i2c_master_cmd_begin((i2c_port_t)bus, cmd, pdMS_TO_TICKS(50));
        i2c_cmd_link_delete(cmd);
        return r == ESP_OK ? 0 : -1;
    }
    return i2c_master_write_to_device((i2c_port_t)bus, (uint8_t)addr, p, n, pdMS_TO_TICKS(100)) == ESP_OK ? 0 : -1;
}

static int i2c_read(int bus, int addr, unsigned char *p, int n) {
    if (bus < 0 || bus >= I2C_NUM_MAX || !i2c_on[bus] || n <= 0) return -1;
    return i2c_master_read_from_device((i2c_port_t)bus, (uint8_t)addr, p, n, pdMS_TO_TICKS(100)) == ESP_OK ? 0 : -1;
}

static int i2c_write_read(int bus, int addr, const unsigned char *w, int wn, unsigned char *r, int rn) {
    if (bus < 0 || bus >= I2C_NUM_MAX || !i2c_on[bus] || rn <= 0) return -1;
    return i2c_master_write_read_device((i2c_port_t)bus, (uint8_t)addr, w, wn, r, rn, pdMS_TO_TICKS(100)) == ESP_OK ? 0 : -1;
}
#endif

/* ---- SPI ---- */
#define SPI_DEVS 8
static int spi_on[2];
static unsigned spi_hz[2];
static struct { int bus, cs, mode; spi_device_handle_t h; } spi_dev[SPI_DEVS];
static int spi_ndev;

static spi_host_device_t spi_host(int bus) {
#if SOC_SPI_PERIPH_NUM > 2
    return bus == 1 ? SPI3_HOST : SPI2_HOST;
#else
    (void)bus;
    return SPI2_HOST;
#endif
}

static int spi_begin(int bus, int sck, int mosi, int miso, unsigned hz) {
    if (bus < 0 || bus > 1) return -1;
    spi_hz[bus] = hz ? hz : 1000000;
    if (spi_on[bus]) return 0;
    spi_bus_config_t bc = {.mosi_io_num = mosi, .miso_io_num = miso, .sclk_io_num = sck,
                           .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 4096};
    if (spi_bus_initialize(spi_host(bus), &bc, SPI_DMA_CH_AUTO) != ESP_OK) return -1;
    spi_on[bus] = 1;
    return 0;
}

static int spi_transfer(int bus, int cs, unsigned char *p, int n, int mode) {
    if (bus < 0 || bus > 1 || !spi_on[bus] || n <= 0) return -1;
    spi_device_handle_t h = 0;
    for (int i = 0; i < spi_ndev; i++)
        if (spi_dev[i].bus == bus && spi_dev[i].cs == cs && spi_dev[i].mode == mode) h = spi_dev[i].h;
    if (!h) {
        if (spi_ndev >= SPI_DEVS) return -1;
        spi_device_interface_config_t dc = {.clock_speed_hz = (int)spi_hz[bus], .mode = (uint8_t)mode, .spics_io_num = cs, .queue_size = 1};
        if (spi_bus_add_device(spi_host(bus), &dc, &h) != ESP_OK) return -1;
        spi_dev[spi_ndev].bus = bus;
        spi_dev[spi_ndev].cs = cs;
        spi_dev[spi_ndev].mode = mode;
        spi_dev[spi_ndev++].h = h;
    }
    unsigned char *buf = heap_caps_malloc((size_t)n, MALLOC_CAP_DMA);
    if (!buf) return -1;
    memcpy(buf, p, (size_t)n);
    spi_transaction_t t = {.length = (size_t)n * 8, .tx_buffer = buf, .rx_buffer = buf};
    esp_err_t r = spi_device_polling_transmit(h, &t);
    memcpy(p, buf, (size_t)n);
    free(buf);
    return r == ESP_OK ? 0 : -1;
}

/* ---- UART (port 0 is the console) ---- */
static int uart_begin(int port, int baud, int tx, int rx) {
    if (port < 0 || port >= UART_NUM_MAX) return -1;
    if (uart_is_driver_installed((uart_port_t)port)) uart_driver_delete((uart_port_t)port);
    uart_config_t c = {.baud_rate = baud, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                       .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT};
    if (uart_driver_install((uart_port_t)port, 2048, 0, 0, 0, 0) != ESP_OK) return -1;
    uart_param_config((uart_port_t)port, &c);
    uart_set_pin((uart_port_t)port, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    return 0;
}

/* ---- Wi-Fi (left out when the program never turns it on: a much smaller build) ---- */
#if !SLOP_NO_WIFI
static EventGroupHandle_t wifi_events;
static esp_netif_t *wifi_sta, *wifi_ap;
static int wifi_started, wifi_want;

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg; (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, 1);
        if (wifi_want) esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_events, 1);
    }
}

static int wifi_setup(void) {
    if (wifi_events) return 0;
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) { nvs_flash_erase(); nvs_flash_init(); }
    esp_netif_init();
    esp_event_loop_create_default();
    wifi_events = xEventGroupCreate();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&cfg) != ESP_OK) return -1;
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, 0, 0);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, 0, 0);
    return 0;
}

static int wifi_connect(const char *ssid, const char *pass, u64 ms) {
    if (wifi_setup() != 0) return 0;
    if (!wifi_sta) wifi_sta = esp_netif_create_default_wifi_sta();
    wifi_config_t wc;
    memset(&wc, 0, sizeof wc);
    strncpy((char *)wc.sta.ssid, ssid, sizeof wc.sta.ssid - 1);
    strncpy((char *)wc.sta.password, pass, sizeof wc.sta.password - 1);
    wc.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_mode(wifi_ap ? WIFI_MODE_APSTA : WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    wifi_want = 1;
    if (!wifi_started) { esp_wifi_start(); wifi_started = 1; }
    esp_wifi_connect();
    EventBits_t b = xEventGroupWaitBits(wifi_events, 1, pdFALSE, pdTRUE, pdMS_TO_TICKS(ms ? ms : 15000));
    return (b & 1) ? 1 : 0;
}

static int wifi_access_point(const char *ssid, const char *pass) {
    if (wifi_setup() != 0) return 0;
    if (!wifi_ap) wifi_ap = esp_netif_create_default_wifi_ap();
    wifi_config_t wc;
    memset(&wc, 0, sizeof wc);
    strncpy((char *)wc.ap.ssid, ssid, sizeof wc.ap.ssid - 1);
    wc.ap.ssid_len = (uint8_t)strlen((char *)wc.ap.ssid);
    strncpy((char *)wc.ap.password, pass, sizeof wc.ap.password - 1);
    wc.ap.max_connection = 4;
    wc.ap.authmode = strlen(pass) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_mode(wifi_sta ? WIFI_MODE_APSTA : WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &wc);
    if (!wifi_started) { esp_wifi_start(); wifi_started = 1; }
    return 1;
}

static long wifi_ip(char *out) {
    esp_netif_ip_info_t info;
    esp_netif_t *n = wifi_sta ? wifi_sta : wifi_ap;
    if (!n || esp_netif_get_ip_info(n, &info) != ESP_OK || info.ip.addr == 0) {
        if (wifi_ap && esp_netif_get_ip_info(wifi_ap, &info) == ESP_OK && info.ip.addr) n = wifi_ap;
        else return 0;
    }
    char buf[20];
    snprintf(buf, sizeof buf, IPSTR, IP2STR(&info.ip));
    memcpy(out, buf, strlen(buf));
    return (long)strlen(buf);
}
#endif

/* ---- sockets: addresses arrive in the Linux layout ---- */
static socklen_t to_sa(u64 a, struct sockaddr_storage *out) {
    const unsigned char *p = (const unsigned char *)PT(a);
    memset(out, 0, sizeof *out);
#if CONFIG_LWIP_IPV6
    if (p[0] == 10) {
        struct sockaddr_in6 *s = (struct sockaddr_in6 *)out;
        s->sin6_len = sizeof *s;
        s->sin6_family = AF_INET6;
        memcpy(&s->sin6_port, p + 2, 2);
        memcpy(&s->sin6_addr, p + 8, 16);
        return sizeof *s;
    }
#endif
    struct sockaddr_in *s = (struct sockaddr_in *)out;
    s->sin_len = sizeof *s;
    s->sin_family = AF_INET;
    memcpy(&s->sin_port, p + 2, 2);
    memcpy(&s->sin_addr, p + 4, 4);
    return sizeof *s;
}

static void from_sa(const struct sockaddr_storage *in, u64 a) {
    unsigned char *p = (unsigned char *)PT(a);
    memset(p, 0, 28);
#if CONFIG_LWIP_IPV6
    if (in->ss_family == AF_INET6) {
        const struct sockaddr_in6 *s = (const struct sockaddr_in6 *)in;
        p[0] = 10;
        memcpy(p + 2, &s->sin6_port, 2);
        memcpy(p + 8, &s->sin6_addr, 16);
        return;
    }
#endif
    const struct sockaddr_in *s = (const struct sockaddr_in *)in;
    p[0] = 2;
    memcpy(p + 2, &s->sin_port, 2);
    memcpy(p + 4, &s->sin_addr, 4);
}

static long wait_sockets(const u64 *fds, int cnt, u64 ms, u64 *out, int max) {
    fd_set rs;
    FD_ZERO(&rs);
    int top = -1;
    for (int i = 0; i < cnt; i++) { FD_SET((int)fds[i], &rs); if ((int)fds[i] > top) top = (int)fds[i]; }
    struct timeval tv = {(time_t)(ms / 1000), (suseconds_t)(ms % 1000) * 1000};
    int r = select(top + 1, &rs, 0, 0, (i64)ms < 0 ? 0 : &tv);
    if (r <= 0 || !out) return r;
    int k = 0;
    for (int i = 0; i < cnt && k < max; i++) if (FD_ISSET((int)fds[i], &rs)) out[k++] = fds[i];
    return k;
}

static long resolve(const char *host, char *out) {
    struct addrinfo hints, *res = 0;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    if (getaddrinfo(host, 0, &hints, &res) != 0 || !res) return 0;
    char buf[48] = {0};
    if (res->ai_family == AF_INET) inet_ntop(AF_INET, &((struct sockaddr_in *)res->ai_addr)->sin_addr, buf, sizeof buf);
#if CONFIG_LWIP_IPV6
    else inet_ntop(AF_INET6, &((struct sockaddr_in6 *)res->ai_addr)->sin6_addr, buf, sizeof buf);
#endif
    freeaddrinfo(res);
    memcpy(out, buf, strlen(buf));
    return (long)strlen(buf);
}

/* ---- LED strips (WS2812 / NeoPixel) through RMT ---- */
#define STRIPS 4
static struct { int pin; rmt_channel_handle_t ch; rmt_encoder_handle_t enc; } strip[STRIPS];
static int nstrip;

static int neopixel(int pin, const unsigned char *p, size_t n) {
    int k = -1;
    for (int i = 0; i < nstrip; i++) if (strip[i].pin == pin) k = i;
    if (k < 0) {
        if (nstrip >= STRIPS) return -1;
        rmt_tx_channel_config_t cc = {.gpio_num = pin, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 10000000,
                                      .mem_block_symbols = 64, .trans_queue_depth = 2};
        rmt_bytes_encoder_config_t ec = {.bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9},
                                         .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3}};
        ec.flags.msb_first = 1;
        k = nstrip;
        if (rmt_new_tx_channel(&cc, &strip[k].ch) != ESP_OK) return -1;
        if (rmt_new_bytes_encoder(&ec, &strip[k].enc) != ESP_OK) return -1;
        rmt_enable(strip[k].ch);
        strip[k].pin = pin;
        nstrip++;
    }
    rmt_transmit_config_t tc = {.loop_count = 0};
    if (rmt_transmit(strip[k].ch, strip[k].enc, p, n, &tc) != ESP_OK) return -1;
    rmt_tx_wait_all_done(strip[k].ch, pdMS_TO_TICKS(200));
    esp_rom_delay_us(80);
    return 0;
}

/* ---- DHT11 / DHT22 and 1-Wire (DS18B20): timed by hand ---- */
static portMUX_TYPE timing_lock = portMUX_INITIALIZER_UNLOCKED;

static int wait_level(int pin, int level, int max_us) {
    int64_t t0 = esp_timer_get_time();
    while (gpio_get_level((gpio_num_t)pin) != level)
        if (esp_timer_get_time() - t0 > max_us) return -1;
    return (int)(esp_timer_get_time() - t0);
}

static int dht_read(int pin, int kind, unsigned char *out) {
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_pull_mode((gpio_num_t)pin, GPIO_PULLUP_ONLY);
    gpio_set_level((gpio_num_t)pin, 0);
    vTaskDelay(pdMS_TO_TICKS(kind == 11 ? 20 : 2));
    unsigned char b[5] = {0};
    int ok = 0;
    portENTER_CRITICAL(&timing_lock);
    gpio_set_level((gpio_num_t)pin, 1);
    if (wait_level(pin, 0, 100) >= 0 && wait_level(pin, 1, 100) >= 0 && wait_level(pin, 0, 100) >= 0) {
        ok = 1;
        for (int i = 0; i < 40 && ok; i++) {
            if (wait_level(pin, 1, 80) < 0) { ok = 0; break; }
            int high = wait_level(pin, 0, 100);
            if (high < 0) { ok = 0; break; }
            b[i / 8] = (unsigned char)((b[i / 8] << 1) | (high > 40));
        }
    }
    portEXIT_CRITICAL(&timing_lock);
    if (!ok || (unsigned char)(b[0] + b[1] + b[2] + b[3]) != b[4]) return -1;
    memcpy(out, b, 5);
    return 0;
}

static void ow_pin(int pin) {
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_pull_mode((gpio_num_t)pin, GPIO_PULLUP_ONLY);
}

static int ow_reset(int pin) {
    ow_pin(pin);
    gpio_set_level((gpio_num_t)pin, 0);
    esp_rom_delay_us(480);
    portENTER_CRITICAL(&timing_lock);
    gpio_set_level((gpio_num_t)pin, 1);
    esp_rom_delay_us(70);
    int present = gpio_get_level((gpio_num_t)pin) == 0;
    portEXIT_CRITICAL(&timing_lock);
    esp_rom_delay_us(410);
    return present;
}

static void ow_write(int pin, int byte) {
    ow_pin(pin);
    for (int i = 0; i < 8; i++) {
        int bit = (byte >> i) & 1;
        portENTER_CRITICAL(&timing_lock);
        gpio_set_level((gpio_num_t)pin, 0);
        esp_rom_delay_us(bit ? 6 : 60);
        gpio_set_level((gpio_num_t)pin, 1);
        portEXIT_CRITICAL(&timing_lock);
        esp_rom_delay_us(bit ? 64 : 10);
    }
}

static int ow_read(int pin) {
    ow_pin(pin);
    int v = 0;
    for (int i = 0; i < 8; i++) {
        portENTER_CRITICAL(&timing_lock);
        gpio_set_level((gpio_num_t)pin, 0);
        esp_rom_delay_us(6);
        gpio_set_level((gpio_num_t)pin, 1);
        esp_rom_delay_us(9);
        int bit = gpio_get_level((gpio_num_t)pin);
        portEXIT_CRITICAL(&timing_lock);
        esp_rom_delay_us(55);
        v |= bit << i;
    }
    return v;
}

static u64 pulse_in(int pin, int level, u64 timeout) {
    int64_t t0 = esp_timer_get_time(), limit = (int64_t)(timeout ? timeout : 1000000);
    while (gpio_get_level((gpio_num_t)pin) == level) if (esp_timer_get_time() - t0 > limit) return 0;
    while (gpio_get_level((gpio_num_t)pin) != level) if (esp_timer_get_time() - t0 > limit) return 0;
    int64_t s = esp_timer_get_time();
    while (gpio_get_level((gpio_num_t)pin) == level) if (esp_timer_get_time() - t0 > limit) return 0;
    return (u64)(esp_timer_get_time() - s);
}

u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    switch (n) {
    case 1000:
        if (a == 1 || a == 2) { fwrite(PT(b), 1, (size_t)c, a == 2 ? stderr : stdout); fflush(a == 2 ? stderr : stdout); return c; }
        return (u64)(i64)write((int)a, PT(b), (size_t)c);
    case 1001: if (a == 0) return (u64)console_read((unsigned char *)PT(b), (long)c);
        return (u64)(i64)read((int)a, PT(b), (size_t)c);
    case 1002: fflush(stdout); slop_exit((int)a); return 0;
    case 1003: return (u64)esp_timer_get_time() * 1000u;
    case 1004: return (u64)time(0);
    case 1005: sleep_us(a); return 0;
    case 1006: return a < 3 ? (u64)(uintptr_t)heap_p[a] : 0;
    case 1007: return a < 3 ? heap_n[a] : 0;
    case 1008: esp_fill_random(PT(a), (size_t)b); return b;
    case 1009: { int fd = b ? open(CS(a), O_WRONLY | O_CREAT | O_TRUNC, 0644) : open(CS(a), O_RDONLY); return (u64)(i64)fd; }
    case 1010: close((int)a); return 0;
    case 1011: { struct stat st; if (fstat((int)a, &st) != 0 || st.st_size <= 0) return (u64)-1; return (u64)st.st_size; }
    case 1012: return (u64)(i64)unlink(CS(a));
    case 1013: return (u64)(uintptr_t)CONFIG_IDF_TARGET;
    case 1014: fflush(stdout); esp_restart(); return 0;
    case 1015: fflush(stdout); esp_deep_sleep(a); return 0;
    case 1016: return esp_get_free_heap_size();
    case 1017: return CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
    case 1018: vTaskDelay(1); return 0;
    case 1019: return (u64)(i64)mkdir(CS(a), 0755);
    case 1020: pin_mode((int)a, (int)b); return 0;
    case 1021: gpio_set_level((gpio_num_t)a, b != 0); return 0;
    case 1022: return (u64)gpio_get_level((gpio_num_t)a);
    case 1023: return (u64)analog_read((int)a, 0);
    case 1024: return (u64)analog_read((int)a, 1);
    case 1025: return (u64)(i64)pwm((int)a, (unsigned)b, (unsigned)c);
#if SOC_DAC_SUPPORTED
    case 1026: {
        static dac_oneshot_handle_t dac[2];
        int ch = -1;
#ifdef CONFIG_IDF_TARGET_ESP32
        ch = a == 25 ? 0 : a == 26 ? 1 : -1;
#else
        ch = a == 17 ? 0 : a == 18 ? 1 : -1;
#endif
        if (ch < 0) return (u64)-1;
        if (!dac[ch]) { dac_oneshot_config_t dc = {.chan_id = (dac_channel_t)ch}; if (dac_oneshot_new_channel(&dc, &dac[ch]) != ESP_OK) return (u64)-1; }
        return dac_oneshot_output_voltage(dac[ch], (uint8_t)b) == ESP_OK ? 0 : (u64)-1;
    }
#endif
    case 1028: return pulse_in((int)a, (int)b, c);
    case 1029: return (u64)(i64)neopixel((int)a, (const unsigned char *)PT(b), (size_t)c);
    case 1030: return (u64)(i64)i2c_begin((int)a, (int)b, (int)c, (unsigned)d);
    case 1031: return (u64)(i64)i2c_write((int)a, (int)b, (const unsigned char *)PT(c), (int)d);
    case 1032: return (u64)(i64)i2c_read((int)a, (int)b, (unsigned char *)PT(c), (int)d);
    case 1033: return (u64)(i64)i2c_write_read((int)a, (int)b, (const unsigned char *)PT(c), (int)d, (unsigned char *)PT(e), (int)f);
    case 1040: return (u64)(i64)spi_begin((int)a, (int)b, (int)c, (int)d, (unsigned)e);
    case 1041: return (u64)(i64)spi_transfer((int)a, (int)b, (unsigned char *)PT(c), (int)d, (int)e);
    case 1050: return (u64)(i64)uart_begin((int)a, (int)b, (int)c, (int)d);
    case 1051: return (u64)(i64)uart_write_bytes((uart_port_t)a, PT(b), (size_t)c);
    case 1052: return (u64)(i64)uart_read_bytes((uart_port_t)a, PT(b), (uint32_t)c, 0);
#if !SLOP_NO_WIFI
    case 1060: return (u64)wifi_connect(CS(a), CS(b), c);
    case 1061: return (u64)wifi_ip((char *)PT(a));
    case 1062: wifi_want = 0; esp_wifi_disconnect(); return 1;
    case 1063: return (u64)wifi_access_point(CS(a), CS(b));
#endif
    case 1070: return (u64)(i64)socket(a == 10 ? AF_INET6 : AF_INET, b == 2 ? SOCK_DGRAM : SOCK_STREAM, 0);
    case 1072: { int one = 1; setsockopt((int)a, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_storage s; socklen_t l = to_sa(b, &s); return (u64)(i64)bind((int)a, (struct sockaddr *)&s, l); }
    case 1073: return (u64)(i64)listen((int)a, (int)b);
    case 1074: return (u64)(i64)accept((int)a, 0, 0);
    case 1075: { struct sockaddr_storage s; socklen_t l = to_sa(b, &s); return (u64)(i64)connect((int)a, (struct sockaddr *)&s, l); }
    case 1076: return (u64)(i64)send((int)a, PT(b), (size_t)c, 0);
    case 1077: { struct sockaddr_storage s; socklen_t l = to_sa(d, &s); return (u64)(i64)sendto((int)a, PT(b), (size_t)c, 0, (struct sockaddr *)&s, l); }
    case 1078: { struct sockaddr_storage s; socklen_t l = sizeof s; long r = recvfrom((int)a, PT(b), (size_t)c, 0, (struct sockaddr *)&s, &l);
        if (r >= 0 && d) from_sa(&s, d); return (u64)(i64)r; }
    case 1079: return (u64)(i64)shutdown((int)a, SHUT_RD);
    case 1080: { struct timeval tv = {(time_t)(b / 1000), (suseconds_t)(b % 1000) * 1000}; return (u64)(i64)setsockopt((int)a, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); }
    case 1081: { int one = 1; return (u64)(i64)setsockopt((int)a, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); }
    case 1082: return (u64)wait_sockets(&a, 1, b, 0, 0);
    case 1083: return (u64)wait_sockets((const u64 *)PT(a), (int)b, c, (u64 *)PT(d), (int)e);
    case 1084: return (u64)resolve(CS(a), (char *)PT(b));
    case 1090: return (u64)(i64)dht_read((int)a, (int)b, (unsigned char *)PT(c));
    case 1091: return (u64)ow_reset((int)a);
    case 1092: ow_write((int)a, (int)b); return 0;
    case 1093: return (u64)ow_read((int)a);
    case 1098: free(PT(a)); return 0;
    case 1099: return (u64)(uintptr_t)calloc(1, (size_t)a);
    }
    return (u64)-38;
}

void app_main(void) {
    /* a missing sensor is reported to the program (ok: false), not as log
       lines on every try; pin set-up messages are noise too */
    esp_log_level_set("gpio", ESP_LOG_WARN);
    esp_log_level_set("i2c", ESP_LOG_NONE);
    esp_log_level_set("i2c.master", ESP_LOG_NONE);
    heap_init();
    int code = slop_main();
    fflush(stdout);
    if (code != 0) printf("\n[Slop program stopped with code %d]\n", code);
}
