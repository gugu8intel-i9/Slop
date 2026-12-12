# Microcontrollers and sensors

Slop runs on small chips: every ESP32 (ESP32, S2, S3, C3, C6, H2, P4), Arduino
boards with enough memory (Raspberry Pi Pico / Pico W, ESP8266, STM32, SAMD,
nRF52, Teensy), and any other chip with a C compiler.

Slop turns your program into C and hands it to the board's own tools, so it
gets their full speed and every chip they support.

## Build and flash

| Command | What you get |
|---|---|
| `slop --target esp32 app.slop` | `app_esp32/`, an ESP-IDF project |
| `slop --target arduino app.slop` | `app_arduino/`, a sketch folder for the Arduino IDE or `arduino-cli` |
| `slop --target c app.slop` | `app.c`, which runs on your computer with a simulated board |
| `slop --target bare app.slop` | `app.c` for any chip with a C library (see "Other chips") |

ESP32 (ESP-IDF 5.x):

```bash
cd app_esp32
idf.py set-target esp32s3
idf.py build flash monitor
```

Arduino (Arduino IDE: open `app_arduino/app_arduino.ino`, pick the board, press Upload). Or:

```bash
arduino-cli compile --upload -p /dev/ttyUSB0 -b esp32:esp32:esp32 app_arduino
```

Try it on your computer first, with simulated pins and sensors:

```bash
slop --target c app.slop
cc -O2 -o app app.c
./app
```

`SLOP_SIM_LOG=1 ./app` shows every pin write and bus message.

## Blink

```slop
use "board"

pin_mode(2, OUTPUT)
while true {
    pin_toggle(2)
    delay_ms(500)
}
```

## The `board` module

