#!/usr/bin/env python3
"""Builds the platformer's art and sound from human-made CC0 packs.

All the pictures come from one pack, so the three zones look like one world:
    super_grotto_escape/  Ansimuz, "Super Grotto Escape" (the explorer, every zone, enemies, props)
    space_background/     Ansimuz, "Space Background" (the Surface's sky and the ending)
and the sound from:
    kenney/               Kenney, "Digital Audio", "Impact Sounds", "Music Jingles" (sound effects)
    hyperpixel/           hyperpixel, "33 Free Chiptune Loops" (three of them: the Caves' music)
    warped_caves/         Ansimuz, "Warped Caves" (only its music loop: the Core's)
They are in examples/assets/third_party/, with their licence files (see its README.md). This script
only cuts and arranges their pictures into the sheets the game loads (the explorer's suit is made
white with grey gloves and boots, enemies are mirrored to face right like him, and some art is
recoloured to fit its zone) and converts the sounds to WAV (the engine does not decode Ogg Vorbis).
It writes examples/assets/runner/textures/, examples/assets/runner/sounds/ and levels/tiles.png:

    python3 scripts/build_runner_assets.py

The pictures need only the Python standard library; the sounds need ffmpeg.

astronaut.png: 8x20 frames of 64x64, everything but the tiles; the art stands on row 39 (8 texels
below the centre, so a frame centred on a tile stands on the tile's bottom edge):
     0-5  idle          6 jump        7 fall        8-13 run
    14 15 an energy cell, full / grey (a life in the HUD; centred)
    16 17 escape pod (the last level's goal), light on/off  18 19 its exhaust (a jet)
    20 21 checkpoint (a terminal) off/on                  22 23 energy cell to pick up, blinking
    24-26 hurt          27-33 pick-up flash (centred)     34-37 dust (the shot's impact)
    38    hover drone (moving platform), its top on row 24                39 the big planet
    40-44 force field, two tiles high                     45 the small planet (ending; centred)
    46-49 explosion: a defeated enemy (centred)           50 the computer: the other levels' goal
    56 + 24 * zone: that zone's enemies, facing right, all frames of each animation:
          +0..7 crawler walking   +8..15 flyer flying   +16..23 spiker walking
          (game.cpp's kEnemies has the frame counts)
    128-131 shooting    132-137 shooting on the run    138-141 climbing (seen from behind)
    142-145 the shot, flying right    146-149 its hit (centred)    150-158 the big explosion
tiles_<zone>.png: 16x16 tiles, 8 to a row, put together by the game (dressing.cpp has the numbers):
     38 ladder            56-59 the energy orb (coin), shimmering
     64-71 72-79 rock's lit surface and the row below it, by column
     80-127 its body, 6 rows by 8 columns     128-139 140-151 its sides, 6 rows of outer, inner
    152-159 its underside     160-163 left and right end of the surface and of the row below it
    164 165 bottom corners    168-173 rock one tile wide, 174 175 its surface and the row below
    176-179 one-way ledge: left end, two middles, right end    180-182 the bridge's rope above it
    184-201 the pillar, 3x6   202 crate   203-206 big crate, 2x2
    216-231 plasma's surface flowing   232-279 its depths, three of them, flowing
    208-215 the surface going on under a wall: to the right, to the left; the row below it
levels/tiles.png: what the Tiled maps' tile numbers mean, to see them in Tiled.
<zone>_*.png: each zone's parallax layers; space_*.png: the ending's.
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

ROOT = Path(__file__).resolve().parent.parent
THIRD_PARTY = ROOT / "examples" / "assets" / "third_party"
GROTTO = THIRD_PARTY / "super_grotto_escape" / "Assets"
LAYERS = GROTTO / "Environment" / "Layers"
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
    "music_surface": ["super_grotto_escape/music/SuperGrottoEscape.ogg"],
    # Three loops that flow into each other (same tempo and key): one 57.6 s loop.
    "music_caves": ["hyperpixel/29 Robot day corridor.ogg", "hyperpixel/30 Robot day cave entrance.ogg",
                    "hyperpixel/31 Robot day deep cave.ogg"],
    "music_core": ["warped_caves/Assets/Sound/platformer_level04_loop.ogg"],
}

ZONES = ("surface", "caves", "core")  # in the order of the levels
FEET = 39  # the row astronaut.png's art stands on


TRANSPARENT = (0, 0, 0, 0)
PADDING = 1


class Sheet:
    """Frames of width x height texels in a grid, drawn with y down inside each frame."""

    def __init__(self, columns, rows, width=16, height=None):
        self.columns, self.rows = columns, rows
        self.w, self.h = width, height or width
        self.pixels = [[TRANSPARENT] * (columns * self.w) for _ in range(rows * self.h)]
        self.ox = self.oy = 0

    def frame(self, index):
        self.ox = (index % self.columns) * self.w
        self.oy = (index // self.columns) * self.h
        return self

    def put(self, x, y, color):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.pixels[self.oy + y][self.ox + x] = color

    def extruded(self):
        """Every frame in its own cell with a PADDING-texel border of repeated edge texels."""
        cw, ch = self.w + 2 * PADDING, self.h + 2 * PADDING
        out = [[TRANSPARENT] * (cw * self.columns) for _ in range(ch * self.rows)]
        for row in range(self.rows):
            for column in range(self.columns):
                for dy in range(-PADDING, self.h + PADDING):
                    for dx in range(-PADDING, self.w + PADDING):
                        sx = column * self.w + min(max(dx, 0), self.w - 1)
                        sy = row * self.h + min(max(dy, 0), self.h - 1)
                        out[row * ch + PADDING + dy][column * cw + PADDING + dx] = \
                            self.pixels[sy][sx]
        return out


def shade(color, factor):
    return tuple(max(0, min(255, round(c * factor))) for c in color[:3]) + (color[3],)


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


def hue_turned(degrees):
    """Turns the hue of a texel by @p degrees (a recolour that keeps the shading)."""
    def turn(p):
        h, sat, v = colorsys.rgb_to_hsv(p[0] / 255, p[1] / 255, p[2] / 255)
        r, g, b = colorsys.hsv_to_rgb((h + degrees / 360) % 1.0, sat, v)
        return (round(r * 255), round(g * 255), round(b * 255), p[3])
    return turn


def hue_set(degrees):
    """Gives a texel the hue @p degrees, keeping its saturation and brightness (a tint)."""
    def tint(p):
        _, sat, v = colorsys.rgb_to_hsv(p[0] / 255, p[1] / 255, p[2] / 255)
        r, g, b = colorsys.hsv_to_rgb(degrees / 360, sat, v)
        return (round(r * 255), round(g * 255), round(b * 255), p[3])
    return tint


def recoloured(images, degrees):
    turn = hue_turned(degrees)
    return [[[turn(p) if p[3] else p for p in row] for row in img] for img in images]


TILES = read_png(LAYERS / "tileset.png")
TILES_2 = read_png(LAYERS / "tileset-2.png")


def sprite(name):
    return read_png(GROTTO / name)


# --- astronaut.png ------------------------------------------------------------------------------

# The explorer's yellow suit and its shade made white, and his orange gloves and boots grey, so he
# reads as an astronaut (the blue visor stays).
SUIT = {(236, 183, 0): (236, 238, 244), (146, 106, 47): (150, 158, 180),
        (236, 111, 0): (128, 136, 152), (170, 80, 0): (92, 98, 116), (120, 45, 24): (62, 64, 80)}


def white_suit(p):
    return (*SUIT.get(p[:3], p[:3]), p[3])


def player(name):
    img = sprite(f"Characters/Player/{name}/spritesheet.png")
    return frames([[white_suit(p) for p in row] for row in img], 32)


def union_bounds(images):
    """bounds() of all of @p images laid over each other."""
    boxes = [bounds(img) for img in images]
    return (min(b[0] for b in boxes), min(b[1] for b in boxes),
            max(b[2] for b in boxes), max(b[3] for b in boxes))


def animate(sheet, first, images, feet_row=FEET, flip=False, tint=None, shift=(0, 0)):
    """Draws the frames of an animation into frames @p first, @p first + 1, ... all at the same
    place: the art of all of them together centred, standing on @p feet_row (None: centred
    vertically), so nothing jitters from one frame to the next. @p shift moves it all, for art whose
    body is not in its middle."""
    x0, y0, x1, y1 = union_bounds(images)
    x = (sheet.w - (x1 - x0)) // 2 - x0
    y = (sheet.h - (y1 - y0)) // 2 - y0 if feet_row is None else feet_row + 1 - y1
    for index, img in enumerate(images):
        paste(sheet, first + index, img, x + shift[0], y + shift[1], flip, tint)


def enemy(name, width):
    return frames(sprite(f"Characters/Enemies/{name}"), width)


# Each zone's enemies (crawler: can be stomped; flyer; spiker: can only be shot), as all the frames
# of their animation and whether the pack draws them facing left. All of them at most 8 frames;
# sprites.hpp (kEnemies) has the same frame counts. Not every zone has every kind.
# A flyer's wings and tail reach further to one side: its shift puts the body in the middle of the
# frame, where its collider is whichever way it faces.
FLYER_SHIFT = {"surface": (-4, -3), "caves": (4, 2)}


def enemies():
    return {
        # Ruins: skeletons of earlier explorers and bats.
        "surface": dict(crawler=(enemy("Skeleton/Spritesheets/skeleton-walk.png", 32), False),
                        flyer=(enemy("Bat/Spritesheet.png", 48), True)),  # its tail trails right
        # Crystal caves: slimes, fly-eyes (their wings the crystals' magenta) and crystal snails,
        # whose crystals cannot be stomped.
        "caves": dict(crawler=(enemy("Slime/spritesheet.png", 32), True),
                      flyer=(enemy("FlyEye/fly-eye.png", 48), True),
                      spiker=(enemy("Crystal Snail/SpriteSheets/move.png", 48), True)),
        # The machine core: crabs, turned from red to violet, the colour of the core's light.
        "core": dict(crawler=(recoloured(enemy("Crab/Spritesheets/crab-walk.png", 48), -80), False)),
    }


def make_big():
    s = Sheet(8, 20, 64)
    idle, run, jump, hurt = player("Idle"), player("Run"), player("Jump"), player("Hurt")
    # One anchor for every pose of the explorer, so switching poses does not shift him.
    x0, y0, x1, y1 = union_bounds(idle + run + jump + hurt)
    x, y = (64 - (x1 - x0)) // 2 - x0, FEET + 1 - y1
    for first, images in ((0, idle), (6, jump), (8, run), (24, hurt), (128, player("Shoot")),
                          (132, player("Run Shoot")), (138, player("Ladder"))):
        for index, img in enumerate(images):
            paste(s, first + index, img, x, y)
    # Lives: an energy cell, full or grey (centred, for the HUD); the cell to pick up blinks
    # between the pack's two cells.
    full, dim = sprite("Props/Sprites/Battery/battery2.png"), sprite("Props/Sprites/Battery/battery1.png")
    centre(s, 14, full)
    centre(s, 15, full, tint=grey)
    animate(s, 22, [full, dim])
    # The escape pod: the capsule machine of the second tileset; the second frame a little
    # darker. Under a lifting pod, a jet: the explorer's energy shot turned to point down (its
    # bright head at the nozzle), its two longest frames in turn, from row 34, which the game draws
    # (kExhaustOffset) at the pod's base.
    pod = crop(TILES_2, 152, 120, 32, 40)
    stand(s, 16, pod, tint=lit(1.5))  # brighter than the pack's, to stand out in the dark Core
    stand(s, 17, pod, tint=lit(1.2))
    shots = frames(sprite("Fx/Spritesheets/player-shoot.png"), 16)
    jets = [[[shot[x][15 - y] for x in range(16)] for y in range(16)] for shot in shots[2:]]
    x0, y0, x1, y1 = union_bounds(jets)
    for index, jet in zip((18, 19), jets):
        paste(s, index, jet, (64 - (x1 - x0)) // 2 - x0, 34 - y0)
    # His shot, flying right, where it hits, and the big explosion of his last life.
    animate(s, 142, shots, None)
    animate(s, 146, frames(sprite("Fx/Spritesheets/player-shoot-hit.png"), 16), None)
    for index, img in enumerate(frames(sprite("Fx/Spritesheets/big-explosion.png"), 64)):
        paste(s, 150 + index, img)
    # A checkpoint: a terminal, dark until reached.
    terminal = sprite("Props/Sprites/terminal.png")
    stand(s, 20, terminal, tint=lambda p: shade(grey(p), 1.7))
    stand(s, 21, terminal)
    # Effects: the pick-up flash (whole frames, centred) and, at the feet, the shot's impact as dust.
    for index, img in enumerate(frames(sprite("Fx/Spritesheets/pick-feedback.png"), 16)):
        paste(s, 27 + index, img, 24, 20)
    animate(s, 34, frames(sprite("Fx/Spritesheets/player-shoot-hit.png"), 16))
    # The hover drone (a moving platform), its top on row 24, the top of its tile.
    paste(s, 38, sprite("Props/Sprites/floating-platform.png"), 24, 24)
    # The force field, standing on the bottom of its tile and the one above.
    animate(s, 40, [sprite(f"Environment/Force-Field/force-field{i}.png") for i in range(1, 6)])
    # The ending: the planet left behind and another one far away.
    centre(s, 39, read_png(SPACE / "prop-planet-big.png"))
    centre(s, 45, read_png(SPACE / "prop-planet-small.png"))
    # A defeated enemy: the pack's explosion (centred). The goal of a level but the last: a
    # computer.
    animate(s, 46, frames(sprite("Fx/Spritesheets/explosion.png"), 32), None)
    stand(s, 50, sprite("Props/Sprites/console.png"))
    for zone, (name, kinds) in enumerate(enemies().items()):
        base = 56 + 24 * zone
        for offset, kind, feet in ((0, "crawler", FEET), (8, "flyer", None), (16, "spiker", FEET)):
            if kind not in kinds:
                continue
            images, faces_left = kinds[kind]
            assert len(images) <= 8, kind
            x0, y0, x1, y1 = union_bounds(images)
            if feet is not None and y1 - y0 > feet + 1:
                # Taller than the frame allows (the snail): it stands lower in its frame, and the
                # game draws it that much higher (kEnemies' lift in game.cpp: 5).
                feet = y1 - y0 - 1
                assert feet == FEET + 5, kind
            shift = FLYER_SHIFT[name] if kind == "flyer" else (0, 0)
            animate(s, base + offset, images, feet, flip=faces_left, shift=shift)
    return s


# --- tiles_<zone>.png ---------------------------------------------------------------------------

DARK = TILES_2[64][80]  # the inside of all the pack's rock
BLANK = [[DARK] * 16 for _ in range(16)]


def tile(img, x, y, w=16, h=16):
    return crop(img, x, y, w, h)


def mirrored(img):
    return [row[::-1] for row in img]


def turned(img):
    """Turned so its left side is on top."""
    return [[row[x] for row in img] for x in range(len(img[0]))]


def halves(left, right):
    """The left half of one tile beside the right half of another: rock one tile wide."""
    return [a[:8] + b[8:] for a, b in zip(left, right)]


def over(top, base):
    """@p top laid over @p base: its rock, not the dark between."""
    return [[t if t != DARK else b for t, b in zip(*rows)] for rows in zip(top, base)]


def rough_floor():
    """A floor of the pack's cave rock, 8 different tiles by 2 rows: the rock's side turned so its lit
    face is on top (48 wide), the other side the same way, and its underside upside down."""
    left = turned(tile(TILES_2, 16, 16, 32, 48))
    right = mirrored(turned(mirrored(tile(TILES_2, 48, 16, 32, 48))))
    under = tile(TILES_2, 32, 64, 32, 16)[::-1] + [[DARK] * 32 for _ in range(16)]
    return [sum(rows, []) for rows in zip(left, under, right)]


def cut_edge(img):
    """The dark above a floor's rough edge made see-through (at most 5 rows)."""
    img = [row[:] for row in img]
    for x in range(len(img[0])):
        for y in range(5):
            if img[y][x] != DARK:
                break
            img[y][x] = TRANSPARENT
    return img


