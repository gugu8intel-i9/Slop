# Slop

Slop is a small, fast programming language with syntax that is easier than Python.

It stands on its own. There is no C compiler, assembler, linker, Python or libc anywhere in the chain:

- The compiler (`compiler.slop`) is written in Slop.
- It writes machine code (x86-64 or ARM64) and the executable file directly: ELF for Linux, Mach-O for macOS, PE (`.exe`) for Windows.
- The runtime (`runtime/`: memory, strings, numbers, math, threads, printing, files, processes, networking) is also Slop code, built into every program. It talks to the operating system directly: Linux system calls, macOS's libSystem, Windows's kernel32.
- `bin/` holds the compiler for each system, built by itself from `compiler.slop`.

```slop
names = ["Gugu", "Slop", "World"]
for name in names {
    print("Hello " + name)
}
```

```bash
bin/slop run hello.slop
```

## Get started

Slop runs on Linux, macOS and Windows, on both Intel/AMD and ARM64 machines. Nothing else needs to be installed.

```bash
git clone https://github.com/gugu8intel-i9/Slop
```

```bash
cd Slop
```

| System | Compiler | Try it |
|---|---|---|
| Linux (Intel/AMD) | `bin/slop` | `bin/slop run examples/hello.slop` |
| Linux (ARM64, e.g. Raspberry Pi 4/5) | `bin/slop-linux-arm64` | `bin/slop-linux-arm64 run examples/hello.slop` |
| macOS (Apple Silicon) | `bin/slop-macos-arm64` | `bin/slop-macos-arm64 run examples/hello.slop` |
| macOS (Intel) | `bin/slop-macos` | `bin/slop-macos run examples/hello.slop` |
| Windows (Intel/AMD) | `bin\slop.exe` | `bin\slop.exe run examples/hello.slop` |
| Windows (ARM64, e.g. Surface, Snapdragon laptops) | `bin\slop-windows-arm64.exe` | `bin\slop-windows-arm64.exe run examples/hello.slop` |

To use `slop` from anywhere, let it install itself (it tells you if a folder needs adding to your PATH):

```bash
bin/slop install
```

### The `slop` command

| Command | What it does |
|---|---|
| `slop run app.slop [args]` | builds and runs a program |
| `slop build app.slop` | builds `./app` (`app.exe` on Windows); `-o name` picks the name |
| `slop check app.slop` | looks for mistakes without building |
| `slop new hello` | starts a new program in `hello.slop` |
| `slop repl` | type Slop code line by line and see results right away |
| `slop install` | copies `slop` into a folder for programs on your computer |
| `slop add NAME` / `slop remove NAME` | adds or removes a package (see below) |
| `slop list` / `slop search [word]` | shows your packages / finds packages |
| `slop std [NAME]` | lists the standard library / shows one module |
| `slop cert [host]` | makes `cert.pem` and `key.pem` for trying https locally |
| `slop convert hello.rs` | turns code in another language into Slop (see below) |
| `slop sync` / `slop update` | gets missing packages / gets the newest versions |
| `slop version` / `slop help` | shows the version / all commands |
| `--target SYSTEM` | builds for another system from any system: `linux`, `linux-arm64`, `macos`, `macos-arm64`, `windows`, `windows-arm64`; microcontrollers: `esp32`, `arduino`, `bare`, and `c` (a simulated board on your computer) (see MCU.md) |

`slop app.slop` (with no command) still builds `./app`.

## The language in one page

```slop
# variables: no `let` needed (it still works), no semicolons
name = "Gugu"
age = 18
scores: array[int] = []          # a type when you want one

# functions
fn greet(who: string) -> string {
    return "Hello " + who
}

# if / else if / else, and / or / not
if age >= 18 and name != "" {
    print(greet(name))
} else if age > 12 {
    print("teen")
} else {
    print("young")
}

# loops
for i in 0..3 {
    push(scores, i * 10)
}
for s in scores {
    print(s)
}
total = 0
while total < 100 {
    total += 25
}

# lists
nums = [5, 3, 8]
push(nums, 1)
last = pop(nums)
evens = [x for x in nums if x % 2 == 0]
print(nums, len(nums))           # print takes any number of values

# structs with methods
struct Point {
    x: int,
    y: int

    fn sum() -> int {
        return this.x + this.y
    }
}
p = Point(3, 4)
print(p.sum())

# match
match name {
    "Gugu" => {
        print("hi Gugu")
    }
    else => {
        print("hi stranger")
    }
}

# pipes: x |> f(a) is f(x, a)
print(16 |> int_to_string() |> len())

# floats: whole numbers turn into floats when mixed with them
r = 2.5
print(3.14159 * r * r, 7 / 2, 7 / 2.0)   # 19.6349375 3 3.5
print(sqrt(2), round(2.5), int(9.99))   # 1.4142135623730951 3.0 9

# threads: spawn runs a call on another CPU core, join waits for its result
fn work(n: int) -> int {
    return n * n
}
jobs = [spawn work(i) for i in 0..4]
for j in jobs {
    print(join(j))
}
```

