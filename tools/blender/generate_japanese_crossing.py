# =========================================================
# ファイルの情報[generate_japanese_crossing.py]
#
# 制作者:ozawa souma        日付:2026/11/29
# =========================================================
"""Blender のバックグラウンドモードで夏見踏切の GLB を生成する。"""

import math
import sys
import tempfile
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector


def material(name, color, roughness, metallic=0.0):
    result = bpy.data.materials.new(name)
    result.use_nodes = True
    shader = result.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*color, 1.0)
    shader.inputs["Roughness"].default_value = roughness
    shader.inputs["Metallic"].default_value = metallic
    return result


def albedo(material_data, name, rgb, scratch_dir):
    # 元写真を貼らず、塗装の濃淡とコンクリートの粒をベイクして GLB に埋め込む。
    height, width, _ = rgb.shape
    image = bpy.data.images.new(name, width=width, height=height, alpha=False)
    pixels = np.ones((height, width, 4), dtype=np.float32)
    pixels[:, :, :3] = np.clip(rgb, 0.0, 1.0)
    image.pixels.foreach_set(pixels.ravel())
    image.filepath_raw = str(scratch_dir / (name + ".png"))
    image.file_format = "PNG"
    image.save()
    image.pack()
    nodes = material_data.node_tree.nodes
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = image
    material_data.node_tree.links.new(texture.outputs["Color"], nodes.get("Principled BSDF").inputs["Base Color"])


def materials(scratch_dir):
    palette = {
        "yellow": material("Traffic yellow enamel", (0.94, 0.72, 0.14), 0.53),
        "black": material("Black impact-resistant paint", (0.095, 0.103, 0.103), 0.59),
        "rubber": material("Rubber and gaskets", (0.049, 0.056, 0.053), 0.84),
        "steel": material("Weathered galvanized steel", (0.42, 0.44, 0.43), 0.52, 0.50),
        "rod_yellow": material("Yellow FRP", (0.95, 0.76, 0.19), 0.54),
        "rod_black": material("Black FRP", (0.10, 0.109, 0.11), 0.62),
        "red": material("Unlit ruby lens", (0.41, 0.045, 0.061), 0.25),
        "red_dark": material("Dark red lens relief", (0.29, 0.029, 0.041), 0.33),
        "white": material("Off-white reflector", (0.91, 0.89, 0.77), 0.52),
        "concrete": material("Aggregate and weather stains", (1.0, 1.0, 1.0), 0.91),
        "panel": material("Diagonal enamel and wear", (1.0, 1.0, 1.0), 0.55),
    }
    coordinate = np.arange(256, dtype=np.float32) / 255.0
    u, v = np.meshgrid(coordinate, coordinate)
    rng = np.random.default_rng(614)
    grain = rng.normal(0, 0.021, u.shape)
    mottling = 0.024 * np.sin(u * 30 + 4 * np.sin(v * 19)) * np.sin(v * 42 - u * 10)
    concrete = np.array((0.47, 0.465, 0.43)) + (grain + mottling)[:, :, None]
    pits = rng.random(u.shape) < 0.027
    concrete[pits] *= 0.79
    albedo(palette["concrete"], "crossing_concrete", concrete, scratch_dir)

    diagonal = v - 0.68 * u
    band = (diagonal > 0.035) & (diagonal < 0.47)
    paint = np.where(band[:, :, None], (0.115, 0.12, 0.113), (0.94, 0.72, 0.14)).astype(np.float32)
    paint += (grain * 0.32 + mottling * 0.38)[:, :, None]
    runoff = np.maximum(0, np.sin(u * 298) + np.sin(u * 159 + 1.3) - 1.32)
    paint *= 1.0 - (0.08 * runoff * (1.0 - v) ** 2)[:, :, None]
    chipped = ((np.minimum(u, 1.0 - u) < 0.022) | (v < 0.025)) & (rng.random(u.shape) < 0.07)
    paint[chipped] = (0.34, 0.25, 0.15)
    albedo(palette["panel"], "crossing_enamel", paint, scratch_dir)
    return palette


def finish(name, material_data):
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(material_data)
    return obj


def box(name, center, size, material_data, bevel=0.0, rotation=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=center)
    obj = finish(name, material_data)
    obj.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.rotation_euler.y = rotation
    if bevel:
        modifier = obj.modifiers.new("Rounded edges", "BEVEL")
        modifier.width = bevel
        modifier.segments = 2
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    return obj


