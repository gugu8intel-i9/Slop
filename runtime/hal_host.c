/* ---- Slop board file: a desktop computer (Linux, macOS, other POSIX) ----
   Runs the C output on a normal computer, for trying programs before
   flashing them. Pins, I2C and the rest are simulated: pin writes are
   remembered, analog pins read pin*10, and a few sensors answer on I2C
   (BME280 0x76, MPU6050 0x68, BH1750 0x23, SHT31 0x44), plus a DHT11, a
   DS18B20 and an HC-SR04 (10 cm), so drivers can be tested. Set SLOP_SIM_LOG=1 to see every pin and bus action. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <signal.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 /* macOS: SIGPIPE is ignored in main instead */
#endif

#ifndef SLOP_HEAP_BYTES
#define SLOP_HEAP_BYTES (64u * 1024 * 1024)
#endif

static unsigned char *slop_heap;
static int slop_sim_log;
static int slop_pins[256];
static int slop_pin_modes[256];

#define CS(p) ((const char *)(uintptr_t)(p))
#define PT(p) ((void *)(uintptr_t)(p))

static void slog(const char *fmt, long a, long b, long c) {
    if (slop_sim_log) { fprintf(stderr, "[board] "); fprintf(stderr, fmt, a, b, c); fprintf(stderr, "\n"); }
}

/* ---- simulated I2C sensors: a register file per address ---- */
static unsigned char sim_regs[128][256];
static int sim_reg_ptr[128];
static int sim_ready;
static int ow_pos;
static void sim_init(void) {
    if (sim_ready) return;
    sim_ready = 1;
    /* BME280 at 0x76: chip id 0x60, the datasheet's example calibration, raw readings */
    unsigned char *b = sim_regs[0x76];
    b[0xD0] = 0x60;
    static const unsigned char cal[26] = {0x70, 0x6B, 0x43, 0x67, 0x18, 0xFC, 0x7D, 0x8E, 0x43, 0xD6, 0xD0, 0x0B,
                                          0x27, 0x0B, 0x8C, 0x00, 0xF9, 0xFF, 0x8C, 0x3C, 0xF8, 0xC6, 0x70, 0x17, 0x00, 0x4B};
    memcpy(b + 0x88, cal, 26);
    static const unsigned char hcal[8] = {0x00, 0x6A, 0x01, 0x00, 0x13, 0x29, 0x03, 0x1E};
    memcpy(b + 0xE1, hcal + 1, 7);
    b[0xA1] = 0x4B;
    static const unsigned char raw[8] = {0x65, 0x5A, 0xC0, 0x7E, 0xED, 0x00, 0x6E, 0x8A};
    memcpy(b + 0xF7, raw, 8);
    /* MPU6050 at 0x68: who-am-i 0x68; 1 g on z, small rotation, 25 C */
    unsigned char *m = sim_regs[0x68];
    m[0x75] = 0x68;
    static const unsigned char acc[14] = {0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0xF2, 0x50, 0x00, 0x83, 0xFF, 0x7D, 0x00, 0x00};
    memcpy(m + 0x3B, acc, 14);
    /* SHT31 at 0x44 and BH1750 at 0x23 answer reads with fixed bytes */
    static const unsigned char sht[6] = {0x66, 0x66, 0x93, 0x80, 0x00, 0xA2};
    memcpy(sim_regs[0x44], sht, 6);
    sim_regs[0x23][0] = 0x01;
    sim_regs[0x23][1] = 0x2C;
}
static int sim_present(int a) { sim_init(); return a == 0x76 || a == 0x68 || a == 0x44 || a == 0x23; }
static int sim_write(int addr, const unsigned char *p, int n) {
    if (!sim_present(addr)) return -1;
    if (addr == 0x44 || addr == 0x23) { sim_reg_ptr[addr] = 0; return 0; }
    if (n > 0) sim_reg_ptr[addr] = p[0];
    for (int i = 1; i < n; i++) {
        int r = (sim_reg_ptr[addr] + i - 1) & 255;
        if (!(addr == 0x76 && (r == 0xD0 || (r >= 0x88 && r < 0xA2) || r >= 0xE1))) sim_regs[addr][r] = p[i];
    }
    return 0;
}
static int sim_read(int addr, unsigned char *p, int n) {
    if (!sim_present(addr)) return -1;
    for (int i = 0; i < n; i++) p[i] = sim_regs[addr][(sim_reg_ptr[addr] + i) & 255];
    sim_reg_ptr[addr] = (sim_reg_ptr[addr] + n) & 255;
    return 0;
}

