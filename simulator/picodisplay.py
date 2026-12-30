"""Desktop stand-in for the Pico's screen, for trying out app code with pygame.

It mirrors the C canvas API (canvas.h / display.h) so drawing code ports over with
little change: draw into a small RGB565 canvas, then show() it on a window that is
scaled up and letterboxed to keep the screen's 4:3 shape.
"""

import re
import struct
from pathlib import Path

import pygame

# The Waveshare 2.8" panel in landscape (LCD_WIDTH / LCD_HEIGHT in display.h)
LCD_WIDTH = 320
LCD_HEIGHT = 240

# Window size the simulator opens at, roughly a real 2.8" screen on a Mac
DEFAULT_WINDOW = (502, 376)

FONT_DIR = Path(__file__).resolve().parent.parent / "PicoFirmware/src/display/font"
# Same fonts as the firmware's Font5x7, Font8, Font16, Font20 and Font24 (fonts.h). The key is the `font` argument of text()
FONT_FILES = {"5x7": "font5x7.c", "8": "font8.c", "16": "font16.c", "20": "font20.c", "24": "font24.c"}


def rgb565(r, g, b):
    """Same packing as the RGB565() macro in canvas.h."""
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def _expand(color):
    """RGB565 back to 8 bit RGB, so the window shows the colours the panel can."""
    r, g, b = (color >> 11) & 0x1F, (color >> 5) & 0x3F, color & 0x1F
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


class _Font:
    """One firmware font: glyph table for ' '..'~', each row is ceil(width / 8) bytes, MSB first."""

    def __init__(self, width, height, table):
        self.width, self.height, self.table = width, height, table
        self.row_bytes = (width + 7) // 8


def _load_font(filename):
    """Reads the glyph table and the width and height out of the firmware's font .c file,
    so there is one copy of each font."""
    src = (FONT_DIR / filename).read_text()
    start = src.index("_Table[]")
    body = src[start:src.index("};", start)]
    body = re.sub(r"/\*.*?\*/|//[^\n]*", "", body, flags=re.S)  # comments hold look-alike text
    table = bytes(int(h, 16) for h in re.findall(r"0x([0-9A-Fa-f]{2})", body))
    # The struct at the end of the file: `sFONT FontN = { Table, <width>, <height> };`
    m = re.search(r"sFONT\s+\w+\s*=\s*\{\s*\w+,\s*(\d+),[^,]*?(\d+)", src[src.index("sFONT "):], re.S)
    font = _Font(int(m.group(1)), int(m.group(2)), table)
    assert len(table) == 95 * font.height * font.row_bytes, f"{filename} is not in the expected format"
    return font


PROP_FONT_FILES = {"inter16": "inter16.c", "inter24": "inter24.c"}


class _PropFont:
    """A proportional font from scripts/font_to_c.py (gfxfont.h), read from the firmware's .c file."""

    def __init__(self, filename):
        src = (FONT_DIR / filename).read_text()
        bitmap = src[src.index("Bitmaps[]"):src.index("};", src.index("Bitmaps[]"))]
        self.bitmap = bytes(int(h, 16) for h in re.findall(r"0x([0-9A-Fa-f]{2})", bitmap))
        glyphs = src[src.index("Glyphs[]"):src.index("};", src.index("Glyphs[]"))]
        self.glyphs = [tuple(map(int, g)) for g in re.findall(r"\{ (\d+), (\d+), (\d+), (\d+), (-?\d+), (-?\d+) \}", glyphs)]
        tail = re.search(r"0x20, 0x7E, (\d+), (\d+)", src)
        self.height, self.ascent = int(tail.group(1)), int(tail.group(2))
        assert len(self.glyphs) == 95, f"{filename} is not in the expected format"

    def width(self, s):
        return sum(self.glyphs[ord(c) - 32][3] for c in s if " " <= c <= "~")