def shaft(name, start, end, radius, material_data, end_radius=None, sides=20):
    start, end = Vector(start), Vector(end)
    direction = end - start
    if end_radius is None:
        end_radius = radius
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=radius, radius2=end_radius,
                                  depth=direction.length, location=(start + end) * 0.5)
    obj = finish(name, material_data)
    obj.rotation_euler = direction.to_track_quat("Z", "Y").to_euler()
    for polygon in obj.data.polygons:
        polygon.use_smooth = len(polygon.vertices) == 4 and sides > 8
    return obj


def mesh_object(name, vertices, faces, material_slots):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for material_data in material_slots:
        mesh.materials.append(material_data)
    return obj


def door_panel(front_y, p):
    # 印刷面は扉の外側に置く。斜線と塗装の傷は同じ面に描く。
    obj = mesh_object("Printed service door", [(-0.275, front_y, 0.71), (0.275, front_y, 0.71),
                      (0.275, front_y, 1.37), (-0.275, front_y, 1.37)], [(0, 1, 2, 3)], [p["panel"]])
    uv = obj.data.uv_layers.new()
    for loop, coordinate in zip(uv.data, ((0, 0), (1, 0), (1, 1), (0, 1))):
        loop.uv = coordinate


def drive(p):
    box("Concrete footing", (0, 0, 0.079), (0.88, 0.65, 0.158), p["concrete"], 0.024)
    box("Steel base plate", (0, 0, 0.17), (0.56, 0.48, 0.027), p["black"], 0.018)
    for x in (-0.21, 0.21):
        for y in (-0.17, 0.17):
            shaft("Anchor washer", (x, y, 0.18), (x, y, 0.187), 0.034, p["steel"])
            shaft("Anchor nut", (x, y, 0.186), (x, y, 0.209), 0.025, p["steel"], sides=6)
    box("Drive stand", (0, 0, 0.429), (0.28, 0.29, 0.50), p["black"], 0.025)
    box("Cast foot", (0, 0, 0.224), (0.39, 0.37, 0.092), p["black"], 0.025)
    shaft("Conduit", (-0.125, 0.115, 0.147), (-0.125, 0.115, 0.68), 0.026, p["rubber"])
    box("Motor housing", (0, 0.035, 1.036), (0.62, 0.47, 0.75), p["yellow"], 0.054)
    box("Housing rim", (0, -0.202, 1.04), (0.578, 0.034, 0.703), p["rubber"], 0.020)
    box("Service door", (0, -0.228, 1.04), (0.57, 0.030, 0.683), p["yellow"], 0.013)
    door_panel(-0.244, p)
    for z in (0.82, 1.25):
        box("Door hinge leaf", (-0.265, -0.258, z), (0.059, 0.025, 0.089), p["steel"], 0.005)
        shaft("Door hinge pin", (-0.288, -0.276, z - 0.049), (-0.288, -0.276, z + 0.049), 0.014, p["steel"])
        shaft("Door lock fastener", (0.240, -0.243, z), (0.240, -0.259, z), 0.017, p["steel"], sides=6)
    box("Inspection plate", (0.166, -0.253, 0.754), (0.14, 0.011, 0.044), p["white"], 0.003)
    for i, width in enumerate((0.073, 0.092, 0.052)):
        box("Inspection plate engraving", (0.166, -0.260, 0.743 + i * 0.011),
            (width, 0.003, 0.002), p["black"])
    for z in (0.78, 0.82, 0.86):
        box("Vent louver", (-0.313, 0.054, z), (0.019, 0.180, 0.020), p["black"], 0.006)
    shaft("Motor flange", (0.297, 0, 1.09), (0.367, 0, 1.09), 0.15, p["black"])
    shaft("Drive axle", (0.349, 0, 1.09), (0.533, 0, 1.09), 0.078, p["steel"])