def straightened(x, drops):
    """16 texels of the rope bridge, its sagging planks (8 texels wide) and rope raised by
    @p drops so they are level: (the planks' tile, the rope's tile above it)."""
    img = [[TRANSPARENT] * 16 for _ in range(32)]
    for part, drop in enumerate(drops):
        for y in range(32):
            for dx in range(8 * part, 8 * part + 8):
                if 16 + y + drop < 48:
                    img[y][dx] = TILES[16 + y + drop][x + dx]
    return img[16:], img[:16]


def rock_side():
    """The pack's cave rock face, 2 tiles deep: 6 rows of [outer, inner]. Its 3 rows, then the same
    upside down, so it goes on without a cut however high the rock is. Its top is only dim stones:
    where it meets itself there, brighter ones from its middle are laid between them."""
    face = tile(TILES_2, 16, 16, 32, 48)
    face += face[::-1]
    middle = tile(TILES_2, 16, 36, 32, 24)
    for y, row in enumerate(middle, start=-12):
        face[y] = [max(pair, key=lambda p: sum(p[:3])) for pair in zip(face[y], row)]
    return [[tile(face, x, 16 * y) for x in (0, 16)] for y in range(6)]


def ledges(zone):
    """One-way ledges: [left end, middle, middle, right end] and, above them, the bridge's rope."""
    if zone == "surface":  # the rope bridge, with its posts
        middle, rope = straightened(96, (4, 5))
        ends = []
        for x in (32, 160):
            planks, posts = [row[:] for row in middle], [row[:] for row in rope]
            for y in range(32):
                target = posts if y < 16 else planks
                for dx in range(16):
                    if TILES[16 + y][x + dx][3] and (y < 16 or dx < 9 if x == 32 else y < 16 or dx > 6):
                        target[y % 16][dx] = TILES[16 + y][x + dx]
            ends.append((planks, posts))
        return [ends[0][0], middle, middle, ends[1][0]], [ends[0][1], rope, ends[1][1]]
    if zone == "caves":  # slabs of the temple's roof
        return [tile(TILES, x, 32, 16, 12) for x in (208, 224, 304, 320)], None
    pipe = turned(tile(TILES_2, 16, 176, 16, 32))  # a steel pipe, lying, a band at each end
    band = crop(pipe, 16, 0, 16, 16)
    return [mirrored(band), crop(pipe, 0, 0, 16, 16), crop(pipe, 0, 0, 16, 16), band], None


