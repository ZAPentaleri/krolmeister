"""Part of the Krolmeister Project (2019-2026).

Flat pictures drawn in code, for NEO games' simple art: a canvas of red, green, blue and alpha with filled
rectangles, polygons, ellipses, lines and vertical blends, written out as PNG with Python's own zlib. Nothing from
outside Python. Used by the sample game's art (tests/neo-sample/make_art.py) and the demo mysteries' art scripts; a
PNG can be read (Canvas.load) and made larger or smaller (resized, placed_on), as neo_export.py makes a game's icons.

    from neo_art import Canvas
    c = Canvas(640, 400, (74, 85, 104))
    c.rect(40, 60, 120, 260, (128, 88, 56))
    c.poly([(0, 400), (320, 260), (640, 400)], (60, 60, 70))
    c.save("pictures/hall.png")
"""
import struct
import zlib


def _color(c):
    if len(c) == 3:
        return (c[0], c[1], c[2], 255)
    return tuple(c)


class Canvas:
    def __init__(self, width, height, background=(0, 0, 0, 0)):
        self.w, self.h = width, height
        bg = _color(background)
        self.px = [list(bg) for _ in range(width * height)]

    def _put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            p = self.px[y * self.w + x]
            a = c[3]
            # (Laid on a clear point, or opaque: the color as it is; else blended over what is there.)
            if a >= 255 or p[3] == 0:
                p[0], p[1], p[2], p[3] = c[0], c[1], c[2], a
                return
            k = a / 255.0
            p[0] = int(c[0] * k + p[0] * (1 - k) + 0.5)
            p[1] = int(c[1] * k + p[1] * (1 - k) + 0.5)
            p[2] = int(c[2] * k + p[2] * (1 - k) + 0.5)
            p[3] = max(p[3], a)

    def _span(self, y, x0, x1, c):
        if y < 0 or y >= self.h:
            return
        for x in range(max(0, x0), min(self.w, x1)):
            self._put(x, y, c)

    def rect(self, x, y, w, h, color):
        c = _color(color)
        for yy in range(int(y), int(y + h)):
            self._span(yy, int(x), int(x + w), c)

    def frame(self, x, y, w, h, color, t=2):
        self.rect(x, y, w, t, color)
        self.rect(x, y + h - t, w, t, color)
        self.rect(x, y + t, t, h - 2 * t, color)
        self.rect(x + w - t, y + t, t, h - 2 * t, color)

    def gradient(self, x, y, w, h, top, bottom):
        a, b = _color(top), _color(bottom)
        for i in range(int(h)):
            k = i / max(1, h - 1)
            c = tuple(int(a[j] + (b[j] - a[j]) * k + 0.5) for j in range(4))
            self._span(int(y) + i, int(x), int(x + w), c)

    def poly(self, points, color):
        c = _color(color)
        ys = [p[1] for p in points]
        n = len(points)
        for y in range(max(0, int(min(ys))), min(self.h, int(max(ys)) + 1)):
            cy = y + 0.5
            xs = []
            for i in range(n):
                ax, ay = points[i]
                bx, by = points[(i + 1) % n]
                if (ay <= cy < by) or (by <= cy < ay):
                    xs.append(ax + (cy - ay) / (by - ay) * (bx - ax))
            xs.sort()
            for k in range(0, len(xs) - 1, 2):
                self._span(y, int(xs[k] + 0.5), int(xs[k + 1] + 0.5), c)

    def ellipse(self, cx, cy, rx, ry, color):
        c = _color(color)
        for y in range(int(cy - ry), int(cy + ry) + 1):
            dy = (y + 0.5 - cy) / ry
            if abs(dy) > 1:
                continue
            half = rx * (1 - dy * dy) ** 0.5
            self._span(y, int(cx - half + 0.5), int(cx + half + 0.5), c)

    def line(self, x1, y1, x2, y2, color, t=2):
        c = _color(color)
        steps = int(max(abs(x2 - x1), abs(y2 - y1))) or 1
        half = t // 2
        seen = set()
        for i in range(steps + 1):
            x = int(x1 + (x2 - x1) * i / steps + 0.5)
            y = int(y1 + (y2 - y1) * i / steps + 0.5)
            for yy in range(y - half, y - half + t):
                for xx in range(x - half, x - half + t):
                    if (xx, yy) not in seen:
                        seen.add((xx, yy))
                        self._put(xx, yy, c)

    def png(self):
        rows = bytearray()
        for y in range(self.h):
            rows.append(0)
            for p in self.px[y * self.w:(y + 1) * self.w]:
                rows.extend(p)

        def chunk(tag, body):
            return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

        head = struct.pack(">IIBBBBB", self.w, self.h, 8, 6, 0, 0, 0)
        return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")

    def save(self, path):
        with open(path, "wb") as f:
            f.write(self.png())

    # ── pictures read, and made larger or smaller ──────────────────────────────
    @classmethod
    def load(cls, path):
        """A PNG read into a canvas: 8 bits a channel, gray, gray and alpha, color, color and alpha or a palette, not
        interlaced (as the games' own pictures and these tools' are)."""
        with open(path, "rb") as f:
            data = f.read()
        if data[:8] != b"\x89PNG\r\n\x1a\n":
            raise ValueError("%s is not a PNG" % path)
        at, idat, palette, alpha = 8, bytearray(), None, None
        width = height = depth = kind = interlace = 0
        while at < len(data):
            (size,) = struct.unpack(">I", data[at:at + 4])
            tag, body = data[at + 4:at + 8], data[at + 8:at + 8 + size]
            at += 12 + size
            if tag == b"IHDR":
                width, height, depth, kind, _, _, interlace = struct.unpack(">IIBBBBB", body)
            elif tag == b"PLTE":
                palette = [tuple(body[i:i + 3]) for i in range(0, len(body), 3)]
            elif tag == b"tRNS":
                alpha = body
            elif tag == b"IDAT":
                idat.extend(body)
            elif tag == b"IEND":
                break
        if depth != 8 or interlace:
            raise ValueError("%s: only 8-bit, not interlaced PNG pictures are read" % path)
        channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[kind]
        raw = zlib.decompress(bytes(idat))
        stride = width * channels
        canvas = cls(width, height)
        previous = bytearray(stride)
        pos = 0
        for y in range(height):
            kind_of_filter = raw[pos]
            row = bytearray(raw[pos + 1:pos + 1 + stride])
            pos += 1 + stride
            for i in range(stride):
                a = row[i - channels] if i >= channels else 0
                b = previous[i]
                c = previous[i - channels] if i >= channels else 0
                if kind_of_filter == 1:
                    row[i] = (row[i] + a) & 255
                elif kind_of_filter == 2:
                    row[i] = (row[i] + b) & 255
                elif kind_of_filter == 3:
                    row[i] = (row[i] + ((a + b) >> 1)) & 255
                elif kind_of_filter == 4:
                    p = a + b - c
                    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                    row[i] = (row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
            previous = row
            for x in range(width):
                v = row[x * channels:(x + 1) * channels]
                if kind == 6:
                    px = list(v)
                elif kind == 2:
                    px = [v[0], v[1], v[2], 255]
                elif kind == 0:
                    px = [v[0], v[0], v[0], 255]
                elif kind == 4:
                    px = [v[0], v[0], v[0], v[1]]
                else:
                    r, g, bl = palette[v[0]]
                    px = [r, g, bl, alpha[v[0]] if alpha and v[0] < len(alpha) else 255]
                canvas.px[y * width + x] = px
        return canvas

    def resized(self, width, height):
        """The picture at another size: halved, point by its four, while at least twice as large, then blended
        between its nearest points to the size asked (colors weighed by their opacity, so clear edges stay clean)."""
        src = self
        while src.w >= 2 * width and src.h >= 2 * height:
            half = Canvas(src.w // 2, src.h // 2)
            for y in range(half.h):
                for x in range(half.w):
                    four = [src.px[(2 * y + dy) * src.w + 2 * x + dx] for dy in (0, 1) for dx in (0, 1)]
                    a = sum(p[3] for p in four)
                    if a == 0:
                        half.px[y * half.w + x] = [0, 0, 0, 0]
                    else:
                        half.px[y * half.w + x] = [int(sum(p[k] * p[3] for p in four) / a + 0.5) for k in range(3)] + [int(a / 4 + 0.5)]
            src = half
        out = Canvas(width, height)
        for y in range(height):
            fy = min(max((y + 0.5) * src.h / height - 0.5, 0), src.h - 1)
            y0 = int(fy)
            y1, ty = min(y0 + 1, src.h - 1), fy - y0
            for x in range(width):
                fx = min(max((x + 0.5) * src.w / width - 0.5, 0), src.w - 1)
                x0 = int(fx)
                x1, tx = min(x0 + 1, src.w - 1), fx - x0
                corners = ((src.px[y0 * src.w + x0], (1 - tx) * (1 - ty)), (src.px[y0 * src.w + x1], tx * (1 - ty)),
                           (src.px[y1 * src.w + x0], (1 - tx) * ty), (src.px[y1 * src.w + x1], tx * ty))
                a = sum(p[3] * w for p, w in corners)
                if a <= 0:
                    out.px[y * width + x] = [0, 0, 0, 0]
                else:
                    out.px[y * width + x] = [int(sum(p[k] * p[3] * w for p, w in corners) / a + 0.5) for k in range(3)] + [int(a + 0.5)]
        return out

    def placed_on(self, width, height, background, share=0.8):
        """The picture fitted in the middle of a canvas of another shape, on a background color, as large as `share`
        of the smaller side (or the whole canvas, for one of its own shape)."""
        if width * self.h == height * self.w:
            return self.resized(width, height)
        side = int(min(width, height) * share + 0.5)
        inner = self.resized(side, side)
        out = Canvas(width, height, background)
        ox, oy = (width - side) // 2, (height - side) // 2
        for y in range(side):
            for x in range(side):
                out._put(ox + x, oy + y, inner.px[y * side + x])
        return out