Code outside functions runs from top to bottom, and its variables are shared with every function. `fn main(args: array[string])` is optional; if it exists it runs after the top-level code.

Types: `int`, `float`, `bool`, `string`, `array[T]`, `thread[T]` and your structs. Numbers can be written as `1_000_000`, `0xff`, `2.5` or `6.02e23`. Floats print the shortest text that reads back as the same number, like Python. Operators: `+ - * / %`, `== != < > <= >=`, `and or not`, `& | ^ << >>`, `+= -= *= /=`.

### Built-in functions

| Area | Functions |
|---|---|
| Output | `print(a, b, ...)`, `eprint(s)`, `input()` |
| Text | `len`, `int_to_string` (or `str`), `to_int`, `char_at`, `byte_at`, `chr`, `slice`, `split`, `join`, `find`, `contains`, `starts_with`, `ends_with`, `trim`, `upper`, `lower`, `replace`, `repeat`, `s[i]` |
| Numbers | `float(x)`, `int(x)` (cuts off the fraction), `abs`, `sqrt`, `floor`, `ceil`, `round`, `pow`, `exp`, `log`, `sin`, `cos`, `tan`, `atan`, `float_bits`, `float_from_bits` |
| Lists | `len`, `push`, `pop`, `a[i]`, `for x in a` |
| Threads | `spawn f(args)`, `join(t)`, `lock()`, `unlock()`, `cpu_count()` |
| Async | `async f(args)`, `await t`, `done(t)`, `task[T]` |
| NPU (`use "npu"`) | `npu_matmul`, `dense`, `npu_name` |
| Matrices (`use "matrix"`) | `matmul`, `gpu_matmul`, `matmul_library` |
| Files | `read_file`, `write_file`, `remove_file`, `make_dir`, `make_executable` |
| Programs | `exit(code)`, `exec(path, args)`, `run(path, args)` (returns the output), `run_status()`, `clock_ns()`, `env(name)`, `program_path()`, `input_ended()` |
| Network | TCP: `socket_listen`, `socket_accept`, `socket_connect(ip, port)`, `socket_read`, `socket_write`, `socket_close`, `socket_timeout(fd, ms)`; UDP: `udp_open(port)`, `udp_send(fd, host, port, data)`, `udp_receive(fd)`, `udp_reply(fd, data)`, `udp_sender(fd)`, `udp_sender_port(fd)`; `is_ip(text)`. IPv4 and IPv6 (see Networking below), or `use "web"` |
| Packing | `slop_pack(list)`, `slop_unpack(packed)` |
| Low level | see [LOW_LEVEL.md](LOW_LEVEL.md); `use "cpu"`, `use "ram"`, `use "gpu"` for deeper control of the processor, memory and GPU |

## How it is fast and small

- **Two-bucket memory.** Each function call gets its memory from one of two buckets: calls at even depth use one, calls at odd depth use the other. When a call returns, everything it made is freed at once, and only its return value is copied to the caller's bucket. There is no garbage collector, no reference counting and no `free`, and memory grows with live data, not with how deep calls go.
- **Calls cost nothing extra when nothing is allocated.** Functions that don't allocate skip the memory bookkeeping entirely.
- **Variables in registers.** Whole-number variables and loop counters live in CPU registers.
- **Strings that don't copy.** String literals point into the program file, and `slice`, `split`, `char_at` and `for ch in s` return views of the original text. `s = s + x` grows `s` in place when it can, so building text in a loop is not quadratic.
- **Lists hold numbers directly**, 8 bytes per item, and grow in place when they're the newest thing in memory.
- **Threads without locks on memory.** Every thread has its own memory buckets, so threads never wait on each other to get memory. `print` keeps each line whole.
- **No C library.** Programs talk to the operating system directly, output is buffered, and a hello-world is about 3 KB on Linux.

Measured on this repo's test machine (Intel Xeon 2.1 GHz):

| Workload | Slop | C (gcc -O2) |
|---|---|---|
| `fib(35)` | 0.07 s, 44 KB peak memory | 0.10 s, 1.8 MB |
| Compiling the Slop compiler (4,500 lines) | 0.02 s | |

Run `bin/slop run examples/benchmark.slop` to time a few more workloads on your machine.

## Safety

- Every list index is bounds-checked; a bad index stops the program with a clear message.
- `read_file` and `write_file` refuse paths containing `..`.
- Memory freed when a call returns is wiped with zeros.

## Repository