# A zone's rock: its lit surface and the row below it (8 columns each), its body (6 rows of 8), its
# left side (6 rows of [outer, inner]; the right is its mirror image), its underside (8 columns),
# the hue its blue is turned by and the colour of the dark between the stones.
def terrain(zone):
    plain = [[BLANK] * 8 for _ in range(6)]
    if zone == "surface":  # brick ruins on dark rock
        columns = (16, 32, 48, 64, 32, 64, 48, 32)  # the stone with the gem only once in 8
        return dict(top=[tile(TILES, x, 64) for x in columns],
                    low=[tile(TILES, x, 80) for x in columns], body=plain, side=rock_side(),
                    under=[tile(TILES_2, x, 64) for x in (32, 48)] * 4, hue=0, dark=DARK)
    if zone == "caves":  # the same rough rock on every side, violet like the crystals
        floor = rough_floor()
        lit = cut_edge(floor)
        return dict(top=[tile(lit, 16 * x, 0) for x in range(8)],
                    low=[tile(floor, 16 * x, 16) for x in range(8)], body=plain, side=rock_side(),
                    under=[tile(floor, 16 * x, 0)[::-1] for x in range(8)], hue=75,
                    dark=(30, 19, 52, 255))
    # The Core is the inside of the temple: its roof's slab over its dark wall, between its columns.
    slab = [tile(TILES, 208 + 16 * x, 32) for x in range(8)]
    wall = [[TILES[128][280]] * 16 for _ in range(16)]
    return dict(top=slab, low=[tile(TILES, 208 + 16 * x, 48) for x in range(8)],
                body=[[wall] * 8 for _ in range(6)],
                joint=[[slab[7], tile(TILES, 336, 32)],
                       [tile(TILES, 320, 48), tile(TILES, 336, 48)]],
                side=[[tile(TILES, x, 80 + 16 * y) for x in (208, 224)] for y in range(6)],
                under=[img[::-1] for img in slab], hue=0, dark=DARK)


