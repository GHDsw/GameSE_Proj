"""Build the static world model pack with Blender's bundled Python.

Run: blender --background --factory-startup --python-exit-code 1 --python Tools/BakeEnvironmentModels.py
"""

import math
import struct
from pathlib import Path

import bpy
from mathutils import Vector


ROOT = Path(__file__).resolve().parents[1]
WUXIA = ROOT / "SimpleGame" / "Assets" / "Wuxia"
ENVIRONMENT = WUXIA / "Environment"
MODELS = {
    "Wudang": ("Mountain_Gate", "Daoist_Main_Hall", "Side_Hall_East", "Lookout_Pavilion",
               "Disciple_Quarters", "Guest_House", "High_Shrine", "Scripture_House"),
    "Shaolin": ("Temple_Gate", "Main_Hall", "Side_Hall", "Monk_Quarters", "Kitchen_Dining",
                "Guest_House", "Food_Wood_Store", "Bell_Tower", "Scripture_House"),
    "HuiXu": ("Clan_Gate_Open", "Ancestral_Shrine", "Reception_Hall", "Alley_House", "One_Story_House",
              "Two_Story_House", "Side_Residence", "Inner_House", "Lineage_House", "Storehouse"),
    "Common": ("Gate_Tower",),
    "Village": ("Headman_House", "Shop", "Workshop"),
    "Nature": ("Rock_Cluster",),
    "Camp": ("Mountain_Hut", "River_Storehouse"),
    "Road": tuple(f"{surface}_{shape}" for surface in ("Dirt", "Stone")
                  for shape in ("End", "Straight", "Bend", "Tee", "Cross")),
}
VILLAGE_REFERENCES = {"Village/House": "01_House", "Village/Inn": "02_Inn",
                      "Village/House_Variant": "07_House_Variant", "Village/Storehouse": "08_Storehouse",
                      "Village/Market_Stall": "09_Market_Stall", "Nature/Pine": "11_Pine",
                      "Nature/Bamboo_Grove": "12_Bamboo_Grove"}
LIGHT = Vector((-0.45, -0.5, 1)).normalized()
TRIANGLE_LIMIT = 768


def reset_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)


def camp_material(name, color):
    material = bpy.data.materials.new(name)
    material.diffuse_color = (*color, 1)
    material.use_nodes = True
    material.node_tree.nodes.get("Principled BSDF").inputs["Base Color"].default_value = material.diffuse_color
    return material


def box(center, size, material):
    bpy.ops.mesh.primitive_cube_add(size=1, location=center)
    obj = bpy.context.object
    obj.scale = size
    obj.data.materials.append(material)


def gabled_roof(center_x, half_width, half_depth, eave, ridge, material):
    points = [(center_x - half_width, -half_depth, eave), (center_x + half_width, -half_depth, eave),
              (center_x + half_width, half_depth, eave), (center_x - half_width, half_depth, eave),
              (center_x, -half_depth, ridge), (center_x, half_depth, ridge)]
    mesh = bpy.data.meshes.new("Gabled roof")
    mesh.from_pydata(points, [], [(0, 1, 4), (3, 5, 2), (0, 4, 5, 3), (4, 1, 2, 5), (0, 3, 2, 1)])
    mesh.materials.append(material)
    bpy.context.collection.objects.link(bpy.data.objects.new(mesh.name, mesh))


