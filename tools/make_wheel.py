"""Makes the wheels of an add-on car out of a wheel from elsewhere: the "wheels" file of car.json.

    python tools/make_wheel.py <folder>/wheel.json

A wheel file of Blur holds the spokes with the front of the rim, a cap with the maker's badge, and a flat
picture of the turning wheel. The tyre, the inside of the rim and the brakes are in the car's own file.
wheel.json says where the new ones come from. Paths start at its folder; lengths are metres of the source.

    "source"         an .obj file: x points away from the car, y up. 26Viewer writes one from most models:
                     26viewer-cli media <archive> <model> <folder>
    "pieces"         the start of the names of the wheel's pieces in it, for example "wheel_lf"
    "tyre"           the end of the tyre's name; the tyre says where the wheel's middle is
    "rim_radius"     to the outer edge of the rim's lip, and "rim_outside", the x of its outside
    "flatten"        0.85 makes the wheel a little flatter, so that its hub stays clear of the game's brakes
    "surfaces"       the end of a piece's name -> "colour" (red, green, blue, 0 to 1) and "triangles" of the 4
                     detail levels. Pieces that aren't named here are left out
    "cap"            the maker's badge: "picture" (square), "radius", "outside" (its x) and "length"
    "car"            the car's .model file: what its tyres hide is left out of the wheel
    "scale", "depth" the wheelScaleFront and wheelDepthFront of car.json: where the car puts the wheel
    "like"           the wheel of the game that is filled with all this, a .model file
    "blur_model_tools"   the folder of the Blender add-on for Blur; its Python knows the file format
    "output"         the file to write

Needs numpy and Pillow, no Blender.
"""

import heapq
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

# All lengths from here on: 1 is the radius of the rim, x points away from the car, 0 is where the car
# puts the wheel (its wheelDepth).
OUTSIDE = 0.016     # the rim's outside lies this far in front of the car's own rim, to cover it
SPAN = 1.25         # the depth pictures reach this far from the middle, ...
PIXELS = 420        # ... have this many pixels each way, ...
DOTS = 60000        # ... and are made of this many dots per square unit


# Triangles --------------------------------------------------------------------------------------------


def read_obj(path, start):
    """{piece: corners (n, 3, 3)} of all pieces whose name starts like this."""
    points, faces, current = [], {}, None
    with path.open(encoding="utf-8", errors="replace") as stream:
        for line in stream:
            if line.startswith("v "):
                points.append(line.split()[1:4])
            elif line.startswith(("o ", "g ")):
                name = line.split(None, 1)[1].strip()
                current = faces.setdefault(name, []) if name.startswith(start) else None
            elif line.startswith("f ") and current is not None:
                corners = [int(corner.split("/")[0]) - 1 for corner in line.split()[1:]]
                current += [(corners[0], corners[i], corners[i + 1]) for i in range(1, len(corners) - 1)]
    points = np.array(points, float)
    return {name: points[np.array(numbers)] for name, numbers in faces.items() if numbers}


def normals_of(corners):
    """(unit normals, areas) of triangles."""
    normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    length = np.linalg.norm(normal, axis=1)
    return normal / np.maximum(length, 1e-12)[:, None], length / 2


