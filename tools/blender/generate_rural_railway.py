# =========================================================
# ファイルの情報[generate_rural_railway.py]
#
# 制作者:ozawa souma        日付:2026/11/29
# 更新日:2026/11/30（木まくらぎの形状と材質）
# =========================================================
"""Blender のバックグラウンドモードで夏見の単線軌道を生成する。"""

import math
import random
import sys
import tempfile
from pathlib import Path

import bpy
import numpy as np


TRACK_LENGTH = 196.0
GAUGE = 1.067
HEAD_WIDTH = 0.065
RAIL_CENTER = (GAUGE + HEAD_WIDTH) / 2
RAIL_BASE = 0.150
RAIL_TOP = RAIL_BASE + 0.153
SLEEPER_LENGTH = 2.100
SLEEPER_WIDTH = 0.200
SLEEPER_DEPTH = 0.140
SLEEPER_TOP = RAIL_BASE - 0.008
SLEEPER_STEP = 0.624
TIMBER_BOARD_RANGES = ((23, 102), (151, 224), (265, 338), (374, 447),
                       (484, 551), (592, 660), (704, 772), (815, 886))
END_GRAIN_COLUMNS = 4
CROSSING_X = 6.1
CROSSING_HALF_WIDTH = 2.225
PANEL_TOP = RAIL_TOP - 0.009
ASSET_DIR = Path(__file__).resolve().parents[2] / "asset/maps/rural-town"
LAB_ASSET_DIR = ASSET_DIR.parents[1] / "graphics-lab"


class Mesh:
    def __init__(self, name, material):
        self.name = name
        self.material = material
        self.vertices = []
        self.faces = []
        self.uv = []

    def face(self, points, uv=None):
        first = len(self.vertices)
        self.vertices.extend(points)
        self.faces.append(tuple(range(first, first + len(points))))
        self.uv.extend(uv if uv is not None else [(p[0], p[1]) for p in points])

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.vertices, [], self.faces)
        mesh.update()
        layer = mesh.uv_layers.new()
        layer.data.foreach_set("uv", [value for vector in self.uv for value in vector])
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.collection.objects.link(obj)
        obj.data.materials.append(self.material)


def material(name, color, roughness, metal=0.0):
    result = bpy.data.materials.new(name)
    result.use_nodes = True
    shader = result.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*color, 1.0)
    shader.inputs["Roughness"].default_value = roughness
    shader.inputs["Metallic"].default_value = metal
    return result


