/* ---- Slop board file: any Arduino board with enough memory ----
   ESP32 (core 3), ESP8266, Raspberry Pi Pico / Pico W (RP2040, RP2350),
   STM32, SAMD, nRF52, Teensy... print goes to Serial at 115200 baud.
   Pins, analog, PWM, I2C (Wire), SPI, Serial1/Serial2, DHT and 1-Wire work
   everywhere; Wi-Fi on ESP32, ESP8266 and Pico W; sockets and LED strips
   on ESP32. slop_hal numbers are listed in the header of slop_program.c. */
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <stdint.h>
#include <string.h>

#if defined(ARDUINO_ARCH_ESP32) && !SLOP_NO_WIFI
#include <WiFi.h>
#include <esp_random.h>
#include <esp_sleep.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#define SLOP_WIFI 1
#define SLOP_SOCKETS 1
#elif defined(ARDUINO_ARCH_ESP32)
#include <esp_random.h>
#include <esp_sleep.h>
#elif defined(ARDUINO_ARCH_ESP8266) && !SLOP_NO_WIFI
#include <ESP8266WiFi.h>
#define SLOP_WIFI 1
#elif (defined(ARDUINO_RASPBERRY_PI_PICO_W) || defined(ARDUINO_RASPBERRY_PI_PICO_2W)) && !SLOP_NO_WIFI
#include <WiFi.h>
#define SLOP_WIFI 1
#endif

typedef uint64_t u64;
typedef int64_t i64;
extern "C" {
u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f);
u64 slop_cycles(void);
u64 slop_cycles_hz(void);
void slop_exit(int code);
void slop_arduino_begin(void);
}

#ifndef SLOP_HEAP_BYTES
#if defined(ARDUINO_ARCH_ESP32)
#define SLOP_HEAP_BYTES 0 /* as much as is free, less SLOP_KEEP_FREE */
#else
#define SLOP_HEAP_BYTES (128u * 1024)
#endif
#endif
#ifndef SLOP_KEEP_FREE
#if SLOP_WIFI
#define SLOP_KEEP_FREE (56u * 1024) /* left for Wi-Fi and the system */
#else
#define SLOP_KEEP_FREE (20u * 1024) /* left for the system */
#endif
#endif

#define PT(p) ((void *)(uintptr_t)(p))
#define CS(p) ((const char *)(uintptr_t)(p))

static unsigned char *heap_p;
static size_t heap_n;

void slop_arduino_begin(void) {
    Serial.begin(115200);
    unsigned long t0 = millis();
    while (!Serial && millis() - t0 < 2000) delay(10);
    size_t want = SLOP_HEAP_BYTES;
#if defined(ARDUINO_ARCH_ESP32)
    if (!want) {
        size_t big = ESP.getMaxAllocHeap();
        size_t freeb = ESP.getFreeHeap();
        want = big;
        if (freeb - big < SLOP_KEEP_FREE) want = freeb > SLOP_KEEP_FREE + 16384 ? freeb - SLOP_KEEP_FREE : big / 2;
        if (want > big) want = big;
    }
#endif
    while (want >= 4096 && !(heap_p = (unsigned char *)calloc(1, want))) want = want * 3 / 4;
    heap_n = heap_p ? want : 0;
}

u64 slop_cycles(void) { return (u64)micros(); }
u64 slop_cycles_hz(void) { return 1000000u; }

static void hal_sleep_us(u64 us) {
    if (us >= 1000) delay((unsigned long)(us / 1000));
    if (us % 1000) delayMicroseconds((unsigned int)(us % 1000));
}

static long console_read(unsigned char *p, long n) {
    long got = 0;
    while (got < n) {
        int c = Serial.read();
        if (c < 0) {
            if (got) break;
            delay(5);
            continue;
        }
        p[got++] = (unsigned char)c;
        if (c == '\n') break;
    }
    return got;
}

static void pin_mode(int pin, int mode) {
    if (mode == 1) pinMode(pin, OUTPUT);
    else if (mode == 2) pinMode(pin, INPUT_PULLUP);
#ifdef INPUT_PULLDOWN
    else if (mode == 3) pinMode(pin, INPUT_PULLDOWN);
#endif
#ifdef OUTPUT_OPEN_DRAIN
    else if (mode == 4) pinMode(pin, OUTPUT_OPEN_DRAIN);
#endif
    else pinMode(pin, INPUT);
}

