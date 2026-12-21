"""Part of the Krolmeister Project (2019-2026).

Draws the Lighthouse sample's art in code (krolmeister-engine/tools/neo_space_art.py): the keeper's room as a cube
(six faces side by side), the lantern gallery as a sphere, a gull and the lamp's glow laid on the sphere, the music
box (OBJ with its MTL and a PNG texture: a keyhole underneath, a key that slides out) and the lamp's lens (one GLB,
its texture inside: an arrow on one side). Every mark stands where the sample's click places do, by direction.

    python krolmeister-neo/editor/samples/lighthouse/make_art.py
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "..", "krolmeister-engine", "tools"))
from neo_space_art import Mesh, panorama, texture, write_glb, write_obj, write_png  # noqa: E402


def wrap(a):
    return (a + 180) % 360 - 180


def inside(yaw, pitch, box):
    y, p, w, h = box
    return abs(wrap(yaw - y)) <= w / 2 and abs(pitch - p) <= h / 2


def mix(a, b, k):
    return tuple(int(a[i] * (1 - k) + b[i] * k) for i in range(3))


# ── the keeper's room (its boxes are the sample's places) ──
WINDOW, TABLE, BOX, DOOR, CABINET, HATCH = (0, 5, 40, 30), (90, -25, 50, 16), (90, -15, 10, 7), (180, -2, 26, 56), (-90, -5, 34, 50), (30, -20, 24, 10)
PANEL, PANEL_DARK, FLOOR, CEIL = (150, 116, 80), (124, 92, 62), (96, 70, 48), (210, 204, 190)


def keeper_room(yaw, pitch):
    if inside(yaw, pitch, WINDOW):
        # (The sea through the window: sky above its horizon, waves below.)
        if pitch > 3:
            return mix((170, 196, 214), (120, 150, 190), (pitch - 3) / 17)
        return (60, 92, 110) if int(yaw * 3) % 4 else (80, 112, 128)
    if inside(yaw, pitch, (0, 5, 44, 34)):
        return (230, 226, 214)
    if inside(yaw, pitch, BOX):
        return (150, 92, 46) if pitch < -13 else (176, 120, 62)
    if inside(yaw, pitch, TABLE):
        return (110, 74, 44) if pitch > -21 else (84, 56, 34)
    if inside(yaw, pitch, DOOR):
        return (100, 66, 40) if abs(wrap(yaw - 180)) < 12 else (70, 46, 30)
    if inside(yaw, pitch, CABINET):
        if abs(wrap(yaw + 90)) < 1 or abs(pitch + 5) < 0.6:
            return (60, 40, 26)
        return (122, 84, 52)
    if inside(yaw, pitch, HATCH):
        return (60, 44, 30) if abs(wrap(yaw - 30)) < 10 and abs(pitch + 20) < 3.5 else (80, 60, 40)
    if pitch < -24:
        return FLOOR if int((yaw + 180) / 6) % 2 else mix(FLOOR, (0, 0, 0), 0.1)
    if pitch > 36:
        return CEIL
    # (Panels: a darker line every 30 degrees, a rail at the height of the table.)
    if abs(wrap(yaw) % 30) < 0.7 or abs(pitch + 12) < 0.6:
        return PANEL_DARK
    return PANEL


# ── the lantern gallery ──
LAMP, SCOPE, GALLERY_DOOR, SHIP = (0, -15, 30, 24), (90, -6, 16, 14), (180, -5, 24, 50), (95, 1, 4, 2)


def lantern(yaw, pitch):
    if inside(yaw, pitch, LAMP):
        cy = (pitch + 15) / 12
        cx = wrap(yaw) / 15
        if cx * cx + cy * cy < 0.6:
            return (236, 222, 160)
        return (170, 136, 60)
    if inside(yaw, pitch, SCOPE):
        return (60, 60, 64) if abs(pitch + 6) < 3 else (150, 120, 60)
    if inside(yaw, pitch, GALLERY_DOOR):
        return (80, 60, 44)
    if inside(yaw, pitch, SHIP):
        return (30, 30, 30) if pitch < 1.4 else (200, 60, 50)
    if -9 < pitch < -6:
        return (40, 40, 44)
    if pitch < -24:
        return (110, 110, 116) if int((yaw + 180) / 8) % 2 else (100, 100, 106)
    if pitch > 0:
        return mix((206, 214, 222), (70, 96, 150), min(1.0, pitch / 70))
    # (The sea, darker toward the gallery, rocks to the west.)
    if inside(yaw, pitch, (-100, -3, 30, 4)):
        return (70, 66, 60)
    return mix((80, 110, 130), (40, 66, 84), min(1.0, -pitch / 24))


def gull(u, v):
    wing = abs(v - 0.55 + 0.35 * abs(u - 0.5)) < 0.12
    return (245, 245, 245, 255) if wing and 0.05 < u < 0.95 else (0, 0, 0, 0)


def glow(u, v):
    d = math.hypot(u - 0.5, v - 0.5) * 2
    a = max(0.0, 1 - d) ** 2
    return (255, 236, 170, int(a * 220))


# ── the music box ──
def box_texture(u, v):
    if u > 0.5 and v < 0.5:
        # (The brass plate underneath, its keyhole.)
        cu, cv = (u - 0.75) * 4, (v - 0.25) * 4
        if cu * cu + (cv + 0.2) ** 2 < 0.05 or (abs(cu) < 0.07 and -0.2 < cv < 0.4):
            return (24, 18, 10)
        return (204, 164, 74)
    if u < 0.5 and v < 0.5:
        # (The front: a carved lighthouse.)
        cu, cv = (u - 0.25) * 4, (v - 0.25) * 4
        if abs(cu) < 0.18 - 0.1 * cv and -0.6 < cv < 0.7:
            return (232, 206, 140)
    grain = int(v * 46 + math.sin(u * 14) * 2.5) % 3
    return (128 + grain * 10, 82 + grain * 6, 46)


def music_box():
    m = Mesh()
    m.material("wood", (1, 1, 1), "music-box.png")
    m.material("brass", (1, 1, 1), "music-box.png")
    m.material("lid", (0.92, 0.86, 0.8), "music-box.png")
    m.material("key", (0.95, 0.8, 0.4))
    body = m.part("body", "wood")
    m.box(body, (-0.5, -0.3, -0.35), (0.5, 0.3, 0.35), {"front": (0, 0, 0.5, 0.5), "back": (0, 0.5, 0.5, 1), "right": (0.5, 0.5, 1, 1),
                                                       "left": (0.5, 0.5, 1, 1), "top": (0, 0.5, 1, 1), "bottom": (0, 0.5, 1, 1)})
    lid = m.part("lid", "lid")
    m.box(lid, (-0.52, 0.3, -0.37), (0.52, 0.4, 0.37), {s: (0, 0.5, 1, 1) for s in ("front", "back", "right", "left", "top", "bottom")})
    plate = m.part("keyhole", "brass")
    y = -0.302
    Mesh.quad(plate, (-0.12, y, -0.12), (0.12, y, -0.12), (0.12, y, 0.12), (-0.12, y, 0.12), ((0.5, 0), (1, 0), (1, 0.5), (0.5, 0.5)))
    key = m.part("key", "key")
    m.box(key, (-0.04, -0.44, -0.03), (0.04, -0.3, 0.03), {})
    m.box(key, (-0.1, -0.52, -0.03), (0.1, -0.44, 0.03), {})
    return m


def lens_texture(u, v):
    # (An arrow on the marked side.)
    if 0.3 < v < 0.7 and 0.2 < u < 0.6 and abs(v - 0.5) < 0.06:
        return (180, 40, 30)
    if 0.6 <= u < 0.8 and abs(v - 0.5) < (0.8 - u) * 1.0:
        return (180, 40, 30)
    return (196, 214, 226)


def lens():
    m = Mesh()
    m.material("glass", (1, 1, 1), "lens.png")
    m.material("frame", (0.62, 0.5, 0.24))
    body = m.part("lens", "glass")
    m.prism(body, 8, 0.5, -0.3, 0.3, uv_side=(0.0, 0.0, 0.0, 0.0), uv_cap=(0.0, 0.0, 0.0, 0.0), turn=22.5)
    mark = m.part("mark", "glass")
    Mesh.quad(mark, (0.47, -0.2, 0.2), (0.47, -0.2, -0.2), (0.47, 0.2, -0.2), (0.47, 0.2, 0.2))
    rim = m.part("rim", "frame")
    m.box(rim, (-0.08, 0.3, -0.08), (0.08, 0.42, 0.08), {})
    return m


def main():
    for sub in ("pano", "pictures", "models"):
        os.makedirs(os.path.join(HERE, sub), exist_ok=True)
    write_png(os.path.join(HERE, "pano", "keeper-room.png"), *panorama("cube", keeper_room, height=384))
    write_png(os.path.join(HERE, "pano", "lantern.png"), *panorama("sphere", lantern, height=768))
    write_png(os.path.join(HERE, "pictures", "gull.png"), *texture(96, 48, gull))
    write_png(os.path.join(HERE, "pictures", "glow.png"), *texture(128, 128, glow))
    write_png(os.path.join(HERE, "models", "music-box.png"), *texture(256, 256, box_texture))
    write_obj(music_box(), os.path.join(HERE, "models", "music-box.obj"), "music-box.mtl")
    # (The lens's texture goes inside the GLB; its PNG is kept in build/, which packages leave out.)
    os.makedirs(os.path.join(HERE, "build"), exist_ok=True)
    lens_png = os.path.join(HERE, "build", "lens.png")
    write_png(lens_png, *texture(128, 128, lens_texture))
    write_glb(lens(), os.path.join(HERE, "models", "lens.glb"), {"lens.png": lens_png})
    print("art written")


if __name__ == "__main__":
    main()