class Sprite:
    """A PPF1 image (scripts/convert_png_to_bin.py), the same checks as sprite_from_bin()."""

    def __init__(self, w, h, keyed, key, px):
        self.w, self.h, self.keyed, self.key, self.px = w, h, keyed, key, px  # px: list of RGB565 ints

    @classmethod
    def from_bin(cls, data, big_endian):
        """Returns None for a bad buffer (too short, wrong magic, pixels cut off), like the C version.
        big_endian must match how the file was built (build_assets.py is big-endian unless --little-endian)."""
        if len(data) < 12 or data[:4] != b"PPF1":
            return None
        w, h = int.from_bytes(data[4:6], "little"), int.from_bytes(data[6:8], "little")
        if w == 0 or h == 0 or len(data) - 12 < w * h * 2:
            return None
        px = list(struct.unpack((">" if big_endian else "<") + f"{w * h}H", data[12:12 + w * h * 2]))
        return cls(w, h, data[8] == 1, int.from_bytes(data[10:12], "little"), px)

    @classmethod
    def load(cls, path, big_endian=True):
        return cls.from_bin(Path(path).read_bytes(), big_endian)


# Shared by the rounded shapes, same integer maths as corner_inset() in canvas.c
def _corner_inset(r, dy):
    d = 2 * (r - dy) - 1
    px = 0
    while px < r and d * d + (2 * (r - px) - 1) ** 2 > 4 * r * r:
        px += 1
    return px