def sunk(first, second, top):
    """Two tiles of the surface going into the rock to the right: they fade into its dark over 24
    texels, the lit edge at the @p top at once, so what stands on the ground is one rock with it."""
    strip = [a + b for a, b in zip(first, second)]
    for y, row in enumerate(strip):
        for x, p in enumerate(row):
            light = max(0.0, 1.0 - x / (6 + 3 * y if top and y < 6 else 24))
            row[x] = DARK if not p[3] else (
                *(round(c * light + d * (1 - light)) for c, d in zip(p[:3], DARK)), 255)
    return [tile(strip, 0, 0), tile(strip, 16, 0)]


def rolled(img, by):
    return [row[by:] + row[:by] for row in img]


def make_tiles(zone):
    kit = terrain(zone)
    recolour = hue_turned(kit["hue"])

    def turn(p):
        return kit["dark"] if p == DARK else recolour(p)

    s = Sheet(8, 35)

    def put(first, images, tint=turn):
        for index, img in enumerate(images):
            paste(s, first + index, img, tint=tint)

    # The energy orb: a blue energy ball of the pick-up effect, shimmering.
    orb = frames(sprite("Fx/Spritesheets/pick-feedback-2.png"), 16)[2]
    for index, light in zip(range(56, 60), (1.0, 1.12, 1.25, 1.12)):
        paste(s, index, orb, tint=lit(light))
    put(38, [tile(sprite("Props/Sprites/ladder-metal.png"), 0, 16)], None)
    top, low, side = kit["top"], kit["low"], kit["side"]
    right = [[mirrored(img) for img in row] for row in side]
    put(64, top + low)
    put(80, [img for row in kit["body"] for img in row])
    # Below the surface: the rough rock goes on from its first two rows, at the surface's ends.
    first = 0 if zone == "core" else 2
    put(128, [img for rows in (side, right) for y in range(6) for img in rows[(y + first) % 6]])
    put(152, kit["under"])
    if zone != "core":  # the sides reach up to the surface (the Core's slab ends straight)
        ends = [over(side[y][0], (top, low)[y][0]) for y in (0, 1)]
        ends = [ends[0], mirrored(ends[0]), ends[1], mirrored(ends[1])]
    else:
        ends = [top[0], top[7], low[0], low[7]]
    put(160, ends)
    edge = [img[12:] for img in kit["under"][:1]][0]  # the underside's last rows end the sides
    put(164, [img[5][0][:12] + edge for img in (side, right)])
    put(168, [halves(side[y][0], right[y][0]) for y in range(6)])
    put(174, [halves(ends[0], ends[1]), halves(ends[2], ends[3])])
    steps, ropes = ledges(zone)
    put(176, steps)
    if ropes:
        put(180, ropes)
    put(184, [tile(TILES, x, y) for y in range(64, 160, 16) for x in (128, 144, 160)])  # the pillar
    crate, big = sprite("Props/Sprites/crate.png"), sprite("Props/Sprites/big-crate.png")
    put(202, [tile(crate, 0, 0)] + [tile(big, x, y) for y in (0, 16) for x in (0, 16)], None)
    # Where a wall stands on the ground, the ground's surface goes on under it for two tiles: the
    # Core's slab to its end, the others fading into the rock.
    joint = kit.get("joint") or [sunk(top[1], top[2], True), sunk(low[1], low[2], False)]
    put(208, [img for row in joint for img in row + [mirrored(img) for img in row]])
    # Plasma: the pack's lava turned from orange to cyan, flowing (the tile rolled sideways, a
    # texel a frame), its depths the lava's bright band, darker the deeper.
    surface, band = tile(TILES, 96, 64), crop(TILES, 96, 68, 16, 8)
    plasma = hue_set(190)
    put(216, [rolled(surface, i) for i in range(16)], plasma)
    for depth, light in enumerate((0.75, 0.5, 0.33)):
        deep = rolled(band + band[::-1], 5 * depth)
        put(232 + 16 * depth, [rolled(deep, i) for i in range(16)],
            lambda p, light=light: shade(plasma(p), light))
    return s


