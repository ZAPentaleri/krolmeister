"""Part of the Krolmeister Project (2019-2026).

Panoramas and 3D models made in code, for NEO games' art, with nothing from outside Python:

- `panorama(kind, color_at, ...)` paints a panorama from a function of direction (yaw and pitch in degrees: yaw 0
  ahead, more to the right; pitch more upward), in the layouts NEO reads (docs/spec/neo-package-format.md,
  "Panoramas"): a sphere's equirectangular picture, a cylinder's strip, or a cube's six faces side by side (front,
  right, back, left, up, down). Written with `write_png`.
- `Mesh` holds a model's parts (each with its material), built from boxes, prisms and quads, with texture points;
  `write_obj` writes it as OBJ with its MTL, `write_gltf` as glTF 2.0 (.gltf and .bin) and `write_glb` as one .glb.

    from neo_space_art import panorama, write_png, Mesh
    w, h, px = panorama("sphere", lambda yaw, pitch: (80, 120, 200) if pitch > 0 else (40, 60, 60), height=512)
    write_png("pano/hall.png", w, h, px)
"""
import json
import math
import struct
import zlib


def write_png(path, w, h, rgba):
    """Writes w by h points (a bytes-like of red, green, blue and alpha, rows top to bottom) as a PNG."""
    rows = bytearray()
    stride = w * 4
    for y in range(h):
        rows.append(0)
        rows.extend(rgba[y * stride:(y + 1) * stride])

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

    head = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def _put(px, i, c):
    px[i] = c[0]
    px[i + 1] = c[1]
    px[i + 2] = c[2]
    px[i + 3] = c[3] if len(c) > 3 else 255


def panorama(kind, color_at, height=512, width=None, span=360.0):
    """A panorama painted by color_at(yaw, pitch) -> (r, g, b[, a]): (width, height, rgba). sphere: width twice the
    height; cylinder: width given (going round `span` degrees), its rows the pitch's tangent at the scale the width
    sets; cube: six faces of height by height side by side."""
    if kind == "sphere":
        w = width or height * 2
        px = bytearray(w * height * 4)
        for y in range(height):
            pitch = 90 - (y + 0.5) / height * 180
            for x in range(w):
                _put(px, (y * w + x) * 4, color_at((x + 0.5) / w * 360 - 180, pitch))
        return w, height, px
    if kind == "cylinder":
        w = width or height * 4
        radius = w / math.radians(span)
        px = bytearray(w * height * 4)
        for y in range(height):
            pitch = math.degrees(math.atan((height / 2 - (y + 0.5)) / radius))
            for x in range(w):
                _put(px, (y * w + x) * 4, color_at((x + 0.5) / w * span - span / 2, pitch))
        return w, height, px
    if kind == "cube":
        f = height
        w = f * 6
        px = bytearray(w * f * 4)
        for face in range(6):
            for y in range(f):
                t = (y + 0.5) / f * 2 - 1
                for x in range(f):
                    s = (x + 0.5) / f * 2 - 1
                    # (Each face's points as directions, as the engine reads them.)
                    if face == 0:
                        d = (s, -t, 1.0)
                    elif face == 1:
                        d = (1.0, -t, -s)
                    elif face == 2:
                        d = (-s, -t, -1.0)
                    elif face == 3:
                        d = (-1.0, -t, s)
                    elif face == 4:
                        d = (s, 1.0, t)
                    else:
                        d = (s, -1.0, -t)
                    yaw = math.degrees(math.atan2(d[0], d[2]))
                    pitch = math.degrees(math.atan2(d[1], math.hypot(d[0], d[2])))
                    _put(px, (y * w + face * f + x) * 4, color_at(yaw, pitch))
        return w, f, px
    raise ValueError("no panorama kind " + kind)


def texture(w, h, color_at):
    """A texture painted by color_at(u, v) -> (r, g, b[, a]), u and v from 0 to 1 (v down): (w, h, rgba)."""
    px = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            _put(px, (y * w + x) * 4, color_at((x + 0.5) / w, (y + 0.5) / h))
    return w, h, px


