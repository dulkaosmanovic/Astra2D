#!/usr/bin/env python3
"""Makes the platformer's Tiled levels from the ASCII maps below:

    python3 scripts/generate_levels.py

Writes examples/assets/levels/level2.tmj and level3.tmj, and tiles.tsj, their tileset with the
collision properties. They open in Tiled and can be edited there (running this again overwrites
them). level1.txt is not generated: it is a hand-written text map (its format is in that file).
"""

import json
from pathlib import Path

ASSETS = Path(__file__).resolve().parent.parent / "examples" / "assets"
FRAME = 16
PADDING = 1
CELL = FRAME + 2 * PADDING

# Same characters as level1.txt (see that file). Tile frames are chosen like the game does for
# text maps (choose_tile below), then saved as an editable Tiled map.
LEVELS = {
    "level2": {
        "name": "Crystal Caves",
        "hint": "Crystal snails cannot be stomped, but shot; ride the hover drones",
        "message": "> CONNECT TERMINAL_12|  ACCESS DENIED|> RUN BYPASS.EXE|  [##################] 100%|  ACCESS GRANTED|> LOCATE ESCAPE_POD|  SECTOR 0: THE PLANET'S CORE|  POWER 61%  STATUS: READY|> ROUTE: DOWN INTO THE CORE",
        "rows": [
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II............................................................................................................................................................II",
            "II..................................................................................v.........................................................................II",
            "II............................................................................................................................................................II",
            "II....................................................................o.o.o.o.o...............................................................................II",
            "II..............................................v.......................................................v...............................H.....................II",
            "II............................................ooooooo...........................k.............................................................................II",
            "II............................................-------...............IIIIIIIIIIIIIIIIIILLIIIII.........ooo.............................-----h..................II",
            "II...........................o.o.o.o................................IIIIIIIIIIIIIIIIIIIIIIIII...ooo...---...ooo............................h..................II",
            "II..........o.o.o.o.................................................IIIIIIIIIIIIIIIIIIIIIIIII...---.........---...............o...o...o...oh..o...o...........II",
            "II.....................................XX...........................IIIIIIIIIIIIIIIIIIIIIIIII..............................................h..................II",
            "II..P...........k......................XX.........k.......C......VV.IIIIIIIIIIIIIIIIIIIIIIIII..............................C......k........h......k.......F...II",
            "IIIIIIIIIIIIIIIIIIIIIIIIIII.MMM.....IIIIIIIIIIIIIIIIILLLLIIIIIIIIII.IIIIIIIIIIIIIIIIIIIIIIIII...................MM.......IIIIIIIIIIIIIIIIIIIILLLIIIIIIIIIIIIIIII",
            "IIIIIIIIIIIIIIIIIIIIIIIIIII.........IIIIIIIIIIIIIIIIILLLLIIIIIIIIII.IIIIIIIIIIIIIIIIIIIIIIIIILLLLLLLLLLLLLLLLLLLLLLLLLLLLIIIIIIIIIIIIIIIIIIIILLLIIIIIIIIIIIIIIII",
            "IIIIIIIIIIIIIIIIIIIIIIIIIII.........IIIIIIIIIIIIIIIIIIIIIIIIIIIIIII.IIIIIIIIIIIIIIIIIIIIIIIIILLLLLLLLLLLLLLLLLLLLLLLLLLLLIIIIIIIIIIIIIIIIIIIILLLIIIIIIIIIIIIIIII",
            "IIIIIIIIIIIIIIIIIIIIIIIIIII.........IIIIIIIIIIIIIIIIIIIIIIIIIIIIIII.IIIIIIIIIIIIIIIIIIIIIIIIILLLLLLLLLLLLLLLLLLLLLLLLLLLLIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII",
            "IIIIIIIIIIIIIIIIIIIIIIIIIII.........IIIIIIIIIIIIIIIIIIIIIIIIIIIIIII.IIIIIIIIIIIIIIIIIIIIIIIIILLLLLLLLLLLLLLLLLLLLLLLLLLLLIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII",
        ],
    },
    "level3": {
        "name": "The Core",
        "hint": "Mind the plasma; cross the force fields one by one while they are off",
        "rows": [
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.....................................................NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN................................oooo.........C.......NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN................................~~~~...NNNNNNNNNNNN..NNNNNNNNNNNNNNNNNNNN.........................................................................NN",
            "NN.......................................NNNNNNNNNNNN..NNNNNNNNNNNNNNNNNNNN......o..o..o..o..o..o...................................................NN",
            "NN...........................oooo........NNNNNNNNNNNN..NNNNNNNNNNNNNNNNNNNN.............~~~~.........................o.o.o.o.o......................NN",
            "NN...........................~~~~........NNNNNNNNNNNN..NNNNNNNNNNNNNNNNNNNN......~~~~..........~~~~.................................................NN",
            "NN.......................................NNNNNNNNNNNN..NNNNNNNNNNNNNNNNNNNN......................................Z..............ooooo...............NN",
            "NN.......................................NNNNNNNNNNNN..NNNNNNNNNNNNNNNNNNNN...........................................MM............................NN",
            "NN........o..o..o.......~~~~.............NNNNNNNNNNNN..NNNNNNNNNNNNNNNNNNNN.............MM.......................Z..............NNNNN...............NN",
            "NN.......................................NNNNNNNNNNNN...........................................................................NNNNN...............NN",
            "NN..P.....................Z...e..........NNNNNNNNNNNN....Z.o.Z.o.Z.o.Z.o.Z.H.VV........................C....e....Z..e...........NNNNN.........F.....NN",
            "NNNNNNNNNNNNNNNNNNN...NNNNNNNNNNNNNLLNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNLLLLLLLLLLLLLLLLLLLLLLNNNNNNNNNNNNNNNNNNLLLLNNNNNNNNNNNNNNNNNNNNNNNN.NN",
            "NNNNNNNNNNNNNNNNNNN...NNNNNNNNNNNNNLLNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNLLLLLLLLLLLLLLLLLLLLLLNNNNNNNNNNNNNNNNNNLLLLNNNNNNNNNNNNNNNNNNNNNNNN.NN",
            "NNNNNNNNNNNNNNNNNNN...NNNNNNNNNNNNNLLNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNLLLLLLLLLLLLLLLLLLLLLLNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNN.NN",
            "NNNNNNNNNNNNNNNNNNN...NNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNLLLLLLLLLLLLLLLLLLLLLLNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNN.NN",
        ],
    },
}