def generate_camp(path, river):
    reset_scene()
    timber = camp_material("Dark timber", (0.20, 0.095, 0.047))
    planks = camp_material("Wood siding", (0.41, 0.26, 0.13))
    roof = camp_material("Reed roof" if river else "Bark shingles",
                         (0.29, 0.31, 0.18) if river else (0.27, 0.14, 0.089))
    trim = camp_material("Dyed cloth", (0.17, 0.33, 0.35) if river else (0.49, 0.16, 0.084))
    deck = 0.60 if river else 0.19
    box((0, 0, deck - 0.09), (5.6, 4.5, 0.18), timber)
    box((0, 0.27, deck + 1), (4.4, 3.0, 2), planks)
    for x in (-2.12, -0.72, 0.72, 2.12):
        box((x, -1.27, deck + 1), (0.14, 0.12, 2.12), timber)
    box((0, -1.28, deck + 0.79), (1.28, 0.11, 1.58), timber)
    box((0, -1.35, deck + 1.72), (1.55, 0.14, 0.26), trim)
    gabled_roof(0, 2.6, 1.95, deck + 2.05, deck + 3.0, roof)
    if river:
        for x in (-2.45, 2.45):
            for y in (-1.8, 1.8):
                box((x, y, deck * 0.55), (0.24, 0.24, deck * 1.1), timber)
        for step in range(3):
            box((0, -2.23 + step * 0.23, 0.10 + step * 0.10), (1.48, 0.40, 0.20 + step * 0.20), planks)
    else:
        box((-2.45, -1.82, 0.60), (0.17, 0.17, 1.2), timber)
        box((2.45, -1.82, 0.60), (0.17, 0.17, 1.2), timber)
        box((-1.95, -1.82, 0.46), (0.88, 0.12, 0.15), timber)
        box((1.95, -1.82, 0.46), (0.88, 0.12, 0.15), timber)
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=str(path), export_format="GLB")


def material_color(obj, index):
    material = obj.material_slots[index].material
    if material.node_tree:
        for node in material.node_tree.nodes:
            if node.type == "BSDF_PRINCIPLED":
                return node.inputs["Base Color"].default_value[:3]
    return material.diffuse_color[:3]


def bake_mesh(path, triangle_limit):
    reset_scene()
    bpy.ops.import_scene.gltf(filepath=str(path), merge_vertices=True)
    objects = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    faces = []
    for obj in objects:
        obj.data.calc_loop_triangles()
        if len(obj.data.loop_triangles) > triangle_limit:
            simplify = obj.modifiers.new("Planar simplification", "DECIMATE")
            simplify.decimate_type = "DISSOLVE"
            simplify.angle_limit = math.radians(4)
            simplify.delimit = {"MATERIAL", "NORMAL"}

        evaluated = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        evaluated.data.calc_loop_triangles()
        remaining = len(evaluated.data.loop_triangles)
        if remaining > triangle_limit:
            simplify = obj.modifiers.new("Triangle limit", "DECIMATE")
            simplify.ratio = triangle_limit / remaining

        evaluated = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        mesh = evaluated.data
        mesh.calc_loop_triangles()
        matrix = evaluated.matrix_world
        normal_matrix = matrix.to_3x3().inverted_safe().transposed()
        for triangle in mesh.loop_triangles:
            normal = (normal_matrix @ triangle.normal).normalized()
            light = 0.62 + 0.38 * max(0, normal.dot(LIGHT))
            color = tuple((value * light) ** (1 / 2.2) for value in material_color(evaluated, triangle.material_index))
            faces.extend((*tuple(matrix @ mesh.vertices[index].co), *color) for index in triangle.vertices)
    if not faces:
        raise ValueError(f"No triangles in {path}")
    return faces


def sources():
    for category, names in MODELS.items():
        for name in names:
            asset = f"{category}/{name}"
            yield asset, ENVIRONMENT / f"{asset}.glb"
    for asset, source in VILLAGE_REFERENCES.items():
        yield asset, WUXIA / "Village" / f"Wuxia_Village_{source}.glb"


def main():
    for name, river in (("Mountain_Hut", False), ("River_Storehouse", True)):
        path = ENVIRONMENT / "Camp" / f"{name}.glb"
        if not path.exists():
            generate_camp(path, river)
    assets = list(sources())
    output = WUXIA.parent / "EnvironmentModels.bin"
    temporary = output.with_suffix(".tmp")
    with temporary.open("wb") as pack:
        pack.write(struct.pack("<8sI", b"WXMODEL1", len(assets)))
        for key, source in assets:
            vertices = bake_mesh(source, 64 if key.startswith("Nature/") else TRIANGLE_LIMIT)
            name = key.encode("ascii")
            pack.write(struct.pack("<II", len(name), len(vertices)))
            pack.write(name)
            pack.writelines(struct.pack("<6f", *vertex) for vertex in vertices)
            print(f"{key}: {len(vertices) // 3} triangles")
    temporary.replace(output)


if __name__ == "__main__":
    main()