static i64 analog_mv(int pin) {
#if defined(ARDUINO_ARCH_ESP32)
    return analogReadMilliVolts(pin);
#else
    return (i64)analogRead(pin) * 3300 / 1023;
#endif
}

static int pwm(int pin, unsigned hz, unsigned duty16) {
#if defined(ARDUINO_ARCH_ESP32) && ESP_ARDUINO_VERSION_MAJOR >= 3
    static int attached[64];
    static unsigned at_hz[64];
    if (pin < 0 || pin >= 64) return -1;
    if (hz == 0) { if (attached[pin]) { ledcDetach(pin); attached[pin] = 0; } return 0; }
    if (!attached[pin] || at_hz[pin] != hz) {
        if (attached[pin]) ledcDetach(pin);
        if (!ledcAttach(pin, hz, 12)) return -1;
        attached[pin] = 1;
        at_hz[pin] = hz;
    }
    ledcWrite(pin, (uint32_t)duty16 * 4095u / 65535u);
    return 0;
#else
#if defined(ARDUINO_ARCH_RP2040)
    analogWriteFreq(hz ? hz : 1000);
    analogWriteRange(65535);
    analogWrite(pin, hz ? duty16 : 0);
#else
    analogWrite(pin, hz ? (int)(duty16 >> 8) : 0);
#endif
    return 0;
#endif
}

/* ---- I2C ---- */
static TwoWire *i2c_bus(int bus) {
#if defined(ARDUINO_ARCH_ESP32)
#if (ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 4, 0) && SOC_I2C_NUM > 1) || (ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 4, 0) && SOC_HP_I2C_NUM > 1)
    if (bus == 1) return &Wire1;
#endif
#elif (defined(WIRE_INTERFACES_COUNT) && WIRE_INTERFACES_COUNT > 1) || defined(ARDUINO_ARCH_RP2040)
    if (bus == 1) return &Wire1;
#endif
    return bus == 0 ? &Wire : 0;
}

static int i2c_begin(int bus, int sda, int scl, unsigned hz) {
    TwoWire *w = i2c_bus(bus);
    if (!w) return -1;
#if defined(ARDUINO_ARCH_ESP32)
    if (sda >= 0 && scl >= 0) w->begin(sda, scl, hz ? hz : 100000); else w->begin();
#elif defined(ARDUINO_ARCH_ESP8266)
    if (sda >= 0 && scl >= 0) w->begin(sda, scl); else w->begin();
#elif defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_STM32)
    if (sda >= 0) w->setSDA(sda);
    if (scl >= 0) w->setSCL(scl);
    w->begin();
#else
    (void)sda; (void)scl;
    w->begin();
#endif
    w->setClock(hz ? hz : 100000);
    return 0;
}

static int i2c_write(int bus, int addr, const unsigned char *p, int n, bool stop) {
    TwoWire *w = i2c_bus(bus);
    if (!w) return -1;
    w->beginTransmission((uint8_t)addr);
    if (n > 0) w->write(p, (size_t)n);
    return w->endTransmission(stop) == 0 ? 0 : -1;
}

static int i2c_read(int bus, int addr, unsigned char *p, int n) {
    TwoWire *w = i2c_bus(bus);
    if (!w || n <= 0) return -1;
    if ((int)w->requestFrom((uint8_t)addr, (uint8_t)n) != n) return -1;
    for (int i = 0; i < n; i++) p[i] = (unsigned char)w->read();
    return 0;
}

/* ---- SPI ---- */
static unsigned spi_hz = 1000000;
static int spi_on;

static int spi_begin(int bus, int sck, int mosi, int miso, unsigned hz) {
    if (bus != 0) return -1;
    spi_hz = hz ? hz : 1000000;
    if (spi_on) return 0;
#if defined(ARDUINO_ARCH_ESP32)
    SPI.begin(sck, miso, mosi);
#elif defined(ARDUINO_ARCH_RP2040)
    if (sck >= 0) SPI.setSCK(sck);
    if (mosi >= 0) SPI.setTX(mosi);
    if (miso >= 0) SPI.setRX(miso);
    SPI.begin();
#else
    (void)sck; (void)mosi; (void)miso;
    SPI.begin();
#endif
    spi_on = 1;
    return 0;
}