def raised_barrier(p):
    # マップで同じモデルを反対向きに置くと、どちらも道路側へわずかに傾く。
    angle = math.radians(82)
    pivot = Vector((0.482, 0, 1.09))
    direction = Vector((math.cos(angle), 0, math.sin(angle)))
    transverse = Vector((direction.z, 0, -direction.x))
    side = Vector((0, 1, 0))

    box("Breakaway holder", pivot + direction * 0.18, (0.207, 0.215, 0.40), p["black"],
        0.024, math.pi / 2 - angle)
    for y in (-0.125, 0.125):
        box("Breakaway side plate", pivot + direction * 0.17 + side * y,
            (0.198, 0.042, 0.29), p["black"], 0.015, math.pi / 2 - angle)
    for distance in (0.072, 0.263):
        center = pivot + direction * distance
        shaft("Holder bolt", center - side * 0.159, center + side * 0.159, 0.022, p["steel"], sides=6)
    shaft("Galvanized rod sleeve", pivot + direction * 0.31, pivot + direction * 0.51, 0.053, p["steel"], 0.047)

    # 一本の先細りの遮断かんに色帯を割り当て、帯どうしで断面を共有する。
    lengths = (0.46, 0.68, 0.93, 1.25, 1.57, 1.89, 2.21, 2.53, 2.85, 3.17, 3.49,
               3.81, 4.06, 4.29, 4.48, 4.52)
    stripes = (1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1)
    sides = 16
    vertices = []
    for distance in lengths:
        radius = 0.043 - 0.025 * distance / lengths[-1]
        center = pivot + direction * distance
        for i in range(sides):
            phase = math.tau * i / sides
            vertices.append(center + radius * (transverse * math.cos(phase) + side * math.sin(phase)))
    faces = []
    for ring in range(len(stripes)):
        for i in range(sides):
            a = ring * sides + i
            b = ring * sides + (i + 1) % sides
            faces.append((a, b, b + sides, a + sides))
    faces.extend((tuple(reversed(range(sides))), tuple(range(len(vertices) - sides, len(vertices)))))
    obj = mesh_object("Tapered fiberglass barrier", vertices, faces, [p["rod_yellow"], p["rod_black"]])
    uv = obj.data.uv_layers.new()
    for polygon in obj.data.polygons:
        if polygon.index < len(stripes) * sides:
            ring, segment = divmod(polygon.index, sides)
            polygon.material_index = stripes[ring]
            polygon.use_smooth = True
            coords = ((segment, ring), (segment + 1, ring), (segment + 1, ring + 1), (segment, ring + 1))
            for loop, (u, v) in zip(polygon.loop_indices, coords):
                uv.data[loop].uv = (u / sides, lengths[v] / lengths[-1])
        else:
            polygon.material_index = 1

    for distance in (1.43, 2.71, 3.97):
        # 薄い反射材は道路から見える側の丸みに沿わせる。
        radius = 0.045 - 0.025 * distance / lengths[-1]
        vertices = []
        for offset in (-0.026, 0.026):
            for i in range(5):
                phase = math.radians(225 + 22.5 * i)
                vertices.append(pivot + direction * (distance + offset) + radius *
                                (transverse * math.cos(phase) + side * math.sin(phase)))
        mesh_object("Reflective marker", vertices, [(i, i + 1, i + 6, i + 5) for i in range(4)], [p["white"]])


def warning_lamp(x, z, p):
    shaft("Round signal backplate", (x, -0.006, z), (x, -0.102, z), 0.219, p["black"], 0.212, 32)
    shaft("Lens gasket", (x, -0.097, z), (x, -0.126, z), 0.123, p["rubber"], sides=32)
    shaft("Ruby signal lens", (x, -0.119, z), (x, -0.148, z), 0.108, p["red"], 0.097, 32)
    for shift in (-0.046, -0.024, 0.0, 0.024, 0.046):
        half_width = math.sqrt(0.090 ** 2 - shift ** 2)
        shaft("Lens molded ribs", (x - half_width, -0.149, z + shift), (x + half_width, -0.149, z + shift),
              0.0026, p["red_dark"], sides=6)

    # フードの上ほど突き出すようにして、下から赤いレンズが見える構造にする。
    vertices = []
    segments = 20
    for radius in (0.127, 0.140):
        for front in (False, True):
            for i in range(segments + 1):
                phase = math.radians(-32 + 244 * i / segments)
                projection = 0.07 + 0.145 * max(math.sin(phase), 0.0) if front else 0.0
                vertices.append((x + radius * math.cos(phase), -0.105 - projection,
                                 z + radius * math.sin(phase)))
    stride = segments + 1
    faces = []
    for i in range(segments):
        a, b, c, d = (i + stride * ring for ring in range(4))
        faces.extend(((a, a + 1, b + 1, b), (c, d, d + 1, c + 1),
                      (b, b + 1, d + 1, d), (a, c, c + 1, a + 1)))
    faces.extend(((0, stride, 3 * stride, 2 * stride),
                  (segments, 2 * stride + segments, 3 * stride + segments, stride + segments)))
    obj = mesh_object("Signal visor", vertices, faces, [p["black"]])
    # 外周と裏面の法線を揃え、暗い内側も斜めから描画できるようにする。
    import bmesh
    topology = bmesh.new()
    topology.from_mesh(obj.data)
    bmesh.ops.recalc_face_normals(topology, faces=list(topology.faces))
    topology.to_mesh(obj.data)
    topology.free()