class Mesh:
    """A model's parts: each a name, a material (its name, color and texture file) and triangles of corners (position,
    texture point, normal)."""

    def __init__(self):
        self.parts = []
        self.materials = {}

    def material(self, name, color=(1.0, 1.0, 1.0, 1.0), texture=None):
        self.materials[name] = {"color": tuple(color) + ((1.0,) if len(color) == 3 else ()), "texture": texture}
        return name

    def part(self, name, material):
        p = {"name": name, "material": material, "tris": []}
        self.parts.append(p)
        return p

    @staticmethod
    def quad(part, a, b, c, d, uv=((0, 0), (1, 0), (1, 1), (0, 1))):
        """A four-cornered face a, b, c, d (counterclockwise seen from in front), its texture's corners in turn."""
        n = _normal(a, b, c)
        part["tris"].append(((a, uv[0], n), (b, uv[1], n), (c, uv[2], n)))
        part["tris"].append(((a, uv[0], n), (c, uv[2], n), (d, uv[3], n)))

    def box(self, part, lo, hi, uvs=None):
        """A box from corner lo to corner hi; uvs: a face's texture box (u0, v0, u1, v1) by its side (front +z, back
        -z, right +x, left -x, top +y, bottom -y), the whole texture where none is given."""
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        uvs = uvs or {}

        def uv(side):
            u0, v0, u1, v1 = uvs.get(side, (0, 0, 1, 1))
            return ((u0, v1), (u1, v1), (u1, v0), (u0, v0))

        self.quad(part, (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), uv("front"))
        self.quad(part, (x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0), uv("back"))
        self.quad(part, (x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), uv("right"))
        self.quad(part, (x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0), uv("left"))
        self.quad(part, (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0), uv("top"))
        self.quad(part, (x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), uv("bottom"))

    def prism(self, part, sides, radius, y0, y1, uv_side=(0, 0, 1, 1), uv_cap=(0, 0, 1, 1), turn=0.0):
        """An upright prism of `sides` sides about the y axis, from height y0 to y1, its caps closed."""
        pts = [(radius * math.sin(math.radians(turn + i * 360 / sides)), radius * math.cos(math.radians(turn + i * 360 / sides))) for i in range(sides)]
        u0, v0, u1, v1 = uv_side
        for i in range(sides):
            (ax, az), (bx, bz) = pts[i], pts[(i + 1) % sides]
            ua, ub = u0 + (u1 - u0) * i / sides, u0 + (u1 - u0) * (i + 1) / sides
            self.quad(part, (ax, y0, az), (bx, y0, bz), (bx, y1, bz), (ax, y1, az), ((ua, v1), (ub, v1), (ub, v0), (ua, v0)))
        cu0, cv0, cu1, cv1 = uv_cap
        cu, cv = (cu0 + cu1) / 2, (cv0 + cv1) / 2
        ru, rv = (cu1 - cu0) / 2, (cv1 - cv0) / 2
        top, bottom = (0, y1, 0), (0, y0, 0)
        for i in range(sides):
            (ax, az), (bx, bz) = pts[i], pts[(i + 1) % sides]
            ta, tb = (cu + ax / radius * ru, cv - az / radius * rv), (cu + bx / radius * ru, cv - bz / radius * rv)
            n = (0.0, 1.0, 0.0)
            part["tris"].append(((top, (cu, cv), n), ((ax, y1, az), ta, n), ((bx, y1, bz), tb, n)))
            n = (0.0, -1.0, 0.0)
            part["tris"].append(((bottom, (cu, cv), n), ((bx, y0, bz), tb, n), ((ax, y0, az), ta, n)))

    def triangles(self):
        return sum(len(p["tris"]) for p in self.parts)


def _normal(a, b, c):
    ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
    n = (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)
    length = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
    return (n[0] / length, n[1] / length, n[2] / length)