# --- backgrounds --------------------------------------------------------------------------------

def core_hall():
    """The Core's far wall, filling the view: the temple's pillars as columns from floor to ceiling,
    in pairs, and the wall lamps between them (nothing that could be taken for a platform)."""
    height = 160
    img = [[DARK] * 320 for _ in range(height)]
    shaft, pattern = crop(TILES, 128, 80, 48, 32), crop(TILES, 128, 112, 48, 32)
    lamp, lantern, moss = (crop(TILES_2, x, 32, 32, 32) for x in (80, 112, 160))
    for x in (16, 80):
        for y in range(0, height, 32):
            paste_into(img, pattern if y == 64 else shaft, x, y)
    for art, x, y in ((lamp, 216, 24), (moss, 160, 70), (lantern, 272, 104)):
        paste_into(img, art, x, y)
    return img


def core_floor():
    """What stands in front of it, on one floor line: the temple's pillars and the pack's control
    panels, a strip that tiles horizontally (see-through around them)."""
    img = [[TRANSPARENT] * 480 for _ in range(96)]
    pillar = crop(TILES, 128, 64, 48, 96)
    panel, vent = sprite("Props/Sprites/back-panels.png"), sprite("Props/Sprites/vent-pipes.png")
    for art, x in ((pillar, 16), (panel, 90), (pillar, 228), (vent, 330)):
        paste_into(img, art, x, len(img) - len(art))
    return img


