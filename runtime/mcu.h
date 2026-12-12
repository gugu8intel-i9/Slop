/* ---- Slop C output: shared header ----
   The program below was ARM64 machine code; each line is one instruction.
   Registers x0-x30, sp and v0-v31 are 64-bit variables. Memory comes from
   the board (slop_hal 1006/1007). Needs GNU C (gcc or clang): "&&label".

   Settings (define before building, e.g. -DSLOP_STACK_BYTES=16384):
     SLOP_STACK_BYTES  stack for calls and values (default 16 KB; a program
                       that needs more stops with "Slop: out of stack space")
     SLOP_UNALIGNED    allow 8-byte reads at any address (chips that trap)

   The board file defines:
     u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f);
     u64 slop_cycles(void); u64 slop_cycles_hz(void);
   and calls slop_main() once. slop_hal numbers:
     1000 write(fd,p,n)  1001 read(fd,p,n)  1002 exit(code)  1003 clock ns
     1004 unix time  1005 sleep us  1006 heap start(k)  1007 heap size(k)
     1008 random(p,n)  1009 open(path,write)  1010 close  1011 size(fd)
     1012 remove(path)  1013 board name  1014 restart  1015 deep sleep us
     1016 free memory  1017 cpu MHz  1018 yield  1019 mkdir  1020 pin mode
     1021 pin write  1022 pin read  1023 analog read  1024 analog mV
     1025 pwm(pin,hz,duty of 65535)  1026 dac  1027 touch  1028 pulse in
     1029 neopixel(pin,p,n)  1030 i2c begin(bus,sda,scl,hz)
     1031 i2c write(bus,addr,p,n)  1032 i2c read(bus,addr,p,n)
     1033 i2c write+read(bus,addr,wp,wn,rp,rn)  1040 spi begin(bus,sck,mosi,miso,hz)
     1041 spi transfer(bus,cs,p,n,mode)  1050 uart begin(port,baud,tx,rx)
     1051 uart write(port,p,n)  1052 uart read(port,p,n)
     1060 wifi connect(ssid,pass,ms)  1061 wifi ip(buf)  1062 wifi off
     1063 wifi access point(ssid,pass)  1070 socket(family,kind)
     1072 bind(fd,addr,n)  1073 listen  1074 accept  1075 connect(fd,addr,n)
     1076 send(fd,p,n)  1077 sendto(fd,p,n,addr,an)  1078 recvfrom(fd,p,n,addr)
     1079 shutdown  1080 timeout(fd,ms)  1081 nodelay  1082 ready(fd,ms)
     1083 wait(fds,n,ms,out,max)  1084 resolve(host,buf)
     1090 dht(pin,kind,out5)  1091 1-wire reset(pin)  1092 1-wire write(pin,b)
     1093 1-wire read(pin)  1098 free(p)  1099 malloc zeroed(n)
   Memory blocks k = 0, 1, 2 (biggest first); size 0 for block 1 means
   one block that Slop splits itself.
   Socket addresses use the Linux layout (family 2 or 10 in the first byte).
   Unknown numbers return -38. */
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <setjmp.h>

#ifndef SLOP_H
#define SLOP_H
typedef uint64_t u64;
typedef int64_t i64;
#ifdef __cplusplus
extern "C" {
#endif
u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f);
u64 slop_cycles(void);
u64 slop_cycles_hz(void);
int slop_main(void);
void slop_exit(int code);
#ifdef __cplusplus
}
#endif
#endif

#ifndef SLOP_STACK_BYTES
#define SLOP_STACK_BYTES 16384
#endif
#define SLOP_STACK_WORDS (SLOP_STACK_BYTES / 8)
/* room kept below each function's values for the pushes inside it */
#define SLOP_STACK_SPARE 256
#define SLOP_NOINLINE __attribute__((noinline))

#define W(x) ((u64)(uint32_t)(x))
#define W32(x) W(x)
#define W64(x) ((u64)(x))
#define ASR64(x, a) ((u64)((i64)(x) >> (a)))
#define ASR32(x, a) W((int32_t)(uint32_t)(x) >> (a))
#define ROR64(x, a) slop_ror64((x), (a))
#define ROR32(x, a) slop_ror32((x), (a))
#define SLOP_FENCE() __sync_synchronize()