| Path | What it is |
|---|---|
| `compiler.slop` | the compiler, in Slop |
| `runtime/` | the runtime built into every program: `core.slop` plus one file per system |
| `bin/` | the compiler for each system (`slop`, `slop-linux-arm64`, `slop-macos`, `slop-macos-arm64`, `slop.exe`, `slop-windows-arm64.exe`) |
| `std/` | the standard library, in Slop |
| `tools/convert.slop` | `slop convert`, in Slop |
| `packages/` | the package list and the packages that come with Slop (`stats`, `text`, `colors`) |
| `examples/` | example programs |
| `tests/` | the test suite (`bin/slop run tests/run.slop`) |
| [LEARN_SLOP_IN_10_MINUTES.md](LEARN_SLOP_IN_10_MINUTES.md) | a short tutorial |
| [SLOP_CHEATSHEET.md](SLOP_CHEATSHEET.md) | one-page reference |
| [RENDER.md](RENDER.md) | 3D and software rendering with `use "render"` |
| [GUI.md](GUI.md) | windows with `use "gui"` |
| [TUI.md](TUI.md) | terminal apps with `use "tui"` |
| [LOW_LEVEL.md](LOW_LEVEL.md) | raw memory and CPU access, and the `cpu`, `ram` and `gpu` modules ([CPU](LOW_LEVEL_CPU.md), [RAM](LOW_LEVEL_RAM.md), [GPU](LOW_LEVEL_GPU.md)) |

After changing `compiler.slop`, `runtime/` or `std/`, rebuild the compilers (from any system) and run the tests:

```bash
bin/slop compiler.slop bin/slop
```

```bash
bin/slop --target linux-arm64 compiler.slop bin/slop-linux-arm64
```

```bash
bin/slop --target macos compiler.slop bin/slop-macos
```

```bash
bin/slop --target macos-arm64 compiler.slop bin/slop-macos-arm64
```

```bash
bin/slop --target windows compiler.slop bin/slop.exe
```

```bash
bin/slop --target windows-arm64 compiler.slop bin/slop-windows-arm64.exe
```

```bash
bin/slop run tests/run.slop
```

The tests check that the compiler reproduces itself byte for byte and that all six compilers in `bin/` match the source. GitHub Actions runs them on Linux, macOS and Windows, on both Intel/AMD and ARM64, for every push.

## Websites

`use "web"` turns a program into a website. Write a `handle` function that answers each request, then call `serve`:

```slop
use "web"

fn handle(req: Request) -> Response {
    if route(req, "GET", "/") {
        return html(page("Home", "<h1>Hello!</h1>"))
    }
    if route(req, "GET", "/hello/:name") {
        return text("Hi " + param("name"))
    }
    if route(req, "POST", "/signup") {
        return html(page("Thanks", render("<p>Welcome, {{who}}!</p>", ["who", form(req, "name")])))
    }
    return not_found()
}

serve(8080)    # open http://localhost:8080
```