static int spi_transfer(int bus, int cs, unsigned char *p, int n, int mode) {
    if (bus != 0 || !spi_on || n <= 0) return -1;
    static const uint8_t modes[4] = {SPI_MODE0, SPI_MODE1, SPI_MODE2, SPI_MODE3};
    if (cs >= 0) { pinMode(cs, OUTPUT); digitalWrite(cs, LOW); }
    SPI.beginTransaction(SPISettings(spi_hz, MSBFIRST, modes[mode & 3]));
    SPI.transfer(p, (size_t)n);
    SPI.endTransaction();
    if (cs >= 0) digitalWrite(cs, HIGH);
    return 0;
}

/* ---- Serial1 / Serial2 ---- */
static HardwareSerial *uart(int port) {
#if defined(ARDUINO_ARCH_ESP32)
    if (port == 1) return &Serial1;
#if SOC_UART_NUM > 2
    if (port == 2) return &Serial2;
#endif
#elif defined(HAVE_HWSERIAL1) || defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_STM32) || defined(ARDUINO_ARCH_SAMD) || defined(ARDUINO_ARCH_NRF52) || defined(TEENSYDUINO)
    if (port == 1) return (HardwareSerial *)&Serial1;
#endif
    (void)port;
    return 0;
}

static int uart_begin(int port, unsigned long baud, int tx, int rx) {
    HardwareSerial *s = uart(port);
    if (!s) return -1;
#if defined(ARDUINO_ARCH_ESP32)
    s->begin(baud, SERIAL_8N1, rx, tx);
#elif defined(ARDUINO_ARCH_RP2040)
    if (tx >= 0) Serial1.setTX(tx);
    if (rx >= 0) Serial1.setRX(rx);
    s->begin(baud);
#else
    (void)tx; (void)rx;
    s->begin(baud);
#endif
    return 0;
}

/* ---- DHT and 1-Wire, timed by hand (a pin pulled up when released) ---- */
static void line_low(int pin) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
static void line_release(int pin) { pinMode(pin, INPUT_PULLUP); }

static int wait_level(int pin, int level, unsigned long max_us) {
    unsigned long t0 = micros();
    while (digitalRead(pin) != level) if (micros() - t0 > max_us) return -1;
    return (int)(micros() - t0);
}

static int dht_read(int pin, int kind, unsigned char *out) {
    unsigned char b[5] = {0};
    line_low(pin);
    delay(kind == 11 ? 20 : 2);
    noInterrupts();
    line_release(pin);
    int ok = wait_level(pin, 0, 100) >= 0 && wait_level(pin, 1, 100) >= 0 && wait_level(pin, 0, 100) >= 0;
    for (int i = 0; i < 40 && ok; i++) {
        if (wait_level(pin, 1, 80) < 0) { ok = 0; break; }
        int high = wait_level(pin, 0, 100);
        if (high < 0) { ok = 0; break; }
        b[i / 8] = (unsigned char)((b[i / 8] << 1) | (high > 40));
    }
    interrupts();
    if (!ok || (unsigned char)(b[0] + b[1] + b[2] + b[3]) != b[4]) return -1;
    memcpy(out, b, 5);
    return 0;
}

static int ow_reset(int pin) {
    line_low(pin);
    delayMicroseconds(480);
    noInterrupts();
    line_release(pin);
    delayMicroseconds(70);
    int present = digitalRead(pin) == LOW;
    interrupts();
    delayMicroseconds(410);
    return present;
}

static void ow_write(int pin, int byte) {
    for (int i = 0; i < 8; i++) {
        int bit = (byte >> i) & 1;
        noInterrupts();
        line_low(pin);
        delayMicroseconds(bit ? 6 : 60);
        line_release(pin);
        interrupts();
        delayMicroseconds(bit ? 64 : 10);
    }
}

static int ow_read(int pin) {
    int v = 0;
    for (int i = 0; i < 8; i++) {
        noInterrupts();
        line_low(pin);
        delayMicroseconds(6);
        line_release(pin);
        delayMicroseconds(9);
        int bit = digitalRead(pin) == HIGH;
        interrupts();
        delayMicroseconds(55);
        v |= bit << i;
    }
    return v;
}