def attach_texture(mat, pixels, path, normal=False):
    height, width, _ = pixels.shape
    image = bpy.data.images.new(path.stem, width=width, height=height, alpha=False)
    if normal:
        image.colorspace_settings.name = "Non-Color"
    rgba = np.ones((height, width, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(pixels, 0.0, 1.0)
    image.pixels.foreach_set(rgba.ravel())
    image.filepath_raw = str(path)
    image.file_format = "PNG"
    image.save()
    image.pack()
    link_image(mat, image, normal)


def link_image(mat, image, normal=False):
    nodes = mat.node_tree.nodes
    link = mat.node_tree.links.new
    shader = nodes.get("Principled BSDF")
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = image
    if normal:
        converter = nodes.new("ShaderNodeNormalMap")
        converter.inputs["Strength"].default_value = 0.63
        link(texture.outputs["Color"], converter.inputs["Color"])
        link(converter.outputs["Normal"], shader.inputs["Normal"])
    else:
        link(texture.outputs["Color"], shader.inputs["Base Color"])


def color_image(base, variation):
    return np.array(base) + variation[:, :, None]


def read_image(path, normal=False):
    image = bpy.data.images.load(str(path))
    if normal:
        image.colorspace_settings.name = "Non-Color"
    width, height = image.size
    rgba = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(rgba)
    bpy.data.images.remove(image)
    return rgba.reshape(height, width, 4)[:, :, :3]


def ballast_material(mat, folder):
    # 実写の砕石を使い、色だけ灰褐色に寄せる。法線は素材と同じ向きで使う。
    rgb = read_image(ASSET_DIR / "rail-ballast-diff.jpg")
    tint = np.array((0.58, 0.574, 0.563))
    attach_texture(mat, rgb * tint, folder / "rail_ballast.png")
    normal = bpy.data.images.load(str(ASSET_DIR / "rail-ballast-nor-gl.jpg"))
    normal.colorspace_settings.name = "Non-Color"
    normal.pack()
    link_image(mat, normal, normal=True)


def timber_material(mat, end_mat, folder):
    photo = read_image(LAB_ASSET_DIR / "siding-diff.jpg")
    relief = read_image(LAB_ASSET_DIR / "siding-nor_dx.jpg", normal=True)
    rng = np.random.default_rng(140)
    colors, normals, ends = [], [], []
    v, u = np.indices((192, 192), dtype=np.float32) / 191.0

    for i, (left, right) in enumerate(TIMBER_BOARD_RANGES):
        # 板同士の継ぎ目を避けて別々の木を切り出す。U は枕木の長手方向。
        across = np.linspace(left, right, 128).round().astype(int)
        rgb = photo[:, across, :].transpose(1, 0, 2)
        dx = relief[:, across, :].transpose(1, 0, 2)
        # 写真の軸を入れ替え、DirectX の緑チャンネルを glTF の向きに直す。
        normals.append(np.stack((1.0 - dx[:, :, 1], dx[:, :, 0], dx[:, :, 2]), axis=-1))
        gray = rgb @ np.array((0.30, 0.59, 0.11))
        age = (0.76, 0.86, 0.72, 0.94, 0.83, 0.89, 0.70, 0.80)[i]
        treated = rgb * 0.35 + gray[:, :, None] * 0.65
        treated *= np.array((1.05, 0.91, 0.78)) * age
        # 踏面が乾いた木と、交換直後の色が濃い木を混ぜる。
        shade = np.linspace(0.86, 1.0, 64)
        treated *= np.concatenate((shade, shade[::-1]))[:, None, None]
        if i in (1, 3, 5, 7):
            # 防腐処理の刺し跡は遠目で模様にならない程度に抑える。
            for row in (17, 37, 60, 84, 108):
                for column in range(25 + row % 13, rgb.shape[1] - 16, 29):
                    offset = rng.integers(-4, 5)
                    treated[row, column + offset:column + offset + 9] *= rng.uniform(0.76, 0.92)
        colors.append(treated)

        # 木口の年輪は中心をずらし、木の半径方向に先細りの乾燥割れを入れる。
        x = (u - rng.uniform(0.20, 0.78)) * (SLEEPER_WIDTH / SLEEPER_DEPTH)
        y = v - rng.uniform(-0.33, 0.19)
        radius = np.hypot(x, y)
        angle = np.arctan2(y, x)
        growth = radius + 0.013 * np.sin(angle * 5 + radius * 17) + 0.025 * np.sin(radius * 28 + i)
        ring = 0.045 * np.maximum(0.0, np.cos(math.tau * growth * (19 + i % 4))) ** 5
        tone = 0.016 * np.sin(growth * 29 + i) - ring + rng.normal(0, 0.013, u.shape)
        for ray in rng.uniform(-math.pi, math.pi, 3):
            angular_distance = np.arctan2(np.sin(angle - ray), np.cos(angle - ray))
            tapered = np.exp(-(angular_distance / 0.018) ** 2) * np.clip((radius - 0.30) / 0.35, 0.0, 1.0)
            tone -= tapered * rng.uniform(0.09, 0.15)
        tint = (0.385, 0.325, 0.262)
        ends.append(color_image(np.array(tint) * age, tone))

    attach_texture(mat, np.concatenate(colors, axis=0), folder / "rail_timber.png")
    attach_texture(mat, np.concatenate(normals, axis=0), folder / "rail_timber_normal.png", normal=True)
    end_rows = [np.concatenate(ends[i:i + END_GRAIN_COLUMNS], axis=1)
                for i in range(0, len(ends), END_GRAIN_COLUMNS)]
    attach_texture(end_mat, np.concatenate(end_rows, axis=0), folder / "rail_timber_end.png")


def build_materials(folder):
    result = {
        "ballast": material("Rural ballast and fine angular aggregate", (1, 1, 1), 0.94),
        "stone": material("Rural loose stone", (0.40, 0.359, 0.326), 0.90),
        "stone_grey": material("Rural grey loose stone", (0.38, 0.382, 0.365), 0.92),
        "wood": material("Rural weathered timber sleeper faces", (1, 1, 1), 0.88),
        "wood_end": material("Rural timber sleeper end grain", (1, 1, 1), 0.91),
        "tread": material("Rural polished steel rail crowns", (0.52, 0.55, 0.55), 0.36, 0.61),
        "rust": material("Rural oxidized rail web and foot", (1, 1, 1), 0.82, 0.12),
        "spikes": material("Rural iron spikes and tie plates", (0.25, 0.19, 0.155), 0.75, 0.25),
        "panel": material("Rural aged precast concrete crossing", (1, 1, 1), 0.88),
        "asphalt": material("Rural worn asphalt transition", (1, 1, 1), 0.91),
    }
    size = 448
    rng = np.random.default_rng(1067)
    ballast_material(result["ballast"], folder)
    timber_material(result["wood"], result["wood_end"], folder)

    v, u = np.indices((size, size), dtype=np.float32) / size
    tau = math.tau
    grain = rng.normal(0.0, 0.012, u.shape)

    rust = (0.045 * np.sin(tau * (3 * u + 0.7 * np.sin(tau * v))) * np.sin(tau * 7 * v)
            + 0.035 * np.sin(tau * (16 * u + 8 * v)) * np.cos(tau * (9 * v - u)) + grain * 1.6)
    attach_texture(result["rust"], color_image((0.325, 0.226, 0.161), rust), folder / "rail_oxidized_steel.png")

    # 染みを複数の向きと大きさで重ね、舗装の繰り返し模様を抑える。
    stains = np.zeros_like(u)
    for scale, strength in ((2, 0.012), (5, 0.008), (13, 0.005), (30, 0.003)):
        for _ in range(5):
            x, y = rng.integers(-scale, scale + 1, size=2)
            stains += np.sin(tau * (x * u + y * v) + rng.uniform(0, tau)) * strength
    grain = rng.normal(0, 0.026, u.shape)
    attach_texture(result["panel"], color_image((0.46, 0.432, 0.391), stains + grain),
                   folder / "rail_crossing_concrete.png")
    attach_texture(result["asphalt"], color_image((0.273, 0.275, 0.270), stains * 0.34 + grain * 0.75),
                   folder / "rail_crossing_asphalt.png")
    return result


def beveled_block(mesh, x0, x1, y0, y1, bottom, top, bevel):
    lower = [(x0, y0, bottom), (x1, y0, bottom), (x1, y1, bottom), (x0, y1, bottom)]
    rim = [(x, y, top - bevel) for x, y, _ in lower]
    upper = [(x0 + bevel, y0 + bevel, top), (x1 - bevel, y0 + bevel, top),
             (x1 - bevel, y1 - bevel, top), (x0 + bevel, y1 - bevel, top)]
    mesh.face(upper)
    for i in range(4):
        j = (i + 1) % 4
        for a, b in ((lower, rim), (rim, upper)):
            quad = [a[i], a[j], b[j], b[i]]
            mesh.face(quad, [(x, y + z) for x, y, z in quad])


def roadbed(mesh, rng):
    # 道床を一続きのメッシュにして、繰り返し配置の継ぎ目をなくす。
    profile = [(-1.82, 0.0), (-1.47, 0.068), (-1.17, 0.115), (-0.71, 0.128),
               (0.0, 0.122), (0.71, 0.128), (1.17, 0.115), (1.47, 0.068), (1.82, 0.0)]
    start = -TRACK_LENGTH / 2
    for i in range(int(TRACK_LENGTH) + 1):
        x = start + i
        current = [(x, y + rng.uniform(-0.035, 0.035), max(0.0, z + rng.uniform(-0.009, 0.009)))
                   for y, z in profile]
        if i:
            for j in range(len(profile) - 1):
                quad = [previous[j], current[j], current[j + 1], previous[j + 1]]
                mesh.face(quad, [(p[0] / 4.5, p[1] / 4.5) for p in quad])
        previous = current


def rails(tread, rust, spikes):
    # 50N の頭部・腹部・底部を断面で成形する。軌間は頭部の内面から測る。
    half = [(.0635, 0.000), (.0635, .010), (.0550, .014), (.0230, .022), (.0110, .030),
            (.0080, .042), (.0075, .098), (.0130, .110), (.0280, .115), (.0325, .125),
            (.0325, .141), (.0290, .148), (.0230, .151), (.0110, .153)]
    profile = half + [(-y, z) for y, z in reversed(half)]
    for center in (-RAIL_CENTER, RAIL_CENTER):
        joints = (-98, -72, -47, -22, 3, 28, 53, 78, 98)
        for section, (start, end) in enumerate(zip(joints, joints[1:])):
            x0 = start + (0.003 if section else 0.0)
            x1 = end - (0.003 if section < len(joints) - 2 else 0.0)
            for i, (y0, z0) in enumerate(profile):
                y1, z1 = profile[(i + 1) % len(profile)]
                target = tread if min(z0, z1) >= 0.148 else rust
                target.face([(x0, center + y0, RAIL_BASE + z0), (x0, center + y1, RAIL_BASE + z1),
                             (x1, center + y1, RAIL_BASE + z1), (x1, center + y0, RAIL_BASE + z0)],
                            [(x0 / 2, (y0 + z0) * 5), (x0 / 2, (y1 + z1) * 5),
                             (x1 / 2, (y1 + z1) * 5), (x1 / 2, (y0 + z0) * 5)])
            rust.face([(x0, center + y, RAIL_BASE + z) for y, z in reversed(profile)])
            rust.face([(x1, center + y, RAIL_BASE + z) for y, z in profile])
        for x in joints[1:-1]:
            for side in (-1, 1):
                y = center + side * 0.018
                beveled_block(rust, x - 0.25, x + 0.25, y - 0.011, y + 0.011, 0.181, 0.25, 0.006)
                for shift in (-0.18, -0.07, 0.07, 0.18):
                    nut_y = y + side * 0.011
                    beveled_block(spikes, x + shift - 0.013, x + shift + 0.013,
                                  nut_y - 0.005, nut_y + 0.005, 0.206, 0.225, 0.003)


def timber_sleeper(timber, end_grain, x, y, rng):
    width = SLEEPER_WIDTH + rng.uniform(-0.003, 0.004)
    length = SLEEPER_LENGTH + rng.uniform(-0.007, 0.007)
    bevel = rng.uniform(0.003, 0.009)
    tip_bevel = rng.uniform(0.004, 0.008)
    bottom = SLEEPER_TOP - SLEEPER_DEPTH
    half = width / 2
    # 厚さを変えずに、木口を面取りして使い込んだ角のわずかな丸みを出す。
    section = [(-half + bevel, bottom), (half - bevel, bottom), (half, bottom + bevel),
               (half, SLEEPER_TOP - bevel), (half - bevel, SLEEPER_TOP),
               (-half + bevel, SLEEPER_TOP), (-half, SLEEPER_TOP - bevel), (-half, bottom + bevel)]
    ring_y = (-length / 2, -length / 2 + tip_bevel, length / 2 - tip_bevel, length / 2)
    rings = []
    for index, longitudinal in enumerate(ring_y):
        inset = tip_bevel * 0.64 if index in (0, 3) else 0.0
        rings.append([(x + cross * (1 - inset / half), y + longitudinal,
                       bottom + inset + (height - bottom) * (1 - 2 * inset / SLEEPER_DEPTH))
                      for cross, height in section])

    variants = len(TIMBER_BOARD_RANGES)
    variant = rng.randrange(variants)
    reverse = rng.choice((False, True))
    # 上面と両側面を一枚の木として展開し、面取り部でも木目を長手方向に通す。
    across = (0.045, 0.955, 0.945, 0.785, 0.745, 0.255, 0.215, 0.055)
    for ring, (start, end) in enumerate(zip(rings, rings[1:])):
        start_u = 0.018 + 0.964 * (ring_y[ring] / length + 0.5)
        end_u = 0.018 + 0.964 * (ring_y[ring + 1] / length + 0.5)
        if reverse:
            start_u, end_u = 1.0 - start_u, 1.0 - end_u
        for i in range(len(section)):
            j = (i + 1) % len(section)
            v0, v1 = (variant + across[i]) / variants, (variant + across[j]) / variants
            timber.face([start[i], end[i], end[j], start[j]], [(start_u, v0), (end_u, v0), (end_u, v1), (start_u, v1)])

    end_rows = variants // END_GRAIN_COLUMNS
    for ring in (rings[0], list(reversed(rings[-1]))):
        uv = [((variant % END_GRAIN_COLUMNS + 0.035 + 0.93 * ((px - x) / width + 0.5)) / END_GRAIN_COLUMNS,
               (variant // END_GRAIN_COLUMNS + 0.035 + 0.93 * ((pz - bottom) / SLEEPER_DEPTH)) / end_rows)
              for px, _, pz in ring]
        end_grain.face(ring, uv)


def sleepers(timber, end_grain, spikes, rng):
    # 在来線の並まくらぎ2号を基準にし、レールを支える上面の高さは揃える。
    for i in range(313):
        x = (i - 156) * SLEEPER_STEP + rng.uniform(-0.015, 0.015)
        if abs(x - CROSSING_X) < CROSSING_HALF_WIDTH + SLEEPER_WIDTH / 2:
            continue
        center_y = rng.uniform(-0.023, 0.023)
        timber_sleeper(timber, end_grain, x, center_y, rng)
        for y in (-RAIL_CENTER, RAIL_CENTER):
            beveled_block(spikes, x - 0.069, x + 0.069, y - 0.097, y + 0.097, SLEEPER_TOP - 0.002, RAIL_BASE, 0.003)
            if -42 < x < 33:
                # 犬くぎの頭がレール底部の端にかかる。
                for side in (-1, 1):
                    spike_x, spike_y = x + 0.034 * side, y + 0.066 * side
                    beveled_block(spikes, spike_x - 0.016, spike_x + 0.016, spike_y - 0.014,
                                  spike_y + 0.014, RAIL_BASE, RAIL_BASE + 0.020, 0.005)


def loose_stones(stone, grey, rng):
    # 駅前の視認距離内だけ、道床の肩と枕木の間に立体の砕石を混ぜる。
    for _ in range(5000):
        x, y = rng.uniform(-38, 29), rng.uniform(-1.55, 1.55)
        if abs(x - CROSSING_X) < CROSSING_HALF_WIDTH + 0.12:
            continue
        if abs(abs(y) - RAIL_CENTER) < 0.077:
            continue
        if abs(y) < 1.06 and abs(x - round(x / SLEEPER_STEP) * SLEEPER_STEP) < 0.12:
            continue
        radius = rng.uniform(0.014, 0.036)
        z = min(0.120, 0.12 - max(0.0, abs(y) - 1.06) * 0.14)
        angle = rng.random() * math.tau
        base = [(x + math.cos(angle + i * math.tau / 5) * radius * rng.uniform(0.62, 1.24),
                 y + math.sin(angle + i * math.tau / 5) * radius, z - 0.014) for i in range(5)]
        crown = (x + radius * 0.22, y - radius * 0.36, z + radius * rng.uniform(0.4, 0.94))
        target = grey if rng.random() < 0.62 else stone
        for i in range(5):
            target.face([base[i], base[(i + 1) % 5], crown])


def crossing(concrete, asphalt, spikes):
    # レール頭頂のすぐ下で舗装を止め、車輪のフランジが通る溝を内側に残す。
    inner_edge = GAUGE / 2 - 0.059
    outer_edge = RAIL_CENTER + HEAD_WIDTH / 2 + 0.012
    span = CROSSING_HALF_WIDTH * 2
    segments = 7
    for i in range(segments):
        x0 = CROSSING_X - CROSSING_HALF_WIDTH + span * i / segments + 0.004
        x1 = x0 + span / segments - 0.008
        for y0, y1 in ((-1.45, -outer_edge), (-inner_edge, inner_edge), (outer_edge, 1.45)):
            beveled_block(concrete, x0, x1, y0, y1, 0.105, PANEL_TOP, 0.006)
        if i in (0, 2, 4, 6):
            for y in (-1.22, 1.22):
                hole_x = (x0 + x1) / 2
                beveled_block(spikes, hole_x - 0.022, hole_x + 0.022, y - 0.017, y + 0.017,
                              PANEL_TOP - 0.003, PANEL_TOP + 0.001, 0.001)

    # 既存の地形舗装はそのまま使い、板の端にだけ勾配のある擦り付けを入れる。
    profile = ((1.45, PANEL_TOP - 0.004), (1.70, 0.273), (2.00, 0.237),
               (2.43, 0.167), (2.86, 0.092))
    for side in (-1, 1):
        for (near, high), (far, low) in zip(profile, profile[1:]):
            near_width = CROSSING_HALF_WIDTH - (near - 1.45) * 0.095
            far_width = CROSSING_HALF_WIDTH - (far - 1.45) * 0.095
            quad = [(CROSSING_X - near_width, side * near, high), (CROSSING_X + near_width, side * near, high),
                    (CROSSING_X + far_width, side * far, low), (CROSSING_X - far_width, side * far, low)]
            asphalt.face(quad if side > 0 else list(reversed(quad)))


def export(output):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    rng = random.Random(1067)
    with tempfile.TemporaryDirectory() as scratch:
        meshes = {label: Mesh(mat.name, mat) for label, mat in build_materials(Path(scratch)).items()}
        roadbed(meshes["ballast"], rng)
        rails(meshes["tread"], meshes["rust"], meshes["spikes"])
        sleepers(meshes["wood"], meshes["wood_end"], meshes["spikes"], random.Random(2140))
        loose_stones(meshes["stone"], meshes["stone_grey"], rng)
        crossing(meshes["panel"], meshes["asphalt"], meshes["spikes"])
        for mesh in meshes.values():
            mesh.finish()
        bpy.ops.object.select_all(action="SELECT")
        bpy.context.view_layer.objects.active = bpy.data.objects[meshes["ballast"].name]
        bpy.ops.object.join()
        obj = bpy.context.object
        obj.name = "Natsumi single track and crossing"
        obj["creator"] = "ozawa souma"
        obj["created"] = "2026/11/29"
        obj["updated"] = "2026/11/30"
        obj["gauge_mm"] = 1067
        bpy.ops.export_scene.gltf(filepath=str(output), export_format="GLB", export_extras=True)


if __name__ == "__main__":
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    asset = Path(arguments[0]).resolve() if arguments else ASSET_DIR / "railway-jp.glb"
    export(asset)
