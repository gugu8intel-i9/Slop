# 3D and software rendering

`use "render"` draws pictures with the CPU alone: no GPU, no drivers, no
libraries. It does 2D drawing, 3D shapes with light and textures, and the
pieces for ray tracing, and it saves pictures as `.bmp` or `.ppm` files.
Big pictures are drawn on all the CPU cores at once.

```slop
use "render"

c = canvas(640, 360)
gradient(c, rgb(30, 40, 80), rgb(200, 180, 160))
cam = camera(v3(0.0, 2.0, 6.0), v3(0.0, 0.5, 0.0), 50.0)
draw_mesh(c, mesh_torus(1.2, 0.4, 48, 24), rotate_x(0.8), cam, rgb(60, 200, 90))
text(c, 10, 10, "hello 3D", WHITE, 2)
save_bmp(c, "hello.bmp")
```

Try the examples:

- `slop run examples/render3d.slop`: a lit, textured scene with fog → `render3d.bmp`
- `slop run examples/raytrace.slop`: shiny balls with shadows and reflections → `raytrace.bmp`
- `slop run examples/spin.slop`: a spinning ring, live in the terminal

## Speed

The scenes below are 1280 x 720 pixels, on a 4-core x86-64 machine. Each
time includes clearing the picture.

| Scene | Slop, 4 cores | Slop, 1 core | The same method in C (`gcc -O2`, 1 core) |
|---|---|---|---|
| ring of 40,000 lit, shiny triangles | 2.1 ms | 6.5 ms | 4.5 ms |
| big textured cube | 1.1 ms | 3.7 ms | |
| clearing the picture | 0.16 ms | 0.54 ms | |

The C version draws exactly the same picture. `examples/render3d.slop`
draws its whole 960 x 540 scene in about 7 ms. `examples/raytrace.slop`
traces 640 x 360 pixels, 4 rays each, with reflections and shadows, in about
105 ms on 4 cores.

How it gets there:

- Corners are lit and projected once each, not once per triangle, on all
  cores.
- Triangles that face away are dropped before any pixel work.
- Each row of a triangle gets its first and last pixel straight from the
  triangle's edges, so no time goes on pixels outside it. Along the row,
  depth, color and texture spot are stepped instead of worked out again.
- The picture is cut into strips of 32 rows. Sorting the triangles into
  strips and filling the strips both run on all cores, and the strips are
  dealt out to the cores in turn, so the busy middle of a picture is
  shared. The strips are the same on every machine, so a picture comes out
  exactly the same whether 1 core or 64 cores drew it.
- The lists the drawing works in are kept from one picture to the next.
- Clearing writes the colors and depth straight into memory.
- The compiler keeps the busiest float variables of a function in
  registers, works out `float(...)`, `floor`, `ceil` and `sqrt` inside fast
  float math, and reads and writes float list items straight from memory
  (all of these help any number-heavy Slop code, not just this module).

## Pictures

A `Canvas` holds the colors and a depth buffer (so near things hide far
things). Colors are whole numbers `0xRRGGBB`.

| Function | What it does |
|---|---|
| `canvas(w, h)` | a new black picture |
| `clear(c, color)` | fill with one color and forget all depth |
| `gradient(c, top, bottom)` | a color fade from top to bottom |
| `clear_depth(c)` | forget depth only |
| `set_pixel(c, x, y, color)`, `get_pixel(c, x, y)` | one pixel (outside the picture is ignored / 0) |
| `blend_pixel(c, x, y, color, alpha)` | draw over what is there; alpha 0.0 to 1.0 |
| `rgb(r, g, b)`, `rgbf(r, g, b)`, `hsv(h, s, v)` | make a color (0..255, 0..1, hue 0..360) |
| `red_of`, `green_of`, `blue_of`, `shade(c, k)`, `mix(a, b, t)` | take colors apart and combine them |
| `BLACK`, `WHITE`, `RED`, `GREEN`, `BLUE`, `YELLOW`, `CYAN`, `MAGENTA`, `GRAY` | ready-made colors |

## 2D drawing

| Function | What it does |
|---|---|
| `line(c, x0, y0, x1, y1, color)` | a line |
| `line_smooth(c, x0, y0, x1, y1, color)` | a smooth (anti-aliased) line, float ends |
| `rect`, `fill_rect(c, x, y, w, h, color)` | a box, outlined or filled |
| `circle`, `fill_circle(c, x, y, r, color)` | a circle, outlined or filled |
| `fill_triangle(c, x0, y0, x1, y1, x2, y2, color)` | a flat triangle |
| `text(c, x, y, s, color, k)` | text in a built-in 5x7 font, `k` times bigger |
| `text_width(s, k)` | how wide that text is |
| `blit(c, src, x, y)` | copy one picture onto another |

