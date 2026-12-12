/* ---- Slop board file: any chip with a C library (newlib, picolibc) ----
   Printing goes to the C library's stdout (a UART, USB serial or the
   debugger, however your startup code sets it up). Memory is a static
   block of SLOP_HEAP_BYTES. Everything that touches the hardware calls a
   slop_board_* function: they are "weak", so define the ones your chip
   needs in another C file and they replace these do-nothing versions. */
#include <stdio.h>
#include <stdlib.h>

#ifndef SLOP_HEAP_BYTES
#define SLOP_HEAP_BYTES (96u * 1024)
#endif

static unsigned char slop_heap[SLOP_HEAP_BYTES] __attribute__((aligned(16)));

#define SLOP_WEAK __attribute__((weak))
SLOP_WEAK u64 slop_board_micros(void) { static u64 t; return t += 10; }
SLOP_WEAK void slop_board_sleep_us(u64 us) { u64 end = slop_board_micros() + us; while (slop_board_micros() < end) {} }
SLOP_WEAK void slop_board_pin_mode(int pin, int mode) { (void)pin; (void)mode; }
SLOP_WEAK void slop_board_pin_write(int pin, int v) { (void)pin; (void)v; }
SLOP_WEAK int slop_board_pin_read(int pin) { (void)pin; return 0; }
SLOP_WEAK int slop_board_analog_read(int pin) { (void)pin; return 0; }
SLOP_WEAK int slop_board_i2c_write(int bus, int addr, const unsigned char *p, int n) { (void)bus; (void)addr; (void)p; (void)n; return -1; }
SLOP_WEAK int slop_board_i2c_read(int bus, int addr, unsigned char *p, int n) { (void)bus; (void)addr; (void)p; (void)n; return -1; }
SLOP_WEAK void slop_board_restart(void) { slop_exit(0); }

#define PT(p) ((void *)(uintptr_t)(p))

u64 slop_cycles(void) { return slop_board_micros(); }
u64 slop_cycles_hz(void) { return 1000000u; }

u64 slop_hal(u64 n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    switch (n) {
    case 1000: fwrite(PT(b), 1, (size_t)c, a == 2 ? stderr : stdout); if (a == 2) fflush(stderr); return c;
    case 1001: return 0;
    case 1002: fflush(stdout); slop_exit((int)a); return 0;
    case 1003: return slop_board_micros() * 1000u;
    case 1004: return slop_board_micros() / 1000000u;
    case 1005: fflush(stdout); slop_board_sleep_us(a); return 0;
    case 1006: return a ? 0 : (u64)(uintptr_t)slop_heap;
    case 1007: return a ? 0 : SLOP_HEAP_BYTES;
    case 1008: for (u64 i = 0; i < b; i++) ((unsigned char *)PT(a))[i] = (unsigned char)(rand() ^ slop_board_micros()); return b;
    case 1013: return (u64)(uintptr_t)"microcontroller";
    case 1014: fflush(stdout); slop_board_restart(); return 0;
    case 1016: return SLOP_HEAP_BYTES;
    case 1018: return 0;
    case 1020: slop_board_pin_mode((int)a, (int)b); return 0;
    case 1021: slop_board_pin_write((int)a, b != 0); return 0;
    case 1022: return (u64)slop_board_pin_read((int)a);
    case 1023: case 1024: return (u64)slop_board_analog_read((int)a);
    case 1030: return 0;
    case 1031: return (u64)(i64)slop_board_i2c_write((int)a, (int)b, (const unsigned char *)PT(c), (int)d);
    case 1032: return (u64)(i64)slop_board_i2c_read((int)a, (int)b, (unsigned char *)PT(c), (int)d);
    case 1033: if (slop_board_i2c_write((int)a, (int)b, (const unsigned char *)PT(c), (int)d) != 0) return (u64)-1;
        return (u64)(i64)slop_board_i2c_read((int)a, (int)b, (unsigned char *)PT(e), (int)f);
    case 1098: free(PT(a)); return 0;
    case 1099: return (u64)(uintptr_t)calloc(1, (size_t)a);
    }
    return (u64)-38;
}

#ifndef SLOP_NO_MAIN
int main(void) { return slop_main(); }
#endif