| Function | What it does |
|---|---|
| `pin_mode(pin, mode)` | `INPUT`, `OUTPUT`, `INPUT_PULLUP`, `INPUT_PULLDOWN`, `OPEN_DRAIN` |
| `pin_write(pin, on)` / `pin_read(pin)` / `pin_toggle(pin)` | digital pins |
| `analog_read(pin)` / `analog_millivolts(pin)` | raw reading, or millivolts (calibrated on ESP32) |
| `pwm(pin, hz, duty)` / `pwm_off(pin)` | duty from 0.0 to 1.0: LED brightness, motors, buzzers |
| `servo(pin, degrees)` | servo motors, 0 to 180 |
| `dac_write(pin, value)` | a real voltage out, 0 to 255 (ESP32 pins 25 and 26) |
| `touch_read(pin)` | ESP32 touch pins |
| `pulse_in(pin, high, timeout_us)` | how long a pulse lasts, in microseconds |
| `neopixel(pin, colors)` / `rgb(r, g, b)` | WS2812 LED strips, one 0xRRGGBB color per LED |
| `i2c_open(bus, sda, scl, hz)` | start an I2C bus (pins -1: the board's usual ones) |
| `i2c_write`, `i2c_read`, `i2c_read_reg`, `i2c_write_reg` | talk to I2C devices |
| `i2c_scan(bus)` / `i2c_found(bus, addr)` | find what is connected |
| `spi_open(bus, sck, mosi, miso, hz)` / `spi_transfer(bus, cs, data, mode)` | SPI devices |
| `uart_open(port, baud, tx, rx)` / `uart_write` / `uart_read` | extra serial ports (GPS, modems) |
| `wifi_connect(name, password, timeout_ms)` / `wifi_ip()` / `wifi_off()` | Wi-Fi (ESP32, ESP8266, Pico W) |
| `wifi_access_point(name, password)` | the board makes its own network |
| `delay_ms`, `delay_us`, `millis`, `micros` | time |
| `deep_sleep_ms(ms)` | power down, then start again from the top |
| `restart()`, `free_memory()`, `cpu_mhz()`, `chip_name()`, `board_yield()` | the chip |

After `wifi_connect`, the normal network code works on ESP32: `web` servers,
`http_get`, sockets, UDP.

## The `sensors` module

| Sensor | Functions | Gives |
|---|---|---|
| BME280 / BMP280 | `bme280_open(bus, addr)`, `bme280_read(s)` | temperature, humidity, pressure |
| SHT31 / SHT30 / SHT35 | `sht31_read(bus, addr)` | temperature, humidity |
| DHT11 / DHT22 | `dht11_read(pin)`, `dht22_read(pin)` | temperature, humidity |
| DS18B20 | `ds18b20_read(pin)` | temperature (waterproof probe) |
| MPU6050 / MPU9250 | `mpu6050_open(bus, addr)`, `mpu6050_read(bus, addr)` | acceleration, rotation |
| BH1750 | `bh1750_open(bus, addr)`, `bh1750_lux(bus, addr)` | light in lux |
| HC-SR04 | `hcsr04_cm(trig_pin, echo_pin)` | distance in cm |

Readings come back as `Weather` (`ok`, `temp_c`, `humidity`, `pressure_hpa`)
or `Motion` (`ok`, `ax`, `ay`, `az` in g, `gx`, `gy`, `gz` in degrees a second,
`temp_c`). `ok` is false when the sensor did not answer or the data was
damaged (checksums are checked), so a loose wire never gives a wrong number.
`map_range` turns a raw reading into your own units.

```slop
use "sensors"

i2c_open(0, 21, 22, 400000)
bme = bme280_open(0, 0x76)
wifi_connect("my network", "my password", 15000)
print("on", wifi_ip())
while true {
    w = bme280_read(bme)
    if w.ok {
        print(w.temp_c, "C", w.humidity, "%", w.pressure_hpa, "hPa")
    }
    delay_ms(2000)
}
```

## Memory and speed

- An ESP32 gives Slop all its free memory but 56 KB (kept for Wi-Fi), or
  but 20 KB when the program does not use Wi-Fi, plus PSRAM when the board
  has it. Arduino boards get 128 KB by default.
- Set a size when building the C: `-DSLOP_HEAP_BYTES=65536`, and
  `-DSLOP_KEEP_FREE=...` on ESP32.
- A loop like `while true { r = bme280_read(s) ... }` frees each pass's
  values when the pass ends, so it runs for ever in a few KB. That
  includes variables set at the start of the loop and used only inside it.
- The stack is 16 KB (`-DSLOP_STACK_BYTES=...`). A program that needs more
  stops with "Slop: out of stack space" instead of crashing.
- `print` writes each line as soon as it ends.
- There is one CPU thread: `parallel for` runs as a normal loop, and
  `spawn` is not available.
- Wi-Fi is only built in when the program calls `wifi_connect` or
  `wifi_access_point`, which keeps builds small (about 460 KB on ESP32
  instead of 1.1 MB).
- ESP32 projects get a 1.5 MB app space. In the Arduino IDE, pick
  Tools > Partition Scheme > "Huge APP" for big programs.
- Big programs (TLS, 3D) need more memory than most chips have; use an
  ESP32 with PSRAM for those.

## Other chips (`--target bare`)

`app.c` holds the whole program. Add it to your chip's project (STM32Cube,
nRF Connect, Pico SDK, a plain Makefile) and build it with GNU C (gcc or clang).

- `print` goes to `stdout`, wherever your startup code sends it.
- Memory is a static block: `-DSLOP_HEAP_BYTES=...`.
- Define any of these in your own C file to reach the hardware (the ones
  you leave out do nothing): `slop_board_micros`, `slop_board_sleep_us`,
  `slop_board_pin_mode`, `slop_board_pin_write`, `slop_board_pin_read`,
  `slop_board_analog_read`, `slop_board_i2c_write`, `slop_board_i2c_read`,
  `slop_board_restart`.
- Add `-DSLOP_NO_MAIN` and call `slop_main()` yourself if you have your own `main`.

Every board call is a numbered request to `slop_hal()`. The full list is at
the top of each generated C file (and in `runtime/mcu.h`) if you want to add
your own board.