/* Linux-layout socket address -> this system's */
static socklen_t to_sa(u64 a, u64 n, struct sockaddr_storage *out) {
    const unsigned char *p = (const unsigned char *)PT(a);
    memset(out, 0, sizeof *out);
    if (p[0] == 10) {
        struct sockaddr_in6 *s = (struct sockaddr_in6 *)out;
        s->sin6_family = AF_INET6;
        memcpy(&s->sin6_port, p + 2, 2);
        memcpy(&s->sin6_addr, p + 8, 16);
        return sizeof *s;
    }
    struct sockaddr_in *s = (struct sockaddr_in *)out;
    s->sin_family = AF_INET;
    memcpy(&s->sin_port, p + 2, 2);
    memcpy(&s->sin_addr, p + 4, 4);
    (void)n;
    return sizeof *s;
}
static void from_sa(const struct sockaddr_storage *in, u64 a) {
    unsigned char *p = (unsigned char *)PT(a);
    memset(p, 0, 28);
    if (in->ss_family == AF_INET6) {
        const struct sockaddr_in6 *s = (const struct sockaddr_in6 *)in;
        p[0] = 10;
        memcpy(p + 2, &s->sin6_port, 2);
        memcpy(p + 8, &s->sin6_addr, 16);
    } else {
        const struct sockaddr_in *s = (const struct sockaddr_in *)in;
        p[0] = 2;
        memcpy(p + 2, &s->sin_port, 2);
        memcpy(p + 4, &s->sin_addr, 4);
    }
}