SOLID_GROUND = "#"
TOPPED = {"=": (4, 5), "I": (22, 23), "R": (24, 25), "N": (27, 28)}  # (top, inside): stone, ice,
# basalt, moss
SPAWNS = {"P": "player", "o": "coin", "e": "crawler", "v": "flyer", "k": "spiker", "Z": "barrier",
          "H": "heart", "M": "platform", "V": "lift", "F": "goal", "C": "checkpoint"}


def choose_tile(rows, x, y):
    """Visual tile for the character at (x, y), or None. Must match ground tiles in the game."""
    def at(cx, cy):
        if 0 <= cy < len(rows) and 0 <= cx < len(rows[cy]):
            return rows[cy][cx]
        return "#"  # outside counts as ground: no grass edges at the map border

    c = at(x, y)
    if c == SOLID_GROUND:
        if at(x, y - 1) == SOLID_GROUND:
            return 1
        left, right = at(x - 1, y) == SOLID_GROUND, at(x + 1, y) == SOLID_GROUND
        return 0 if left and right else 3 if left else 2 if right else 14
    if c in TOPPED:
        top, inside = TOPPED[c]
        return inside if at(x, y - 1) == c else top
    return {"-": 6, "^": 7, "X": 12, "B": 13, "L": 15, "~": 20, "h": 38, "T": 39}.get(c)


def make_tileset():
    solid = [0, 1, 2, 3, 4, 5, 12, 13, 14, 22, 23, 24, 25, 27, 28, 39]
    tiles = []
    for i in range(40):
        props = []
        if i in solid:
            props.append({"name": "collision", "type": "string", "value": "solid"})
        elif i in (6, 20):
            props.append({"name": "collision", "type": "string", "value": "oneway"})
        elif i in (7, 15):
            props.append({"name": "hazard", "type": "bool", "value": True})
        if props:
            tiles.append({"id": i, "properties": props})
    return {
        "type": "tileset", "version": "1.10", "tiledversion": "1.10.2", "name": "tiles",
        "image": "tiles.png", "imagewidth": CELL * 8, "imageheight": CELL * 5,
        "tilewidth": FRAME, "tileheight": FRAME, "tilecount": 40, "columns": 8,
        "margin": PADDING, "spacing": 2 * PADDING, "tiles": tiles,
    }


def make_map(level):
    rows = level["rows"]
    width, height = max(len(r) for r in rows), len(rows)
    rows = [r.ljust(width, ".") for r in rows]
    ground, objects = [], []
    for y in range(height):
        for x in range(width):
            tile = choose_tile(rows, x, y)
            ground.append(0 if tile is None else tile + 1)  # gid = firstgid (1) + local id
            c = rows[y][x]
            if c in SPAWNS:
                objects.append({
                    "id": len(objects) + 1, "name": "", "type": SPAWNS[c], "point": True,
                    "x": (x + 0.5) * FRAME, "y": (y + 0.5) * FRAME, "width": 0, "height": 0,
                    "rotation": 0, "visible": True,
                })

    def layer(layer_id, name, data):
        return {"id": layer_id, "name": name, "type": "tilelayer", "width": width,
                "height": height, "x": 0, "y": 0, "opacity": 1, "visible": True, "data": data}

    return {
        "type": "map", "version": "1.10", "tiledversion": "1.10.2", "orientation": "orthogonal",
        "renderorder": "right-down", "infinite": False, "width": width, "height": height,
        "tilewidth": FRAME, "tileheight": FRAME, "nextlayerid": 4,
        "nextobjectid": len(objects) + 1, "compressionlevel": -1,
        "properties": [{"name": "name", "type": "string", "value": level["name"]},
                       {"name": "hint", "type": "string", "value": level["hint"]}]
                      + ([{"name": "message", "type": "string", "value": level["message"]}]
                         if "message" in level else []),
        "tilesets": [{"firstgid": 1, "source": "tiles.tsj"}],
        "layers": [layer(2, "ground", ground),
                   {"id": 3, "name": "objects", "type": "objectgroup", "draworder": "topdown",
                    "opacity": 1, "visible": True, "x": 0, "y": 0, "objects": objects}],
    }


def make_levels():
    levels = ASSETS / "levels"
    levels.mkdir(parents=True, exist_ok=True)
    (levels / "tiles.tsj").write_text(json.dumps(make_tileset(), indent=1) + "\n")
    for name, level in LEVELS.items():
        (levels / f"{name}.tmj").write_text(json.dumps(make_map(level), indent=1) + "\n")
    print(f"Wrote {levels / 'tiles.tsj'} and {len(LEVELS)} Tiled maps")


if __name__ == "__main__":
    make_levels()