#if SLOP_SOCKETS
static socklen_t to_sa(u64 a, struct sockaddr_storage *out) {
    const unsigned char *p = (const unsigned char *)PT(a);
    memset(out, 0, sizeof *out);
    struct sockaddr_in *s = (struct sockaddr_in *)out;
    s->sin_len = sizeof *s;
    s->sin_family = AF_INET;
    memcpy(&s->sin_port, p + 2, 2);
    memcpy(&s->sin_addr, p + 4, 4);
    return sizeof *s;
}

static void from_sa(const struct sockaddr_storage *in, u64 a) {
    unsigned char *p = (unsigned char *)PT(a);
    const struct sockaddr_in *s = (const struct sockaddr_in *)in;
    memset(p, 0, 28);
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
#endif

#if defined(ARDUINO_ARCH_ESP32) && ESP_ARDUINO_VERSION_MAJOR >= 3
static int neopixel(int pin, const unsigned char *p, size_t n) {
    static int ready[64];
    if (pin < 0 || pin >= 64) return -1;
    if (!ready[pin]) { if (!rmtInit(pin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000)) return -1; ready[pin] = 1; }
    rmt_data_t *d = (rmt_data_t *)malloc(n * 8 * sizeof(rmt_data_t));
    if (!d) return -1;
    for (size_t i = 0; i < n * 8; i++) {
        int bit = (p[i / 8] >> (7 - i % 8)) & 1;
        d[i].level0 = 1;
        d[i].duration0 = bit ? 9 : 3;
        d[i].level1 = 0;
        d[i].duration1 = bit ? 3 : 9;
    }
    bool ok = rmtWrite(pin, d, n * 8, RMT_WAIT_FOR_EVER);
    free(d);
    delayMicroseconds(80);
    return ok ? 0 : -1;
}
#endif

u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    (void)e; (void)f;
    switch (n) {
    case 1000: Serial.write((const uint8_t *)PT(b), (size_t)c); return c;
    case 1001: return a == 0 ? (u64)console_read((unsigned char *)PT(b), (long)c) : (u64)-1;
    case 1002: Serial.flush(); slop_exit((int)a); return 0;
    case 1003: return (u64)micros() * 1000u;
#if defined(ARDUINO_ARCH_ESP32)
    case 1004: return (u64)time(0);
#else
    case 1004: return millis() / 1000u;
#endif
    case 1005: hal_sleep_us(a); return 0;
    case 1006: return a ? 0 : (u64)(uintptr_t)heap_p;
    case 1007: return a ? 0 : heap_n;
    case 1008:
#if defined(ARDUINO_ARCH_ESP32)
        esp_fill_random(PT(a), (size_t)b);
#else
        for (u64 i = 0; i < b; i++) ((unsigned char *)PT(a))[i] = (unsigned char)random(256);
#endif
        return b;
    case 1009: return (u64)-1;
#ifdef ARDUINO_BOARD
    case 1013: return (u64)(uintptr_t)ARDUINO_BOARD;
#else
    case 1013: return (u64)(uintptr_t)"arduino";
#endif
    case 1014:
        Serial.flush();
#if defined(ARDUINO_ARCH_ESP32) || defined(ARDUINO_ARCH_ESP8266)
        ESP.restart();
#elif defined(ARDUINO_ARCH_RP2040)
        rp2040.reboot();
#elif defined(__arm__)
        NVIC_SystemReset();
#endif
        return 0;
    case 1015:
        Serial.flush();
#if defined(ARDUINO_ARCH_ESP32)
        esp_deep_sleep(a);
#elif defined(ARDUINO_ARCH_ESP8266)
        ESP.deepSleep(a);
#else
        hal_sleep_us(a);
        slop_exit(0);
#endif
        return 0;
    case 1016:
#if defined(ARDUINO_ARCH_ESP32) || defined(ARDUINO_ARCH_ESP8266)
        return ESP.getFreeHeap();
#elif defined(ARDUINO_ARCH_RP2040)
        return rp2040.getFreeHeap();
#else
        return heap_n;
#endif
#if defined(ARDUINO_ARCH_ESP32)
    case 1017: return getCpuFrequencyMhz();
#elif defined(F_CPU)
    case 1017: return F_CPU / 1000000u;
#endif
    case 1018: yield(); return 0;
    case 1020: pin_mode((int)a, (int)b); return 0;
    case 1021: digitalWrite((int)a, b ? HIGH : LOW); return 0;
    case 1022: return digitalRead((int)a) == HIGH;
    case 1023: return (u64)analogRead((int)a);
    case 1024: return (u64)analog_mv((int)a);
    case 1025: return (u64)(i64)pwm((int)a, (unsigned)b, (unsigned)c);
#if defined(ARDUINO_ARCH_ESP32) && SOC_DAC_SUPPORTED
    case 1026: dacWrite((uint8_t)a, (uint8_t)b); return 0;
#endif
#if defined(ARDUINO_ARCH_ESP32) && SOC_TOUCH_SENSOR_SUPPORTED
    case 1027: return (u64)touchRead((uint8_t)a);
#endif
    case 1028: return (u64)pulseIn((uint8_t)a, b ? HIGH : LOW, c ? (unsigned long)c : 1000000ul);
#if defined(ARDUINO_ARCH_ESP32) && ESP_ARDUINO_VERSION_MAJOR >= 3
    case 1029: return (u64)(i64)neopixel((int)a, (const unsigned char *)PT(b), (size_t)c);
#endif
    case 1030: return (u64)(i64)i2c_begin((int)a, (int)(i64)b, (int)(i64)c, (unsigned)d);
    case 1031: return (u64)(i64)i2c_write((int)a, (int)b, (const unsigned char *)PT(c), (int)d, true);
    case 1032: return (u64)(i64)i2c_read((int)a, (int)b, (unsigned char *)PT(c), (int)d);
    case 1033: if (i2c_write((int)a, (int)b, (const unsigned char *)PT(c), (int)d, false) != 0) return (u64)-1;
        return (u64)(i64)i2c_read((int)a, (int)b, (unsigned char *)PT(e), (int)f);
    case 1040: return (u64)(i64)spi_begin((int)a, (int)(i64)b, (int)(i64)c, (int)(i64)d, (unsigned)e);
    case 1041: return (u64)(i64)spi_transfer((int)a, (int)(i64)b, (unsigned char *)PT(c), (int)d, (int)e);
    case 1050: return (u64)(i64)uart_begin((int)a, (unsigned long)b, (int)(i64)c, (int)(i64)d);
    case 1051: { HardwareSerial *s = uart((int)a); return s ? (u64)s->write((const uint8_t *)PT(b), (size_t)c) : (u64)-1; }
    case 1052: { HardwareSerial *s = uart((int)a); if (!s) return (u64)-1;
        u64 k = 0; while (k < c && s->available() > 0) ((unsigned char *)PT(b))[k++] = (unsigned char)s->read(); return k; }
#if SLOP_WIFI
    case 1060: {
        WiFi.mode(WIFI_STA);
        WiFi.begin(CS(a), CS(b));
        unsigned long t0 = millis(), ms = c ? (unsigned long)c : 15000ul;
        while (WiFi.status() != WL_CONNECTED && millis() - t0 < ms) delay(100);
        return WiFi.status() == WL_CONNECTED;
    }
    case 1061: {
        String ip = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
        if (ip == "0.0.0.0") return 0;
        memcpy(PT(a), ip.c_str(), ip.length());
        return ip.length();
    }
    case 1062: WiFi.disconnect(); return 1;
    case 1063: return WiFi.softAP(CS(a), CS(b)) ? 1 : 0;
#endif
#if SLOP_SOCKETS
    case 1070: return (u64)(i64)socket(AF_INET, b == 2 ? SOCK_DGRAM : SOCK_STREAM, 0);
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
    case 1084: {
        IPAddress ip;
        if (!WiFi.hostByName(CS(a), ip)) return 0;
        String t = ip.toString();
        memcpy(PT(b), t.c_str(), t.length());
        return t.length();
    }
    case 1010: close((int)a); return 0;
#else
    case 1010: return 0;
#endif
    case 1090: return (u64)(i64)dht_read((int)a, (int)b, (unsigned char *)PT(c));
    case 1091: return (u64)ow_reset((int)a);
    case 1092: ow_write((int)a, (int)b); return 0;
    case 1093: return (u64)ow_read((int)a);
    case 1098: free(PT(a)); return 0;
    case 1099: return (u64)(uintptr_t)calloc(1, (size_t)a);
    }
    return (u64)-38;
}