static u64 now_ns(int real) {
    struct timespec t;
    clock_gettime(real ? CLOCK_REALTIME : CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000000u + (u64)t.tv_nsec;
}

u64 slop_cycles(void) { return now_ns(0); }
u64 slop_cycles_hz(void) { return 1000000000u; }

u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    (void)f;
    switch (n) {
    case 1000: { long r = write((int)a, PT(b), (size_t)c); return (u64)(r < 0 ? -errno : r); }
    case 1001: { long r = read((int)a, PT(b), (size_t)c); return (u64)(r < 0 ? -errno : r); }
    case 1002: fflush(stdout); slop_exit((int)a); return 0;
    case 1003: return now_ns(0);
    case 1004: return now_ns(1) / 1000000000u;
    case 1005: { struct timespec t = {(time_t)(a / 1000000), (long)(a % 1000000) * 1000}; nanosleep(&t, 0); return 0; }
    case 1006: return a ? 0 : (u64)(uintptr_t)slop_heap;
    case 1007: return a ? 0 : SLOP_HEAP_BYTES;
    case 1008: {
        int fd = open("/dev/urandom", O_RDONLY);
        long got = fd >= 0 ? read(fd, PT(a), (size_t)b) : -1;
        if (fd >= 0) close(fd);
        if (got != (long)b) for (u64 i = 0; i < b; i++) ((unsigned char *)PT(a))[i] = (unsigned char)rand();
        return b;
    }
    case 1009: { int fd = b ? open(CS(a), O_WRONLY | O_CREAT | O_TRUNC, 0644) : open(CS(a), O_RDONLY); return (u64)(i64)(fd < 0 ? -errno : fd); }
    case 1010: close((int)a); return 0;
    case 1011: { struct stat st; if (fstat((int)a, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) return (u64)-1; return (u64)st.st_size; }
    case 1012: return (u64)(i64)unlink(CS(a));
    case 1013: return (u64)(uintptr_t)"computer (simulated board)";
    case 1014: slog("restart", 0, 0, 0); fflush(stdout); slop_exit(0); return 0;
    case 1015: slog("deep sleep %ld us", (long)a, 0, 0); fflush(stdout); slop_exit(0); return 0;
    case 1016: return SLOP_HEAP_BYTES;
    case 1017: return 240;
    case 1018: return 0;
    case 1019: return (u64)(i64)mkdir(CS(a), 0755);
    case 1020: slop_pin_modes[a & 255] = (int)b; slog("pin %ld mode %ld", (long)a, (long)b, 0); return 0;
    case 1021: slop_pins[a & 255] = b != 0; slog("pin %ld = %ld", (long)a, (long)(b != 0), 0); return 0;
    case 1022: return slop_pin_modes[a & 255] == 2 && !slop_pins[a & 255] ? 1 : (u64)slop_pins[a & 255];
    case 1023: return (a * 10) & 4095;
    case 1024: return (a * 10) & 4095;
    case 1025: slog("pwm pin %ld %ld Hz duty %ld/65535", (long)a, (long)b, (long)c); return 0;
    case 1026: slog("dac pin %ld = %ld", (long)a, (long)b, 0); return 0;
    case 1027: return 500;
    case 1028: return 580;
    case 1029: slog("neopixel pin %ld, %ld bytes", (long)a, (long)c, 0); return 0;
    case 1030: slog("i2c %ld sda %ld scl %ld", (long)a, (long)b, (long)c); return 0;
    case 1031: return (u64)(i64)sim_write((int)b, (const unsigned char *)PT(c), (int)d);
    case 1032: return (u64)(i64)sim_read((int)b, (unsigned char *)PT(c), (int)d);
    case 1033: if (sim_write((int)b, (const unsigned char *)PT(c), (int)d) != 0) return (u64)-1;
        return (u64)(i64)sim_read((int)b, (unsigned char *)PT(e), (int)f);
    case 1040: slog("spi %ld sck %ld mosi %ld", (long)a, (long)b, (long)c); return 0;
    case 1041: slog("spi transfer %ld bytes (cs %ld)", (long)d, (long)b, 0); return 0;
    case 1050: slog("uart %ld at %ld baud", (long)a, (long)b, 0); return 0;
    case 1051: if (slop_sim_log) { fprintf(stderr, "[board] uart %ld: ", (long)a); fwrite(PT(b), 1, (size_t)c, stderr); fprintf(stderr, "\n"); } return c;
    case 1052: return 0;
    case 1060: slog("wifi connect", 0, 0, 0); return 1;
    case 1061: memcpy(PT(a), "127.0.0.1", 9); return 9;
    case 1062: case 1063: return 1;
    case 1070: { int fd = socket(a == 10 ? AF_INET6 : AF_INET, b == 2 ? SOCK_DGRAM : SOCK_STREAM, 0);
        if (fd >= 0) { int one = 1; setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); }
        return (u64)(i64)fd; }
    case 1072: { struct sockaddr_storage s; socklen_t l = to_sa(b, c, &s); return (u64)(i64)bind((int)a, (struct sockaddr *)&s, l); }
    case 1073: return (u64)(i64)listen((int)a, (int)b);
    case 1074: return (u64)(i64)accept((int)a, 0, 0);
    case 1075: { struct sockaddr_storage s; socklen_t l = to_sa(b, c, &s); return (u64)(i64)connect((int)a, (struct sockaddr *)&s, l); }
    case 1076: { long r = send((int)a, PT(b), (size_t)c, MSG_NOSIGNAL); return (u64)(i64)r; }
    case 1077: { struct sockaddr_storage s; socklen_t l = to_sa(d, e, &s); return (u64)(i64)sendto((int)a, PT(b), (size_t)c, 0, (struct sockaddr *)&s, l); }
    case 1078: { struct sockaddr_storage s; socklen_t l = sizeof s; long r = recvfrom((int)a, PT(b), (size_t)c, 0, (struct sockaddr *)&s, &l);
        if (r >= 0 && d) from_sa(&s, d); return (u64)(i64)r; }
    case 1079: return (u64)(i64)shutdown((int)a, SHUT_RD);
    case 1080: { struct timeval tv = {(time_t)(b / 1000), (long)(b % 1000) * 1000}; return (u64)(i64)setsockopt((int)a, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); }
    case 1081: { int one = 1; return (u64)(i64)setsockopt((int)a, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); }
    case 1082: case 1083: {
        fd_set rs; FD_ZERO(&rs);
        int maxfd = -1, cnt = n == 1082 ? 1 : (int)b;
        const u64 *fds = n == 1082 ? &a : (const u64 *)PT(a);
        for (int i = 0; i < cnt; i++) { FD_SET((int)fds[i], &rs); if ((int)fds[i] > maxfd) maxfd = (int)fds[i]; }
        u64 ms = n == 1082 ? b : c;
        struct timeval tv = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000};
        int r = select(maxfd + 1, &rs, 0, 0, (i64)ms < 0 ? 0 : &tv);
        if (r <= 0 || n == 1082) return (u64)(i64)r;
        int k = 0;
        for (int i = 0; i < cnt && k < (int)e; i++) if (FD_ISSET((int)fds[i], &rs)) ((u64 *)PT(d))[k++] = fds[i];
        return (u64)k;
    }
    case 1084: {
        struct addrinfo hints, *res = 0;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_UNSPEC;
        if (getaddrinfo(CS(a), 0, &hints, &res) != 0 || !res) return 0;
        char buf[64] = {0};
        if (res->ai_family == AF_INET) inet_ntop(AF_INET, &((struct sockaddr_in *)res->ai_addr)->sin_addr, buf, sizeof buf);
        else inet_ntop(AF_INET6, &((struct sockaddr_in6 *)res->ai_addr)->sin6_addr, buf, sizeof buf);
        freeaddrinfo(res);
        memcpy(PT(b), buf, strlen(buf));
        return strlen(buf);
    }
    case 1090: { unsigned char *o = (unsigned char *)PT(c); o[0] = 45; o[1] = 0; o[2] = 23; o[3] = 5; o[4] = (unsigned char)(o[0] + o[1] + o[2] + o[3]); return 0; }
    case 1091: ow_pos = 0; return 1;
    case 1092: return 0;
    case 1093: { /* a DS18B20 reading 25.0625 C */
        static const unsigned char pad[9] = {0x91, 0x01, 0x4B, 0x46, 0x7F, 0xFF, 0x0F, 0x10, 0x25};
        return pad[ow_pos++ % 9]; }
    case 1098: free(PT(a)); return 0;
    case 1099: return (u64)(uintptr_t)calloc(1, (size_t)a);
    }
    return (u64)-38;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    slop_sim_log = getenv("SLOP_SIM_LOG") != 0;
    slop_heap = (unsigned char *)calloc(1, SLOP_HEAP_BYTES + 64);
    if (!slop_heap) { fprintf(stderr, "Slop: no memory\n"); return 1; }
    return slop_main();
}