def write_obj(mesh, obj_path, mtl_name):
    """The mesh as OBJ (its parts as objects) with its materials in an MTL file beside it, named mtl_name."""
    import os
    lines = ["# Made in code by neo_space_art.py.", "mtllib " + mtl_name]
    vi = 1
    for p in mesh.parts:
        lines.append("o " + p["name"])
        lines.append("usemtl " + p["material"])
        for tri in p["tris"]:
            for pos, uv, n in tri:
                lines.append("v %.5f %.5f %.5f" % pos)
                lines.append("vt %.5f %.5f" % (uv[0], 1 - uv[1]))
                lines.append("vn %.5f %.5f %.5f" % n)
            lines.append("f %d/%d/%d %d/%d/%d %d/%d/%d" % (vi, vi, vi, vi + 1, vi + 1, vi + 1, vi + 2, vi + 2, vi + 2))
            vi += 3
    with open(obj_path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    out = []
    for name, m in mesh.materials.items():
        out.append("newmtl " + name)
        out.append("Kd %.4f %.4f %.4f" % m["color"][:3])
        out.append("d %.4f" % m["color"][3])
        if m["texture"]:
            out.append("map_Kd " + m["texture"])
    with open(os.path.join(os.path.dirname(obj_path), mtl_name), "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")


def _gltf(mesh, embed_images=None):
    """The glTF document and its binary buffer: a node and a mesh a part, each part's triangles one primitive."""
    buf = bytearray()
    doc = {"asset": {"version": "2.0", "generator": "neo_space_art.py"}, "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [],
           "accessors": [], "bufferViews": [], "materials": [], "buffers": []}
    mat_index = {}
    images = {}
    for name, m in mesh.materials.items():
        entry = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": list(m["color"]), "metallicFactor": 0.0, "roughnessFactor": 1.0}}
        if m["texture"]:
            if m["texture"] not in images:
                images[m["texture"]] = len(images)
            entry["pbrMetallicRoughness"]["baseColorTexture"] = {"index": images[m["texture"]]}
        mat_index[name] = len(doc["materials"])
        doc["materials"].append(entry)

    def view(data, target=None):
        while len(buf) % 4:
            buf.append(0)
        v = {"buffer": 0, "byteOffset": len(buf), "byteLength": len(data)}
        if target:
            v["target"] = target
        buf.extend(data)
        doc["bufferViews"].append(v)
        return len(doc["bufferViews"]) - 1

    for p in mesh.parts:
        pos, uvs, nor = [], [], []
        for tri in p["tris"]:
            for a, uv, n in tri:
                pos.append(a)
                uvs.append(uv)
                nor.append(n)
        count = len(pos)
        lo = [min(v[k] for v in pos) for k in range(3)]
        hi = [max(v[k] for v in pos) for k in range(3)]
        pv = view(b"".join(struct.pack("<3f", *v) for v in pos), 34962)
        nv = view(b"".join(struct.pack("<3f", *v) for v in nor), 34962)
        tv = view(b"".join(struct.pack("<2f", *v) for v in uvs), 34962)
        iv = view(b"".join(struct.pack("<H", i) for i in range(count)), 34963)
        acc = doc["accessors"]
        acc.append({"bufferView": pv, "componentType": 5126, "count": count, "type": "VEC3", "min": lo, "max": hi})
        acc.append({"bufferView": nv, "componentType": 5126, "count": count, "type": "VEC3"})
        acc.append({"bufferView": tv, "componentType": 5126, "count": count, "type": "VEC2"})
        acc.append({"bufferView": iv, "componentType": 5123, "count": count, "type": "SCALAR"})
        a0 = len(acc) - 4
        doc["meshes"].append({"name": p["name"], "primitives": [{"attributes": {"POSITION": a0, "NORMAL": a0 + 1, "TEXCOORD_0": a0 + 2},
                                                                 "indices": a0 + 3, "material": mat_index[p["material"]]}]})
        doc["nodes"].append({"name": p["name"], "mesh": len(doc["meshes"]) - 1})
        doc["scenes"][0]["nodes"].append(len(doc["nodes"]) - 1)
    if images:
        doc["textures"] = [{"source": i} for i in range(len(images))]
        doc["images"] = []
        for path, _ in sorted(images.items(), key=lambda kv: kv[1]):
            if embed_images is not None:
                with open(embed_images[path], "rb") as f:
                    doc["images"].append({"bufferView": view(f.read()), "mimeType": "image/png"})
            else:
                doc["images"].append({"uri": path})
    return doc, buf


def write_gltf(mesh, gltf_path, bin_name):
    """The mesh as glTF 2.0: the document, and its buffer in a .bin file beside it named bin_name."""
    import os
    doc, buf = _gltf(mesh)
    doc["buffers"] = [{"uri": bin_name, "byteLength": len(buf)}]
    with open(gltf_path, "w", newline="\n") as f:
        json.dump(doc, f, indent=1)
    with open(os.path.join(os.path.dirname(gltf_path), bin_name), "wb") as f:
        f.write(bytes(buf))


def write_glb(mesh, glb_path, images):
    """The mesh as one .glb, its textures (images: a texture's name to its PNG file) inside it."""
    doc, buf = _gltf(mesh, embed_images=images)
    while len(buf) % 4:
        buf.append(0)
    doc["buffers"] = [{"byteLength": len(buf)}]
    text = json.dumps(doc).encode("utf-8")
    while len(text) % 4:
        text += b" "
    body = struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(buf), 0x004E4942) + bytes(buf)
    with open(glb_path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + len(body)) + body)