def _clamp_radius(w, h, r):
    return max(0, min(r, min(w, h) // 2))


def _round_span(w, h, r, row):
    """[x0, x1) covered by row `row` of a w x h rounded rectangle."""
    near = min(row, h - 1 - row)
    inset = _corner_inset(r, near) if near < r else 0
    return inset, w - inset


class Display:
    """A canvas plus the window it is shown in.

    width is 320 (full res) or 160 (half res, drawn at 160x120 and doubled by the
    real display_blit()). Colours are RGB565 ints, as on the Pico.
    """

    def __init__(self, width=160, title="Pico simulator"):
        if width not in (LCD_WIDTH, LCD_WIDTH // 2):
            raise ValueError("canvas width must be 320 or 160, like display_blit()")
        self.w = width
        self.h = width * LCD_HEIGHT // LCD_WIDTH

        pygame.init()
        self.canvas = pygame.Surface((self.w, self.h))
        self.screen = pygame.display.set_mode(DEFAULT_WINDOW, pygame.RESIZABLE)
        pygame.display.set_caption(title)
        self.clock = pygame.time.Clock()
        self._surfaces = {}
        self._fonts = {name: _load_font(f) for name, f in FONT_FILES.items()}
        self._prop_fonts = {name: _PropFont(f) for name, f in PROP_FONT_FILES.items()}

    # Drawing, same names and argument order as canvas.h ------------------------------

    def fill_rect(self, x, y, w, h, color):
        self.canvas.fill(_expand(color), (x, y, w, h))

    def rect_outline(self, x, y, w, h, color):
        c = _expand(color)
        self.canvas.fill(c, (x, y, w, 1))
        self.canvas.fill(c, (x, y + h - 1, w, 1))
        self.canvas.fill(c, (x, y, 1, h))
        self.canvas.fill(c, (x + w - 1, y, 1, h))

    def set_pixel(self, x, y, color):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.canvas.set_at((x, y), _expand(color))

    def get_pixel(self, x, y):
        """RGB565 of a pixel, 0 outside the canvas (like canvas_get_pixel)."""
        if not (0 <= x < self.w and 0 <= y < self.h):
            return 0
        r, g, b, _ = self.canvas.get_at((x, y))
        return rgb565(r, g, b)

    def hline(self, x, y, length, color):
        self.fill_rect(x, y, length, 1, color)

    def vline(self, x, y, length, color):
        self.fill_rect(x, y, 1, length, color)

    def line(self, x0, y0, x1, y1, color):
        """Bresenham, both ends included. Same steps as canvas_line, so the pixels match."""
        dx, dy = abs(x1 - x0), -abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        while True:
            self.set_pixel(x0, y0, color)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy

    def circle(self, cx, cy, r, color):
        """Midpoint circle, same walk as canvas_circle."""
        if r < 0:
            return
        x, y, err = r, 0, 1 - r
        while x >= y:
            for px, py in ((x, y), (-x, y), (x, -y), (-x, -y), (y, x), (-y, x), (y, -x), (-y, -x)):
                self.set_pixel(cx + px, cy + py, color)
            y += 1
            if err < 0:
                err += 2 * y + 1
            else:
                x -= 1
                err += 2 * (y - x) + 1

    def fill_circle(self, cx, cy, r, color):
        """Same walk as canvas_fill_circle: each step fills the spans between mirrored points."""
        if r < 0:
            return
        x, y, err = r, 0, 1 - r
        while x >= y:
            self.hline(cx - x, cy + y, 2 * x + 1, color)
            self.hline(cx - x, cy - y, 2 * x + 1, color)
            self.hline(cx - y, cy + x, 2 * y + 1, color)
            self.hline(cx - y, cy - x, 2 * y + 1, color)
            y += 1
            if err < 0:
                err += 2 * y + 1
            else:
                x -= 1
                err += 2 * (y - x) + 1

    def round_rect(self, x, y, w, h, r, color):
        """1 pixel outline, same rows as canvas_round_rect."""
        if w <= 0 or h <= 0:
            return
        r = _clamp_radius(w, h, r)
        ir = _clamp_radius(w - 2, h - 2, r - 1)
        for row in range(h):
            ox0, ox1 = _round_span(w, h, r, row)
            if row in (0, h - 1) or w < 3 or h < 3:
                self.hline(x + ox0, y + row, ox1 - ox0, color)
                continue
            ix0, ix1 = _round_span(w - 2, h - 2, ir, row - 1)
            ix0, ix1 = ix0 + 1, ix1 + 1
            self.hline(x + ox0, y + row, ix0 - ox0, color)
            self.hline(x + ix1, y + row, ox1 - ix1, color)

    def fill_round_rect(self, x, y, w, h, r, color):
        if w <= 0 or h <= 0:
            return
        r = _clamp_radius(w, h, r)
        for row in range(h):
            x0, x1 = _round_span(w, h, r, row)
            self.hline(x + x0, y + row, x1 - x0, color)

    def round_corners(self, x, y, w, h, r, color):
        """Paints only the corner pieces outside a rounded rectangle (canvas_round_corners)."""
        if w <= 0 or h <= 0:
            return
        r = _clamp_radius(w, h, r)
        for row in range(min(r, h)):
            x0, x1 = _round_span(w, h, r, row)
            for py in (y + row, y + h - 1 - row):
                self.hline(x, py, x0, color)
                self.hline(x + x1, py, w - x1, color)

    def _text_prop(self, x, y, s, fg_rgb, bg_rgb, f):
        for ch in s:
            if not " " <= ch <= "~":
                continue
            off, w, h, adv, xo, yo = f.glyphs[ord(ch) - 32]
            if bg_rgb is not None:
                self.canvas.fill(bg_rgb, (x, y, adv, f.height))
            for row in range(h):
                for col in range(w):
                    bit = row * w + col
                    if f.bitmap[off + bit // 8] & (0x80 >> (bit % 8)):
                        self.canvas.set_at((x + xo + col, y + f.ascent + yo + row), fg_rgb)
            x += adv

    def text_size(self, s, font="5x7", scale=1):
        """(width, height) in pixels of s: works for every font, proportional or not."""
        if font in self._prop_fonts:
            f = self._prop_fonts[font]
            return f.width(s), f.height
        f = self._fonts[font]
        return len(s) * f.width * scale, f.height * scale

    def font_size(self, font="5x7"):
        """(advance, height) in pixels of one character of a font at scale 1. Fonts are monospaced."""
        f = self._fonts[font]
        return f.width, f.height

    def draw_sprite_tinted(self, sprite, x, y, color):
        """Like canvas_draw_sprite_tinted(): the sprite's shape in one colour. Every pixel that is
        not the colour key becomes `color`."""
        rgb = _expand(color)
        for row in range(max(0, -y), min(sprite.h, self.h - y)):
            for col in range(max(0, -x), min(sprite.w, self.w - x)):
                if not (sprite.keyed and sprite.px[row * sprite.w + col] == sprite.key):
                    self.canvas.set_at((x + col, y + row), rgb)

    def draw_sprite_scaled(self, sprite, x, y, dw, dh, overlay=False):
        """Like canvas_draw_sprite_scaled(): the sprite stretched to dw x dh, nearest-neighbour.
        The Sprite is converted to a pygame Surface once and scaled by pygame, so the pixel
        rounding can differ from the C loop by one source pixel at the edges."""
        if dw <= 0 or dh <= 0:
            return
        img = pygame.transform.scale(self._sprite_surface(sprite), (dw, dh))
        if overlay and sprite.keyed:
            img.set_colorkey(_expand(sprite.key))
        self.canvas.blit(img, (x, y))

    def _sprite_surface(self, sprite):
        """The sprite as a pygame Surface, built once per sprite."""
        surf = self._surfaces.get(id(sprite))
        if surf is None or surf[0] is not sprite:
            img = pygame.Surface((sprite.w, sprite.h))
            for i, p in enumerate(sprite.px):
                img.set_at((i % sprite.w, i // sprite.w), _expand(p))
            surf = self._surfaces[id(sprite)] = (sprite, img)   # keep sprite so its id stays unique
        return surf[1]

    def text(self, x, y, s, scale, fg, bg=None, font="5x7"):
        """Text in the firmware's "5x7" (the default), "8" or "16" font, like canvas_text().
        bg=None leaves the pixels under the text alone (CANVAS_NO_BG)."""
        fg_rgb = _expand(fg)
        bg_rgb = None if bg is None else _expand(bg)
        if font in self._prop_fonts:               # proportional: scale is always 1, like canvas_text_prop()
            return self._text_prop(x, y, s, fg_rgb, bg_rgb, self._prop_fonts[font])
        f = self._fonts[font]
        for ch in s:
            if " " <= ch <= "~":
                glyph = f.table[(ord(ch) - 32) * f.height * f.row_bytes:]
                for row in range(f.height):
                    for col in range(f.width):
                        rect = (x + col * scale, y + row * scale, scale, scale)
                        if glyph[row * f.row_bytes + col // 8] & (0x80 >> (col % 8)):
                            self.canvas.fill(fg_rgb, rect)
                        elif bg_rgb is not None:
                            self.canvas.fill(bg_rgb, rect)
            x += f.width * scale

    def draw_sprite(self, sprite, x, y, overlay=False):
        """Like canvas_draw_sprite(): top left at (x, y), clipped to the canvas.
        overlay=False replaces what is there, key colour included (backgrounds).
        overlay=True keeps what is there under key-coloured pixels (characters)."""
        img = self._sprite_surface(sprite)
        if overlay and sprite.keyed:
            img = img.copy()                       # the cached surface keeps its key pixels
            img.set_colorkey(_expand(sprite.key))
        self.canvas.blit(img, (x, y))              # blit clips to the canvas

    # Output --------------------------------------------------------------------------

    def poll(self):
        """Handles window events. Returns False once the window has been closed."""
        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                return False
        return True

    def show(self, fps=30):
        """The display_blit() equivalent: scales the canvas into the window, with black
        bars if the window isn't 4:3, then waits to hold the frame rate."""
        win_w, win_h = self.screen.get_size()
        scale = min(win_w / self.w, win_h / self.h)
        out_w, out_h = max(1, int(self.w * scale)), max(1, int(self.h * scale))

        self.screen.fill((0, 0, 0))
        frame = pygame.transform.scale(self.canvas, (out_w, out_h))
        self.screen.blit(frame, ((win_w - out_w) // 2, (win_h - out_h) // 2))
        pygame.display.flip()
        self.clock.tick(fps)

    def to_canvas(self, pos):
        """Window pixel -> canvas pixel, undoing the scale and the black bars of show(). Returns
        None when the point is on a bar."""
        win_w, win_h = self.screen.get_size()
        scale = min(win_w / self.w, win_h / self.h)
        out_w, out_h = max(1, int(self.w * scale)), max(1, int(self.h * scale))
        x = (pos[0] - (win_w - out_w) // 2) / scale
        y = (pos[1] - (win_h - out_h) // 2) / scale
        return (int(x), int(y)) if 0 <= x < self.w and 0 <= y < self.h else None

    def close(self):
        pygame.quit()