| To | Use |
|---|---|
| answer | `html(text)`, `text(text)`, `json(text)`, `redirect(url)`, `not_found()`, `send_file(path)`, `send_dir(req, "/static/", "public")`, `with_status(r, 201)`, `with_header(r, name, value)`, `set_cookie(r, name, value)` |
| read the request | `route(req, method, "/path/:part")`, `param(name)`, `query(req, key)`, `form(req, key)`, `header(req, name)`, `cookie(req, name)`, `req.method`, `req.path`, `req.body` |
| make pages | `page(title, body)` (a full page with a clean look), `render(template, ["key", value, ...])` (`{{key}}` is made safe for HTML, `{{{key}}}` is put in as is), `render_file(path, pairs)`, `escape_html` |
| JSON | `json_string(s)`, `json_object(["key", json_text, ...])`, `json_list(items)` |
| ask other servers | `http_get(url)`, `http_post(url, form_data)`, `http_status()`, `http_error()` (http:// and https://) |
| https | `serve_https(port, cert, key)`, `make_cert(host, cert, key)`, `trust_cert(cert)` |

- `slop new mysite --web` starts a website you can build on; `examples/web_server.slop` is a small notes app.
- `serve_count(port, n)` stops after `n` requests, and `quiet()` turns off the request log.

### WebSockets

A WebSocket stays open, and both sides send messages whenever they like (chats, live updates, games). Return `websocket(req)` for an address, and write `on_websocket`, which runs for each connection:

```slop
use "web"

fn handle(req: Request) -> Response {
    if route(req, "GET", "/chat") {
        return websocket(req)
    }
    return not_found()
}

fn on_websocket(ws: WebSocket) {
    ws = ws_receive(ws)              # waits for the next message
    while ws.ok {
        ws_broadcast(ws.message)     # to everyone connected
        ws = ws_receive(ws)
    }
}

serve(8080)
```

| To | Use |
|---|---|
| receive | `ws = ws_receive(ws)`: then `ws.message` (and `ws.binary` if it was bytes); `ws.ok` is false once the connection has closed |
| send | `ws_send(ws, text)`, `ws_send_binary(ws, bytes)`, `ws_send_to(id, text)` (`ws.id` names a connection), `ws_broadcast(text)` (to every visitor) |
| other | `ws_count()` (visitors connected), `ws.path`, `ws_close(ws)` |
| connect to a server | `ws = ws_connect("ws://host:8080/chat")` or `wss://` (TLS); `ws.err` says why if `ws.ok` is false |

- Works with browsers and other WebSocket software, over `serve` (`ws://`) and `serve_https` (`wss://`). Pings are answered and split messages joined for you; messages can be up to 16 MB.
- Each connection's `on_websocket` runs in its own task, so many run at once: use `lock()` / `unlock()` around shared globals. Sending works from any task.
- `examples/chat.slop` is a chat room for the browser.

### Speed

- Connections stay open between requests (HTTP keep-alive), so a browser or client sends many requests over one.
- On Linux and macOS the server is an event loop (epoll / kqueue): a few worker threads, two per core, wait on one poller that watches every open connection, and a connection takes a worker only while a request is being answered. Thousands of open connections cost no threads; ones idle for a minute are closed. On Windows each connection has its own task.
- Small answers go out at once (no packet batching), slow senders get 10 seconds per request, and `handle` itself runs for one request at a time, so it can use globals safely.
- `http_get` and `http_post` keep connections to the servers they talk to and use them again, so a second https request to the same site skips the handshake.
- A server's memory stays flat however long it runs: each request (or each batch of requests on a connection) is answered in its own function, and Slop frees a function's memory when it returns.
- On a 4-core test machine: about 74,000 requests a second over 50 connections, about 42,000 a second with 5,000 connections open at once; 200 https requests in a row to one server in 23 ms (20 seconds before connections were kept).

### HTTP/2

`serve_https` and `http_get` / `http_post` speak HTTP/2 whenever the other side does (browsers, curl and most sites do), and HTTP/1.1 otherwise. Nothing changes in your code: `handle` sees the same requests either way.

- Many requests share one connection at the same time (streams), headers are compressed (HPACK, with its Huffman code), and big answers are sent as fast as the other side's flow-control windows allow.
- Both sides agree on HTTP/2 during the TLS handshake (ALPN), so it is used over https; plain `serve` stays HTTP/1.1.
- `http_version()` says which one the last `http_get` / `http_post` used (`"2"` or `"1.1"`), and `use_http2(false)` turns HTTP/2 off.
- On a 4-core test machine (h2load, 100 connections, 10 requests at a time on each): about 23,000 https requests a second over HTTP/2, against about 5,000 to 14,000 over HTTP/1.1.
- The `http2` module has the pieces, for other uses: `hpack_encode`, `hpack_decode`, `h2_frame`.

### https

Slop speaks https itself (TLS 1.3 and 1.2, written in Slop like everything else):

```slop
serve_https(443, "cert.pem", "key.pem")      # instead of serve(8080)
page = http_get("https://example.com/")      # checks the site's certificate
```

- `slop cert` (or `make_cert("localhost", "cert.pem", "key.pem")`) makes a self-signed certificate for trying https on your computer. Browsers warn about self-signed certificates; `trust_cert("cert.pem")` makes `http_get` accept yours.
- For a real site, use a certificate from a certificate authority such as Let's Encrypt. RSA keys (2048 to 4096 bits) and ECDSA keys (P-256, P-384) both work; ECDSA makes each new connection faster. Pass the `fullchain.pem` and `privkey.pem` files.
- `http_get` checks certificates against the ones your system trusts (ECDSA and RSA, with expiry dates and the host name) and refuses the connection if anything is wrong; `http_error()` says why.
- Slop uses TLS 1.3 whenever the other side can, and TLS 1.2 for older browsers and servers (with the extended master secret, and the check that stops an attacker from pushing a 1.3 connection down to 1.2). TLS 1.1 and older are not supported: they are no longer safe.
- Ciphers: ChaCha20-Poly1305 (preferred) and AES-128-GCM. Key exchange: X25519 (preferred) and P-256.

## Networking: UDP and IPv6

**UDP** sends single messages with no connection (games, live data, discovery, DNS-style questions). Each message arrives whole or not at all, and up to about 64 KB fits in one:

```slop
# a server that answers every message
fd = udp_open(9000)
while true {
    msg = udp_receive(fd)                  # waits for the next message
    print(udp_sender(fd), "sent", msg)     # who sent it ("192.168.1.5" or "2001:db8::5")
    udp_reply(fd, "got it")                # answers whoever sent it
}
```

```slop
# a client
fd = udp_open(0)                           # 0: any free port
udp_send(fd, "localhost", 9000, "hello")   # an address or a name
socket_timeout(fd, 2000)                   # wait at most 2 seconds for answers
print(udp_receive(fd))                     # "" if nothing came in time
```

**IPv6** works everywhere an address goes:

- Servers (`serve`, `serve_https`, `socket_listen`, `udp_open`) take visitors over IPv6 and IPv4 on the same port. On a computer without IPv6 they use IPv4 alone.
- `socket_connect("::1", 8080)`, `udp_send(fd, "2001:db8::5", ...)`, and web addresses with the address in brackets: `http_get("http://[::1]:8080/")`, `ws_connect("ws://[::1]:8080/chat")`.
- Names with only an IPv6 address are found (Slop asks for IPv4 first, then IPv6).
- Addresses are shown in their usual short form (`2001:db8::1`), and an IPv4 visitor on an IPv6 socket is shown as IPv4 (`127.0.0.1`, not `::ffff:127.0.0.1`).
- `make_cert("localhost", ...)` names `::1` too, so https works over `https://[::1]:8443/`.

## Bring code from other languages

`slop convert` reads a program written in Rust, C, C++, Java, C#, JavaScript, TypeScript, Go, Kotlin, Swift or Python and writes the Slop version next to it:

```rust
fn main() {
    println!("Hello");
}
```

```bash
slop convert hello.rs
```

```slop
# converted from hello.rs by slop convert
fn main() {
    print("Hello")
}
```

- It translates functions, variables and types, printing (`println!`, `printf`, `cout`, `System.out.println`, `console.log`, `fmt.Println`, f-strings, `${}` and `{}` formats), if/else, loops (including C-style `for`), `switch`/`match`, `a ? b : c`, structs (and Rust `impl` and Go methods), and common string and list methods.
- Anything it cannot translate (classes, pointers, exceptions, closures, ...) is kept as a `# TODO:` comment, so nothing is lost silently.
- It then checks the result and says whether it builds. Python and JavaScript have no types, so it guesses them from how the code uses its values; the line says so when it guessed.
- The language comes from the file's extension; `--from python` (or `rust`, `c`, `cpp`, `java`, `csharp`, `js`, `go`, `kotlin`, `swift`) sets it by hand. `-o name.slop` picks the output file.

## Standard library

Modules that come with Slop, built into `slop` itself (nothing to download). Put `use "NAME"` at the top of a program:

| Module | What it has |
|---|---|
| `web` | websites: `serve`, `serve_https`, `route`, `html`, `page`, `render`, `form`, `query`, `json_object`, `http_get`, HTTP/2, WebSockets (`websocket`, `ws_connect`, `ws_send`, `ws_receive`, `ws_broadcast`) (see Websites) |
| `crypto` | `sha256`, `sha384`, `sha512`, `sha1` (only where required, such as WebSockets), `hmac`, `hkdf_extract`/`hkdf_expand`, `chacha20_poly1305_seal`/`open`, `aes128_gcm_seal`/`open`, `x25519`, `p256_shared`, `ecdsa_sign`/`ecdsa_verify` (P-256, P-384), `rsa_sign_pss`/`rsa_sign_pkcs1`, `rsa_verify_pss`/`rsa_verify_pkcs1`, `random_bytes`, `to_hex`, `to_bytes` |
| `tls` | TLS 1.3 connections, certificates and keys (used by `web`): `tls_connect`, `tls_accept` (and `_alpn` forms that agree on a protocol such as HTTP/2), `parse_cert`, `pem_blocks`, `base64_encode`/`decode` |
| `http2` | HTTP/2 pieces (used by `web`): `hpack_encode`, `hpack_decode`, `hpack_huffman_encode`/`decode`, `h2_frame` |
| `cpu` | low-level processor control: `cpu_has`, `cpu_model`, `cpu_cache_size`, `cpu_pin`, `cpu_current`, `cpu_priority`, `cpu_thread_time_ns` (see LOW_LEVEL_CPU.md) |
| `ram` | low-level memory control: `ram_alloc`, `ram_alloc_huge`, `ram_protect`, `ram_lock`, `ram_advise`, `ram_total`, `ram_arena` (see LOW_LEVEL_RAM.md) |
| `gpu` | low-level GPU control: `gpu_alloc`, `gpu_write`, `gpu_read`, `gpu_kernel`, `gpu_run`, `gpu_backend` (see LOW_LEVEL_GPU.md) |
| `math` | `PI`, `E`, `gcd`, `lcm`, `is_prime`, `factorial`, `ipow`, `clamp`, `lerp`, `hypot`, `radians`, `min_int`/`max_float`, ... |
| `lists` | `sum_ints`, `sort_ints`, `sort_floats`, `sort_strings`, `reverse_ints`, `unique_ints`, `index_of_int`, `range_list`, ... |
| `strings` | `pad_left`, `center`, `title_case`, `capitalize`, `words`, `lines`, `count`, `is_digit`, `trim_left`, `strip_suffix`, ... |
| `random` | `random_int`, `random_float`, `coin_flip`, `pick_string`, `shuffle_ints`, `seed` |
| `render` | 3D and 2D drawing on the CPU: `canvas`, `draw`, `mesh_torus`, `load_obj`, `camera`, `textured`, `save_bmp`, ray hits (see RENDER.md) |
| `gui` | windows on Linux, Windows and macOS: `gui_open`, `gui_frame`, `ui_button`, `ui_input`, `ui_slider`, `ui_list`, `ui_dropdown`, `ui_tabs`, `draw_text`, `fill_round`, mouse, keys, clipboard (see GUI.md) |
| `tui` | full-screen terminal apps: `tui_start`, `tui_box`, `tui_markup`, `tui_show`, `tui_key`, mouse, `list_box`, `text_box`, `tui_table`, `tui_progress` (see TUI.md) |
| `board` | microcontrollers (ESP32, Arduino, Pico): `pin_mode`, `pin_write`, `analog_read`, `pwm`, `servo`, `neopixel`, `i2c_read_reg`, `spi_transfer`, `uart_open`, `wifi_connect`, `deep_sleep_ms` (see MCU.md) |
| `sensors` | sensor drivers: BME280, MPU6050, SHT31, BH1750, DHT11/22, DS18B20, HC-SR04 (see MCU.md) |
| `time` | `sleep(ms)`, `now_ms`, `elapsed_ms`, `format_duration` |
| `files` | `read_lines`, `write_lines`, `append_file`, `join_path`, `file_name`, `extension`, `exists` |
| `csv` | `read_csv`, `parse_csv`, `write_csv`, `to_csv_line` |
| `testing` | `check`, `check_int`, `check_float`, `check_string`, `test_summary` |

```slop
use "random"
use "lists"

roll = random_int(1, 6)
print("you rolled", roll)
print(sort_ints([5, 3, 9, 1]))
```

`slop std` lists the modules; `slop std NAME` shows everything in one.

A function's variables stay its own: a plain `x = 1` inside a function changes a global `x` only when that global is in the same file. So a library can never change your program's variables by accident (it can still read them, like `PI`).

## Packages

Put `use` lines at the top of a program to use code from other files:

```slop
use "stats"          # a package
use "helpers.slop"   # a file next to this one

print(median([3.0, 1.0, 2.0]))
```

```bash
slop search          # see the package list
slop add stats       # download a package into slop_packages/
slop run app.slop
```

- `slop add` takes a name from the package list, `github:user/repo` (or `github:user/repo@v1.0`) for any repository, or a link to a `.slop` file. A package needs `NAME.slop` or `lib.slop` at its top.
- `slop add` writes the packages your program uses into `slop.pkg`. Commit that file; anyone can then run `slop sync` to get the same packages.
- Packages a package uses are added for it.
- To share a package, put it on GitHub. To list it in `slop search`, add a line to [packages/index.txt](packages/index.txt).
- Downloads use `curl` and `tar`, which come with Linux, macOS and Windows 10 and later.

## 3D and software rendering

`use "render"` draws 3D scenes and 2D shapes with the CPU alone, on all
cores, and saves `.bmp`/`.ppm` files or prints to the terminal:

```slop
use "render"

c = canvas(640, 360)
cam = camera(v3(0.0, 2.0, 6.0), v3(0.0, 0.0, 0.0), 50.0)
draw_mesh(c, mesh_torus(1.2, 0.4, 48, 24), rotate_x(0.8), cam, rgb(60, 200, 90))
save_bmp(c, "ring.bmp")
```

It has light with highlights, textures, fog, wireframes, `.obj` files and
ray-tracing helpers. 40,000 lit triangles at 1280 x 720 take about 2 ms.
See [RENDER.md](RENDER.md) and `examples/render3d.slop`,
`examples/raytrace.slop` and `examples/spin.slop`.

## Windows and terminal apps

`use "gui"` opens real windows on Linux, Windows and macOS with nothing to
install: buttons, text boxes, sliders, lists, menus, tabs, smooth text, and
your own drawing (including 3D from `render`). It sleeps when nothing
happens, and is sharp on high-resolution screens.

```slop
use "gui"

gui_open("Hello", 400, 300)
n = 0
while gui_frame() {
    if ui_button("Click me") {
        n += 1
    }
    ui_label("Clicked " + str(n) + " times")
}
```

`use "tui"` does the same in the terminal: boxes, colors, styled text, the
mouse, lists, text boxes and tables, redrawing only what changed.

See [GUI.md](GUI.md), [TUI.md](TUI.md), `examples/gui_demo.slop` and
`examples/tui_demo.slop`.

## Using every CPU core

`parallel for` shares a loop out over all the CPU cores:

```slop
results: array[float] = []
for i in 0..1_000_000 {
    push(results, 0.0)
}
parallel for i in 0..1_000_000 {
    results[i] = sqrt(float(i)) * 2.5
}
```

- The range is cut into small blocks that are dealt out to one thread per core, so loops whose steps take different times stay balanced. The loop ends when every block is done.
- The body can read local variables (it gets copies), write into lists (`results[i] = ...`), and change globals inside `lock()` / `unlock()`. Changing a local variable is an error, since the change would be lost; so are `break` and `return`.
- Threads come from a pool that is kept between loops, so even small loops are cheap to share out.
- On a 4-core machine, counting primes below 3 million takes 316 ms instead of 1047 ms.

## Using the GPU

`gpu for` runs each step of a loop on the graphics chip (GPU), all at once:

```slop
xs: array[float] = []
for i in 0..1_000_000 {
    push(xs, float(i))
}
scale = 2.5
gpu for i in 0..1_000_000 {
    xs[i] = sqrt(xs[i]) * scale
}
print(gpu_name())    # e.g. "Apple M2", or "" when there is no GPU
```

- Works on the GPU of Apple Silicon Macs (M1 and later, through Metal). On Windows and Linux it uses Vulkan, which every current GPU driver offers (NVIDIA, AMD, Intel, and Mesa on Linux), and else OpenCL. Without a GPU or its driver, the same loop runs as a `parallel for` on the CPU cores, so programs work the same on every machine.
- For Vulkan, the compiler turns the loop body into SPIR-V (Vulkan's own binary form) itself; nothing else is needed. `SLOP_GPU=vulkan` or `SLOP_GPU=opencl` picks one.
- On Linux, programs that use `gpu for` load the system's C library (glibc) to reach the driver, and use the GPU from the main thread only (elsewhere the loop runs on the CPU). Other programs stay fully standalone.
- `SLOP_VULKAN_CPU=1` and `SLOP_OPENCL_CPU=1` let `gpu for` use a Vulkan or OpenCL driver for the CPU (such as lavapipe or POCL), for testing without a GPU.
- The body can use numbers, lists of numbers (by index, like `xs[i]`), `if`/`else`, `for`, `while`, `continue`, and math: `sqrt`, `sin`, `cos`, `tan`, `atan`, `exp`, `log`, `pow`, `abs`, `floor`, `ceil`, `round`, `float()`, `int()`. It cannot print, use text, or call your own functions; the compiler says so if you try.
- Like `parallel for`, it can read local numbers and write into lists, but not change outside variables.
- GPUs work with 32-bit numbers: floats there have about 7 correct digits instead of about 16, and whole numbers must stay between about -2 billion and 2 billion (bigger ones wrap around).
- Going past the end of a list stops the program, as everywhere else in Slop.
- `slop --show-gpu check app.slop` prints the GPU code made for each `gpu for` (Metal for `--target macos-arm64`, OpenCL otherwise) and writes the Vulkan SPIR-V next to it as `slop_gpu_N.spv`.
- Moving lists to and from the GPU takes time, so it pays off for loops with lots of work per step, or millions of steps. `examples/gpu.slop` draws the Mandelbrot set this way.
- To keep that cost low, the GPU's buffers are kept from one `gpu for` to the next (Vulkan, OpenCL and Metal), Vulkan and Metal read and write the lists' numbers in memory the GPU shares, and floats are converted to the GPU's 32-bit form two at a time (SSE2 / NEON). With Vulkan on a CPU driver, a `gpu for` over 4 million floats takes about 13 ms after the first run (51 ms before), and a small one about 0.15 ms (1 ms before; 21 ms before with OpenCL).

## Fast matrix math

```slop
use "matrix"

c = matmul(a, b, m, k, n)    # a: m rows of k numbers, b: k rows of n; c: m rows of n
print(matmul_library())      # "Accelerate", "OpenBLAS", "MKL", or "" for Slop's own
```

- Uses the computer's tuned matrix library when there is one: Accelerate on macOS (always there; it uses Apple's matrix units), and OpenBLAS, MKL or BLIS on Linux and Windows if installed. `SLOP_BLAS` can name another library file, or `none`.
- Otherwise Slop's own: the work is cut into blocks that stay in the CPU caches, shared over all cores, and multiplied two numbers per instruction (SSE2 / NEON). It gives exactly the same answers as plain loops.
- Full 64-bit precision either way. On a 4-core test machine, 1024 x 1024: plain loops on all cores 2.5 s, Slop's own 91 ms (about 28 times faster), OpenBLAS 32 ms.
- `gpu_matmul(a, b, m, k, n)` does the same on the GPU with 32-bit floats (about 7 correct digits): Apple's own tuned multiply (Metal Performance Shaders) on Macs, and on Windows and Linux a tuned kernel through Vulkan or OpenCL, where each group of 256 GPU threads makes a 64 x 64 block of the answer from pieces kept in the GPU's fast shared memory. Without a GPU it is `matmul`. `SLOP_MPS=none` uses Slop's own kernel on Macs too.
- `examples/matmul.slop` shows the speed on your computer.

## Using the NPU

NPUs are the chips for AI in newer computers. They don't run any code, only neural-network math, so Slop offers that math in the `npu` module:

```slop
use "npu"

# 4 examples with 2 numbers each, through a layer of 3 (weights 2 x 3)
x = [0.0, 1.0, 1.0, 0.0, 1.0, 1.0, 0.5, 0.5]
w = [0.2, -0.4, 1.0, 0.7, 0.1, -1.0]
y = dense(x, w, [0.1, 0.0, -0.1], 4, 2, 3, "relu")
z = npu_matmul(x, w, 4, 2, 3)
print(npu_name())    # "Apple Neural Engine", "Intel NPU", "Qualcomm NPU", "AMD NPU", or ""
```

- `npu_matmul(a, b, m, k, n)` multiplies `a` (m rows of k) by `b` (k rows of n) on the NPU; for full precision use `matmul` from the `matrix` module. `dense(x, w, bias, m, k, n, activation)` is one network layer: the same, plus `bias` (n numbers, or `[]`), then `"relu"`, `"sigmoid"`, `"tanh"` or `""`. Lists hold their numbers row after row.
- Uses the Apple Neural Engine on Macs (through Core ML, macOS 14 and later). On Windows and Linux:
  - Intel NPUs (Core Ultra) through OpenVINO (`SLOP_OPENVINO` can name its `openvino_c` library file).
  - Qualcomm NPUs (Snapdragon X) through ONNX Runtime with its QNN provider, and AMD NPUs (Ryzen AI) through ONNX Runtime with its VitisAI provider (`SLOP_ONNXRUNTIME` can name the `onnxruntime` library file; `SLOP_VITISAI_CONFIG` passes AMD's config file if your setup needs one).
  - These libraries come with the vendors' NPU software and must be installed. `SLOP_NPU_BACKEND=openvino` or `onnxruntime` picks one when both are there.
- Without an NPU, the same math runs on the GPU (`gpu for`), or else the CPU. If the NPU can't take a network, it runs there too (never half on the NPU).
- NPUs compute with 16-bit floats, so expect about 3 correct digits.
- Each new size of network is prepared once (that takes a moment on an NPU); later calls with the same sizes are fast.
- `SLOP_NPU_DEVICE=CPU` sends the work through Core ML, OpenVINO or ONNX Runtime on the CPU, for testing without an NPU; `SLOP_NPU_DEVICE=QNN-CPU` uses Qualcomm's QNN with its CPU backend.
- `examples/npu.slop` runs a tiny network that knows XOR.

## Doing things at the same time (async)

`async` starts a function call in the background; `await` waits for its result:

```slop
use "web"

fn size_of(url: string) -> int {
    return len(http_get(url))
}

pages = ["https://example.com", "https://github.com", "https://slop.dev"]
tasks: array[task[int]] = []
for url in pages {
    push(tasks, async size_of(url))     # all three downloads run at once
}
for t in tasks {
    print(await t)
}
```

- `async f(a, b)` returns a `task[T]` right away, where `T` is what `f` returns. The call runs on its own thread, so waiting (for the network, files, `sleep`) and heavy work both happen in parallel.
- Threads come from a pool: when a task's result is collected, its thread waits for the next task instead of ending. Starting a task then takes well under a microsecond (10,000 tasks one after another: 2 ms), instead of the tens of microseconds a new system thread costs. The pool keeps up to 256 threads; more are started when needed and end when done.
- `await t` waits for the task and gives its result. Results can be anything: numbers, text, lists or structs. Await each task once.
- `done(t)` tells whether a task has finished, without waiting.
- `async http_get(url)` works directly, since `http_get` is a function too.
- Tasks can read globals; change shared globals inside `lock()` / `unlock()`. If you pass a task text or lists, await it before the function that started it returns.
- Web servers (`serve`, `serve_https`) answer every visitor in its own task, so a slow visitor never holds up the others. Your `handle` function still runs for one visitor at a time, so it can use globals safely.

## Threads in short

- `t = spawn f(a, b)` runs `f(a, b)` on another thread (from the same pool as `async`). `f` must return `int`, `float`, `bool` or nothing.
- `join(t)` waits for it and gives its result. Join each thread once.
- Global variables are shared. Wrap changes to shared values in `lock()` / `unlock()`.
- Join a thread before the function that started it returns if you passed it strings or lists.


## Microcontrollers and sensors

Slop runs on ESP32 (every model), Arduino boards and the Raspberry Pi Pico. It turns the program into C for the board's own tools:

```bash
slop --target esp32 weather.slop
```

```slop
use "sensors"
i2c_open(0, 21, 22, 400000)
bme = bme280_open(0, 0x76)
while true {
    w = bme280_read(bme)
    print(w.temp_c, w.humidity, w.pressure_hpa)
    delay_ms(1000)
}
```

`--target c` runs the same program on your computer with a simulated board and sensors. See MCU.md.

## License

GPL-3.0, see [LICENSE](LICENSE).