def warning_signal(p):
    x = -0.98
    box("Signal mast footing", (x, 0.26, 0.057), (0.62, 0.58, 0.114), p["concrete"], 0.026)
    box("Signal mast base", (x, 0.26, 0.129), (0.288, 0.276, 0.036), p["steel"], 0.015)
    levels = (0.14, 0.40, 0.70, 1.00, 1.30, 1.60, 1.90, 2.20, 2.48, 2.76, 3.04, 3.28)
    for i, (bottom, top) in enumerate(zip(levels, levels[1:])):
        finish_radius = 0.059 - top * 0.003
        shaft("Striped warning mast", (x, 0.26, bottom), (x, 0.26, top),
              0.059 - bottom * 0.003, p["yellow" if i % 2 else "black"], finish_radius)
    shaft("Mast cap", (x, 0.26, 3.25), (x, 0.26, 3.30), 0.059, p["steel"], 0.040)

    box("Crossbuck mount", (x, 0.165, 2.94), (0.145, 0.17, 0.48), p["steel"], 0.014)
    # 交差する二枚の警標は取付金具の厚みだけ前後に離す。
    for blade, y in ((-1, 0.073), (1, 0.015)):
        rotation = blade * math.radians(46)
        axis = Vector((math.cos(rotation), 0, -math.sin(rotation)))
        center = Vector((x, y, 2.99))
        box("Crossbuck blade", center, (1.19, 0.042, 0.157), p["yellow"], 0.011, rotation)
        for distance, width in ((-0.30, 0.21), (0.0, 0.21), (0.30, 0.21)):
            box("Black band on crossbuck", center + distance * axis + Vector((0, -0.024, 0)),
                (width, 0.010, 0.149), p["black"], 0.003, rotation)
    for offset in (-0.041, 0.041):
        shaft("Crossbuck bolt", (x + offset, -0.012, 2.99), (x + offset, -0.025, 2.99),
              0.014, p["steel"], sides=6)

    shaft("Warning light crossarm", (x - 0.53, 0.165, 2.38), (x + 0.53, 0.165, 2.38), 0.027, p["black"])
    for offset in (-0.36, 0.36):
        box("Signal head hanger", (x + offset, 0.104, 2.295), (0.12, 0.21, 0.22), p["steel"], 0.013)
        warning_lamp(x + offset, 2.22, p)
    box("Audible warning housing", (x, 0.066, 1.71), (0.284, 0.28, 0.207), p["black"], 0.029)
    for z in (1.66, 1.685, 1.71, 1.735, 1.76):
        box("Speaker louver", (x, -0.077, z), (0.197, 0.012, 0.009), p["steel"], 0.003)


def export(output):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    with tempfile.TemporaryDirectory() as scratch_dir:
        p = materials(Path(scratch_dir))
        drive(p)
        raised_barrier(p)
        warning_signal(p)

        # 静的オブジェクトのためメッシュをまとめ、材質単位に描画できる GLB にする。
        bpy.ops.object.select_all(action="SELECT")
        bpy.context.view_layer.objects.active = bpy.data.objects["Concrete footing"]
        bpy.ops.object.join()
        obj = bpy.context.object
        obj.name = "Natsumi crossing - gate and warning signal"
        obj["creator"] = "ozawa souma"
        obj["created"] = "2026/11/29"
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        bpy.ops.export_scene.gltf(filepath=str(output), export_format="GLB", export_extras=True)


if __name__ == "__main__":
    project = Path(__file__).resolve().parents[2]
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    destination = Path(arguments[0]).resolve() if arguments else project / "asset/maps/rural-town/crossing-jp.glb"
    export(destination)
