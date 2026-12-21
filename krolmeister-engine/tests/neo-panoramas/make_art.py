"""Part of the Krolmeister Project (2019-2026).

Draws the panorama test game's art in code (krolmeister-engine/tools/neo_space_art.py): a sphere, a cylinder (all
round, and a half strip), a cube of six faces, a sprite laid on the sphere, and a box model written three ways (OBJ
with MTL and a PNG texture, glTF with its .bin, and one .glb). Each picture's marks stand where the game's click
places do, by direction.

    python krolmeister-engine/tests/neo-panoramas/make_art.py
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from neo_space_art import Mesh, panorama, texture, write_glb, write_gltf, write_obj, write_png  # noqa: E402


def wrap(a):
    return (a + 180) % 360 - 180


def inside(yaw, pitch, at):
    y, p, w, h = at
    return abs(wrap(yaw - y)) <= w / 2 and abs(pitch - p) <= h / 2


SKY, SEA, DOOR, SCOPE, LAMP = (120, 170, 220), (40, 80, 110), (120, 80, 50), (200, 170, 70), (250, 230, 120)


def gallery(yaw, pitch):
    if inside(yaw, pitch, (180, 0, 30, 50)):
        return DOOR
    if inside(yaw, pitch, (90, -5, 20, 25)):
        return SCOPE
    if inside(yaw, pitch, (0, -20, 24, 16)):
        return LAMP
    if pitch > 0:
        k = min(1.0, pitch / 90)
        return (int(SKY[0] * (1 - k) + 40 * k), int(SKY[1] * (1 - k) + 70 * k), int(SKY[2] * (1 - k) + 140 * k))
    # (Waves: darker stripes by pitch, the yaw's marks every 30 degrees.)
    stripe = 12 if int(-pitch * 2) % 6 == 0 else 0
    tick = 30 if abs(wrap(yaw) % 30) < 0.6 else 0
    return (SEA[0] - stripe + tick, SEA[1] - stripe + tick, SEA[2] - stripe + tick)


def room(yaw, pitch):
    # (Four walls, their own colors, a door on the south wall, a table to the east.)
    walls = [(0, (170, 150, 120)), (90, (140, 160, 130)), (180, (150, 130, 160)), (270, (130, 150, 170))]
    if pitch < -30:
        return (90, 70, 50)
    if pitch > 40:
        return (220, 220, 210)
    if inside(yaw, pitch, (180, -5, 30, 45)):
        return DOOR
    if inside(yaw, pitch, (90, -20, 40, 14)):
        return (110, 75, 45)
    best = min(walls, key=lambda w: abs(wrap(yaw - w[0])))
    return best[1]


def shore(yaw, pitch):
    if inside(yaw, pitch, (-60, 2, 16, 14)):
        return (230, 230, 230)
    if pitch > 0:
        return (150, 190, 230)
    return (200, 180, 130) if pitch < -8 else (60, 110, 140)


def strip(yaw, pitch):
    band = int((yaw + 90) / 30) % 2
    return (180, 120, 80) if band else (150, 100, 70)


def box_texture(u, v):
    # (Wood across most of it; the front's emblem in the left half's top, the brass keyhole plate at the right top.)
    if u > 0.5 and v < 0.5:
        cu, cv = (u - 0.75) * 4, (v - 0.25) * 4
        if cu * cu + (cv + 0.25) ** 2 < 0.06 or (abs(cu) < 0.08 and -0.2 < cv < 0.45):
            return (20, 15, 10)
        return (200, 160, 70)
    if u < 0.5 and v < 0.5:
        cu, cv = (u - 0.25) * 4, (v - 0.25) * 4
        if abs(cu * cu + cv * cv - 0.5) < 0.12:
            return (230, 200, 120)
    grain = int((v * 40 + math.sin(u * 12) * 2)) % 3
    return (130 + grain * 10, 85 + grain * 6, 50)


def box_mesh():
    m = Mesh()
    m.material("wood", (1, 1, 1), "box.png")
    m.material("brass", (1, 1, 1), "box.png")
    m.material("lid", (0.9, 0.85, 0.8), "box.png")
    body = m.part("body", "wood")
    m.box(body, (-0.5, -0.3, -0.35), (0.5, 0.3, 0.35), {"front": (0.0, 0.0, 0.5, 0.5), "back": (0, 0.5, 0.5, 1), "right": (0.5, 0.5, 1, 1),
                                                       "left": (0.5, 0.5, 1, 1), "top": (0, 0.5, 1, 1), "bottom": (0, 0.5, 1, 1)})
    lid = m.part("lid", "lid")
    m.box(lid, (-0.52, 0.3, -0.37), (0.52, 0.4, 0.37), {"front": (0, 0.5, 1, 1), "back": (0, 0.5, 1, 1), "right": (0, 0.5, 1, 1),
                                                        "left": (0, 0.5, 1, 1), "top": (0, 0.5, 1, 1), "bottom": (0, 0.5, 1, 1)})
    plate = m.part("keyhole", "brass")
    y = -0.302
    Mesh.quad(plate, (-0.1, y, -0.1), (0.1, y, -0.1), (0.1, y, 0.1), (-0.1, y, 0.1), ((0.5, 0), (1, 0), (1, 0.5), (0.5, 0.5)))
    crank = m.part("crank", "brass")
    m.box(crank, (0.5, -0.04, -0.04), (0.62, 0.04, 0.04), {})
    key = m.part("key", "brass")
    m.box(key, (-0.2, 0.0, 0.0), (0.2, 0.06, 0.05), {})
    return m


def lens_mesh():
    m = Mesh()
    m.material("glass", (0.75, 0.85, 0.95))
    m.material("mark", (0.85, 0.2, 0.15))
    body = m.part("housing", "glass")
    m.prism(body, 6, 0.5, -0.45, 0.45, turn=30)
    mark = m.part("mark", "mark")
    m.box(mark, (0.43, -0.12, -0.12), (0.5, 0.12, 0.12), {})
    return m


def main():
    for sub in ("pano", "pictures", "models"):
        os.makedirs(os.path.join(HERE, sub), exist_ok=True)
    write_png(os.path.join(HERE, "pano", "gallery.png"), *panorama("sphere", gallery, height=384))
    write_png(os.path.join(HERE, "pano", "room.png"), *panorama("cube", room, height=192))
    write_png(os.path.join(HERE, "pano", "shore.png"), *panorama("cylinder", shore, height=240, width=1600))
    write_png(os.path.join(HERE, "pano", "strip.png"), *panorama("cylinder", strip, height=300, width=1000, span=180))
    write_png(os.path.join(HERE, "pictures", "gull.png"), *texture(64, 40, lambda u, v: (250, 250, 250, 255) if abs(v - 0.5) < 0.5 - abs(u - 0.5) else (0, 0, 0, 0)))
    write_png(os.path.join(HERE, "models", "box.png"), *texture(128, 128, box_texture))
    box = box_mesh()
    write_obj(box, os.path.join(HERE, "models", "box.obj"), "box.mtl")
    write_gltf(box, os.path.join(HERE, "models", "box.gltf"), "box.bin")
    write_glb(box, os.path.join(HERE, "models", "box.glb"), {"box.png": os.path.join(HERE, "models", "box.png")})
    write_gltf(lens_mesh(), os.path.join(HERE, "models", "lens.gltf"), "lens.bin")
    print("art written:", box.triangles(), "triangles in the box")


if __name__ == "__main__":
    main()
