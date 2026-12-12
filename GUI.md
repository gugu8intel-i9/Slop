# Windows: `use "gui"`

Real windows with buttons, text boxes, sliders, lists, menus and your own
drawing, on Linux, Windows and macOS. Nothing to install: Slop talks to the
system itself (X11 on Linux, which Wayland desktops also run; user32 on
Windows; AppKit on macOS) and draws everything, text included, with smooth
edges and sharp on high-resolution screens.

```slop
use "gui"

gui_open("Hello", 480, 320)
count = 0
name = ""
while gui_frame() {
    ui_heading("Clicks")
    if ui_button("Click me") {
        count += 1
    }
    ui_label("You clicked " + str(count) + " times")
    name = ui_input_hint("name", name, "Your name")
}
```

`gui_frame()` shows the last picture, waits for the mouse or keyboard, and
starts a new picture. It is false once the window is closed. Each frame you
say what is on the screen; parts give back what the person did. When nothing
happens the program sleeps (no CPU used). `gui_fps(60)` draws 60 times a
second instead, for games and animation.

## The window

| Call | What it does |
|---|---|
| `gui_open(title, w, h)` | open a window `w` x `h` points big; false if none can be shown |
| `gui_frame()` | next frame; false when closed |
| `gui_close()`, `gui_title(s)` | close it, change its title |
| `gui_fps(n)` | frames a second (0: only when something happens) |
| `gui_animate()` | draw the next frame soon, once |
| `gui_width()`, `gui_height()`, `gui_scale()` | size in pixels, pixels per point (2.0 on most high-resolution screens) |
| `gui_resized()` | the size changed this frame |
| `gui_draw(pic, x, y)` | put a `canvas` (from `render`) on the window |
| `gui_picture()`, `gui_save(path)` | a copy of what is shown, or save it as `.bmp` |
| `gui_clipboard()`, `gui_set_clipboard(s)` | the system clipboard |
| `gui_backend()` | `"x11"`, `"win32"`, `"cocoa"` or `"test"` |

## Mouse and keys

| Call | What it gives |
|---|---|
| `gui_mouse_x()`, `gui_mouse_y()` | where the mouse is, in pixels (-1 outside) |
| `gui_mouse_down(b)`, `gui_mouse_pressed(b)`, `gui_mouse_released(b)` | `b` is `"left"`, `"right"` or `"middle"`: held, went down this frame, came up this frame |
| `gui_double_click()` | a double click this frame |
| `gui_wheel()` | wheel turns this frame (up is positive) |
| `gui_key_pressed(name)` | pressed this frame: `"a"`, `"A"`, `"enter"`, `"esc"`, `"space"`, `"left"`, `"f1"`, `"ctrl+s"`, `"shift+tab"` ... |
| `gui_key_down(name)` | held now (`"a"`, `"left"`, `"space"` ...) |
| `gui_shortcut(key)` | ctrl+key, or cmd+key on macOS |
| `gui_typed()`, `gui_keys()` | text typed this frame, all keys this frame |

## Ready-made parts

They place themselves one under the other. `ui_row()` ... `ui_end_row()`
puts them side by side (wrapping when the line is full).

| Call | What it is |
|---|---|
| `ui_label(s)`, `ui_heading(s)`, `ui_note(s)`, `ui_colored(s, color)` | text (wraps) |
| `ui_button(label)`, `ui_button_main(label)` | true when clicked |
| `ui_checkbox(label, on)`, `ui_toggle(label, on)` | give back the new state |
| `ui_radio(label, on)` | true when picked |
| `ui_slider(label, v, lo, hi)`, `ui_slider_int(...)` | give back the new value |
| `ui_input(id, text)`, `ui_input_hint(id, text, hint)`, `ui_password(id, text)` | a line to type in; `ui_entered(id)`: Enter was pressed in it |
| `ui_list(id, items, pick, rows)` | a list; gives back the picked number |
| `ui_dropdown(id, items, pick)` | a menu button |
| `ui_tabs(names, pick)` | tabs across |
| `ui_progress(part)`, `ui_separator()`, `ui_space(h)` | |
| `ui_panel(title, h)` ... `ui_end_panel()` | a box around parts (`h` 0: as tall as its parts) |
| `ui_image(pic)` | a `canvas` in the layout |
| `ui_area(h)` | room to draw yourself: gives `[x, y, w, h]` |
| `ui_width(w)`, `ui_place(x, y, w)` | the next part's width; start placing elsewhere |

Text boxes do what people expect: click to place the cursor, shift+arrows
select, ctrl+arrows move by words, copy, cut and paste. Tab and shift+Tab
move between parts; Space or Enter presses; arrows move lists and sliders.

`ui_theme("light")` or `"dark"`, `ui_accent(color)`, `ui_text_size(n)` and
`ui_color(name)` (`"background"`, `"panel"`, `"text"`, `"muted"`, `"accent"`,
`"good"`, `"danger"`) set and read the look.

## Drawing your own

Draw on a `canvas` with everything in `use "render"` (lines, circles, 3D)
plus:

| Call | What it draws |
|---|---|
| `draw_text(c, x, y, s, size, color)`, `draw_mono(...)` | smooth text; gives its width |
| `text_size(s, size)`, `text_fit(s, size, w)`, `text_wrap(s, size, w)` | measure, cut, wrap |
| `fill_round(c, x, y, w, h, r, color)`, `round_frame(c, x, y, w, h, r, t, color)` | rounded rectangles |
| `fill_disc(c, x, y, r, color)`, `smooth_line(c, x0, y0, x1, y1, width, color)` | smooth circles and lines |
| `blend_at(c, x, y, color, a)`, `soft_shadow(c, x, y, w, h, r, spread)` | see-through color, shadows |

then `gui_draw(c, x, y)` or `ui_image(c)`.

## Testing without a screen

`gui_test(w, h)` (or `SLOP_GUI=test`) has no window. `gui_feed_click(x, y)`,
`gui_feed_mouse`, `gui_feed_key`, `gui_feed_text` and `gui_feed_wheel` act in
the next `gui_frame()`; check the results and `gui_picture()`.

`SLOP_GUI_SCALE=2` sets the size of points yourself. The letters come from
the DejaVu fonts (license in `std/gui.slop`).

See `examples/gui_demo.slop`.