def crystal_wall():
    """The caves' far wall, filling the view: the pack's crystal clusters, freed of their plain
    background and set at different heights, some mirrored, some farther back."""
    img = read_png(LAYERS / "back.png")
    cluster = [[TRANSPARENT if p == DARK else p for p in row] for row in img]
    wall = [[DARK] * 620 for _ in range(340)]
    for x, y, light, mirror in ((150, 140, 0.55, False), (450, 150, 0.55, True),
                                (0, -20, 1.0, False), (310, 50, 1.0, True)):
        paste_into(wall, mirrored(cluster) if mirror else cluster, x, y, light)
    return wall


# The caves' crystal pillars, two strips that stand on the level's bottom: name -> (width, [(x, rows
# sunk, mirrored)], shade). Mirrored and sunk differently, so they do not repeat in step.
CAVE_PILLARS = {
    "caves_near": (600, [(90, 0, False), (330, 45, True), (500, 20, False)], 1.0),
    "caves_mid": (520, [(180, 10, True), (420, 50, False), (20, 70, False)], 0.6),
}


def cave_pillars(width, copies, light):
    pillar = crop(read_png(LAYERS / "middle.png"), 56, 92, 144, 148)
    img = [[TRANSPARENT] * width for _ in range(len(pillar))]
    for x, sunk, mirror in copies:
        paste_into(img, mirrored(pillar) if mirror else pillar, x, sunk, light)
    return img


