#!/usr/bin/env python3
"""Builds the platformer's art and sound from human-made CC0 packs.

The packs are in examples/assets/third_party/, with their licence files (see its README.md):
    super_grotto_escape/  Ansimuz, "Super Grotto Escape" (the player, enemies, the Crystal Moon)
    warped_caves/         Ansimuz, "Warped Caves" (Nimbus, and Pyros recoloured red)
    warped_city/          Ansimuz, "Warped City" (Neon)
    space_background/     Ansimuz, "Space Background" (the ending)
    kenney/               Kenney, "Digital Audio", "Impact Sounds", "Music Jingles" (sound effects)
    hyperpixel/           hyperpixel, "33 Free Chiptune Loops" (three of them, music)
This script only cuts and arranges their pictures into the sheets the game loads (the one new
picture is Pyros, Warped Caves with its hues turned to fire) and converts the sounds to WAV (the
engine does not decode Ogg Vorbis). It writes examples/assets/runner/textures/ and
examples/assets/runner/sounds/:

    python3 scripts/build_runner_assets.py

The pictures need only the Python standard library; the sounds need ffmpeg.

astronaut.png: 8x9 frames of 64x64, the art standing on row 39 (8 texels below the centre, so a
frame centred on a tile stands on the tile's bottom edge):
     0-5  idle          6 jump        7 fall
     8-13 run          14 hurt
    16 17 escape pod (the level's goal), light on/off     18 19 its exhaust
    20 21 checkpoint (a battery) off/on                   22 energy pack (the ending)
    24-28 slime walking (crawler)    29 slime squashed
    32-35 fly-eye flying (flyer)     36 fly-eye stunned   37-39 lizard walking (spiker)
    40 + 8 * planet + tile % 8: the decoration of each planet (in the order of the levels)
platformer.png: 16x16 frames, layout of the generated sheet (see generate_platformer_assets.py):
    11-14 energy orb (coin)   15 the player's helmet (a life)   20 a lost life   21-23 sparkle
    30 31 jump pad, pressed   32-34 dust   35-37 hover platform left/middle/right
tiles_<planet>.png: 16x16 tiles; the generated tile numbers keep their meaning (so the levels
load unchanged): 6 and 20 one-way, 7 spikes, 15 lava, every ground material solid rock, and 40-55
the rock seen from its four sides, 40 + N + 2E + 4S + 8W, set by the game's autotiling
(Level::autotile). Decoration is not in these: the game draws it from astronaut.png.
<planet>_*.png: each planet's parallax layers; space_*.png: the ending's.
"""

import colorsys
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from generate_assets import write_png  # noqa: E402  (same directory)
from generate_platformer_assets import TRANSPARENT, Sheet, shade  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
THIRD_PARTY = ROOT / "examples" / "assets" / "third_party"
GROTTO = THIRD_PARTY / "super_grotto_escape" / "Assets"
CAVES = THIRD_PARTY / "warped_caves" / "Assets" / "PNG"
CITY = THIRD_PARTY / "warped_city" / "Assets"
SPACE = THIRD_PARTY / "space_background" / "Assets" / "Blue Version" / "layered"
OUT = ROOT / "examples" / "assets" / "runner" / "textures"
SOUNDS_OUT = ROOT / "examples" / "assets" / "runner" / "sounds"

# The game's sound files and where each comes from.
SOUNDS = {
    "jump": ["kenney/digital-audio/phaseJump1.ogg"],
    "coin": ["kenney/digital-audio/highUp.ogg"],
    "stomp": ["kenney/impact-sounds/impactPunch_medium_000.ogg"],
    "hurt": ["kenney/digital-audio/lowDown.ogg"],
    "checkpoint": ["kenney/digital-audio/threeTone1.ogg"],
    "win": ["kenney/music-jingles/jingles_NES00.ogg"],
    "gameover": ["kenney/music-jingles/jingles_NES13.ogg"],
    # Three loops that flow into each other (same tempo and key): one 57.6 s loop.
    "music": ["hyperpixel/29 Robot day corridor.ogg", "hyperpixel/30 Robot day cave entrance.ogg",
              "hyperpixel/31 Robot day deep cave.ogg"],
    "music_moon": ["super_grotto_escape/music/SuperGrottoEscape.ogg"],
    "music_pyros": ["warped_caves/Assets/Sound/platformer_level04_loop.ogg"],
}