## 3D

Points and directions are `Vec3`; matrices are `Mat4`.

| Function | What it does |
|---|---|
| `v3(x, y, z)`, `vadd`, `vsub`, `vscale`, `vmul`, `dot`, `cross`, `vlen`, `normalize`, `vlerp`, `reflect`, `vstr` | vector math |
| `identity()`, `translate(x, y, z)`, `scale3(x, y, z)`, `rotate_x/y/z(angle)` | matrices (angles in radians) |
| `mat_mul(a, b)` | `b` happens first, then `a` |
| `transform(m, p)`, `transform_dir(m, d)`, `inverse(m)`, `transpose(m)` | use and undo matrices |
| `look_at(eye, target, up)`, `perspective(fov, aspect, near, far)` | camera matrices |
| `camera(eye, target, fov)` | a camera; `fov` is the view height in degrees |
| `light(dir)` | a sun-like light shining along `dir` |
| `shiny(light, strength, sharpness)` | adds highlights (e.g. 0.6, 40.0) |

### Meshes

A `Mesh` is triangles that share corners. Each corner has a position, a
normal (for smooth light), a texture spot (u, v) and a color.

| Function | What it does |
|---|---|
| `mesh_cube()`, `mesh_plane(size)`, `mesh_sphere(rings, segments)`, `mesh_torus(r1, r2, rings, segments)` | ready-made shapes |
| `parse_obj(text)`, `load_obj(path)` | shapes from Wavefront `.obj` files (`v`, `vt`, `vn`, `f`; bigger faces are cut into triangles) |
| `mesh_from(pos, tri)` | a mesh from your own lists of numbers |
| `m = add_vertex(m, p, n, u, v, color)`, `m = add_triangle(m, a, b, c)` | build one up piece by piece |
| `paint(m, color)`, `compute_normals(m)` | recolor; work out smooth normals |
| `vertex_count`, `triangle_count`, `vertex_at` | look inside |

Corners go counter-clockwise when seen from outside; the back sides are not
drawn unless you ask.

### Drawing

`draw_mesh(c, mesh, model, cam, color)` draws with smooth light from a
default sun. For more control:

```slop
draw(c, mesh, model, cam, light, style, color)
```

`style` says how:

| Style | What it does |
|---|---|
| `style()` | smooth light (the default) |
| `flat()` | one light value per triangle, for a faceted look |
| `wireframe()` | only the edges |
| `textured(picture)` | wraps a picture over the mesh by its u, v spots (it repeats) |
| `with_fog(style, color, near, far)` | far things fade into a color |
| `two_sided(style)` | draw the back sides too |
| `unlit(style)` | colors as they are, no light |

`checker(size, n, a, b)` makes a checkered texture.

Triangles that reach behind the camera are cut at the camera's near plane,
so the camera can stand inside a scene. Textures and colors are corrected
for perspective.

## Ray tracing pieces

| Function | What it does |
|---|---|
| `camera_ray(cam, x, y, w, h)` | the direction of the ray through pixel `x, y` |
| `hit_sphere(o, d, center, radius)` | distance along the ray, or -1.0 |
| `hit_plane(o, d, point, normal)` | distance, or -1.0 |
| `hit_triangle(o, d, a, b, c)` | distance, or -1.0 |

`examples/raytrace.slop` shows a whole ray tracer that uses `parallel for`
to trace rows on all cores.

## Effects, files and the terminal

| Function | What it does |
|---|---|
| `downsample(c, k)` | a smaller copy, averaging k x k blocks (draw big, then shrink, for smooth edges) |
| `vignette(c, k)` | darker toward the corners |
| `depth_picture(c)` | the depth buffer as a gray picture |
| `save_bmp(c, path)`, `bmp_bytes(c)` | a `.bmp` file (opens everywhere) |
| `save_ppm(c, path)`, `ppm_bytes(c)` | a `.ppm` file |
| `load_picture(path)` | reads `.bmp` (24/32-bit) and `.ppm` (P6/P3) files |
| `ansi(c)` | the picture as true-color terminal text, two pixels a character |
| `ascii(c)` | the picture as plain text |
| `picture_hash(c)` | a short check value, handy in tests |

## Notes

- Slop structs and lists are copied when passed to a function, so building
  a mesh uses `m = add_vertex(m, ...)`. Pixels, depth and mesh numbers can
  still be changed in place (`c.px[i] = ...`), since copies share them.
- Float math gives the same results on every system, so a picture's
  `picture_hash` is the same on Linux, macOS and Windows, x86-64 and ARM64.