#ifdef SLOP_UNALIGNED
typedef struct __attribute__((packed)) { uint16_t v; } slop_p16;
typedef struct __attribute__((packed)) { uint32_t v; } slop_p32;
typedef struct __attribute__((packed)) { uint64_t v; } slop_p64;
#define M8(a) (*(uint8_t *)(uintptr_t)(a))
#define M16(a) (((slop_p16 *)(uintptr_t)(a))->v)
#define M32(a) (((slop_p32 *)(uintptr_t)(a))->v)
#define M64(a) (((slop_p64 *)(uintptr_t)(a))->v)
#else
#define M8(a) (*(uint8_t *)(uintptr_t)(a))
#define M16(a) (*(uint16_t *)(uintptr_t)(a))
#define M32(a) (*(uint32_t *)(uintptr_t)(a))
#define M64(a) (*(uint64_t *)(uintptr_t)(a))
#endif

static inline u64 slop_ror64(u64 x, unsigned a) { a &= 63; return a ? (x >> a) | (x << (64 - a)) : x; }
static inline u64 slop_ror32(u64 x, unsigned a) { uint32_t v = (uint32_t)x; a &= 31; return a ? (uint32_t)((v >> a) | (v << (32 - a))) : v; }
static inline double F64(u64 v) { double d; memcpy(&d, &v, 8); return d; }
static inline u64 D2U(double d) { u64 v; memcpy(&v, &d, 8); return v; }
static inline float F32(u64 v) { float f; uint32_t u = (uint32_t)v; memcpy(&f, &u, 4); return f; }
static inline u64 S2U(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
#ifdef SLOP_FAST_FMA
#define FMA(a, b, c) ((a) * (b) + (c))
#define FMAF(a, b, c) ((a) * (b) + (c))
#else
#define FMA(a, b, c) fma((a), (b), (c))
#define FMAF(a, b, c) fmaf((a), (b), (c))
#endif
static inline double slop_fmax(double a, double b) { if (a != a || b != b) return a + b; return a > b ? a : (b > a ? b : (signbit(a) ? b : a)); }
static inline double slop_fmin(double a, double b) { if (a != a || b != b) return a + b; return a < b ? a : (b < a ? b : (signbit(a) ? a : b)); }
static inline float slop_fmaxf(float a, float b) { if (a != a || b != b) return a + b; return a > b ? a : (b > a ? b : (signbit(a) ? b : a)); }
static inline float slop_fminf(float a, float b) { if (a != a || b != b) return a + b; return a < b ? a : (b < a ? b : (signbit(a) ? a : b)); }
#define UDIV64(a, b) slop_udiv64((a), (b))
#define SDIV64(a, b) slop_sdiv64((a), (b))
#define UDIV32(a, b) slop_udiv32((a), (b))
#define SDIV32(a, b) slop_sdiv32((a), (b))
static inline u64 slop_udiv64(u64 a, u64 b) { return b ? a / b : 0; }
static inline u64 slop_sdiv64(u64 a, u64 b) {
    if (!b) return 0;
    if ((i64)b == -1) return 0 - a;
    return (u64)((i64)a / (i64)b);
}
static inline u64 slop_udiv32(u64 a, u64 b) { uint32_t x = (uint32_t)a, y = (uint32_t)b; return y ? x / y : 0; }
static inline u64 slop_sdiv32(u64 a, u64 b) {
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (!y) return 0;
    if (y == -1) return W(0u - (uint32_t)x);
    return W(x / y);
}
static inline u64 slop_umulh(u64 a, u64 b) {
#ifdef __SIZEOF_INT128__
    return (u64)(((unsigned __int128)a * b) >> 64);
#else
    u64 al = (uint32_t)a, ah = a >> 32, bl = (uint32_t)b, bh = b >> 32;
    u64 ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    u64 mid = (ll >> 32) + (uint32_t)lh + (uint32_t)hl;
    return hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
#endif
}
static inline u64 slop_smulh(u64 a, u64 b) {
    u64 h = slop_umulh(a, b);
    if ((i64)a < 0) h -= b;
    if ((i64)b < 0) h -= a;
    return h;
}
static inline u64 slop_clz64(u64 x) { return x ? (u64)__builtin_clzll(x) : 64; }
static inline u64 slop_clz32(u64 x) { return (uint32_t)x ? (u64)__builtin_clz((uint32_t)x) : 32; }
static inline u64 slop_rbit64(u64 x) { u64 r = 0; for (int i = 0; i < 64; i++) { r = (r << 1) | (x & 1); x >>= 1; } return r; }
static inline u64 slop_rbit32(u64 x) { uint32_t r = 0, v = (uint32_t)x; for (int i = 0; i < 32; i++) { r = (r << 1) | (v & 1); v >>= 1; } return r; }
static inline u64 slop_bswap64(u64 x) { return __builtin_bswap64(x); }
static inline u64 slop_bswap32(u64 x) { return __builtin_bswap32((uint32_t)x); }
/* float -> int the ARM way: NaN is 0, too big is the nearest limit */
static inline u64 slop_f2i64(double d) {
    if (d != d) return 0;
    if (d >= 9223372036854775807.0) return (u64)INT64_MAX;
    if (d <= -9223372036854775808.0) return (u64)INT64_MIN;
    return (u64)(i64)d;
}
static inline u64 slop_f2i32(double d) {
    if (d != d) return 0;
    if (d >= 2147483647.0) return 2147483647u;
    if (d <= -2147483648.0) return 0x80000000u;
    return W((int32_t)d);
}
static inline u64 slop_f2u64(double d) {
    if (d != d || d <= 0) return 0;
    if (d >= 18446744073709551615.0) return UINT64_MAX;
    return (u64)d;
}
static inline u64 slop_f2u32(double d) {
    if (d != d || d <= 0) return 0;
    if (d >= 4294967295.0) return 4294967295u;
    return (u64)(uint32_t)d;
}
/* condition cc from the last flag-setting instruction (kind fk) */
static inline int slop_cc(int fk, u64 a, u64 b, int cc) {
    int n = 0, z = 0, c = 0, v = 0;
    if (fk == 1) { u64 r = a - b; n = r >> 63; z = r == 0; c = a >= b; v = ((a ^ b) & (a ^ r)) >> 63; }
    else if (fk == 2) { uint32_t x = a, y = b, r = x - y; n = r >> 31; z = r == 0; c = x >= y; v = ((x ^ y) & (x ^ r)) >> 31; }
    else if (fk == 3) { u64 r = a + b; n = r >> 63; z = r == 0; c = r < a; v = (~(a ^ b) & (a ^ r)) >> 63; }
    else if (fk == 4) { uint32_t x = a, y = b, r = x + y; n = r >> 31; z = r == 0; c = r < x; v = (~(x ^ y) & (x ^ r)) >> 31; }
    else if (fk == 5) { n = (i64)a < 0; z = a == 0; }
    else if (fk == 6) { n = (int32_t)a < 0; z = (uint32_t)a == 0; }
    else if (fk == 7 || fk == 8) {
        double x = fk == 7 ? F64(a) : F32(a), y = fk == 7 ? F64(b) : F32(b);
        if (x != x || y != y) { c = 1; v = 1; }
        else if (x == y) { z = 1; c = 1; }
        else if (x < y) { n = 1; }
        else { c = 1; }
    } else if (fk == 9) { n = (a >> 3) & 1; z = (a >> 2) & 1; c = (a >> 1) & 1; v = a & 1; }
    int r;
    switch (cc >> 1) {
    case 0: r = z; break;
    case 1: r = c; break;
    case 2: r = n; break;
    case 3: r = v; break;
    case 4: r = c && !z; break;
    case 5: r = n == v; break;
    case 6: r = !z && n == v; break;
    default: return 1;
    }
    return (cc & 1) ? !r : r;
}

static u64 slop_stack[SLOP_STACK_WORDS] __attribute__((aligned(16)));
static jmp_buf slop_jb;
static int slop_code;
static void slop_trap(void) {
    static const char m[] = "Slop: stopped (internal trap)\n";
    slop_hal(1000, 2, (u64)(uintptr_t)m, sizeof m - 1, 0, 0, 0);
    slop_exit(134);
}
void slop_exit(int code) {
    slop_code = code;
    longjmp(slop_jb, 1);
}
static SLOP_NOINLINE void slop_stack_full(void) {
    static const char m[] = "Slop: out of stack space (calls nested too deep; raise SLOP_STACK_BYTES)\n";
    slop_hal(1000, 2, (u64)(uintptr_t)m, sizeof m - 1, 0, 0, 0);
    slop_exit(1);
}
#define SLOP_STACK_CHECK(p) do { if (__builtin_expect((p) < (u64)(uintptr_t)(slop_stack + SLOP_STACK_SPARE), 0)) slop_stack_full(); } while (0)
static int slop_run(void);
int slop_main(void) {
    if (setjmp(slop_jb)) return slop_code;
    slop_run();
    return 0;
}
/* ---- the program ---- */