def paste_into(img, art, x, y, light=1.0):
    """Draws @p art into @p img with its top-left at (x, y), wrapping around horizontally (the
    strips tile) and clipped vertically."""
    width = len(img[0])
    for dy, row in enumerate(art):
        for dx, p in enumerate(row):
            if p[3] and 0 <= y + dy < len(img):
                img[y + dy][(x + dx) % width] = shade(p, light)


def sky_planets():
    """Its big and small planet, once in a strip so wide that a level never shows them twice (the
    game holds it near the top of the view)."""
    img = [[TRANSPARENT] * 1400 for _ in range(64)]
    paste_into(img, read_png(SPACE / "prop-planet-big.png"), 330, 2)
    paste_into(img, read_png(SPACE / "prop-planet-small.png"), 240, 44)
    return img


def backgrounds():
    """Parallax layers, as the packs have them."""
    return {
        "surface_sky": read_png(SPACE / "blue-with-stars.png"),
        "surface_far": read_png(LAYERS / "far.png"),
        "surface_near": [list(reversed(row)) for row in read_png(LAYERS / "far.png")],
        "surface_planets": sky_planets(),
        "caves_far": crystal_wall(),
        "core_far": core_hall(),
        **{name: cave_pillars(*strip) for name, strip in CAVE_PILLARS.items()},
        "core_near": core_floor(),
        "space_back": read_png(SPACE / "blue-back.png"),
        "space_stars": read_png(SPACE / "blue-stars.png"),
    }


def tiled_tiles():
    """The Tiled maps' tileset (levels/tiles.tsj): each material's tile, from the Surface's art."""
    kit, sheet = terrain("surface"), Sheet(8, 5)
    steps, _ = ledges("surface")
    solid = {0: "top", 2: "top", 3: "top", 4: "top", 14: "top", 22: "top", 24: "top", 27: "top",
             1: "low", 5: "low", 13: "low", 23: "low", 25: "low", 28: "low"}
    for index, part in solid.items():
        paste(sheet, index, kit[part][index % 8])
    for index in (6, 20):
        paste(sheet, index, steps[1])
    for index in (7, 15):
        paste(sheet, index, tile(TILES, 96, 64), tint=hue_set(190))
    paste(sheet, 12, tile(sprite("Props/Sprites/crate.png"), 0, 0))
    paste(sheet, 38, tile(sprite("Props/Sprites/ladder-metal.png"), 0, 16))
    paste(sheet, 39, tile(TILES, 144, 80))
    return sheet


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
    write_png(OUT / "astronaut.png", make_big().extruded())
    for zone in ZONES:
        write_png(OUT / f"tiles_{zone}.png", make_tiles(zone).extruded())
    write_png(OUT.parent.parent / "levels" / "tiles.png", tiled_tiles().extruded())
    for name, img in backgrounds().items():
        write_png(OUT / f"{name}.png", img)
    print(f"Wrote the sheets and backgrounds to {OUT}")
    convert_sounds()


if __name__ == "__main__":
    main()