def weld(corners, tolerance=2e-4):
    """(points, triangles): corners in the same place become one point."""
    flat = corners.reshape(-1, 3)
    _, first, number = np.unique(np.round(flat / tolerance).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    a, b, c = triangles = number.reshape(-1, 3).T
    return flat[first], triangles.T[(a != b) & (b != c) & (a != c)]


def without_bits(points, triangles, smallest=0.01):
    """Leaves out loose pieces with less surface than this, such as the valve."""
    piece = np.arange(len(points))
    while True:                                     # every point gets the lowest number it is connected with
        low = piece.copy()
        np.minimum.at(low, triangles.ravel(), piece[triangles].min(axis=1).repeat(3))
        low = low[low]
        if (low == piece).all():
            break
        piece = low
    owner = piece[triangles[:, 0]]
    return triangles[np.bincount(owner, normals_of(points[triangles])[1])[owner] > smallest]


def cut(corners, value):
    """The part of triangles where `value` of a place is above 0. Triangles on the border are cut in two."""
    height = value(corners.reshape(-1, 3)).reshape(-1, 3)
    above = height > 0
    result = [corners[above.all(axis=1)]]
    for amount in (1, 2):                           # so many corners are above
        some = above.sum(axis=1) == amount
        alone = np.argmax(above[some] == (amount == 1), axis=1)
        turn = (alone[:, None] + [0, 1, 2]) % 3      # the corner that is alone on its side comes first
        place = np.take_along_axis(corners[some], turn[:, :, None], axis=1)
        a, b, c = np.take_along_axis(height[some], turn, axis=1).T[:, :, None]
        on_ab = place[:, 0] + (a / (a - b)) * (place[:, 1] - place[:, 0])
        on_ac = place[:, 0] + (a / (a - c)) * (place[:, 2] - place[:, 0])
        if amount == 1:
            result.append(np.stack([place[:, 0], on_ab, on_ac], axis=1))
        else:
            result += [np.stack([on_ab, place[:, 1], place[:, 2]], axis=1), np.stack([on_ab, place[:, 2], on_ac], axis=1)]
    return np.concatenate(result)


def dots_on(corners, amount=DOTS):
    """(dots spread evenly over triangles, the triangle of every dot)"""
    dice = np.random.default_rng(1)
    which = np.repeat(np.arange(len(corners)), np.floor(normals_of(corners)[1] * amount + dice.random(len(corners))).astype(int))
    u, v = dice.random((2, len(which), 1))
    u, v = np.where(u + v > 1, 1 - u, u), np.where(u + v > 1, 1 - v, v)
    a, b, c = corners[which].transpose(1, 0, 2)
    return a + u * (b - a) + v * (c - a), which


# What is seen, and how much light gets there --------------------------------------------------------------


def directions(count):
    """Directions spread evenly over the sphere."""
    i = np.arange(count) + 0.5
    out = 1 - 2 * i / count
    around, side = np.pi * (1 + 5 ** 0.5) * i, np.sqrt(1 - out ** 2)
    return np.stack([out, side * np.cos(around), side * np.sin(around)], axis=1)


class View:
    """What is in front when a cloud of dots is looked at from one direction."""

    def __init__(self, dots, toward):
        self.toward = toward
        right = np.cross([0, 1, 0] if abs(toward[1]) < 0.9 else [0, 0, 1], toward)
        self.right = right / np.linalg.norm(right)
        self.up = np.cross(toward, self.right)
        self.depth = np.full(PIXELS * PIXELS, -np.inf)
        np.maximum.at(self.depth, self._cells(dots), dots @ toward)

    def _cells(self, places):
        cell = np.stack([places @ self.up, places @ self.right], axis=1)
        row, column = np.clip(((cell / SPAN + 1) / 2 * PIXELS).astype(int), 0, PIXELS - 1).T
        return row * PIXELS + column

    def sees(self, places, gap):
        return places @ self.toward + gap >= self.depth[self._cells(places)]


def seen_from_outside(corners, dots):
    """Which triangles somebody beside the car can see."""
    normal, _ = normals_of(corners)
    seen = np.zeros(len(corners), bool)
    spots = np.einsum("sc,tcd->std", [[1 / 3] * 3, [.8, .1, .1], [.1, .8, .1], [.1, .1, .8]], corners) + normal * 0.004
    for toward in directions(180):
        if toward[0] > 0.2:                         # flatter, and the tyre is in the way
            view, facing = View(dots, toward), normal @ toward > 0.02
            for spot in spots:
                seen |= facing & view.sees(spot, 0.012)
    return seen


def baked_light(places, normals, dots):
    """The light Blur keeps in every corner: how open the place is, and from where the light comes.
    As the four numbers of a colour: blue, green, red, alpha."""
    weight, openness, mean = np.zeros(len(places)), np.zeros(len(places)), np.zeros((len(places), 3))
    for toward in directions(160):
        slope = np.clip(normals @ toward, 0, None)
        free = slope * View(dots, toward).sees(places + normals * 0.02, 0)
        weight += slope
        openness += free
        mean += free[:, None] * toward
    weight = np.maximum(weight, 1e-9)
    out, up, forward = (mean / weight[:, None]).T
    return np.stack([0.4157 * openness / weight, 0.4975 - 0.3615 * up, 0.4975 + 0.3615 * forward, 0.4975 + 0.3615 * out], axis=1)


# Fewer triangles --------------------------------------------------------------------------------------------


def simplify(points, triangles, goals):
    """The same shape with fewer and fewer triangles: (points, triangles) for every number in `goals`.

    Again and again one edge shrinks to a point: the one with which the shape changes least. How much that is, every
    point knows from the planes of the triangles around it (Garland and Heckbert, quadric error metrics)."""
    points, planes = points.copy(), _planes(points, triangles)
    faces = dict(enumerate(triangles.tolist()))
    around = [set() for _ in points]
    for number, face in faces.items():
        for point in face:
            around[point].add(number)
    age, queue = [0] * len(points), []

    def neighbours(point):
        return {other for number in around[point] for other in faces[number]} - {point}

    def offer(u, v):
        both, middle = planes[u] + planes[v], (points[u] + points[v]) / 2
        places = [points[u], points[v], middle]
        try:
            best = np.linalg.solve(both[:3, :3], -both[:3, 3])
            if np.linalg.norm(best - middle) < 2 * np.linalg.norm(points[u] - points[v]):
                places.append(best)
        except np.linalg.LinAlgError:
            pass
        change = [float(np.r_[place, 1] @ both @ np.r_[place, 1]) for place in places]
        least = int(np.argmin(change))
        short = 1e-9 * float(((points[u] - points[v]) ** 2).sum())      # between equals, the shorter edge
        heapq.heappush(queue, (max(change[least], 0) + short, u, v, age[u], age[v], tuple(places[least])))

    def turns_over(point, other, place):
        for number in around[point]:
            if other not in faces[number]:
                old = [points[w] for w in faces[number]]
                new = [place if w == point else points[w] for w in faces[number]]
                before, after = (np.cross(b - a, c - a) for a, b, c in (old, new))
                if after @ before < 0.2 * np.linalg.norm(before) * np.linalg.norm(after):
                    return True
        return False

    for u, v in {tuple(sorted(edge)) for a, b, c in triangles.tolist() for edge in ((a, b), (b, c), (c, a))}:
        offer(u, v)
    results = []
    for goal in goals:
        while len(faces) > goal and queue:
            _, u, v, age_u, age_v, place = heapq.heappop(queue)
            if (age_u, age_v) != (age[u], age[v]) or not around[u] or not around[v]:
                continue                            # one of them has changed since: there is a newer offer
            place, shared = np.array(place), around[u] & around[v]
            if len(neighbours(u) & neighbours(v)) > len(shared) or turns_over(u, v, place) or turns_over(v, u, place):
                continue
            for number in shared:
                for point in faces.pop(number):
                    around[point].discard(number)
            for number in around[v]:
                faces[number] = [u if point == v else point for point in faces[number]]
            around[u], around[v] = around[u] | around[v], set()
            points[u] = place
            planes[u] += planes[v]
            age[u] += 1
            for other in neighbours(u):
                offer(min(u, other), max(u, other))
        used, number = np.unique(np.array(list(faces.values())), return_inverse=True)
        results.append((points[used].copy(), number.reshape(-1, 3)))
    return results


def _planes(points, triangles, border=4.0):
    """For every point: the sum of the planes around it, as a 4 x 4 matrix. An open edge also gets a plane that stands
    upright on it, so that it stays where it is."""
    normal, area = normals_of(points[triangles])
    edges = np.concatenate([triangles[:, [0, 1]], triangles[:, [1, 2]], triangles[:, [2, 0]]])
    _, first, count = np.unique(np.sort(edges, axis=1), axis=0, return_index=True, return_counts=True)
    first = first[count == 1]
    along = points[edges[first, 1]] - points[edges[first, 0]]
    wall = np.cross(along, normal[first % len(triangles)])
    wall /= np.maximum(np.linalg.norm(wall, axis=1), 1e-12)[:, None]
    planes = np.zeros((len(points), 4, 4))
    for corners, upright, weight in ((triangles, normal, area), (edges[first], wall, border * (along ** 2).sum(axis=1))):
        plane = np.c_[upright, -(upright * points[corners[:, 0]]).sum(axis=1)]
        for column in corners.T:
            np.add.at(planes, column, plane[:, :, None] * plane[:, None, :] * weight[:, None, None])
    return planes


def with_normals(points, triangles, sharp=38):
    """(places, normals, triangles) of the corners: smooth where the surface is round, separate at edges sharper than so
    many degrees."""
    normal, area = normals_of(points[triangles])
    around, corners, places, normals = [[] for _ in points], {}, [], []
    for number, face in enumerate(triangles.tolist()):
        for point in face:
            around[point].append(number)
    result = np.empty_like(triangles)
    for number, face in enumerate(triangles.tolist()):
        for place, point in enumerate(face):
            near = [other for other in around[point] if normal[other] @ normal[number] > np.cos(np.radians(sharp))]
            mean = (normal[near] * area[near, None]).sum(axis=0)
            mean /= max(np.linalg.norm(mean), 1e-12)
            corner = (point, *np.round(mean * 50).astype(int).tolist())
            if corner not in corners:
                corners[corner] = len(places)
                places.append(points[point])
                normals.append(mean)
            result[number, place] = corners[corner]
    return np.array(places), np.array(normals), result


# The parts of the wheel ---------------------------------------------------------------------------------------


def with_neighbours(triangles, chosen, steps=3):
    """The chosen triangles and those around them, so that what is cut away has an edge out of sight."""
    for _ in range(steps):
        touched = np.zeros(triangles.max() + 1, bool)
        touched[triangles[chosen]] = True
        chosen = touched[triangles].any(axis=1)
    return chosen


def front_of_rim(place):
    """Above 0 for places that the car's own file doesn't have: the inside of the rim, behind the spokes, is there."""
    return place[:, 0] + 0.09 + 4 * np.maximum(0, 0.80 - np.hypot(place[:, 1], place[:, 2]))


def is_doubled(corners, cap_radius, cap_from):
    """Which triangles have a double: the ring behind the lip in the car's file, the middle of the hub in the cap."""
    middle, (normal, _) = corners.mean(axis=1), normals_of(corners)
    radius = np.hypot(middle[:, 1], middle[:, 2])
    towards_middle = np.abs((normal[:, 1:] * middle[:, 1:]).sum(axis=1)) / np.maximum(radius, 1e-9)
    ring = (radius > 0.78) & (middle[:, 0] < -0.045) & (towards_middle > 0.45)
    return ring | ((radius < 1.08 * cap_radius) & (middle[:, 0] > cap_from))


def cap(radius, outside, inside, steps):
    """(places, normals, triangles, picture places) of a short cylinder with a badge on its end."""
    turn = np.linspace(0, 2 * np.pi, steps, endpoint=False)
    ring = np.stack([np.cos(turn), np.sin(turn)], axis=1)
    here, following = np.arange(steps), (np.arange(steps) + 1) % steps
    places = np.concatenate([np.c_[np.full(steps, x), ring * radius] for x in (outside, outside, inside)] + [[[outside, 0, 0]]])
    normals = np.concatenate([np.tile([1.0, 0, 0], (steps, 1)), np.c_[np.zeros(steps), ring], np.c_[np.zeros(steps), ring], [[1.0, 0, 0]]])
    end = np.stack([np.full(steps, 3 * steps), here, following], axis=1)
    side = np.concatenate([np.stack([steps + here, 2 * steps + here, steps + following], axis=1),
                           np.stack([steps + following, 2 * steps + here, 2 * steps + following], axis=1)])
    picture = np.concatenate([0.5 - 0.49 * ring[:, ::-1]] * 3 + [[[0.5, 0.5]]])
    return places, normals, np.concatenate([end, side]), picture


def turning_picture(surfaces, size=512, smear=9):
    """How the wheel looks from outside when it turns: smeared by so many degrees, see-through between the spokes."""
    picture, depth = np.zeros((size * size, 4)), np.full(size * size, -np.inf)
    for corners, colour in surfaces:
        normal, _ = normals_of(corners)
        spots, which = dots_on(corners, 1.5 * size * size)
        front = normal[which, 0] > 0
        spots, which = spots[front], which[front]
        order = np.argsort(spots[:, 0])             # what is further out is painted later
        spots, which = spots[order], which[order]
        row, column = np.clip(((0.5 - spots[:, 1:].T / 2.004) * size).astype(int), 0, size - 1)
        cell = row * size + column
        free = spots[:, 0] >= depth[cell]
        cell, which = cell[free], which[free]
        depth[cell] = spots[free, 0]
        light = 0.35 + 0.65 * np.clip(normal[which] @ [0.8, 0.5, 0.33], 0, 1)
        picture[cell] = np.c_[np.array(colour) * light[:, None], np.ones(len(cell))]
    layers = [Image.fromarray(layer.astype(np.float32)) for layer in picture.reshape(size, size, 4).transpose(2, 0, 1)]
    turned = np.stack([np.mean([np.asarray(layer.rotate(turn, Image.BILINEAR)) for turn in np.linspace(-smear, smear, 25)], axis=0)
                       for layer in layers], axis=2)
    turned[..., :3] /= np.maximum(turned[..., 3:], 1 / 255)
    return np.clip(turned * 255 + 0.5, 0, 255).astype(np.uint8)


# The file --------------------------------------------------------------------------------------------------------


class WheelFile:
    """A wheel of the game that gets other shapes, colours and pictures."""

    def __init__(self, file, formats):
        self.format, self.data = formats, file.read_bytes()
        self.path = formats.chunks.find_path(formats.chunks.parse(self.data), "Scene")
        scene = self.path[-1]
        self.scene = formats.scene.read(self.data, scene.payload_offset, scene.offset + scene.size)
        parts, places = formats.parts.parts(self.scene), formats.parts.TEXCOORD
        with_picture = [part for part in parts if formats.parts.find(self._layout(part), places)]
        self.spokes = next(part.record for part in parts if part not in with_picture)
        self.cap = next(part.record for part in with_picture if part.element == 0)
        self.turning = next(part.record for part in with_picture if part.element != 0)      # the element m_Alloy

    def _part(self, record):
        return next(part for part in self.format.parts.parts(self.scene) if part.record is record)

    def _layout(self, part):
        return self.format.parts.layout(self.format.parts.vertex_buffer(self.scene, part.vb))

    def _edit(self, part, levels):
        """New contents for a part, from [(places, normals, triangles, light, picture places or None)]."""
        parts, layout = self.format.parts, self._layout(part)
        rows, triangles, count = [], [], 0
        for places, normals, numbers, light, picture in levels:
            raw = np.zeros((len(places), parts.vertex_buffer(self.scene, part.vb)["stride"]), np.uint8)
            mirrored = np.array([-1, 1, 1])         # the game keeps a left wheel: its outside is on the left
            parts.encode(raw, parts.find(layout, parts.POSITION), places * mirrored)
            parts.encode(raw, parts.find(layout, parts.NORMAL), normals * mirrored)
            parts.encode(raw, parts.find(layout, parts.COLOR), light)
            if picture is not None:
                parts.encode(raw, parts.find(layout, parts.TEXCOORD), picture)
            rows.append(raw)
            triangles.append(numbers[:, ::-1] + count)
            count += len(places)
        return parts.Edit(np.concatenate(rows), triangles)

    def fill(self, record, levels):
        part = self._part(record)
        self.format.parts.rebuild(self.scene, {part.key: self._edit(part, levels)})

    def add(self, like, levels):
        """One more part, like this one but with a colour of its own."""
        part = self._part(like)
        edit = self._edit(part, levels)
        return self.format.parts.add_part(self.scene, part, part.element, edit.vertices, edit.lods)

    def set(self, record, name, values):
        """Changes a value of the material of a part."""
        lists = self._part(record).rl
        table = lists.get("values") or lists["materials"]["values"]
        chosen, at = table["sets"][record["streams"][0]["buffer"]["a"]], 0
        for element in lists["materials"]["types"][chosen["type"]]["elements"]:
            if element["name"] == name:
                chosen["values"][at:at + len(values)] = values
                return
            at += element["count"]
        raise SystemExit(f"the wheel it is made like has no {name}")

    def colour(self, record, colour):
        self.set(record, "g_MattParams", [struct.pack("<f", value) for value in colour])

    def picture(self, record, name, rgba, see_through=False):
        code, mips, pixels = self.format.textures.compress(rgba, see_through)
        number = self.format.textures.add_keyed(self.scene, name, code, rgba.shape[1], rgba.shape[0], mips, pixels)
        table = self._part(record).rl["textures"]["items"]
        table.append([0xFFFFFFFF, number])
        self.set(record, "g_MeshTexture", [struct.pack("<I", len(table) - 1)])

    def save(self, file):
        self.format.parts.fill_empty(self.scene)
        file.write_bytes(self.format.chunks.replace_payload(self.data, self.path, self.format.scene.write(self.scene)))


def rest_of_the_wheel(file, formats, scale, depth):
    """What the car's own file has at the front left wheel: tyre, inside of the rim, brakes."""
    model, found = formats.model.read(file.read_bytes()), []
    for group in model.groups:
        name = model.elements[group.element].name if 0 <= group.element < len(model.elements) else ""
        numbers = np.array(formats.model.triangles(model, group, 0), int).reshape(-1, 3)
        if re.fullmatch(r"(?i)E_(AlloyRim|Tyre|BrakeDisc)_FrontLeft", name) and len(numbers):
            buffer = model.vertex_buffers[group.vertex_buffer]
            raw = np.frombuffer(model.data, np.uint8, buffer.size, buffer.start).reshape(buffer.count, buffer.stride)
            places = raw[:, :6].copy().view("<f2") if buffer.position_bytes == 8 else raw[:, :12].copy().view("<f4")
            found.append((places.astype(float) * [-1, 1, 1] - [depth, 0, 0])[numbers] / scale)
    return found


# -----------------------------------------------------------------------------------------------------------------


def make(recipe, folder):
    sys.path.insert(0, str(Path(recipe["blur_model_tools"])))
    import blur.chunks
    import blur.model
    import blur.parts
    import blur.scene
    import blur.textures

    formats = sys.modules["blur"]
    pieces = read_obj(folder / recipe["source"], recipe["pieces"])
    tyre = next(corners for name, corners in pieces.items() if name.endswith(recipe["tyre"])).reshape(-1, 3)
    middle = np.r_[recipe["rim_outside"], (tyre[:, 1:].min(0) + tyre[:, 1:].max(0)) / 2]
    radius, flatten, scale, depth = recipe["rim_radius"], recipe["flatten"], recipe["scale"], recipe["depth"]

    def along(x):
        return (x - recipe["rim_outside"]) / radius * flatten + OUTSIDE

    surfaces = {end: (np.concatenate([corners for name, corners in pieces.items() if name.endswith(end)]) - middle) / radius * [flatten, 1, 1]
                + [OUTSIDE, 0, 0] for end in recipe["surfaces"]}
    badge = recipe["cap"]
    cap_radius, cap_outside, cap_inside = badge["radius"] / radius, along(badge["outside"]), along(badge["outside"] - badge["length"])

    dots = np.concatenate([dots_on(part)[0] for part in (*surfaces.values(), *rest_of_the_wheel(folder / recipe["car"], formats, scale, depth))])
    levels = {}
    for end, corners in surfaces.items():
        points, triangles = weld(cut(corners, front_of_rim))
        seen = with_neighbours(triangles, seen_from_outside(points[triangles], dots))
        triangles = without_bits(points, triangles[seen & ~is_doubled(points[triangles], cap_radius, cap_outside - 0.07)])
        levels[end] = [with_normals(*level) for level in simplify(points, triangles, recipe["surfaces"][end]["triangles"])]
        print(f"{end}: {len(corners):,} triangles, {len(triangles):,} of them seen, now " + ", ".join(str(len(t)) for _, _, t in levels[end]))
    levels["the cap"] = [cap(cap_radius, cap_outside, cap_inside, steps) for steps in (28, 18, 12, 8)]

    # The light, worked out for all of them at once.
    solid = [levels[end][0][0][levels[end][0][2]] for end in levels]
    dots = np.concatenate([dots_on(corners)[0] for corners in solid])
    every = [level for end in levels for level in levels[end]]
    light = baked_light(np.concatenate([level[0] for level in every]), np.concatenate([level[1] for level in every]), dots)
    light = np.split(light, np.cumsum([len(level[0]) for level in every])[:-1])
    ready = {end: [(*level[:3], light.pop(0), level[3] if len(level) > 3 else None) for level in levels[end]] for end in levels}

    wheel = WheelFile(folder / recipe["like"], formats)
    first, *others = recipe["surfaces"]
    for end in others:
        wheel.colour(wheel.add(wheel.spokes, ready[end]), recipe["surfaces"][end]["colour"])
    wheel.fill(wheel.spokes, ready[first])
    wheel.colour(wheel.spokes, recipe["surfaces"][first]["colour"])
    wheel.fill(wheel.cap, ready["the cap"])
    name = Path(recipe["output"]).stem.replace(" ", "_")
    wheel.picture(wheel.cap, f"{name}_badge", np.asarray(Image.open(folder / badge["picture"]).convert("RGBA").resize((256, 256), Image.LANCZOS)))
    wheel.picture(wheel.turning, f"{name}_blur", turning_picture(
        [(solid[number], recipe["surfaces"][end]["colour"]) for number, end in enumerate(recipe["surfaces"])] + [(solid[-1], [0.2, 0.2, 0.2])]), True)
    wheel.save(folder / recipe["output"])
    print(f"{folder / recipe['output']}: {(folder / recipe['output']).stat().st_size:,} bytes")
    return solid


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    make(json.loads(Path(sys.argv[1]).read_text(encoding="utf-8")), Path(sys.argv[1]).resolve().parent)