PLANETS = ("neon", "moon", "nimbus", "pyros")  # in the order of the levels
FEET = 39  # the row astronaut.png's art stands on


def read_png(path):
    """8-bit, non-interlaced RGBA, RGB or palette PNG (what the packs use) -> rows of (r, g, b, a)."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, idat, width, height, color, palette, alpha = 8, b"", 0, 0, 0, [], b""
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or color not in (2, 3, 6) or interlace:
                raise ValueError(f"{path}: only 8-bit RGB(A) or palette without interlacing")
        elif kind == b"PLTE":
            palette = [tuple(body[i:i + 3]) for i in range(0, len(body), 3)]
        elif kind == b"tRNS":
            alpha = body
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    bpp = {2: 3, 3: 1, 6: 4}[color]  # bytes per texel
    stride = width * bpp
    rows, previous = [], bytearray(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            left = line[i - bpp] if i >= bpp else 0
            up = previous[i]
            corner = previous[i - bpp] if i >= bpp else 0
            if kind == 1:
                line[i] = (line[i] + left) & 255
            elif kind == 2:
                line[i] = (line[i] + up) & 255
            elif kind == 3:
                line[i] = (line[i] + (left + up) // 2) & 255
            elif kind == 4:
                p = left + up - corner
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
                line[i] = (line[i] + (left if pa <= pb and pa <= pc else up if pb <= pc else corner)) & 255
        if color == 6:
            rows.append([tuple(line[x:x + 4]) for x in range(0, stride, 4)])
        elif color == 2:  # no tRNS colour key in these packs: fully opaque
            rows.append([(*line[x:x + 3], 255) for x in range(0, stride, 3)])
        else:
            rows.append([(*palette[i], alpha[i] if i < len(alpha) else 255) for i in line])
        previous = line
    return rows


def crop(img, x, y, w, h):
    return [row[x:x + w] for row in img[y:y + h]]


def bounds(img):
    """(x0, y0, x1, y1) of the opaque texels, exclusive end."""
    xs = [x for row in img for x, p in enumerate(row) if p[3]]
    ys = [y for y, row in enumerate(img) if any(p[3] for p in row)]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def paste(sheet, index, img, x=0, y=0, flip=False, tint=None):
    """Draws @p img into frame @p index with its top-left at (x, y)."""
    sheet.frame(index)
    for dy, row in enumerate(img):
        for dx, p in enumerate(reversed(row) if flip else row):
            if p[3]:
                sheet.put(x + dx, y + dy, tint(p) if tint else p)


def stand(sheet, index, img, feet_row=FEET, flip=False, tint=None):
    """Draws the art of @p img centred in the frame with its lowest texel on @p feet_row."""
    x0, y0, x1, y1 = bounds(img)
    art = crop(img, x0, y0, x1 - x0, y1 - y0)
    paste(sheet, index, art, (sheet.w - (x1 - x0)) // 2, feet_row + 1 - (y1 - y0), flip, tint)


def centre(sheet, index, img, flip=False, tint=None):
    """Draws the art of @p img in the middle of the frame (things that fly)."""
    x0, y0, x1, y1 = bounds(img)
    art = crop(img, x0, y0, x1 - x0, y1 - y0)
    paste(sheet, index, art, (sheet.w - (x1 - x0)) // 2, (sheet.h - (y1 - y0)) // 2, flip, tint)


def frames(img, size_w, size_h=None):
    size_h = size_h or len(img)
    return [crop(img, x, 0, size_w, size_h) for x in range(0, len(img[0]) - size_w + 1, size_w)]


def grey(p):
    v = (p[0] * 3 + p[1] * 6 + p[2]) // 10
    return (v // 2, v // 2, v // 2 + 10, p[3])


def lit(factor):
    return lambda p: shade(p, factor)


def fire(p):
    """Warped Caves' blue and violet (hue 200-300) turned to red, its pink (300-360) to orange and
    its cyan glow to embers: the colours of a lava world."""
    h, s, v = colorsys.rgb_to_hsv(p[0] / 255, p[1] / 255, p[2] / 255)
    degrees = h * 360
    if 150 <= degrees < 200:
        degrees = 30
    elif degrees >= 200:
        degrees = max(degrees - 240, 0) / 3  # 240 -> 0 (red), 360 -> 40 (orange)
    r, g, b = colorsys.hsv_to_rgb(degrees / 360, s, v)
    return (round(r * 255), round(g * 255), round(b * 255), p[3])


def recoloured(img, tint):
    return [[tint(p) if p[3] else p for p in row] for row in img]


GROTTO_TILES = read_png(GROTTO / "Environment/Layers/tileset.png")
GROTTO_TILES_2 = read_png(GROTTO / "Environment/Layers/tileset-2.png")
CAVE_TILES = read_png(CAVES / "environment/layers/tilesets.png")
CITY_TILES = read_png(CITY / "ENVIRONMENT/tileset.png")
FIRE_TILES = recoloured(CAVE_TILES, fire)


# --- astronaut.png ------------------------------------------------------------------------------

def player(name):
    return frames(read_png(GROTTO / f"Characters/Player/{name}/spritesheet.png"), 32)


def grotto_enemy(path, width):
    return frames(read_png(GROTTO / "Characters/Enemies" / path), width)


def squashed(img):
    """Every second row: the art at half its height (a stomped slime)."""
    return img[::2]


# Each planet's decoration: props that stand on the ground, at most 64x40. Every decoration tile
# of a level becomes one of these (tile % 8), so a level shows a mix of all of them.
def decorations():
    caves = [read_png(CAVES / "environment/props/plant-small.png"),
             crop(CAVE_TILES, 48, 96, 32, 32),   # glowing mushrooms on a stone
             crop(CAVE_TILES, 96, 100, 16, 28),  # a tuft of glowing grass on a stone
             crop(CAVE_TILES, 128, 100, 16, 28)]
    city = CITY / "ENVIRONMENT/props"
    return {
        "neon": [read_png(city / "monitorface/monitor-face-1.png"), read_png(city / "control-box-1.png"),
                 read_png(city / "control-box-2.png"), read_png(city / "banner-floor.png"),
                 read_png(city / "monitorface/monitor-face-3.png")],
        "moon": [read_png(GROTTO / "Environment/Layers/props/plant.png"),
                 read_png(GROTTO / "Props/Sprites/crate.png"),
                 read_png(GROTTO / "Props/Sprites/big-crate.png"),
                 read_png(GROTTO / "Props/Sprites/terminal.png")],
        "nimbus": caves,
        "pyros": [recoloured(img, fire) for img in caves],
    }


def make_big():
    s = Sheet(8, 9, 64)
    idle, run, jump, hurt = player("Idle"), player("Run"), player("Jump"), player("Hurt")
    for index, art in enumerate(idle):
        stand(s, index, art)
    stand(s, 6, jump[0])
    stand(s, 7, jump[1])
    for index, art in enumerate(run):
        stand(s, 8 + index, art)
    stand(s, 14, hurt[1])
    # The escape pod: the capsule machine of the Grotto's second tileset; the second frame with
    # its light dimmed. Under a lifting pod, the first puffs of Warped Caves' enemy death.
    pod = crop(GROTTO_TILES_2, 152, 120, 32, 40)
    stand(s, 16, pod)
    stand(s, 17, pod, tint=lit(0.8))
    puffs = frames(read_png(CAVES / "spritesheets/Fx/enemy-death.png"), 67)
    stand(s, 18, puffs[1], 47)
    stand(s, 19, puffs[2], 47)
    battery = [read_png(GROTTO / f"Props/Sprites/Battery/battery{i}.png") for i in (1, 2)]
    stand(s, 20, battery[0], tint=grey)
    stand(s, 21, battery[1])
    stand(s, 22, battery[1])
    slime = grotto_enemy("Slime/spritesheet.png", 32)
    for index, art in enumerate(slime):
        stand(s, 24 + index, art)
    stand(s, 29, squashed(slime[0]))
    eye = grotto_enemy("FlyEye/fly-eye.png", 48)
    for index, art in enumerate(eye):
        centre(s, 32 + index, art)
    centre(s, 36, eye[0][::-1])  # upside down
    for index, art in enumerate(grotto_enemy("Lizzard/spritesheet/lizard-move.png", 32)):
        stand(s, 37 + index, art)
    for planet, props in enumerate(decorations().values()):
        for slot in range(8):
            stand(s, 40 + (8 * planet) + slot, props[slot % len(props)])
    return s


# --- platformer.png -----------------------------------------------------------------------------

def middle16(img):
    """The 16x16 square around the middle of the art."""
    x0, y0, x1, y1 = bounds(img)
    return crop(img, (x0 + x1) // 2 - 8, (y0 + y1) // 2 - 8, 16, 16)


def make_characters():
    s = Sheet(8, 5)
    orb = frames(read_png(CAVES / "spritesheets/Fx/power-up.png"), 23)
    for index, art in zip(range(11, 15), (orb[3], orb[4], orb[5], orb[6])):
        paste(s, index, middle16(art))
    # A life: the player's helmet.
    helmet = player("Idle")[0]
    x0, y0, x1, _ = bounds(helmet)
    head = crop(helmet, (x0 + x1) // 2 - 8, y0, 16, 16)
    paste(s, 15, head)
    paste(s, 20, head, tint=grey)
    feedback = frames(read_png(GROTTO / "Fx/Spritesheets/pick-feedback.png"), 16)
    for index, art in zip(range(21, 24), (feedback[1], feedback[3], feedback[5])):
        paste(s, index, middle16(art))
    # A jump pad: the top of Warped Caves' pink grille; pressed, it is lower.
    grille = crop(CAVE_TILES, 160, 16, 16, 8)
    paste(s, 30, grille, 0, 8)
    paste(s, 31, grille[3:], 0, 11)
    impact = frames(read_png(CAVES / "spritesheets/Fx/impact.png"), 12)
    for index, art in zip(range(32, 35), impact[:3]):
        stand(s, index, art, 15)
    for index, x in zip(range(35, 38), (32, 48, 96)):  # Warped Caves' hover platform
        paste(s, index, crop(CAVE_TILES, x, 16, 16, 16))
    return s


# --- tiles_<planet>.png -------------------------------------------------------------------------

def rock_tile(img, table, mask):
    """A 16x16 cell for the neighbours in @p mask (1 N, 2 E, 4 S, 8 W) from @p table, the 16x16
    tiles (x, y) of a block of rock: [top, middle, bottom] rows of [left, middle, right]. Each 8x8
    quadrant comes from the same quadrant of the tile for its sides: an edge where no neighbour is."""
    n, e, so, w = mask & 1, mask & 2, mask & 4, mask & 8
    cell = [[TRANSPARENT] * 16 for _ in range(16)]
    for qx, qy, vertical, horizontal in ((0, 0, n, w), (8, 0, n, e), (0, 8, so, w), (8, 8, so, e)):
        column = 1 if horizontal else (0 if qx == 0 else 2)
        row = 1 if vertical else (0 if qy == 0 else 2)
        tx, ty = table[row][column]
        for dy in range(8):
            for dx in range(8):
                cell[qy + dy][qx + dx] = img[ty + qy + dy][tx + qx + dx]
    return cell


# Per planet: its tileset, the rock block, a one-way tile, spikes and lava (x, y of 16x16 tiles).
CAVE_ROCK = [[(208, 112), (224, 112), (256, 112)],
             [(208, 128), (224, 128), (256, 128)],
             [(208, 160), (224, 160), (256, 160)]]
GROUND = {
    "neon": dict(tiles=CITY_TILES, oneway=(120, 176),
                 rock=[[(144, 16), (160, 16), (304, 16)],
                       [(144, 32), (160, 32), (304, 32)],
                       [(144, 64), (160, 64), (304, 64)]]),
    "moon": dict(tiles=GROTTO_TILES, oneway=(48, 32),
                 rock=[[(16, 64), (32, 64), (80, 64)],
                       [(16, 112), (32, 112), (32, 112)],
                       [(16, 128), (32, 128), (32, 128)]]),
    "nimbus": dict(tiles=CAVE_TILES, oneway=(48, 16), rock=CAVE_ROCK),
    "pyros": dict(tiles=FIRE_TILES, oneway=(48, 16), rock=CAVE_ROCK),
}
SOLID = (0, 1, 2, 3, 4, 5, 10, 12, 13, 14, 22, 23, 24, 25, 27, 28)


def make_tiles(planet):
    ground = GROUND[planet]
    img, rock = ground["tiles"], ground["rock"]
    s = Sheet(8, 7)
    for index in SOLID:
        paste(s, index, rock_tile(img, rock, 15))  # Level::autotile picks 40-55 for solid tiles
    for index in (6, 20):
        paste(s, index, crop(img, *ground["oneway"], 16, 16))
    caves = FIRE_TILES if planet == "pyros" else CAVE_TILES
    stand(s, 7, crop(caves, 192, 48, 16, 16)[::-1], 15)  # a Warped Caves stalactite, upside down
    paste(s, 15, crop(GROTTO_TILES, 96, 64, 16, 16))  # the Grotto's lava
    for mask in range(16):
        paste(s, 40 + mask, rock_tile(img, rock, mask))
    return s


# --- backgrounds --------------------------------------------------------------------------------

def backgrounds():
    """Parallax layers, as the packs have them (Pyros: Nimbus' caves on fire)."""
    caves = CAVES / "environment/layers"
    city = CITY / "ENVIRONMENT/background"
    return {
        "neon_sky": read_png(city / "skyline-a.png"),
        "neon_far": read_png(city / "buildings-bg.png"),
        "neon_near": read_png(city / "near-buildings-bg.png"),
        "moon_far": read_png(GROTTO / "Environment/Layers/back.png"),
        "moon_near": read_png(GROTTO / "Environment/Layers/far.png"),
        "nimbus_far": read_png(caves / "background.png"),
        "nimbus_near": read_png(caves / "middleground.png"),
        "pyros_far": recoloured(read_png(caves / "background.png"), fire),
        "pyros_near": recoloured(read_png(caves / "middleground.png"), fire),
        "space_back": read_png(SPACE / "blue-back.png"),
        "space_stars": read_png(SPACE / "blue-stars.png"),
    }


def convert_sounds():
    """Each sound as 16-bit mono 22050 Hz WAV, like the generated ones; several sources are
    joined one after the other."""
    SOUNDS_OUT.mkdir(parents=True, exist_ok=True)
    for name, sources in SOUNDS.items():
        with tempfile.NamedTemporaryFile("w", suffix=".txt") as playlist:
            for source in sources:
                path = str(THIRD_PARTY / source).replace("'", "'\\''")
                playlist.write(f"file '{path}'\n")
            playlist.flush()
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "concat", "-safe", "0", "-i",
                            playlist.name, "-ac", "1", "-ar", "22050", "-c:a", "pcm_s16le",
                            str(SOUNDS_OUT / f"{name}.wav")], check=True)
    print(f"Wrote {len(SOUNDS)} sounds to {SOUNDS_OUT}")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for old in ("tiles.png", "cave.png", "scaffold.png"):  # the Space Runner sheets
        (OUT / old).unlink(missing_ok=True)
    write_png(OUT / "astronaut.png", make_big().extruded())
    write_png(OUT / "platformer.png", make_characters().extruded())
    for planet in PLANETS:
        write_png(OUT / f"tiles_{planet}.png", make_tiles(planet).extruded())
    for name, img in backgrounds().items():
        write_png(OUT / f"{name}.png", img)
    print(f"Wrote the sheets and backgrounds to {OUT}")
    convert_sounds()


if __name__ == "__main__":
    main()
