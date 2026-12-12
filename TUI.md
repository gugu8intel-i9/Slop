# Terminal apps: `use "tui"`

Full-screen programs in the terminal: menus, forms, dashboards, editors,
games. Works in Linux, macOS and Windows terminals, with the mouse, colors,
pasting and resizing.

```slop
use "tui"

tui_start()
while true {
    tui_clear()
    tui_box(0, 0, tui_width(), tui_height(), 0x5fafff, "Hello")
    tui_markup(2, 2, "Press [b]q[/] to quit, or click [#ff8800]here[/]")
    tui_show()
    k = tui_key(100)
    if k.name == "q" or tui_clicked(k, 28, 2, 4, 1) {
        break
    }
}
tui_stop()
```

How it works: you draw on a hidden screen, then `tui_show()` sends only the
cells that changed, in one write, so nothing flickers (an unchanged frame
sends about 20 bytes). Colors are `0xRRGGBB`; `-1` is the terminal's own
color. Positions start at `0, 0` in the top left. Ctrl+C always puts the
terminal back the way it was.

## Starting and stopping

| Call | What it does |
|---|---|
| `tui_start()` | full screen, keys one at a time, mouse on |
| `tui_stop()` | the terminal as it was |
| `tui_width()`, `tui_height()` | the size, in columns and rows |
| `tui_title(s)`, `tui_bell()` | window title, a beep |
| `tui_mouse_moves(on)` | also report the mouse moving with no button down |
| `tui_quit_on_ctrl_c(on)` | turn off to handle Ctrl+C yourself |

## Drawing

| Call | What it does |
|---|---|
| `tui_clear()` | empty the screen |
| `tui_text(x, y, s, fg, bg)` | text |
| `tui_styled(x, y, s, fg, bg, style)` | text with `BOLD`, `DIM`, `ITALIC`, `UNDERLINE`, `REVERSE`, `STRIKE` (add them: `BOLD + UNDERLINE`) |
| `tui_markup(x, y, s)` | text with tags: `[b]` `[i]` `[u]` `[dim]` `[rev]` `[s]` `[#ff8800]` `[red]` `[on #222222]`, `[/]` ends them, `[[` is a `[` |
| `tui_fill(x, y, w, h, bg)` | a filled rectangle |
| `tui_box(x, y, w, h, fg, title)` | a frame; `tui_box_style("round")` (or `single`, `double`, `heavy`, `ascii`) |
| `tui_hline`, `tui_vline` | lines |
| `tui_clip(x, y, w, h)`, `tui_clip_off()` | draw only inside a rectangle |
| `tui_cursor(x, y)`, `tui_no_cursor()` | show the blinking cursor there, or hide it |
| `tui_show()`, `tui_redraw()` | put it on the terminal (redraw: everything again) |

Wide letters (Chinese, Japanese, emoji) take two columns and are handled for
you. `tui_width_of`, `tui_fit` (cut with …), `tui_pad`, `tui_wrap` and
`tui_paragraph` work in columns.

## Keys and the mouse

`k = tui_key(ms)` waits up to `ms` milliseconds and gives a `Key`:

- `k.kind`: `"key"`, `"mouse"`, `"paste"`, `"resize"`, or `"none"` when nothing came
- `k.name`: `"a"`, `"A"`, `"enter"`, `"esc"`, `"tab"`, `"shift+tab"`, `"backspace"`, `"up"`, `"pageup"`, `"f5"`, `"ctrl+s"`, `"alt+x"`, `"ctrl+left"`; for the mouse `"left"`, `"right"`, `"middle"`, `"wheel_up"`, `"wheel_down"`, `"drag"`, `"move"`, `"release"`
- `k.text`: what was typed or pasted
- `k.x`, `k.y`: where the mouse was

`tui_clicked(k, x, y, w, h)` is true for a left click inside a rectangle.

## Ready-made parts

| Call | What it is |
|---|---|
| `tui_button(x, y, label, fg, focused)` | a button; gives its width |
| `tui_checkbox(x, y, label, on, fg, focused)` | `[x] label` |
| `tui_progress(x, y, w, part, fg, bg)` | a smooth bar (0.0 to 1.0) |
| `tui_spinner(i)` | a turning sign for frame `i` |
| `tui_scrollbar(x, y, h, top, total, fg)` | a scroll bar |
| `tui_tabs(x, y, names, pick, fg, hi)` | tabs; `tui_tab_at(edges, k.x)` finds the clicked one |
| `tui_table(x, y, w, h, heads, widths, rows, pick, top, fg, hi)` | a table; rows are tab-separated text |
| `list_box(items)` | a list to pick from: `l = list_key(l, k)`, `l = list_click(l, k, x, y, w)`, `l = list_draw(l, x, y, w, h, fg, hi, focused)`, `list_picked(l)` |
| `text_box(text)` | a line to type in (moves by words, pastes, `ctrl+u`, `ctrl+w`): `t = text_key(t, k)`, `t = text_draw(t, x, y, w, fg, bg, focused)`; `t.secret = true` shows stars |

## Testing without a terminal

`tui_test(w, h)` draws to memory only. `tui_feed("\e[A")` gives it input as
if typed; `tui_screen()`, `tui_char_at(x, y)` and `tui_color_at(x, y)` show
what is on the screen.

Colors drop to 256 or 16 when the terminal has fewer (and none with
`NO_COLOR` set); `SLOP_COLORS=256` picks it yourself.

See `examples/tui_demo.slop`.
